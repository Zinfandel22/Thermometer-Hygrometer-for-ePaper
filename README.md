# E-Paper Thermometer & Hygrometer (Low-Power)

A battery-powered vertical thermometer with optional hygrometer display, using a 2.9" e-paper display and deep sleep (~14 µA at rest) for extended battery life.

## Features

- **Ultra-low power consumption** (~14 µA in deep sleep)
- **15-minute sampling intervals** with RTC timer wake
- **Button-toggle humidity display** (EXT0 GPIO wake interrupt)
- **Dual-scale temperature display** (°F on left, °C on right)
- **High-precision SHT40 sensor** for temperature and humidity
- **Persistent display mode** via RTC memory across sleep cycles
- **Estimated battery percentage** from a 2:1 voltage divider
- **e-Paper hibernation** between refresh cycles
- **Vertical orientation** optimized for traditional thermometer layout

## Hardware

| Component | Model | Interface | Pins |
|-----------|-------|-----------|------|
| **MCU** | Seeed XIAO ESP32S3 | — | — |
| **Sensor** | SHT40 | I2C | D4 (SDA), D5 (SCL) |
| **Display** | WeAct 2.9" red/black/white e-Paper 296×128 | SPI | D1 (BUSY), D2 (RST), D3 (DC), D7 (CS), D8 (CLK), D10 (DIN) |
| **Button** | Momentary switch | GPIO (RTC) | D9 (GPIO8) → GND |
| **Battery monitor** | 2x 330k Equal-resistor voltage divider between b+, gnd and mid to D0 | ADC | D0 (GPIO1) |
| **Power** | 3.7V LiPo | — | BAT+, BAT— |

### Pin Connections

```
SHT40 (I2C):
  VCC → 3V3
  GND → GND
  SDA → D4 (GPIO5)
  SCL → D5 (GPIO6)

E-Paper Display (SPI):
  VCC → 3V3
  GND → GND
  BUSY → D1 (GPIO2)
  RST → D2 (GPIO3)
  DC → D3 (GPIO4)
  CS → D7 (GPIO44)
  CLK → D8 (GPIO7)
  DIN → D10 (GPIO9)

Button:
  One side → D9 (GPIO8)
  Other side → GND

Battery monitor (2:1 divider):
  BAT+ → resistor (330k) → D0 (GPIO1) → resistor (330k) → BAT−/GND
  2x 330k Ohm
```

Move the button from D0 to D9 before installing the divider. Never connect BAT+
directly to D0. The divider continuously draws current; its resistance and any
filter capacitor affect battery life and measurement accuracy.

## Software Architecture

### Main Flow

1. **Boot/Wake**: Check wake causes via `esp_sleep_get_wakeup_causes()`
   - `ESP_SLEEP_WAKEUP_EXT0` (button): Toggle `showHumidity` flag
   - `ESP_SLEEP_WAKEUP_TIMER` (15 min): Maintain current display mode
   - Cold boot: Default to temperature display

2. **Sensor Reading**: Single-shot SHT40 high-precision measurement

3. **Display Update**: Render vertical scale with temperature or humidity

4. **Sleep Configuration**:
   - Configure RTC GPIO pull-up on button pin
   - Enable EXT0 wake on GPIO8 (active-low)
   - Enable timer wake (15 minutes = 900 seconds)
   - Enter deep sleep

### Key Files

- **`src/main.cpp`**: Core firmware with sleep/wake logic, sensor reading, display rendering
- **`include/board_config.h`**: Pin definitions and power constants
- **`platformio.ini`**: Project configuration, library dependencies

### Libraries Used

- **Adafruit_SHT4x**: SHT40 sensor driver (1-wire, high precision)
- **GxEPD2**: E-paper display driver (`GxEPD2_290_C90c` for the WeAct three-color panel)
- **Arduino core**: Built-in Wire (I2C), GPIO, deep sleep APIs

## Display Modes

### Temperature Mode (Default)

- **Left side**: Fahrenheit scale (0–120°F), labeled every 20°F, with
  intermediate 10°F and 2°F divisions
- **Right side**: Celsius labels at 0°C, 20°C and 40°C, with intermediate
  10°C and 2°C divisions across the visible Fahrenheit range
- **Column headings**: F and C identify the units for the larger scale labels
- **Central display**: Red bar showing the temperature on both scales

### Humidity Mode (Button Toggle)

- **Both sides**: 0–100% relative humidity scales
  - Labels every 20%, with intermediate 10% and 2% divisions
  - Red bar showing the humidity

The bar is limited to the displayed scale range. On a timer wake in temperature
mode, the display refreshes only if the bar's temperature has changed by at
least 2°F since the last temperature refresh. Cold boots and button wakes always
refresh when the sensor reading is valid, as do timer wakes in humidity mode.
On a sensor failure, the existing display is retained and the next valid reading
refreshes it. Each refresh updates the full screen.
Battery percentage is sampled only when the screen refreshes. Eight calibrated
ADC readings are averaged and converted using an interpolated LiPo curve, clamped to
0% at 3.20 V and 100% at 4.05 V. Charging, load and ADC/divider tolerances affect
accuracy. `BAT --%` indicates that no usable voltage was measured.

## Power Optimization

### Sleep Current Consumption

| State | Current |
|-------|---------|
| Deep sleep (RTC-only) | ~14 µA |
| MCU active | ~80 mA (at 240 MHz) |
| Sensor idle | <1 µA |
| e-Paper hibernated | <10 µA |
| **Average (15 min cycle)** | ~15–20 µA |

### Battery Life Estimate

- **3000 mAh LiPo**
  - If average consumption = 20 µA
  - Runtime ≈ 3000 mAh / 20 µA ≈ 150,000 hours ≈ **17 years**
  - Practical life: 2–3 years (accounting for circuit inefficiencies, sensor warm-up, display refresh)

## Building and Uploading

### Prerequisites

- **PlatformIO** (VS Code extension or CLI)
- **USB-C cable** for XIAO ESP32S3
- **Drivers** for XIAO ESP32S3 (usually auto-installed)

### Build

```bash
# From project root
pio run -e seeed_xiao_esp32s3
```

### Upload

```bash
# Auto-detect serial port
pio run -e seeed_xiao_esp32s3 -t upload

# Or specify port explicitly
pio run -e seeed_xiao_esp32s3 -t upload --upload-port COM3
```

### Monitor Serial Output

```bash
pio device monitor
```

Open the monitor at 115200 baud and press RESET on the XIAO to see startup
messages. When a USB host is detected, the firmware waits up to three seconds
for the monitor; it does not wait on battery-only starts. USB serial may
disconnect during deep sleep and require the monitor to be reopened.

Output example:
```
=== E-Paper Thermometer/Hygrometer Starting ===
SHT40 sensor initialized successfully
Woke up by timer (15 min interval)
Temperature: 22.45°C
Humidity: 42.30%
Entering deep sleep for 15 minutes...
```

## Troubleshooting

### No Serial Output

- Use a USB data cable and select the XIAO's serial port in PlatformIO.
- Open the monitor at 115200 baud, then press RESET.
- If the board has already entered deep sleep, wake or reset it and reopen the
  monitor if the USB serial port disconnects.

### Sensor Not Detected

```
ERROR: Could not find SHT40 sensor!
```

**Check:**
- I2C wiring (SDA/SCL, power, ground)
- Pull-up resistors on I2C bus (typically 4.7 kΩ)
- Sensor address: 0x44 (default)

### Display Not Updating

**Check:**
- SPI wiring (CLK, DIN, CS, DC, RST, BUSY)
- Display is the WeAct red/black/white 2.9-inch model and is set to 4-line SPI
- Serial output for `Busy Timeout!`, which can indicate a BUSY wiring or display communication problem
- Display power (3V3 rail)

### Battery Not Lasting

**Reduce display refresh rate:**
- Increase `SLEEP_INTERVAL_SEC` in `board_config.h` (e.g., 30 minutes)

**Reduce sensor precision:**
- Change `sht4.setPrecision(SHT4X_MEDIUM_PRECISION)` in `main.cpp`

### Button Not Waking

**Check:**
- GPIO8 continuity to GND when pressed
- RTC GPIO configuration enabled (should be automatic)
- Try longer button press (~1 second)

## Development Notes

### RTC Memory Persistence

Variables declared with `RTC_DATA_ATTR` survive deep sleep:

```c
RTC_DATA_ATTR bool showHumidity = false;  // Persists across sleep
bool tempVar = false;                      // Lost on sleep
```

### Display Refresh Time

E-paper full refresh: ~13–15 seconds (3-color mode)
Partial update available but not used to avoid complexity.

### Future Enhancements

- [ ] Partial display updates (faster refresh) Needs 2 Color ePaper
- [ ] WiFi sync to NTP for clock display
- [ ] Data logging to SPIFFS or SD card (Min/Max)
- [ ] Multiple custom scales (Temp and Humidity on same screen, medical, industrial)
- [ ] LED indicator for low battery

## References

- [Seeed XIAO ESP32S3 Docs](https://wiki.seeedstudio.com/xiao_esp32s3_getting_started/)
- [SHT40 Datasheet](https://sensirion.com/sht4x/)
- [GxEPD2 Library](https://github.com/ZinggJM/GxEPD2)
- [ESP32 Deep Sleep API](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-reference/system/sleep_modes.html)

## License

MIT License

## Author

Dave WIlliams with Copilot
