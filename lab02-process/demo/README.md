# Lab 2 – Process – 2452330
Lê Lương Trung Hiếu

Bộ mã bám theo Lab2-Process (1).pdf, gồm Practice 3.1–3.5,
Exercise 4.1–4.4 và sum_fork của phần 4.2 Plus.
Đọc DEMO.md để chạy từng bài.

Yêu cầu Linux (Ubuntu hoặc WSL Ubuntu), GCC, GNU Make, Bash, procps,
psmisc và util-linux. Biên dịch bằng make. Kiểm tra bằng make check.
Dọn executable bằng make clean.

Bộ này được chuẩn bị trên Windows, chưa biên dịch/chạy thử trên Linux.
check.sh là bộ kiểm tra để bạn chạy trên máy demo. Không có số đo benchmark mới.

Summation hỗ trợ 1 <= n <= 4294967295 và 1 <= p <= n, tùy tài nguyên OS.
Tổng lớn nhất 9223372034707292160 vừa unsigned long long.
CLOCK_MONOTONIC, đơn vị giây. Serial đo loop. Parallel đo cả cấp phát,
tạo worker, tính, tổng hợp, join/wait và cleanup. Parse/print ở ngoài.
benchmark.sh chạy 5 lần/cấu hình và ghi results.csv.
Speedup = median(serial)/median(parallel) cùng n.

ratings đọc userID movieID rating timestamp, movieID 1..1682, rating 1..5.
Kết quả là trung bình từng phim từng file. Hai file mẫu tự tạo để tập demo.
Cần dùng hai file ratings gốc của giảng viên khi làm đầy đủ Exercise 4.1.

hello_fork giữ child 20 giây. hello_thread giữ worker 15 giây.
hello_thread thêm mutex so với ví dụ PDF có data race ở count++.
reader đọc lại sau Enter, writer ghi rồi detach, reader xóa segment.
Demo shared memory yêu cầu thao tác theo thứ tự, chưa có giao thức đồng bộ tổng quát.
chat dùng key cố định, chỉ chạy một cặp A/B. Cả hai gửi /quit rồi
chạy ./chat --clean khi cả hai đã thoát để giải phóng queue.
mmap_demo tạo file mới và giữ lại để kiểm tra sau demo.

Bộ demo này không thay thế ZIP nộp riêng 4.2 Plus, không có report.pdf.
