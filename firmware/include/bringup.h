#pragma once
#include <Wire.h>
#include "board_config.h"
#include "calc.h"

// Mỗi mạch khai báo bảng lệnh CMDS trong src/<mạch>/main.cpp. "all" chạy các lệnh có inAll = true.
struct Cmd { const char *name; const char *help; bool inAll; void (*run)(const char *arg); };
extern const Cmd CMDS[];
extern const int CMD_COUNT;

void consolePoll();                       // gọi trong loop()
void flushInput();                        // bỏ ký tự xuống dòng còn sót của lệnh vừa gõ, trước vòng lặp "gõ phím để dừng"
bool askNumber(float &v, bool (*idle)());  // chờ người dùng gõ số + Enter; false = gõ x, quá 120 giây, hoặc idle() trả về false
void resultTag(bool ok, const char *name);

// In "[OK] tên: ..." hoặc "[LOI] tên: ..." (không dấu vì nhiều terminal không hiện được tiếng Việt)
template <class... A> void report(bool ok, const char *name, A... a)
{
  resultTag(ok, name);
  (Dbg.print(a), ...);
  Dbg.println();
}

uint16_t adcAvg(uint32_t pin, int n = 64);
float readVdda();
float readPinVolt(uint32_t pin, int n = 64);

bool i2cStart(TwoWire &w, uint32_t sda, uint32_t scl, const char *name);   // kiểm pull-up, gỡ kẹt bus, rồi begin; name = nullptr: lỗi thì im lặng
void i2cScan(TwoWire &w, const char *name);
bool i2cPing(TwoWire &w, uint8_t addr);
bool regRead(TwoWire &w, uint8_t addr, uint8_t reg, uint8_t *buf, int n);
bool regRead16(TwoWire &w, uint8_t addr, uint8_t reg, uint16_t &val);      // byte cao trước

// Phép thử dùng chung
void testChip(const char *);
void testVdda(const char *);
bool readIna219(TwoWire &w, float rShunt, float &volt, float &amp);
void powerCommand(const char *arg, TwoWire &w, float rShunt);               // các chế độ năng lượng; bus đã mở, INA219 ở 0x40
bool oledInit(TwoWire &w);                                                 // bật và xóa màn hình; false = không thấy 0x3C
void oledLine(TwoWire &w, uint8_t page, const char *text, bool big);       // ghi đè cả dòng: 21 ký tự, hoặc 10 ký tự cỡ lớn (chiếm 2 page)
void testOled(TwoWire &w);                                                 // SH1106 / SSD1306 ở 0x3C
bool pressed(uint32_t pin, int activeLevel, uint8_t &hist);                 // gọi mỗi 10 ms, báo một lần khi 3 mẫu liền đều nhấn; hist ban đầu = 0xFF
void watchButtons(const uint32_t *pins, const char *const *names, int n, int activeLevel);   // 10 s
