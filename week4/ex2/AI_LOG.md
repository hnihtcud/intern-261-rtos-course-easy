# AI_LOG.md — Week 4 / Ex2

> Bắt buộc: ghi lại MỌI prompt đã dùng với AI khi làm bài này. Thiếu file
> này hoặc không tự giải thích được code mình nộp khi vấn đáp = phần vấn
> đáp của bài = 0 (xem SYLLABUS.md "Điểm liệt").

| # | Prompt (tóm tắt) | AI dùng | Mình giữ lại gì / sửa gì |
|---|---|---|---|
| 1 | Đọc MPU6050 bằng ngắt I²C khác polling ở đâu? TIM2 làm gì, khi nào mẫu đã nằm trong RAM và có thể gửi vào queue? | ChatGPT | Em dùng TIM2 để khởi động lần đọc mới mỗi 2,5 ms. Khi I²C nhận đủ dữ liệu, callback hoàn tất mới tạo mẫu và gửi vào queue. |
| 2 | Cấu hình CubeMX cho STM32F103 như thế nào? Kiểm tra giúp clock, TIM2, ngắt I²C1, USART1, cách nối dây và các mục cần sửa trong `FreeRTOSConfig.h`. | ChatGPT | Em dùng I²C1 ở 400 kHz, USART1 ở 115.200 baud và TIM2 ở 400 Hz. Với clock timer 72 MHz, em đặt `PSC = 71`, `ARR = 2499`. Em đặt heap FreeRTOS bằng 10.240 B theo đề. |
| 3 | Hướng dẫn tôi hoàn thiện `mpu6050.c` theo cách đọc bằng ngắt. Vì sao build báo thiếu `datalogger_types.h` và `conflicting types`? | ChatGPT | Em dùng lại `sensor_sample_t` từ Ex1, sửa định nghĩa hàm trong `.c` cho khớp `.h`. Em dùng buffer `static` 14 byte cho `HAL_I2C_Mem_Read_IT()`, giải mã sáu trục, bỏ qua hai byte nhiệt độ và ghi timestamp DWT. |
| 4 | Vì sao gọi `xQueueSend()` trong ISR lại dừng ở `vPortEnterCritical()`? `VECTACTIVE` là gì? Cách triển khai lại `sampler_isr.c` thế nào sau khi đã quan sát lỗi? | ChatGPT | Em giữ lệnh sai để kiểm thử trước. Debugger dừng tại kiểm tra `VECTACTIVE == 0` khi CPU đang ở trong ngắt. Sau đó em dùng `xQueueSendFromISR()` và `portYIELD_FROM_ISR()` khi callback I²C gửi mẫu đã đọc xong. |
| 5 | `process_task` nên xử lý việc gì? | ChatGPT | Em tạo queue mẫu thô 16 phần tử và queue mẫu đã xử lý 32 phần tử. `process_task` chạy ở priority 3, lấy trung bình mẫu hiện tại và mẫu thô trước đó trên từng trục. Mẫu đầu tiên được chuyển nguyên vì chưa có mẫu trước. |
| 6 | Vì sao UART hiện ký tự lạ, và xem dữ liệu ở chế độ HEX như thế nào? | ChatGPT | Em cho `logger_task` chạy ở priority 2, nhận mẫu từ `log_q`, gom đủ 32 mẫu rồi gọi `HAL_UART_Transmit()` một lần cho cả khối 512 byte. Em giữ định dạng nhị phân và dùng chế độ HEX để quan sát dữ liệu. |
| 7 | Vì sao debugger hay dừng trong Idle task, UART chưa có dữ liệu và `s_initialized` bằng 0? Nên kiểm tra đoạn nào trước? | ChatGPT | Em kiểm tra lần lượt bước đánh thức MPU6050, khởi động TIM2, callback hoàn tất I²C và đường đi của mẫu đến logger. Em dùng `s_initialized` cùng bộ đếm lỗi I²C để theo dõi phần lấy mẫu. |
| 8 | Tính số khối mỗi giây và thời gian gửi một khối thế nào? Đặt con trỏ trên xung PA8 ở đâu? | ChatGPT | Em dùng PA8 đánh dấu trước và sau lệnh truyền UART. Em đo độ rộng xung khoảng 44,45 ms/khối và khoảng cách giữa hai cạnh lên liên tiếp là 80 ms, tương ứng `1 / 0,080 = 12,5 khối/s`. |