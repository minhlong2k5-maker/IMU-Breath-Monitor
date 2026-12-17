#pragma once
// Thẻ microSD chế độ SPI (JP2, SPI1): mở thẻ và đọc/ghi từng sector
#include <stdint.h>

const char *sdOpen();                                  // nullptr = được, khác = nguyên nhân
bool sdIo(uint32_t sector, uint8_t *buf, bool write);
uint32_t sdMegabytes();                                // 0 = không đọc được
