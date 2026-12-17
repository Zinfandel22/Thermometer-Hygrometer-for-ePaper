# E-Paper Thermometer & Hygrometer - Project Overview

## Project Summary

A **battery-powered e-paper trend clock, thermometer, and hygrometer** using a Seeed Studio XIAO ESP32S3. The 2.9-inch display shows local date/time, the selected temperature or humidity reading, battery level, and a six-hour trend graph. It wakes every five minutes and returns to deep sleep between readings.

### Key Features
- ✅ Ultra-low power (~14 µA in deep sleep)
- ✅ Five-minute sampling scheduled 2 minutes 30 seconds after each boundary when time is valid
- ✅ DS3231 real-time clock with weekly NTP synchronization
- ✅ Clock rounded to five-minute increments with a 2:30 offset
- ✅ Selectable 12-hour or 24-hour clock display
- ✅ Portrait (default) or landscape display layout
- ✅ Touch-toggle between temperature and humidity trend views
- ✅ Configurable Celsius/Fahrenheit units and timezone
- ✅ Six-hour trend history retained in ESP32 RTC memory across deep sleep
- ✅ Wi-Fi setup portal for credentials and regional settings
- ✅ Estimated 2-3 year battery life on 3000 mAh LiPo

---

## Hardware Connections

### Component List
| Component | Model | Interface | Qty |
|-----------|-------|-----------|-----|
| **MCU** | Seeed XIAO ESP32S3 | — | 1 |
| **Sensor** | SHT40 (I2C) | I2C | 1 |
| **RTC** | DS3231 module with backup battery | Shared I2C bus | 1 |
| **Display** | WeAct 2.9" red/black/white e-Paper 296×128 | SPI | 1 |
| **Touch input** | Conductive touch pad | ESP32-S3 native capacitive touch | 1 |
| **Power** | 3.7V LiPo Battery | — | 1 |

The DS3231 shares the SHT40's I2C bus on D4/D5. Install a backup battery in the
RTC module so it retains time while the thermometer is powered off. The
firmware stores UTC in the DS3231 and applies the configured timezone for
display. If the RTC is unavailable or its time is invalid, Wi-Fi/NTP is used to
set the clock when possible.

---

## Pinout Diagram

```
┌─────────────────────────────────────────────────────────────┐
│          Seeed XIAO ESP32S3 (Top View)                      │
├─────────────────────────────────────────────────────────────┤
│                                                             │
│  5V  GND  5V  3V3  3V3  GND                     USB-C       │
│  │   │    │   │    │    │                        │          │
│  ├───┼────┼───┼────┼────┼────────────────────────┤          │
│                                                  │          │
│  │  D0  D1  D2  D3  D4  D5  D6  D7  D8  D9  D10  │          │
│  ├────┬───┬───┬───┬───┬───┬───┬───┬───┬───┬────┤          │
│  │    │   │   │   │   │   │   │   │   │   │    │          │
│  │                                                 │          │
│  ├────┴───┴───┴───┴───┴───┴───┴───┴───┴───┴────┤          │
│  │   GPIO1 GPIO2 GPIO3 GPIO4 GPIO5 GPIO6        │          │
│  │                                                 │          │
│  └─────────────────────────────────────────────────┘          │
│                                                              │
│  3V3  GND  RST  BOOT  BAT+  BAT-                            │
└─────────────────────────────────────────────────────────────┘
```
![alt text](image.png)
---

## Connection Diagram

### **1. SHT40 Sensor (I2C) - 4 Pins**
```
SHT40 Module
├─ VCC      → XIAO 3V3 (3.3V power)
├─ GND      → XIAO GND (ground)
├─ SDA      → XIAO D4 (GPIO5)  [I2C data]
└─ SCL      → XIAO D5 (GPIO6)  [I2C clock]
```

### **2. DS3231 Real-Time Clock (I2C)**
```
DS3231 RTC module (shares the SHT40 I2C bus)
├─ VCC      → XIAO 3V3 (use a 3.3V-compatible module)
├─ GND      → XIAO GND
├─ SDA      → XIAO D4 (GPIO5)
├─ SCL      → XIAO D5 (GPIO6)
└─ Backup battery → RTC module battery holder
```

### **3. E-Paper Display (SPI) - 6 Pins + Power**
```
WeAct 2.9" red/black/white E-Paper Display (296×128, 4-line SPI)
├─ VCC      → XIAO 3V3 (3.3V power)
├─ GND      → XIAO GND (ground)
├─ BUSY     → XIAO D1 (GPIO2)   [busy signal]
├─ RST      → XIAO D2 (GPIO3)   [reset]
├─ DC       → XIAO D3 (GPIO4)   [data/command]
├─ CS       → XIAO D7 (GPIO44)  [chip select]
├─ CLK      → XIAO D8 (GPIO7)   [SPI clock]
└─ DIN      → XIAO D10 (GPIO9)  [SPI MOSI]
```

### **4. Touch Pad (Wake Input)**
```
Conductive touch pad
└─ Pad → XIAO D9 (GPIO8 / touch channel 8)
```

Connect the pad only to D9, not to GND. The ESP32-S3 detects capacitance
directly; no external touch module is required.

### **5. Battery - 2 Pins**
```
3.7V LiPo Battery
├─ Positive → XIAO BAT+ (charging pad)
└─ Negative → XIAO BAT-  (charging pad)

Battery voltage monitor:
BAT+ → resistor → D0 (GPIO1) → equal-value resistor → BAT-/GND

   [Optional: Charge via USB-C on XIAO]
```
Never connect BAT+ directly to D0. The divider continuously draws current,
depending on resistor values.

---

## Wi-Fi, Time, and Touch Setup

No additional radio hardware is required; Wi-Fi is built into the XIAO
ESP32S3. On first startup, or after holding the D9 touch pad for at least 2.5
seconds, the firmware starts the open `Thermometer-Setup` access point. Connect
to it and open `http://192.168.4.1` to save the Wi-Fi SSID/password, temperature
units, and POSIX timezone. The device restarts after saving.

During normal operation, the firmware reads UTC from the DS3231 and applies the
saved timezone. It synchronizes with `pool.ntp.org` or `time.nist.gov` if the
RTC is missing, reports lost power, has an invalid date, or has not been
synchronized for seven days. Successful NTP synchronization sets both the
ESP32 system clock and DS3231; Wi-Fi is then turned off.

The displayed clock is rounded to the nearest five-minute mark. The firmware
adds 2 minutes 30 seconds before rounding down, keeping displayed time within
about 2 minutes 30 seconds of RTC time. When the clock is valid, sensor wakes
are scheduled for 2 minutes 30 seconds after each five-minute boundary. If no
valid time is available from the RTC or NTP, the display shows `NO TIME SYNC`
and the timer continues at five-minute intervals without the offset.

The setup portal also lets you select 12-hour (AM/PM) or 24-hour clock format.

---

## Wiring Summary Table

| Component | Pin Name | XIAO GPIO | Function |
|-----------|----------|-----------|----------|
| **SHT40** | VCC | 3V3 | Power |
| | GND | GND | Ground |
| | SDA | D4 (GPIO5) | I2C Data |
| | SCL | D5 (GPIO6) | I2C Clock |
| **DS3231 RTC** | VCC | 3V3 | Power (module must support 3.3V) |
| | GND | GND | Ground |
| | SDA | D4 (GPIO5) | Shared I2C data |
| | SCL | D5 (GPIO6) | Shared I2C clock |
| **E-Paper** | VCC | 3V3 | Power |
| | GND | GND | Ground |
| | BUSY | D1 (GPIO2) | Busy signal |
| | RST | D2 (GPIO3) | Reset |
| | DC | D3 (GPIO4) | Data/Command |
| | CS | D7 (GPIO44) | Chip Select |
| | CLK | D8 (GPIO7) | SPI Clock |
| | DIN | D10 (GPIO9) | SPI MOSI |
| **Touch pad** | Pad | D9 (GPIO8) | Capacitive touch wake |
| **Battery** | — | BAT+ | +3.7V |
| | — | BAT- | Ground |
| | Divider midpoint | D0 (GPIO1) | Battery voltage ADC |

---

## Power Rails

```
Power Distribution
─────────────────

3V3 Rail (from XIAO 3V3 output):
├─ SHT40 VCC
├─ DS3231 VCC (if module supports 3.3V)
└─ E-Paper VCC

GND Rail (from XIAO GND):
├─ SHT40 GND
├─ DS3231 GND
└─ E-Paper GND

Battery (3.7V LiPo):
├─ Charges via USB-C (XIAO onboard charger)
└─ Supplies power to XIAO BAT+/BAT-
```

---

## Display and Touch Operation

The firmware supports portrait and landscape layouts; portrait is the default
PlatformIO environment. Both layouts show the local date and clock, battery
indicator, selected sensor reading, trend arrow, secondary measurement, and
six-hour trend graph. The clock can use 12-hour (AM/PM) or 24-hour format.

A short touch of the D9 pad toggles between temperature and humidity
views. Hold it for at least 2.5 seconds to launch the Wi-Fi setup access point.
The firmware retains the selected view and trend samples through deep sleep.
Leave the pad untouched during startup and timer wakes so the firmware can
calibrate its baseline. The touch threshold is 5% above that baseline and can
be adjusted with `TOUCH_THRESHOLD_PCT` in `src/main.cpp`.

---

## Power Budget

| State | Current | Duration |
|-------|---------|----------|
| Deep Sleep | ~14 µA* | 5 minutes |
| Active (read + display) | ~80 mA | ~15 seconds |
| **Average (5 min cycle)** | ~20 µA | — |

**Battery Life Estimate (3000 mAh LiPo):**
- Theoretical: 3000 mAh / 20 µA ≈ 150,000 hours ≈ 17 years
- Practical: 2–3 years (accounting for circuit inefficiencies and aging)

*Approximate board-only estimate; the actual current depends on the DS3231
module, its backup-cell circuitry, and the rest of the build.

---

## Software Workflow

```
Boot/Wake
    ↓
Check Wake Cause
    ├─ D9 short touch → Toggle temperature/humidity view
    ├─ D9 touch held ≥2.5 s → Start setup access point
    └─ Timer (5 min) → Add sensor sample and update display
    ↓
Load Wi-Fi, units, and timezone from NVS
    ↓
Read UTC from DS3231; sync with NTP if missing, invalid, lost power, or due (weekly)
    ↓
Initialize I2C + SPI
    ↓
Read SHT40 Sensor
    ├─ Temperature (°C)
    └─ Humidity (% RH)
    ↓
Append to six-hour RTC-memory trend history
    ↓
Render date/time, readings, battery, and trend graph
    ↓
E-Paper Hibernation
    ↓
Configure touch wake + Deep Sleep
    ├─ D9 wake on touch
    └─ Timer wake every 5 minutes, 2m30 after the boundary when time is valid
    ↓
esp_deep_sleep_start()
    ↓
[Repeat cycle]
```

History samples are added after valid sensor reads on timer wakes and cold
boots. Short touch toggles do not add duplicate samples once history exists.

---

## Quick Reference: GPIO Mapping

| XIAO Pin | GPIO # | Function | Purpose |
|----------|--------|----------|---------|
| D0 | GPIO1 | ADC | Battery divider midpoint |
| D1 | GPIO2 | Output (SPI) | Display BUSY |
| D2 | GPIO3 | Output (SPI) | Display RST |
| D3 | GPIO4 | Output (SPI) | Display DC |
| D4 | GPIO5 | I2C (SDA) | SHT40 and DS3231 data |
| D5 | GPIO6 | I2C (SCL) | SHT40 and DS3231 clock |
| D7 | GPIO44 | Output (SPI) | Display CS |
| D8 | GPIO7 | Output (SPI) | Display CLK |
| D9 | GPIO8 | Capacitive touch input | Touch pad and wake |
| D10 | GPIO9 | Output (SPI) | Display DIN |

---

## Assembly Notes

1. **Touch Pad Placement**: Connect a conductive pad to D9 and mount it in an accessible location (e.g., top of enclosure)
2. **I2C Pull-ups**: SHT40 bus may need 4.7kΩ pull-up resistors if sensor doesn't work
3. **Display Orientation**: Build with the `portrait` environment (default) or `landscape` environment; firmware selects the matching display rotation
4. **Enclosure**: Design around 296×128 display dimensions (68.5mm × 29mm)
5. **Antenna Clearance**: Keep the XIAO ESP32S3 Wi-Fi antenna area clear for NTP synchronization and setup access point operation

---

## Files
- **Firmware**: [`src/main.cpp`](../src/main.cpp)
- **Configuration**: [`include/board_config.h`](../include/board_config.h)
- **Full Documentation**: [`README.md`](../README.md)
