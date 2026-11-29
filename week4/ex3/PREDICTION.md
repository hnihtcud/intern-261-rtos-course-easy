# Dự đoán — Week 4 / Ex3

> **Commit TRƯỚC khi đo tải cao nhất.**

`student_id`: 2510379
1. Dự đoán CPU% của `logger_task` khi hệ thống ở tải cao nhất — ước lượng
   dựa trên `SAMPLE_RATE_HZ` và thời gian xử lý 1 mẫu bạn đã ước lượng ở
   `week4/ex1`.

   Em dự đoán `logger_task` dùng khoảng **55,6% CPU** nếu bài đo tải cao vẫn giữ `SAMPLE_RATE_HZ = 400` và UART gửi đủ 12,5 khối mỗi giây.

   - **Tải xử lý mẫu.** Theo `week4/ex1`, thời gian xử lý ước lượng là **50 µs/mẫu**. Ở 400 mẫu/s, `process_task` cần `400 × 50 µs = 20 ms CPU/s`, tương ứng khoảng **2% CPU**. Đây là thời gian lọc và đóng gói mẫu.
   - **Tải ghi UART.** `logger_task` gom **32 mẫu/khối**, nên gửi `400 / 32 = 12,5 khối/s`. Một khối 512 byte ở 115.200 baud, cấu hình 8N1, mất khoảng **44,44 ms** để truyền. Vì `HAL_UART_Transmit()` dùng polling, `logger_task` dùng CPU để kiểm tra cờ UART trong lúc chờ truyền. Lấy thời gian polling xấp xỉ thời gian truyền, tải CPU dự đoán là `12,5 × 44,44 / 1.000 × 100% ≈ 55,6%`.

   Con số **55,6%** là ước lượng dựa trên tải truyền ở 400 mẫu/s. Khi task ưu tiên cao hơn giành CPU, thời gian đó thuộc về task đang chạy. Nếu tải nhiễu làm giảm số khối gửi mỗi giây, CPU% đo được của `logger_task` có thể thấp hơn dự đoán.

2. Dự đoán stack HWM (bytes còn trống) của từng task — task nào bạn nghĩ
   sẽ có margin thấp nhất? Vì sao?

   | Task | Stack cấp phát | Mức dùng stack dùng để dự đoán | HWM dự đoán |
   |---|---:|---:|---:|
   | `process_task` | 128 words | 64 words | `(128 − 64) × 4 = 256 B` |
   | `logger_task` | 256 words | 184 words | `(256 − 184) × 4 = 288 B` |
   | Idle | 128 words | 23 words | `(128 − 23) × 4 = 420 B` |
   | `measure_task` | 512 words | 256 words | `(512 − 256) × 4 = 1.024 B` |
   | `noise_task` | 128 words | 32 words | `(128 − 32) × 4 = 384 B` |

   Em dự đoán **`process_task` có margin thấp nhất, khoảng 256 B**. Task này được cấp 128 words và giữ ba biến mẫu `sample`, `previous_raw` và `filtered`. Ba mẫu chiếm tổng cộng 48 B theo kích thước kiểu dữ liệu. Task còn cần stack cho các lời gọi queue và bộ lọc.

   Đối với `logger_task`, em lấy mức 184 words của `ram_report_task` tuần 1 làm tham chiếu cho thao tác ghi UART. Mảng gom khối 512 B của logger được khai báo `static` nên nằm ngoài stack. 
   
   Với `measure_task`, em dự trù 512 words vì task phải gọi hàm thống kê và định dạng chuỗi trước khi in UART. 
   Giá trị dự đoán của Idle dựa trên HWM 105 words đã đo ở tuần 1.
3. Dự đoán latency ISR→xử lý ở worst-case có còn nằm trong
   `ISR_TO_PROC_DEADLINE_US` không khi có task nhiễu priority cao hơn
   chạy cùng? Nếu không đạt, bạn dự đoán lệch bao nhiêu %?

   Em dự đoán hệ thống **không đạt `ISR_TO_PROC_DEADLINE_US = 300 µs` trong trường hợp xấu nhất**. `noise_task` có priority 4, cao hơn `process_task` (priority 3), và chạy vòng lặp bận **3.000 µs mỗi 10 ms**.

   Trường hợp xấu nhất xảy ra khi mẫu vừa nằm trong RAM ngay sau lúc `noise_task` bắt đầu đợt chạy bận. Callback hoàn tất I²C đưa mẫu vào `sample_queue` và đánh thức `process_task`. Khi thoát ngắt, CPU tiếp tục chạy `noise_task` do task này có priority cao hơn. Vì vậy, `process_task` có thể phải chờ gần **3.000 µs**.

   Dùng latency ISR → task **10,667 µs** đã đo ở Week 3 / Ex1 và thời gian xử lý **50 µs/mẫu** đã ước lượng ở Week 4 / Ex1, em dự đoán:

   | Mốc tính từ callback hoàn tất I²C | Thời gian dự đoán |
   |---|---:|
   | Đến khi `process_task` bắt đầu xử lý | `3.000 + 10,667 ≈ 3.010,7 µs` |

   Deadline tính đến khi **xử lý xong mẫu**. Trong trường hợp trên, em dự đoán thời gian xử lý vượt deadline khoảng **2.760,7 µs**, tương ứng **`(3.060,7 − 300) / 300 × 100% ≈ 920,2%`**.