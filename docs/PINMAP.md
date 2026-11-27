# STM32F103C8T6 (U1) pin map

Generated from the design netlist (rev v1.1, 36 nets). Unlisted pins are unused.

| Pin | Port | Net | Function |
|---:|---|---|---|
| 1 | VBAT | `VBAT_MCU` |  |
| 5 | PD0-OSC_IN | `HSE_IN` | 8 MHz crystal |
| 6 | PD1-OSC_OUT | `HSE_OUT` | 8 MHz crystal |
| 7 | NRST | `NRST` |  |
| 8 | VSSA | `GND` |  |
| 9 | VDDA | `VDDA` |  |
| 10 | PA0 | `BTN_USER` | User button |
| 11 | PA1 | `VBAT_ADC` | ADC1_IN1 - battery voltage (470k/470k divider) |
| 12 | PA2 | `USART2_TX` | USART2 -> HC-05 |
| 13 | PA3 | `USART2_RX` | USART2 <- HC-05 |
| 14 | PA4 | `SD_CS` | SPI1 chip select (MicroSD) |
| 15 | PA5 | `SPI1_SCK` | SPI1 (MicroSD) |
| 16 | PA6 | `SPI1_MISO` | SPI1 (MicroSD) |
| 17 | PA7 | `SPI1_MOSI` | SPI1 (MicroSD) |
| 18 | PB0 | `LED_STATUS` | Status LED |
| 19 | PB1 | `BLE_STATE` | HC-05 STATE input |
| 20 | PB2/BOOT1 | `BOOT1` |  |
| 21 | PB10 | `I2C2_SCL` | I2C2 - OLED SH1106 + INA219 |
| 22 | PB11 | `I2C2_SDA` | I2C2 - OLED SH1106 + INA219 |
| 23 | VSS_1 | `GND` |  |
| 24 | VDD_1 | `3V3_MAIN` |  |
| 29 | PA8 | `MCO` | Clock output test point |
| 30 | PA9 | `UART1_TX` | Debug UART / bootloader |
| 31 | PA10 | `UART1_RX` | Debug UART / bootloader |
| 34 | PA13 | `SWDIO` | SWD |
| 35 | VSS_2 | `GND` |  |
| 36 | VDD_2 | `3V3_MAIN` |  |
| 37 | PA14 | `SWCLK` | SWD |
| 41 | PB5 | `IMU_INT` | EXTI - MPU-6050 data-ready |
| 42 | PB6 | `I2C1_SCL` | I2C1 - MPU-6050 |
| 43 | PB7 | `I2C1_SDA` | I2C1 - MPU-6050 |
| 44 | BOOT0 | `BOOT0` |  |
| 47 | VSS_3 | `GND` |  |
| 48 | VDD_3 | `3V3_MAIN` |  |
