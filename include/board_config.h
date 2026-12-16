/*
 * Pin configuration for Seeed Studio XIAO ESP32S3
 * E-Paper Thermometer/Hygrometer Project
 */

#ifndef BOARD_CONFIG_H
#define BOARD_CONFIG_H

#include <driver/gpio.h>

// XIAO ESP32S3 Pin Mapping
// D0 = GPIO1 (battery divider)
// D1 = GPIO2
// D2 = GPIO3
// D3 = GPIO4
// D4 = GPIO5 (SDA)
// D5 = GPIO6 (SCL)
// D6 = GPIO43 (not used)
// D7 = GPIO44 (CS for SPI)
// D8 = GPIO7 (CLK for SPI)
// D9 = GPIO8 (button)
// D10 = GPIO9 (DIN/MOSI for SPI)

// I2C Configuration (SHT40 Sensor)
#define I2C_SDA_PIN GPIO_NUM_5    // D4
#define I2C_SCL_PIN GPIO_NUM_6    // D5
#define I2C_FREQ 400000           // 400 kHz I2C bus speed

// SPI Configuration (E-Paper Display)
#define SPI_CLK_PIN GPIO_NUM_7    // D8
#define SPI_DIN_PIN GPIO_NUM_9    // D10
#define SPI_CS_PIN GPIO_NUM_44    // D7

// E-Paper Control Pins
#define EPAPER_DC_PIN GPIO_NUM_4  // D3: Data/Command
#define EPAPER_RST_PIN GPIO_NUM_3 // D2: Reset
#define EPAPER_BUSY_PIN GPIO_NUM_2 // D1: Busy

// Battery divider and wake button
#define BATTERY_ADC_PIN GPIO_NUM_1  // D0: divider midpoint
#define BUTTON_WAKE_PIN GPIO_NUM_8 // D9: RTC-capable GPIO for wake interrupt
#define LONG_PRESS_MS 2500         // Hold >= 2.5s on D9 to trigger Wi-Fi setup AP

// Timing & History Configuration
#define WAKE_INTERVAL_SEC (5 * 60)              // 5-minute wake & display interval
#define TREND_HOURS 6                           // 6-hour trend window
#define TREND_SAMPLES ((TREND_HOURS * 3600) / WAKE_INTERVAL_SEC) // 72 samples
#define NTP_SYNC_INTERVAL_SEC (7UL * 24UL * 3600UL) // Re-sync NTP weekly (every 7 days)

// Default POSIX Timezone (US Pacific - Gilroy, CA)
#define DEFAULT_TZ_INFO "PST8PDT,M3.2.0,M11.1.0"

#endif // BOARD_CONFIG_H