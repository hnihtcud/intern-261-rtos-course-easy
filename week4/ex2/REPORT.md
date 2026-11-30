# Report — Week 4 / Ex2

`student_id`: 2510379    Commit của PREDICTION.md: dcb1a3f


## 1. Mô tả lỗi non-FromISR đã sửa
Vị trí trong code, thông điệp/hành vi quan sát được trước khi sửa, và giải
thích chính xác vì sao đó là lỗi (tên macro assert nếu có, cơ chế kernel).

**Trả lời:**

Vị trí lỗi

- Trong `app/sampler_isr.c`, hàm `sampler_timer_callback()` được gọi khi CPU đang xử lý ngắt TIM2. Bản trước khi sửa dùng lệnh sau để đưa mẫu `s` vào hàng đợi:

```c
xQueueSend(sample_queue, &s, 0);
```

Hành vi quan sát được trước khi sửa

- Khi chạy đến lệnh gửi mẫu, debugger cho thấy chương trình đi vào `xQueueGenericSend()` rồi tới `vPortEnterCritical()`. Trong `vPortEnterCritical()`, FreeRTOS có phép kiểm tra `configASSERT` dành cho trường hợp gọi API của task từ ngữ cảnh ngắt.

Vì sao chương trình đi tới `configASSERT`?

- `xQueueSend()` là một macro gọi `xQueueGenericSend()`. Để cập nhật hàng đợi an toàn, `xQueueGenericSend()` gọi `taskENTER_CRITICAL()` để vào vùng tới hạn. Trên Cortex-M3, lời gọi này dẫn tới `vPortEnterCritical()`.
- Trong `vPortEnterCritical()`, FreeRTOS che các ngắt theo ngưỡng ưu tiên của kernel và tăng bộ đếm `uxCriticalNesting`. Nếu bộ đếm tăng từ `0` lên `1`, đây là lần vào vùng tới hạn ngoài cùng. FreeRTOS thực hiện kiểm tra `configASSERT` ở lần này.
- Điều kiện bên trong `configASSERT` lấy trường `VECTACTIVE` từ thanh ghi `ICSR`. Trường này bằng `0` khi CPU đang ở chế độ thực thi bình thường, chẳng hạn khi chạy một task. Khi CPU đang xử lý ngắt TIM2, trường này chứa số hiệu ngoại lệ đang chạy nên khác `0`.
- `sampler_timer_callback()` là hàm được gọi từ ngắt TIM2, vì vậy CPU vẫn ở ngữ cảnh ngắt khi chạy vào `vPortEnterCritical()`. Do `VECTACTIVE != 0`, phép so sánh `== 0` cho kết quả sai khi nhánh kiểm tra được thực thi.

```c
if (uxCriticalNesting == 1)
{
    configASSERT((portNVIC_INT_CTRL_REG & portVECTACTIVE_MASK) == 0);
}
```

Cách sửa

- Thay `xQueueSend()` bằng `xQueueSendFromISR()` tại chỗ gửi mẫu trong ngắt:

```c
BaseType_t xHigherPriorityTaskWoken = pdFALSE;

xQueueSendFromISR(sample_queue, &s, &xHigherPriorityTaskWoken);
portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
```

- `xQueueSendFromISR()` dùng cơ chế bảo vệ hàng đợi dành cho ISR. Nếu gửi mẫu thành công và đánh thức một task có ưu tiên cao hơn task vừa bị ngắt, FreeRTOS đặt `xHigherPriorityTaskWoken` thành `pdTRUE`. Khi đó, `portYIELD_FROM_ISR()` yêu cầu chuyển task sau khi xử lý xong ngắt.
## 2. Kiến trúc hiện thực
So với design doc `week4/ex1/REPORT.md`: có điểm nào phải đổi so với thiết
kế ban đầu không? Vì sao?

**Trả lời:**

Kiến trúc Ex2 bám sát thiết kế trong `week4/ex1/REPORT.md`. TIM2 tạo nhịp lấy mẫu, `process_task` xử lý từng mẫu và `logger_task` gom mẫu thành khối để gửi UART. Hai hàng đợi giúp mỗi giai đoạn nhận dữ liệu theo thứ tự và chờ khi chưa có mẫu.

### Lấy mẫu bằng ISR

Trong luồng đọc MPU6050, việc lấy mẫu diễn ra qua hai ngắt:

1. **Ngắt TIM2 khởi động lượt đọc.** TIM2 phát ngắt ở tần số 400 Hz, tức mỗi 2.500 µs. `sampler_timer_callback()` gọi `mpu6050_read_sample()` để bắt đầu giao dịch I²C bằng `HAL_I2C_Mem_Read_IT()`. Sau khi khởi động giao dịch, ngắt TIM2 kết thúc. HAL tiếp tục nhận dữ liệu qua ngắt I²C và ghi vào buffer tĩnh 14 B.
2. **Callback hoàn tất I²C gửi mẫu vào queue.** Khi đã nhận đủ 14 byte, HAL gọi `HAL_I2C_MemRxCpltCallback()`. Callback ghi timestamp DWT, giải mã sáu giá trị gia tốc và gyro, rồi dùng `xQueueSendFromISR()` để chép một mẫu `sensor_sample_t` 16 B vào `sample_queue`, tương ứng với `raw_q` trong sơ đồ Ex1. Nếu thao tác gửi đánh thức `process_task` có ưu tiên cao hơn task vừa bị ngắt, `portYIELD_FROM_ISR()` yêu cầu chuyển task khi thoát ngắt.

Cách này dùng TIM2 để định kỳ khởi động lượt đọc và chỉ đưa mẫu vào hàng đợi khi dữ liệu I²C đã đầy đủ. Công việc lấy mẫu diễn ra trong ngữ cảnh ngắt, nên thiết kế dùng hai task ứng dụng là `process_task` và `logger_task`.

### Xử lý và ghi dữ liệu

`process_task` nhận từng mẫu từ `raw_q` (16 mẫu) và chuyển kết quả sang `log_q` (32 mẫu). Task này có ưu tiên cao hơn `logger_task` để xử lý mẫu mới kịp thời. `logger_task` nhận dữ liệu từ `log_q`, gom đủ 32 mẫu rồi gửi một khối 512 B qua USART1.

## 3. Thông lượng UART

| Đại lượng | Dự đoán | Đo được bằng Saleae |
|---|---:|---:|
| Khối/giây | 12,5 khối/s | **12,5 khối/s** |
| Thời gian truyền một khối | ≈ 44.444 µs | **44.450 µs** |

### Số khối mỗi giây

TIM2 kích hoạt lấy mẫu ở **400 Hz**, tương ứng một mẫu mỗi `1.000 / 400 = 2,5 ms`. Task ghi UART gom **32 mẫu** thành một khối. Khi hệ thống chạy ổn định và không mất mẫu, cứ `32 × 2,5 = 80 ms` thì có đủ dữ liệu cho một khối. Thông lượng dự đoán là `400 / 32 = 12,5 khối/s`.

Trên Saleae, mỗi cạnh lên của PA8 đánh dấu lúc bắt đầu gọi `HAL_UART_Transmit()`. Khoảng cách đo được giữa hai cạnh lên liên tiếp là **80 ms**, tức cứ 80 ms hệ thống bắt đầu gửi một khối. Quy đổi sang một giây:

`1.000 ms/s ÷ 80 ms/khối = 12,5 khối/s`.

### Thời gian truyền một khối

Mỗi khối chứa `32 × 16 = 512 byte`. UART chạy ở **115.200 baud**, cấu hình **8N1**. Mỗi byte chiếm 10 bit trên đường truyền, gồm 1 bit start, 8 bit dữ liệu và 1 bit stop. Thời gian truyền lý thuyết là:

`512 byte × 10 bit/byte ÷ 115.200 bit/s ≈ 44,444 ms ≈ 44.444 µs`.

PA8 lên mức cao ngay trước khi gọi `HAL_UART_Transmit()` và xuống mức thấp ngay sau khi hàm trả về. Độ rộng đo được từ cạnh lên đến cạnh xuống của cùng một xung là **44,450 ms = 44.450 µs**. Giá trị này bao gồm thời gian thực thi lời gọi gửi UART và gần với thời gian truyền dự đoán.

![](./Ques3_1.jpg)
![](./Ques3_2.jpg)

## 4. Lệch so với dự đoán
Mỗi mục lệch + nguyên nhân.

**Trả lời:**

| Hạng mục | Dự đoán | Kết quả thực tế | Kết luận |
|---|---|---|---|
| Lỗi gọi `xQueueSend()` trong ISR | Lời gọi từ ISR đi vào `vPortEnterCritical()` và vi phạm điều kiện `configASSERT` kiểm tra `VECTACTIVE`. | Debugger ghi nhận đường gọi `ISR TIM2 → xQueueGenericSend() → vPortEnterCritical()`, đúng vị trí kiểm tra `configASSERT`. | **Khớp về vị trí và cơ chế lỗi.** |
| Thông lượng UART | 12,5 khối/s, tương ứng 80 ms/khối. | Hai cạnh lên liên tiếp của PA8 cách nhau 80 ms, tương ứng 12,5 khối/s. | **Không lệch.** |
| Thời gian truyền một khối | Khoảng 44.444 µs. | Độ rộng xung PA8 là 44.450 µs. | **Lệch khoảng +6 µs.** UART vẫn gửi xong trước khi khối tiếp theo sẵn sàng. |

1. **Lỗi gọi API từ ISR.** `xQueueSend()` dùng vùng tới hạn dành cho task. Khi lời gọi xuất phát từ ngắt TIM2, `VECTACTIVE` khác `0`, nên điều kiện `VECTACTIVE == 0` tại `vPortEnterCritical()` sai. Tham số chờ bằng `0` chỉ quy định thời gian chờ khi queue đầy. Nó không thay đổi đường gọi vào vùng tới hạn. Bản sửa dùng `xQueueSendFromISR()` để gửi mẫu từ ngắt.

2. **Thông lượng UART.** Tốc độ lấy mẫu 400 Hz cho một mẫu mỗi 2,5 ms. Logger gom 32 mẫu nên chu kỳ dự đoán là `32 × 2,5 = 80 ms`. Chu kỳ đo được cũng là 80 ms, do đó `1.000 / 80 = 12,5 khối/s`, đúng với dự đoán.

3. **Thời gian truyền một khối.** Giá trị lý thuyết tính từ số bit trên đường UART. Xung PA8 đo toàn bộ khoảng từ trước khi gọi đến sau khi `HAL_UART_Transmit()` trả về, nên còn bao gồm phần xử lý của lời gọi HAL. Mức chênh khoảng 6 µs tương đối nhỏ nên vẫn chấp nhận được.
## 5. AI_LOG.md
Xác nhận file tồn tại và đầy đủ: 

[](./AI_LOG.md)
