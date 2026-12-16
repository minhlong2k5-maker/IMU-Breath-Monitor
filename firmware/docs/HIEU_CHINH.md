# Hiệu chỉnh khi mạch thật khác dự đoán
Phần lớn sai khác sửa bằng lệnh UART, không cần nạp lại. Gửi lệnh bằng `.\nap <mạch> --cmd "..."` hoặc terminal 115200.

| Lệnh (cả 3 mạch) | Tác dụng |
|---|---|
| `set` | xem mọi thông số; dấu `*` = khác mặc định trong code |
| `set <tên> <số>` | đổi ngay, mất khi reset |
| `save` | lưu Flash, giữ nguyên khi reset và khi nạp firmware mới |
| `default` | về mặc định trong code (gõ `save` nếu muốn giữ) |
| `stat` | số đo hiện tại |
| `log <giây>` | in số liệu CSV; thêm `--csv ten` để ghi vào `logs/ten.csv` |

## IMU (nhịp thở)
Đeo chặt ngang ngực, ngồi yên khoảng 20 giây thì có số. Nút USER: đo lại từ đầu. HC-05 gửi mỗi giây một dòng.

| Triệu chứng | Sửa |
|---|---|
| Ngồi yên vẫn báo DANG CU DONG | xem `cu dong` trong `stat`, đặt `set move` lớn hơn khoảng 2 lần |
| TIN HIEU YEU | đeo chặt hơn, đổi vị trí; sau đó mới giảm `qmin` (0,45 → 0,35) |
| Sai nhịp | ghi dữ liệu thô rồi chỉnh trên máy tính (dưới) |

Ghi dữ liệu thô 2 phút, đếm nhịp thở bằng tay cùng lúc, rồi chạy lại đúng thuật toán trên máy tính:

    .\nap imu --cmd "log 120" --csv tho1
    g++ -std=gnu++17 -O2 -Iinclude tools/test_breath.cpp -o logs/test_breath.exe
    logs\test_breath.exe logs\tho1.csv

