#include "bringup.h"
#include "oled_text.h"

// ---------- ADC ----------
uint16_t adcAvg(uint32_t pin, int n)
{
  analogReadResolution(12);
  uint32_t sum = 0;
  for (int i = 0; i < n; i++) sum += analogRead(pin);
  return (sum + n / 2) / n;
}

float readVdda() { return vddaFromVref(adcAvg(AVREF)); }
float readPinVolt(uint32_t pin, int n) { return adcAvg(pin, n) * readVdda() / 4095.0f; }

// ---------- I2C ----------
bool i2cStart(TwoWire &w, uint32_t sda, uint32_t scl, const char *name)
{
  // end() trước lần begin() đầu tiên làm HAL ghi qua con trỏ rỗng -> treo chip, nên phải nhớ bus nào đã mở
  static TwoWire *opened[2];
  TwoWire *&slot = opened[opened[1] == &w || (opened[0] && opened[0] != &w)];
  if (slot == &w) w.end();
  slot = nullptr;
  // Slave kẹt giữa chừng giữ SDA thấp: cấp 9 xung SCL rồi STOP (errata BUSY của F1 cũng cần bước này)
  pinMode(sda, INPUT);
  digitalWrite(scl, HIGH);
  pinMode(scl, OUTPUT_OPEN_DRAIN);
  for (int i = 0; i < 9; i++) {
    digitalWrite(scl, LOW);
    delayMicroseconds(5);
    digitalWrite(scl, HIGH);
    delayMicroseconds(5);
  }
  digitalWrite(sda, LOW);
  pinMode(sda, OUTPUT_OPEN_DRAIN);
  delayMicroseconds(5);
  digitalWrite(sda, HIGH);
  delayMicroseconds(5);

  // Kéo xuống yếu (~40k): có điện trở kéo lên bên ngoài thì chân vẫn cao
  pinMode(sda, INPUT_PULLDOWN);
  pinMode(scl, INPUT_PULLDOWN);
  delay(2);
  bool sdaOk = digitalRead(sda), sclOk = digitalRead(scl);
  if (!sdaOk || !sclOk) {
    if (name) report(false, name, sdaOk ? "SCL" : sclOk ? "SDA" : "SDA va SCL",
           " muc thap: thieu dien tro keo len, chua cam module hoac cham GND");
    return false;
  }
  w.begin();
  slot = &w;
  w.setClock(100000);
  return true;
}

bool i2cPing(TwoWire &w, uint8_t addr)
{
  w.beginTransmission(addr);
  return w.endTransmission() == 0;
}

void i2cScan(TwoWire &w, const char *name)
{
  int found = 0;
  Dbg.print(name);
  Dbg.print(" co:");
  for (uint8_t a = 0x08; a < 0x78; a++) {
    if (!i2cPing(w, a)) continue;
    found++;
    Dbg.print(" 0x");
    Dbg.print(a, HEX);
  }
  Dbg.println(found ? "" : " khong thay gi");
}

bool regRead(TwoWire &w, uint8_t addr, uint8_t reg, uint8_t *buf, int n)
{
  w.beginTransmission(addr);
  w.write(reg);
  if (w.endTransmission() != 0 || (int)w.requestFrom(addr, (uint8_t)n) != n) return false;
  for (int i = 0; i < n; i++) buf[i] = w.read();
  return true;
}

bool regRead16(TwoWire &w, uint8_t addr, uint8_t reg, uint16_t &val)
{
  uint8_t b[2];
  if (!regRead(w, addr, reg, b, 2)) return false;
  val = (uint16_t)(b[0] << 8 | b[1]);
  return true;
}

// ---------- Phép thử dùng chung ----------
void testChip(const char *)
{
  uint32_t id = DBGMCU->IDCODE;
  uint16_t kb = *(volatile uint16_t *)FLASHSIZE_BASE;
  bool hse = (RCC->CFGR & RCC_CFGR_PLLSRC) != 0;
  resultTag((id & 0xFFF) == 0x410 && (kb == 64 || kb == 128) && hse, "chip");
  Dbg.print("IDCODE=0x");
  Dbg.print(id, HEX);
  Dbg.print(" flash=");
  Dbg.print(kb);
  Dbg.println(hse ? "KB thach anh OK" : "KB THACH ANH KHONG CHAY");
}

void testVdda(const char *)
{
  float v = readVdda();
  report(v > 3.1f && v < 3.5f, "vdda", v, " V (can 3.1-3.5)");
}

bool readIna219(TwoWire &w, float rShunt, float &volt, float &amp)
{
  uint16_t bus, shunt;
  if (!regRead16(w, 0x40, 0x02, bus) || !regRead16(w, 0x40, 0x01, shunt)) return false;
  volt = ina219Bus(bus);
  amp = ina219Amp(shunt, rShunt);
  return true;
}

// Ghi theo từng page, SH1106 (132 cột) và SSD1306 (128 cột) đều hiểu
static void oledPos(TwoWire &w, uint8_t page)
{
  const uint8_t pos[] = {0x00, (uint8_t)(0xB0 | page), 0x00, 0x10};
  w.beginTransmission(0x3C);
  w.write(pos, sizeof(pos));
  w.endTransmission();
}

static void oledFill(TwoWire &w, bool checker)
{
  // Ô caro chu kỳ 16 cột nên SSD1306 cuộn lại ở cột 128 vẫn đúng hình
  for (uint8_t page = 0; page < 8; page++) {
    oledPos(w, page);
    for (int x = 0; x < 132; x += 4) {
      uint8_t v = checker && (((x >> 3) + page) & 1) ? 0xFF : 0x00;
      const uint8_t data[] = {0x40, v, v, v, v};
      w.beginTransmission(0x3C);
      w.write(data, sizeof(data));
      w.endTransmission();
    }
  }
}

bool oledInit(TwoWire &w)
{
  static const uint8_t init[] = {0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40, 0x8D, 0x14, 0xA1,
                                 0xC8, 0xDA, 0x12, 0x81, 0xCF, 0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6, 0xAF};
  if (!i2cPing(w, 0x3C)) return false;
  for (uint8_t c : init) {
    w.beginTransmission(0x3C);
    w.write((uint8_t)0x00);
    w.write(c);
    w.endTransmission();
  }
  oledFill(w, false);
  return true;
}

void oledLine(TwoWire &w, uint8_t page, const char *text, bool big)
{
  const int len = strlen(text), step = big ? 12 : 6;
  for (int half = 0; half < (big ? 2 : 1); half++) {
    oledPos(w, page + half);
    // Bắt đầu từ cột 2: SH1106 giấu 2 cột đầu
    for (int x = -2; x < 126; x += 16) {
      w.beginTransmission(0x3C);
      w.write((uint8_t)0x40);
      for (int k = x; k < x + 16; k++) {
        const int ch = k / step, col = (k % step) / (big ? 2 : 1);
        uint8_t v = k >= 0 && ch < len && col < 5 ? glyph(text[ch])[col] : 0;
        if (big) {                                 // nhân đôi chiều cao: 4 bit -> 8 bit
          uint8_t n = half ? v >> 4 : v & 0x0F;
          v = 0;
          for (int b = 0; b < 4; b++) if (n & (1 << b)) v |= 3 << (2 * b);
        }
        w.write(v);
      }
      w.endTransmission();
    }
  }
}

void testOled(TwoWire &w)
{
  const bool ok = oledInit(w);
  if (ok) oledFill(w, true);
  report(ok, "oled", ok ? "tra loi 0x3C - NHIN MAN HINH: phai thay o ban co" : "khong tra loi o 0x3C");
}

bool pressed(uint32_t pin, int activeLevel, uint8_t &hist)
{
  hist = hist << 1 | (digitalRead(pin) == activeLevel);
  return (hist & 0x0F) == 0x07;
}

void watchButtons(const uint32_t *pins, const char *const *names, int n, int activeLevel)
{
  Dbg.println("Bam tung nut trong 10 giay...");
  uint32_t seen = 0, t0 = millis();
  while (millis() - t0 < 10000 && seen != (1u << n) - 1) {
    for (int i = 0; i < n; i++) {
      if (digitalRead(pins[i]) != activeLevel || (seen & (1u << i))) continue;
      delay(20);
      if (digitalRead(pins[i]) == activeLevel) {
        seen |= 1u << i;
        Dbg.println(names[i]);
      }
    }
  }
  for (int i = 0; i < n; i++) report(seen & (1u << i), names[i], seen & (1u << i) ? "da nhan" : "khong thay bam");
}
