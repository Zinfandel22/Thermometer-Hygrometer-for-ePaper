# E-Paper Trend Clock & Thermometer/Hygrometer

A battery-powered Seeed XIAO ESP32S3 displays the local date and time, SHT40
temperature and humidity, battery level, and a six-hour trend graph on a 2.9"
three-color e-paper display. When time is valid, it wakes 2 minutes 30 seconds
after each five-minute boundary, then returns to deep sleep.

## Features

- **Ultra-low power consumption** (~14 µA in deep sleep)
- **Five-minute sampling intervals**, scheduled 2 minutes 30 seconds after each boundary when time is valid
- **DS3231 real-time clock**, synchronized from NTP over configured Wi-Fi
- **Five-minute displayed time** rounded with a 2:30 offset to center rounding error
- **12-hour or 24-hour clock** and configurable timezone
- **Six-hour temperature or humidity trend graph** with min/max and one-hour change
- **Touch-toggle temperature/humidity display** and configurable Celsius/Fahrenheit units
- **High-precision SHT40 sensor** for temperature and humidity
- **Persistent settings** in ESP32 NVS and trend history in RTC memory across deep sleep
- **Estimated battery percentage** from a 2:1 voltage divider
- **e-Paper hibernation** between refresh cycles
- **Captive setup portal** for Wi-Fi credentials, units, and timezone

## Hardware

| Component | Model | Interface | Pins |
|-----------|-------|-----------|------|
| **MCU** | Seeed XIAO ESP32S3 | — | — |
| **Sensor** | SHT40 | I2C | D4 (SDA), D5 (SCL) |
| **RTC** | DS3231 | Shared I2C bus | D4 (SDA), D5 (SCL) |
| **Display** | WeAct 2.9" red/black/white e-Paper 296×128 | SPI | D1 (BUSY), D2 (RST), D3 (DC), D7 (CS), D8 (CLK), D10 (DIN) |
| **Touch input** | Conductive touch pad | ESP32-S3 native capacitive touch | D9 (GPIO8, touch channel 8) |
| **Battery monitor** | 2x 330k Equal-resistor voltage divider between b+, gnd and mid to D0 | ADC | D0 (GPIO1) |
| **Power** | 3.7V LiPo | — | BAT+, BAT— |

The DS3231 shares the SHT40's I²C bus. Fit and power the RTC module with its
backup battery installed so it can retain time while the device is off. The
firmware stores UTC in the DS3231 and applies the configured timezone when
displaying local time. If the DS3231 is missing or has lost/invalid time, the
firmware attempts an NTP sync and updates the RTC when available.

The display orientation is selectable at build time: portrait is the default;
landscape is also supported.

### Pin Connections

```
SHT40 (I2C):
  VCC → 3V3
  GND → GND
  SDA → D4 (GPIO5)
  SCL → D5 (GPIO6)

DS3231 RTC (shared I2C):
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

Touch pad:
  Conductive pad → D9 (GPIO8 / touch channel 8)

Battery monitor (2:1 divider):
  BAT+ → resistor (330k) → D0 (GPIO1) → resistor (330k) → BAT−/GND
  2x 330k Ohm
```

Connect the touch pad only to D9, not to GND; no external touch module is
required. Never connect BAT+ directly to D0. The divider continuously draws
current; its resistance and any filter capacitor affect battery life and
measurement accuracy.

## Software Architecture

### Main Flow

1. **Boot/Wake**: Restore display mode and six-hour sample history from RTC
   memory. A short touch on D9 switches between temperature and humidity; a touch
   held for at least 2.5 seconds opens setup.
2. **Time**: Load Wi-Fi credentials, units, clock format, and timezone from NVS.
   Read UTC from the DS3231 and apply the configured timezone. Try NTP
   (`pool.ntp.org` and `time.nist.gov`) if the RTC is unavailable, reports lost
   power, has an invalid date, or has not been synchronized for seven days.
   Successful NTP sync updates both the system clock and DS3231. If time is
   valid, schedule the next wake for 2 minutes 30 seconds after a five-minute
   boundary; otherwise use a five-minute timer.
3. **Sensor and history**: Read the SHT40. Add samples on timer wakes and cold
   boots; short touch toggles do not duplicate samples once history exists.
   The ring buffer holds up to 72 samples spanning six hours.
4. **Display**: Draw the date/time, current reading, secondary measurement,
   battery level, trend arrow, and six-hour graph. A failed sensor read leaves
   the existing e-paper image untouched.
5. **Sleep**: Configure D9 (GPIO8) for capacitive touch wake and enable the
   boundary-aligned timer, then enter deep sleep.

### Wi-Fi Setup Portal

The portal starts automatically if no SSID is saved, or when the D9 touch pad
is held for at least 2.5 seconds. Join the open Wi-Fi network `Thermometer-Setup` and visit
`http://192.168.4.1` to enter the Wi-Fi SSID/password, temperature units, and
POSIX timezone, and 12-hour or 24-hour clock format. Saving settings restarts
the device so it can synchronize time. The firmware attempts station-mode
Wi-Fi only for NTP synchronization, then turns Wi-Fi off again.

### Key Files

- **`src/main.cpp`**: Core firmware with sleep/wake logic, sensor reading, display rendering
- **`include/board_config.h`**: Pin definitions and power constants
- **`platformio.ini`**: Project configuration, library dependencies

### Libraries Used

- **robtillaart/SHT4x**: SHT40 sensor driver (I2C)
- **Adafruit RTClib**: DS3231 real-time clock driver
- **GxEPD2**: E-paper display driver (`GxEPD2_290_C90c` for the WeAct three-color panel)
- **Arduino core**: Built-in Wire (I2C), GPIO, deep sleep APIs

## Dashboard and Trends

The selected portrait or landscape layout shows the uppercase local date and
clock, battery level, selected temperature or humidity reading, trend arrow,
secondary sensor reading, and a six-hour trend graph. The graph plots up to 72
five-minute samples, with minimum/maximum labels and the change from about one
hour earlier. The graph and temperature reading use the saved temperature unit
(Celsius by default, or Fahrenheit); humidity is shown as percent.

The clock can show 24-hour time (default) or 12-hour time with AM/PM. Its
displayed minutes are rounded to the nearest five-minute mark: firmware adds
2 minutes 30 seconds, then rounds down to the five-minute boundary. This
centers the rounding error, keeping the displayed time within about 2 minutes
30 seconds of the DS3231 time. When time is valid, the firmware also schedules
sensor wakes for 2 minutes 30 seconds past each five-minute boundary.

A short touch on D9 toggles the primary graph/readout between
temperature and relative humidity. The setting is retained in RTC memory across
deep sleep. Battery percentage is sampled when a valid sensor reading is
available. Eight calibrated ADC readings are averaged and converted using an
interpolated LiPo curve, clamped to 0% at 3.20 V and 100% at 4.05 V. Charging,
load, and ADC/divider tolerances affect accuracy. `--%` indicates that no
usable voltage was measured.

The trend history is held in ESP32 RTC memory, so it survives deep sleep but
not a full power loss or a fresh reset. The DS3231 separately keeps the clock
with its backup battery. NTP synchronization is attempted weekly, or sooner if
the DS3231 is unavailable or its time is invalid. If neither the RTC nor NTP
provides valid time, the dashboard displays `NO TIME SYNC` and `--:--`, and
timer wakes continue every five minutes without the 2:30 alignment.

## Power Optimization

### Sleep Current Consumption

| State | Current |
|-------|---------|
| Deep sleep | ~14 µA (estimate; depends on the DS3231 module) |
| MCU active | ~80 mA (at 240 MHz) |
| Sensor idle | <1 µA |
| e-Paper hibernated | <10 µA |
| **Average (5 min cycle)** | ~15–20 µA |

### Battery Life Estimate

- **3000 mAh LiPo**
  - If average consumption = 20 µA
  - Runtime ≈ 3000 mAh / 20 µA ≈ 150,000 hours ≈ **17 years**
  - Practical life depends on display refreshes, Wi-Fi/NTP synchronization,
    circuit inefficiencies, sensor warm-up, and battery aging.

## Building and Uploading

### Prerequisites

- **PlatformIO** (VS Code extension or CLI)
- **USB-C cable** for XIAO ESP32S3
- **Drivers** for XIAO ESP32S3 (usually auto-installed)

### Build

```bash
# From project root
pio run -e portrait

# Optional landscape layout
pio run -e landscape
```

### Upload

```bash
# Auto-detect serial port
pio run -e portrait -t upload

# Or specify port explicitly
pio run -e portrait -t upload --upload-port COM3

# Upload the landscape layout instead
pio run -e landscape -t upload
```

### Monitor Serial Output

```bash
pio device monitor
```

Open the monitor at 115200 baud and press RESET on the XIAO to see startup
messages. When a USB host is detected, the firmware waits up to two seconds
for the monitor; it does not wait on battery-only starts. USB serial may
disconnect during deep sleep and require the monitor to be reopened.

The serial log reports the wake cause, Wi-Fi/NTP synchronization result,
sensor readings, and the calculated sleep duration.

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
- Increase `WAKE_INTERVAL_SEC` in `board_config.h` (e.g., 30 minutes)

**Reduce sensor precision:**
- Change `sht4.setPrecision(SHT4X_MEDIUM_PRECISION)` in `main.cpp`

### Touch Pad Not Waking

**Check:**
- The conductive pad is connected to D9 (GPIO8), not GND.
- Leave the pad untouched during startup and timer wakes so the firmware can
  calibrate its baseline. The threshold is 5% above the baseline; the serial
  log reports the baseline and threshold. `TOUCH_THRESHOLD_PCT` in
  `src/main.cpp` can be tuned for the assembled device.
- A short touch toggles the displayed trend; hold for at least 2.5 seconds to
  start the Wi-Fi setup portal. The portal remains active until settings are
  saved and the device restarts.

### Clock Shows `NO TIME SYNC`

- Configure valid Wi-Fi credentials using the setup portal.
- Confirm the network can reach `pool.ntp.org` or `time.nist.gov`.
- Confirm the DS3231 is connected on D4/D5 and its backup battery is installed.
- Check the saved POSIX timezone string if the clock is synchronized but shows
  the wrong local time.

### DS3231 RTC Not Detected

- Check RTC power, ground, and shared I²C wiring to D4 (SDA) and D5 (SCL).
- Check that the RTC module is a DS3231-compatible board and its I²C pull-ups
  are suitable for the 3.3 V logic bus.
- If its time was lost, configure Wi-Fi so the firmware can set it from NTP.

## Development Notes

### Clock and RTC Memory

The DS3231 is the battery-backed wall clock; NTP updates it weekly and when it
reports lost power or invalid time. The configured timezone is applied in
software, while UTC is stored in the DS3231.

Variables declared with `RTC_DATA_ATTR` survive deep sleep. The 72-entry
temperature and humidity ring buffers provide the six-hour trend and are lost
when ESP32 RTC memory is cleared (for example, on power loss):

```c
RTC_DATA_ATTR bool showHumidity = false;  // Persists across sleep
bool tempVar = false;                      // Lost on sleep
```

### Display Refresh Time

E-paper full refresh: ~13–15 seconds (3-color mode)
Partial update available but not used to avoid complexity.

### Future Enhancements

- [ ] Partial display updates (faster refresh) Needs 2 Color ePaper
- [ ] Data logging to SPIFFS or SD card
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

Dave WIlliams with GEMINI
