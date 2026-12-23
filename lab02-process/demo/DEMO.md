# Hướng dẫn demonstration đầy đủ Lab 2

## Chuẩn bị
Giải nén ZIP. Mở terminal Linux trong thư mục 2452330-lab2-demo.
Nếu dùng Windows, cần Ubuntu máy ảo, máy phòng lab hoặc WSL Ubuntu.
Hai terminal A/B phải cd cùng thư mục.

    sudo apt update
    sudo apt install build-essential procps psmisc util-linux
    make
    make check

make tạo 14 executable. make check thành công in PASS.
Bộ mã chưa được chạy trên Linux trong phiên chuẩn bị này.

## Practice 3.1 – Tiến trình và trạng thái
A chạy ./hello_wait, ghi lại PID.
B thay 1234 bằng PID đó

    ps -o pid,ppid,stat,cmd -p 1234
    head -n 10 /proc/1234/status
    ls /proc/1234
    kill -STOP 1234
    ps -o pid,ppid,stat,cmd -p 1234
    kill -CONT 1234

Quan sát S khi chờ nhập, T sau STOP. A nhấn Enter để kết thúc.
Giải thích “Program khi chạy trở thành process có PID riêng. /proc cung cấp thông tin process.”

## Practice 3.2 – fork và cây tiến trình
A chạy ./hello_fork.
Trong 20 giây, B thay 1234 bằng PID parent, 5678 bằng PID child

    pstree -p 1234
    cat /proc/1234/task/1234/children
    grep -E 'Name|State|Pid|PPid' /proc/5678/status

PPid child bằng PID parent. Sau 20 giây child thoát, parent waitpid thu hồi.
Giải thích fork trả 0 ở child và PID child ở parent. Thứ tự in có thể thay đổi.

## Practice 3.3 – Memory layout
A chạy ./multivar. B thay 1234 bằng PID vừa in

    cat /proc/1234/maps
    readelf -S multivar | grep -E 'text|data|bss'

Đối chiếu địa chỉ với khoảng trong maps. Global khởi tạo ở data, global chưa khởi tạo
ở BSS, malloc ở heap, biến local ở stack, hàm ở text. Data và BSS có thể chung mapping.
Địa chỉ có thể đổi vì ASLR. A nhấn Enter để kết thúc.

## Practice 3.4.1 – Shared memory
A chạy ./reader và đợi tại Enter.
B chạy

    ./writer
    ipcs -m

A nhấn Enter. Lần đọc sau có “hello world from writer”.
So sánh cùng shmid, địa chỉ ảo có thể khác.
Giải thích hai process ánh xạ chung segment nên nhìn được dữ liệu đã ghi.
Writer detach, reader detach và IPC_RMID.
Nếu ngắt reader giữa chừng, dùng ipcs -m chọn đúng shmid có key 0x02452330,
rồi ipcrm -m SHMID khi cả hai chương trình đã dừng để dọn trước lần demo mới.

## Practice 3.4.2 – Message queue một chiều
A chạy ./msgrcv. B chạy ./msgsnd.
B gõ hello rồi Enter. A in received=hello.
B nhấn Ctrl+D ở dòng trống. Sender gửi end, receiver nhận rồi xóa queue.
Giải thích msgsnd đặt message vào queue, msgrcv chờ và lấy message.
Kiểm tra ipcs -q. Nếu ngắt giữa chừng, sau khi cả hai dừng,
chỉ xóa đúng queue có key 0x02452331 bằng ipcrm -q MSQID.

## Practice 3.5 – Pthreads
A chạy ./hello_thread. Trong 15 giây B dùng PID vừa in

    ps -T -p 1234
    ls /proc/1234/task

Thấy main + 2 worker, cùng process và TID khác nhau.
Kết thúc phải Final count=20000.
Giải thích các thread chia sẻ bộ nhớ, mutex bảo vệ phép tăng count, join đợi worker.
Ví dụ PDF tăng count không khóa có data race, không bảo đảm kết quả 20000.

## Exercise 4.1 – Hai process tính ratings

    ./ratings data/sample1.tsv data/sample2.tsv

Kết quả mẫu

    file,movie,count,average
    1,1,2,4.000000
    1,2,1,4.000000
    2,1,1,2.000000
    2,2,2,4.000000

Với dữ liệu giảng viên

    ./ratings /duong-dan/file1 /duong-dan/file2

Giải thích parent tạo shared mmap và đúng hai child.
Mỗi child đọc một file, cộng rating/count theo movie vào vùng riêng.
Parent wait cả hai rồi xuất average=sum/count từng phim từng file.
Hai file mẫu chỉ minh họa, cần lấy hai file gốc theo link Exercise 4.1 trong PDF.

## Exercise 4.2 và phần Plus

    ./sum_serial 10
    ./sum_multi-thread 3 10
    ./sum_fork 3 10

Cả ba sum=55. Chia 4+3+3 phần tử để xử lý dư.

    ./sum_serial 100000003
    ./sum_multi-thread 4 100000003
    ./sum_fork 4 100000003
    ./sum_serial 0
    ./sum_multi-thread 11 10

Hai lệnh cuối báo lỗi. Giải thích cộng bằng loop, thread ghi job riêng,
join rồi cộng. Fork ghi shared mmap, waitpid rồi cộng.
Timer parallel bao gồm tạo, tính, truyền kết quả, chờ và cleanup.

    bash benchmark.sh 2> benchmark-env.txt

Dùng số đo thực tế, median 5 lần. Speedup = median serial / median parallel.
Small n có thể chậm hơn do overhead.
Khác biệt code generation, CPU frequency và scheduling cũng ảnh hưởng kết quả.
Công thức tổng chỉ dùng kiểm tra đúng sai.

## Exercise 4.3 – Chat hai chiều
Khi các chat cũ đã dừng, chạy ./chat --clean để dọn queue cũ.
A chạy ./chat A. B chạy ./chat B.
A gõ “xin chao B” rồi Enter. B nhận.
B gõ “chao A” rồi Enter. A nhận.
Giải thích mỗi đầu có main gửi và thread nhận nên nhận được khi đang chờ gõ.
Type 1 là A gửi B, type 2 là B gửi A.
Kết thúc bằng /quit rồi Enter ở CẢ HAI terminal.
Sau khi cả hai trở về shell

    ./chat --clean
    ipcs -q

Chỉ một bên gửi /quit thì bên đó vẫn đợi /quit từ phía kia.
Không chạy --clean khi chat còn hoạt động.

## Exercise 4.4 – mmap file

    ./mmap_demo demo-01.dat
    head -c 16 demo-01.dat
    echo

Output Child reads “hello from parent”, Parent reads “reply from child”.
head đọc lại “reply from child” từ file.
Giải thích ftruncate đặt kích thước, mmap MAP_SHARED ánh xạ file,
child cập nhật, parent đọc sau waitpid, msync đẩy cập nhật về file.
Nếu tên file đã có, dùng tên mới demo-02.dat. Chương trình giữ file để đối chiếu.

## Trước buổi demo
Chạy make và make check trên máy Linux thực tế.
Mở sẵn hai terminal. Chuẩn bị hai file ratings gốc.
Tập thay PID vào /proc. Chạy từng cặp IPC và dọn trước khi chạy lại.
Hiểu fork, waitpid, pthread_create/join, shmget/shmat, msgsnd/msgrcv và mmap.
