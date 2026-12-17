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

## Số liệu cho báo cáo: phân tích trên máy tính
Chạy ở thư mục firmware, python của máy có numpy, matplotlib.

    python tools/phan_tich.py sosanh logs/s1.csv logs/s2.csv --don-vi rpm --nguong 2
    python tools/phan_tich.py ablation logs/mot_vong.csv logs/hai_vong.csv
    python tools/phan_tich.py buoc logs/mot_vong_b.csv logs/hai_vong_b.csv

`sosanh`: ME, MAE, RMSE, MAPE, hồi quy, Bland–Altman kèm khoảng tin cậy và hình. `ablation`: Wilcoxon, paired t, kích thước hiệu ứng. `--nguong` phải chọn trước khi đo.

## Dòng theo chế độ năng lượng
`power` đo lần lượt run 72 MHz, run 8 MHz, sleep, stop bằng INA219 trên mạch. `power stop 60` giữ một chế độ 60 giây để đo bằng PPK2/DMM ở J_IMEAS; Standby chỉ đo được cách này. Thời gian ngủ chỉ gần đúng.
- Số đo là dòng **cả đường nguồn**: IMU là đường pin (gồm HC-05, thẻ SD, OLED; lệnh tự cho IMU ngủ), P16 là 3V3 (gồm OLED, INA219; không gồm encoder 5V), pH_EC_T là tổng 5V (gồm hai nguồn cách ly, nên ngủ cũng không giảm nhiều).
- INA219 chia nấc 0,1 mA: đừng dùng nó để kết luận dòng Stop/Standby cỡ µA.

## IMU (nhịp thở)
Đeo chặt ngang ngực, ngồi yên khoảng 20 giây thì có số. Nút USER: đo lại từ đầu. HC-05 gửi mỗi giây một dòng.

**Thẻ SD tự ghi:** có thẻ là mạch tự tạo `NHIP0001.CSV`, `NHIP0002.CSV`... (6 trục thô + nhịp thở, 50 dòng/giây, khoảng 10 MB mỗi giờ). Mỗi lần bật nguồn hoặc bấm nút USER là một file mới: mỗi người đo một file. Rút nguồn lúc nào cũng được, mất tối đa 5 giây cuối. Màn hình hiện số file đang ghi. Thẻ phải định dạng FAT32 (hoặc FAT16); thẻ từ 64 GB thường là exFAT, phải định dạng lại. Mạch không có đồng hồ lịch nên file ghi ngày 1/1/1980: tự ghi số file ứng với ai. Tắt bằng `set sdlog 0`.

**So với đếm tay:** `.\nap imu --cmd compare --csv tho_a`, đếm nhịp đúng 60 giây rồi gõ ngay số đếm được, lặp lại, `x` để xong; phân tích bằng `phan_tich.py sosanh logs/tho_a.csv --don-vi "nhip/phut" --nguong 2`.

| Triệu chứng | Sửa |
|---|---|
| Ngồi yên vẫn báo DANG CU DONG | xem `cu dong` trong `stat`, đặt `set move` lớn hơn khoảng 2 lần |
| TIN HIEU YEU | đeo chặt hơn, đổi vị trí; sau đó mới giảm `qmin` (0,45 → 0,35) |
| Sai nhịp | ghi dữ liệu thô rồi chỉnh trên máy tính (dưới) |
| KHONG GHI DUOC THE | chạy `sd`, đọc nguyên nhân |

Ghi dữ liệu thô 2 phút, đếm nhịp thở bằng tay cùng lúc, rồi chạy lại đúng thuật toán trên máy tính (file NHIPnnnn.CSV trong thẻ dùng thẳng được):

    .\nap imu --cmd "log 120" --csv tho1
    g++ -std=gnu++17 -O2 -Iinclude tools/test_breath.cpp -o logs/test_breath.exe
    logs\test_breath.exe logs\tho1.csv

