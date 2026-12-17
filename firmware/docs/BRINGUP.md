# Phiếu test khi mạch về
Làm từng mạch một. Bước nào sai thì dừng ở đó, đừng cắm tiếp.

## Chuẩn bị trước
- ST-Link V2, USB-UART **mức 3,3 V**, dây Dupont cái–cái, đồng hồ đo, nguồn chỉnh được dòng (nếu mượn được).
- Cài driver ST-Link. Cắm ST-Link vào máy rồi chạy `.\nap imu --check`: nếu báo "chip không trả lời" hoặc "không thấy điện áp mạch" thay vì "Không thấy ST-Link" là driver đã chạy.

## Chung cho cả 3 mạch
1. Chưa cấp nguồn, chưa cắm module: soi cầu thiếc chân STM32, đo điện trở từng đường nguồn với GND. Gần 0 ôm là chập, dừng.
2. Cấp nguồn, đo 3V3 (3,2–3,4 V). Chip nóng thì rút ngay.
3. Nối SWD theo bảng chân trong README (hoặc skill `nap-stm32`), nối UART chéo TX/RX.
4. `.\nap <mạch> --register --test`. Chưa cắm module nào thì chỉ cần `chip` và `vdda` OK.
5. Rút nguồn, cắm từng module, cấp lại, chạy `.\nap <mạch> --cmd all`.

**Đầu cắm OLED ngược nhau:** IMU M4 và P16 J302 là `3V3, GND, SCL, SDA`; pH_EC_T J602 là `GND, 3V3, SCL, SDA`. Cắm nhầm là ngược nguồn, hỏng OLED. So chữ in trên module trước khi cắm.

## IMU_Breath
| Lệnh | Kiểm khối | Đạt khi |
|---|---|---|
| `imu` | MPU6050 (JP1) + chân INT | để yên \|a\| = 0,8–1,2 g |
| `sys` | INA219 (shunt 0,22 ôm), đo pin, OLED | pin 3,0–4,2 V; đo pin lệch INA219 < 6 %; OLED hiện ô bàn cờ |
| `sd` | thẻ microSD (JP2), thẻ FAT32 | báo dung lượng và số file vừa tạo; cắm thẻ vào máy tính thấy file NHIPnnnn.CSV |
| `bt` rồi `chat` | HC-05 (JP3) | điện thoại ghép đôi, gõ chữ hai chiều |
| `btn` | nút USER | |
| `mco` | 8 MHz ở TP1 | đo bằng oscilloscope |

- J5 (J_IMEAS) phải có jumper, không thì mạch không có nguồn.

## Sau khi mọi khối đạt
Chỉnh motor, hiệu chuẩn pH/EC, chỉnh nhịp thở: làm theo `docs/HIEU_CHINH.md`.

## Kết quả
| Ngày | Mạch | Bo số | Phép thử lỗi | Cách sửa |
|---|---|---|---|---|
