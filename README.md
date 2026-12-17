# IMU Breath Monitor — STM32 Wearable Respiration Sensor

A chest-worn device that measures **breathing rate** from chest-wall motion using an IMU (MPU-6050).
Built around an **STM32F103C8T6**, it shows results on a 1.3" OLED, logs to MicroSD and streams data over Bluetooth.
The repository holds the hardware (schematic and PCB, **Altium Designer**) and the firmware (PlatformIO).

> Course project (microcontroller systems) — 2026.
> *Thiết bị đeo ngực đo nhịp thở bằng IMU, dùng STM32F103C8T6. Bài tập lớn môn Vi xử lý.*

| Schematic (6 sheets) | PCB |
|---|---|
| [![Schematic overview](images/schematic_overview.png)](images/schematic_overview.png) | [![PCB 3D view](images/pcb_3d.png)](images/pcb_3d.png) |
| Images show rev v1.2: Top, MCU, Power, Sensor, Comms, Current measurement | Image shows rev v1.1: routed 2-layer board, 3D view in Altium |

Full-size sheets: [`images/`](images/).

## Highlights

- **6-sheet hierarchical schematic**: Top sheet, MCU, Power, Sensor, Comms, Current measurement.
- **2-layer PCB, 49.4 × 58 mm (v1.3)**, designed for hand soldering (0805 passives, plug-in modules).
- ERC clean, netlist checked against a machine-readable design spec.
- **Routed board**: GND pour on both layers, a stitching-via grid (150 mil), tented vias, teardrops, 4 × M3 mounting holes.
  DRC is clean apart from silkscreen-overlap warnings.
- **Built-in current measurement**: INA219 with a 0.22 Ω shunt, plus a jumper (J_IMEAS) for an external ammeter.
  It is used to profile power consumption.
- Peripherals are **plug-in modules on headers** (IMU, MicroSD, HC-05, OLED, TP4056 charger), which lowers risk for a first board.

## Block diagram

```mermaid
flowchart LR
  USB[USB-C] --> CHG[TP4056 + DW01/8205 module]
  BAT[LiPo 1S 1000 mAh] <--> CHG
  CHG --> SW[Power switch] --> J5[J_IMEAS jumper] --> SH[0.22 Ω shunt + INA219] --> VSYS((VBAT_SYS 3.0–4.2 V))
  VSYS --> LDO[RT9013-33 LDO] --> V33((3V3))
  VSYS --> DIV[470k/470k divider] --> MCU
  VSYS --> BT[HC-05 Bluetooth]
  V33 --> MCU[STM32F103C8T6<br/>8 MHz HSE]
  V33 --> IMU[MPU-6050 GY-521]
  V33 --> SD[MicroSD]
  V33 --> OLED[OLED 1.3in SH1106]
  MCU <-- I2C1 + INT --> IMU
  MCU <-- I2C2 --> OLED
  MCU <-- I2C2 --> SH
  MCU <-- SPI1 --> SD
  MCU <-- USART2 + STATE --> BT
  DBG[SWD + UART1 debug] <--> MCU
```

## Hardware summary

| Block | Parts | Notes |
|---|---|---|
| MCU | STM32F103C8T6 (LQFP-48) | 8 MHz crystal; decoupling on every VDD pin; VDDA filtered with a ferrite bead |
| Power | TP4056 charger module, RT9013-33 LDO (500 mA) | 1S LiPo, USB-C charging, battery voltage read by the ADC |
| Sensor | GY-521 (MPU-6050) | I2C1 plus a data-ready interrupt (EXTI) |
| Storage | MicroSD module | SPI1 |
| Display | 1.3" OLED SH1106 | I2C2 (separate from the IMU bus so screen refreshes don't delay sampling) |
| Wireless | HC-05 (ZS-040) | USART2 + STATE pin |
| Power profiling | INA219 + 0.22 Ω 1 % shunt | Shares I2C2; jumper for an external meter |
| Debug | SWD header, UART1 header, BOOT0 jumper, test points | |

Full pin assignment: [`docs/PINMAP.md`](docs/PINMAP.md). Bill of materials: [`docs/BOM.csv`](docs/BOM.csv).

## PCB design rules

| Parameter | Value |
|---|---|
| Layers / thickness | 2 layers, 1.6 mm, 1 oz copper |
| Min. track / clearance | 0.2 mm / 0.2 mm (7 mil neck-down at the LQFP pins) |
| Power tracks | ≥ 0.5 mm, plus copper regions on the main power path |
| Via | 0.6 mm pad / 0.3 mm drill, tented |
| Ground | Pour on Top + Bottom, stitching vias on a 150 mil grid |

## Firmware

PlatformIO + STM32duino, in [`firmware/`](firmware/):

- Reads the MPU-6050 FIFO at 50 Hz, filters all six axes and finds the breathing period with a combined autocorrelation
  over a 30 s window (6–40 breaths per minute). No number is shown while the wearer is moving.
- Shows the result on the OLED and sends it over HC-05 every second.
- Logs raw 6-axis data and the breathing rate to MicroSD (FAT16/FAT32), one CSV file per measurement; at most the last 5 s are lost on power-off.
- `compare` checks the result against a manual 60 s count (MAE, Bland–Altman); `power` measures the current in each MCU power mode.
- Self-test for every hardware block (`all`), raw CSV logging (`log`); recorded data can be replayed through the same algorithm on a PC.

```powershell
cd firmware
pio run                             # build
.\nap imu --register --test         # flash with ST-Link, verify, run the self-test (Windows)
```

| Header | Pin 1 → last |
|---|---|
| SWD (J2) | 3V3, SWCLK, GND, SWDIO, NRST |
| UART (J3, 115200 8N1, 3.3 V) | GND, TX, RX |

Bring-up checklist: [`firmware/docs/BRINGUP.md`](firmware/docs/BRINGUP.md). Tuning: [`firmware/docs/HIEU_CHINH.md`](firmware/docs/HIEU_CHINH.md) (Vietnamese).

## Repository layout

```
hardware/          Altium project: .PrjPcb, 6 × .SchDoc, .PcbDoc, SchLib/PcbLib/IntLib
hardware/3D/       STEP models used by the footprints
docs/BOM.csv       Bill of materials
docs/PINMAP.md     STM32 pin assignment
docs/*.pdf         Schematic (v1.3) and assembly drawing
fabrication/       Gerber + drill (zip), pick & place (v1.3)
firmware/          PlatformIO project
```

Open `hardware/IMU_Breath.PrjPcb` in Altium Designer (24 or newer).

## Status

- [x] Requirements, architecture, part selection
- [x] Schematic (6 sheets, ERC clean)
- [x] PCB placement, routing, ground pour, DRC
- [x] Gerber export (v1.3), boards ordered
- [ ] Bring-up and power measurements
- [ ] Firmware: written and tested on a PC, **not run on hardware yet**

## Design notes and known risks

- Module pinouts vary between vendors, so check header pin order against the real modules before fabrication.
- There is no reverse-polarity protection on the battery connector: check battery lead polarity before plugging in.
- The TP4056 has no power-path, so charging while running can make it report "full" too early.
- Keep the Bluetooth antenna at the board edge with no copper under it.
- Clone MPU-6050 parts are common: read `WHO_AM_I` during bring-up.

## Tools

Altium Designer · Python scripts driving the Altium API (for netlist checks and parts of the layout automation) · Git

## License

[MIT](LICENSE)
