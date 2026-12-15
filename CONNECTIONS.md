# E-Paper Thermometer & Hygrometer - Project Overview

## Project Summary

A **battery-powered e-paper trend clock, thermometer, and hygrometer** using a Seeed Studio XIAO ESP32S3. The 2.9-inch display shows local date/time, the selected temperature or humidity reading, battery level, and a six-hour trend graph. It wakes every five minutes and returns to deep sleep between readings.

### Key Features
- ✅ Ultra-low power (~14 µA in deep sleep)
- ✅ Five-minute sampling aligned to clock boundaries when time is synchronized
- ✅ NTP clock synchronization over configured Wi-Fi
- ✅ Button-toggle between temperature and humidity trend views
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
| **Display** | WeAct 2.9" red/black/white e-Paper 296×128 | SPI | 1 |
| **Button** | Momentary Switch | GPIO (RTC) | 1 |
| **Power** | 3.7V LiPo Battery | — | 1 |

The current firmware uses the ESP32's internal clock and NTP synchronization.
An external RTC module is planned, but is not installed or wired in this
version.

---

## Pinout Diagram

```
┌─────────────────────────────────────────────────────────────┐
│          Seeed XIAO ESP32S3 (Top View)                      │
├─────────────────────────────────────────────────────────────┤
│                                                              │
│  5V  GND  5V  3V3  3V3  GND                     USB-C        │
│  │   │    │   │    │    │                        │          │
│  ├───┼────┼───┼────┼────┼────────────────────────┤          │
│  │                                                 │          │
│  │  D0  D1  D2  D3  D4  D5  D6  D7  D8  D9  D10 │          │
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

### **2. E-Paper Display (SPI) - 6 Pins + Power**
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

### **3. Button (Wake Interrupt) - 2 Pins**
```
Momentary Push Button
├─ One side → XIAO D9 (GPIO8)  [RTC-capable GPIO]
└─ Other side → XIAO GND       [ground]
   
   [Push button pulls GPIO8 low when pressed]
```

### **4. Battery - 2 Pins**
```
3.7V LiPo Battery
├─ Positive → XIAO BAT+ (charging pad)
└─ Negative → XIAO BAT-  (charging pad)

Battery voltage monitor:
BAT+ → resistor → D0 (GPIO1) → equal-value resistor → BAT-/GND

   [Optional: Charge via USB-C on XIAO]
```
Move the button to D9 before connecting the divider. Never connect BAT+ directly
to D0. The divider continuously draws current, depending on resistor values.

---

## Wi-Fi, Time, and Button Setup

No additional radio hardware is required; Wi-Fi is built into the XIAO
ESP32S3. On first startup, or after holding the D9 button for at least 2.5
seconds, the firmware starts the open `Thermometer-Setup` access point. Connect
to it and open `http://192.168.4.1` to save the Wi-Fi SSID/password, temperature
units, and POSIX timezone. The device restarts after saving.

During normal operation, Wi-Fi is used to synchronize the ESP32 clock with
`pool.ntp.org` or `time.nist.gov` on cold boot, if the clock is invalid, and
every six hours. Wi-Fi is then turned off. When synchronized, readings are
scheduled on five-minute clock boundaries. If synchronization fails, the
display reports `NO TIME SYNC` and the firmware still wakes on a five-minute
timer.

The external RTC module planned for a future revision has no assigned pins in
this wiring guide; do not connect one based on this document.

---

## Wiring Summary Table

| Component | Pin Name | XIAO GPIO | Function |
|-----------|----------|-----------|----------|
| **SHT40** | VCC | 3V3 | Power |
| | GND | GND | Ground |
| | SDA | D4 (GPIO5) | I2C Data |
| | SCL | D5 (GPIO6) | I2C Clock |
| **E-Paper** | VCC | 3V3 | Power |
| | GND | GND | Ground |
| | BUSY | D1 (GPIO2) | Busy signal |
| | RST | D2 (GPIO3) | Reset |
| | DC | D3 (GPIO4) | Data/Command |
| | CS | D7 (GPIO44) | Chip Select |
| | CLK | D8 (GPIO7) | SPI Clock |
| | DIN | D10 (GPIO9) | SPI MOSI |
| **Button** | — | D9 (GPIO8) | Wake Interrupt |
| | — | GND | Ground |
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
└─ E-Paper VCC

GND Rail (from XIAO GND):
├─ SHT40 GND
├─ E-Paper GND
└─ Button (other side)

Battery (3.7V LiPo):
├─ Charges via USB-C (XIAO onboard charger)
└─ Supplies power to XIAO BAT+/BAT-
```

---

## Display and Button Operation

The landscape display has the date and 24-hour clock at left, along with the
battery indicator, selected sensor reading, trend arrow, and secondary
measurement. At right, a red line graph shows up to six hours of the selected
measurement, with low/high and roughly one-hour change values.

A short press of the D9-to-GND button toggles between temperature and humidity
views. Hold it for at least 2.5 seconds to launch the Wi-Fi setup access point.
The firmware retains the selected view and trend samples through deep sleep.

---

## Power Budget

| State | Current | Duration |
|-------|---------|----------|
| Deep Sleep (RTC only) | ~14 µA | 5 minutes |
| Active (read + display) | ~80 mA | ~15 seconds |
| **Average (5 min cycle)** | ~20 µA | — |

**Battery Life Estimate (3000 mAh LiPo):**
- Theoretical: 3000 mAh / 20 µA ≈ 150,000 hours ≈ 17 years
- Practical: 2–3 years (accounting for circuit inefficiencies and aging)

---

## Software Workflow

```
Boot/Wake
    ↓
Check Wake Cause
    ├─ GPIO8 short press → Toggle temperature/humidity view
    ├─ GPIO8 hold ≥2.5 s → Start setup access point
    └─ Timer (5 min) → Add sensor sample and update display
    ↓
Load Wi-Fi, units, and timezone from NVS
    ↓
Sync clock with NTP when needed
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
Configure RTC GPIO + Deep Sleep
    ├─ GPIO8 wake on button press
    └─ Timer wake every 5 minutes (clock-aligned when synchronized)
    ↓
esp_deep_sleep_start()
    ↓
[Repeat cycle]
```

History samples are added after valid sensor reads on timer wakes and cold
boots. Short button toggles do not add duplicate samples once history exists.

---

## Quick Reference: GPIO Mapping

| XIAO Pin | GPIO # | Function | Purpose |
|----------|--------|----------|---------|
| D0 | GPIO1 | ADC | Battery divider midpoint |
| D1 | GPIO2 | Output (SPI) | Display BUSY |
| D2 | GPIO3 | Output (SPI) | Display RST |
| D3 | GPIO4 | Output (SPI) | Display DC |
| D4 | GPIO5 | I2C (SDA) | Sensor data |
| D5 | GPIO6 | I2C (SCL) | Sensor clock |
| D7 | GPIO44 | Output (SPI) | Display CS |
| D8 | GPIO7 | Output (SPI) | Display CLK |
| D9 | GPIO8 | Input (RTC) | Button interrupt |
| D10 | GPIO9 | Output (SPI) | Display DIN |

---

## Assembly Notes

1. **Button Placement**: Mount D9-to-GND button in an accessible location (e.g., top of enclosure)
2. **I2C Pull-ups**: SHT40 bus may need 4.7kΩ pull-up resistors if sensor doesn't work
3. **Display Orientation**: `setRotation(0)` uses portrait orientation with the connector at the bottom; use `setRotation(2)` for the opposite orientation
4. **Enclosure**: Design around 296×128 display dimensions (68.5mm × 29mm)
5. **Antenna Clearance**: Keep the XIAO ESP32S3 Wi-Fi antenna area clear for NTP synchronization and setup access point operation

---

## Files
- **Firmware**: [`src/main.cpp`](../src/main.cpp)
- **Configuration**: [`include/board_config.h`](../include/board_config.h)
- **Full Documentation**: [`README.md`](../README.md)
