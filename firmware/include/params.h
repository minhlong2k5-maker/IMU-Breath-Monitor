#pragma once
// Thông số chỉnh được qua UART và lưu trong Flash: mạch thật khác dự đoán thì sửa bằng lệnh, không phải nạp lại.
//   set              xem tất cả        set <ten> <so>   đổi ngay (mất khi reset)
//   save             lưu vào Flash     default          về mặc định trong code (chưa lưu)
// Mỗi mạch khai báo PARAMS trong src/<mạch>/main.cpp. Lưu theo tên nên thêm/bớt thông số vẫn đọc được bản cũ.
struct Param { const char *name; float *value; float min, max; const char *help; };
extern const Param PARAMS[];
extern const int PARAM_COUNT;

void paramsBegin();                 // gọi đầu setup(): nhớ mặc định rồi nạp bản đã lưu
bool paramsSave();                  // CPU đứng khoảng 40 ms khi xóa Flash
bool paramsCommand(const char *cmd, const char *arg);   // false = không phải lệnh thông số
void beforeSave();                  // mạch nào cần dừng thiết bị trước khi ghi Flash thì định nghĩa lại hàm này
