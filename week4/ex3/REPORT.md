# Report — Week 4 / Ex3

`student_id`: 2510379    Commit của PREDICTION.md: 41df2a8


## 1. CPU% / stack HWM từng task

| Task trong log UART | CPU% | Stack HWM (bytes còn trống) |
|---|---:|---:|
| Task xử lý (`process`) | 1% | 276 |
| Task ghi UART (`logger`) | 50% | 836 |
| Task đo thống kê (`measure`) | 1% | 1.512 |
| Task tạo tải nhiễu (`noise`) | 30% | 312 |
| Task nhàn rỗi (`IDLE`) | 16% | 436 |

**Ảnh log UART đính kèm.**

![](./images/ques1.jpg)

## 2. Cách tạo tải cao nhất
Mô tả task nhiễu / cơ chế ép worst-case đã dùng.

**Trả lời:**

Em chạy `noise_task` trong khi hệ thống lấy mẫu MPU6050 ở **400 Hz**, ghi dữ liệu qua UART và in bảng thống kê. `noise_task` có priority **4**, cao hơn `process_task` (**3**) và `logger_task` (**2**), nên được chạy trước khi các task này cùng sẵn sàng.

Mỗi **10 ms**, `noise_task` chạy một vòng lặp bận trong **3.000 µs**, đo bằng bộ đếm `DWT->CYCCNT`. Ở xung nhịp **72 MHz**, khoảng thời gian này tương ứng `72.000.000 × 0,003 = 216.000` chu kỳ. Sau đó, task gọi `vTaskDelayUntil()` để chờ đến đợt tiếp theo. Tải nhiễu danh định là `3 / 10 × 100% = 30% CPU`.

Em chọn đợt nhiễu dài **3 ms** vì hai mẫu liên tiếp cách nhau **2,5 ms**. Khi cảm biến trả mẫu đều, ít nhất một mẫu sẽ đến trong mỗi đợt nhiễu. Ngắt I²C vẫn có thể ngắt `noise_task` để đưa mẫu vào queue. Khi ISR kết thúc, FreeRTOS tiếp tục chạy `noise_task` vì task này có priority cao hơn. `process_task` phải chờ đến khi `noise_task` kết thúc vòng lặp bận và chuyển sang trạng thái chờ.

Trường hợp bất lợi nhất là mẫu đến ngay sau khi đợt nhiễu bắt đầu, khiến `process_task` phải chờ gần **3 ms**. Trên logic analyzer, em nhận biết trường hợp này khi **CH1 (PA6) lên gần đầu xung HIGH của CH0 (PA5)** và **CH2 (PA7) chỉ lên sau khi CH0 xuống**.
## 3. Latency worst-case vs deadline

| Đại lượng | Dự đoán | Đo được | Đạt `ISR_TO_PROC_DEADLINE_US`? |
|---|---:|---:|---|
| Latency từ callback I²C đến khi `process_task` bắt đầu xử lý | 3.010,7 µs (worst-case dự đoán) | 2.014,17 µs (mẫu trễ trong ảnh) | **Không đạt**. |

Trên logic analyzer, em đo từ cạnh lên **CH1 (PA6)**, khi mẫu đã nằm trong RAM, đến cạnh lên **CH2 (PA7)**, khi `process_task` bắt đầu xử lý. Mẫu đến sau khi `noise_task` đã chạy khoảng 1 ms. Do `noise_task` có priority cao hơn, `process_task` phải chờ phần còn lại của đợt nhiễu 3 ms. Vì vậy, latency đo được khoảng 2 ms, thấp hơn dự đoán cho trường hợp mẫu đến ngay đầu đợt nhiễu.

Ảnh logic analyzer đính kèm.
![](./images/ques3.jpg)

## 4. Phân tích (nếu không đạt)
Nguyên nhân cụ thể + đề xuất sửa (không bắt buộc phải sửa, chỉ cần phân
tích đúng).

**Trả lời:**

**Kết quả thực đo.** Với tải nhiễu 3 ms mỗi 10 ms, em đo được **2.014,17 µs** từ lúc callback I²C báo mẫu đã nằm trong RAM (PA6 lên) đến lúc `process_task` bắt đầu xử lý (PA7 lên). Ngay tại thời điểm bắt đầu xử lý, mẫu đã vượt deadline 300 µs ít nhất **1.714,17 µs**. Vì vậy, hệ thống **không đạt deadline** trong phép thử này.

**Nguyên nhân chính là thứ tự ưu tiên.** Trên ảnh logic analyzer, PA6 lên khi PA5 đang HIGH, nghĩa là mẫu đến trong lúc `noise_task` đang chạy. Callback I²C đưa mẫu vào `raw_q` và đánh thức `process_task`. Khi thoát ngắt, FreeRTOS tiếp tục chạy `noise_task` vì task này có priority 4, cao hơn `process_task` ở priority 3. PA7 chỉ lên sau khi PA5 xuống, cho thấy task xử lý phải chờ đợt nhiễu kết thúc.

- **Về queue:** `raw_q` chứa được 16 mẫu. Ở 400 Hz, trong một đợt nhiễu 3 ms chỉ có tối đa hai mẫu mới đến nên độ dài queue không phải nguyên nhân trong bài này.
- **Về UART:** `logger_task` có priority 2, thấp hơn `process_task`. Khi `process_task` sẵn sàng, nó có thể ngắt logger đang polling UART. Do đó, thời gian truyền một khối UART không giải thích khoảng trễ quan sát được ở mẫu này.

**Đề xuất cho lần thử sau.** Nếu ưu tiên đáp ứng deadline 300 µs, có thể đặt `process_task` ở priority 4, `noise_task` ở priority 3 và `logger_task` ở priority 2. Khi đó, task xử lý có thể chạy ngay sau khi ISR đánh thức nó, còn task nhiễu vẫn tạo tải cho logger.
## 5. Lệch so với dự đoán
Mỗi mục lệch + nguyên nhân.

**Trả lời:**


Các số đo dưới đây ứng với cấu hình `noise_task` chạy bận **3 ms mỗi 10 ms**. Độ lệch được tính bằng **đo được − dự đoán**.

5.1. CPU% của từng task

| Task | Dự đoán | Đo được | Độ lệch và nguyên nhân |
|---|---:|---:|---|
| `logger_task` | 55,6% | 50% | Thấp hơn **5,6 điểm phần trăm**. Dự đoán lấy toàn bộ thời gian truyền UART làm thời gian CPU của logger. Trong thực tế, UART vẫn phát các byte đã nạp khi task ưu tiên cao hơn giành CPU. |
| `process_task` | 2% | 1% | Thấp hơn khoảng **1 điểm phần trăm** theo số hiển thị. Dự đoán dùng mức ước lượng 50 µs CPU/mẫu, còn bảng UART hiển thị phần trăm nguyên nên có thể sai lệch|
| `noise_task` | 30% | 30% | **Khớp dự đoán** từ `3 ms / 10 ms × 100% = 30%`. |

5.2. Stack high-water mark


| Task | HWM dự đoán | HWM đo được | Độ lệch và nguyên nhân |
|---|---:|---:|---|
| `process_task` | 256 B | 276 B | **+20 B**. Với stack cấp 512 B, mức dùng sâu nhất quan sát được là `512 − 276 = 236 B`, thấp hơn mức dự trù 256 B. |
| `logger_task` | 288 B | 836 B | **+548 B**.|
| Idle | 420 B | 436 B | **+16 B**.  |
| `measure_task` | 1.024 B | 1.512 B | **+488 B**. |
| `noise_task` | 384 B | 312 B | **−72 B**. |

Dự đoán **`process_task` có margin thấp nhất** là đúng. HWM đo được của task này là **276 B**, thấp nhất trong năm task.

5.3. Latency ISR → xử lý

- **Đến lúc bắt đầu xử lý:** Dự đoán **3.010,7 µs**, đo được **2.014,17 µs** trên mẫu trong ảnh, thấp hơn khoảng **996,5 µs**. Dự đoán giả sử mẫu đến ngay đầu đợt nhiễu. Trên logic analyzer, PA6 lên khi PA5 đã HIGH khoảng **1 ms**, nên mẫu chỉ phải chờ phần còn lại của đợt nhiễu.
- **Kết luận về deadline:** Dự đoán **không đạt** là đúng. Ngay khi `process_task` bắt đầu xử lý, mẫu đã vượt deadline 300 µs một khoảng `2.014,17 − 300 = 1.714,17 µs`.