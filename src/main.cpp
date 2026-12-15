#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <time.h>
#include <sys/time.h>
#include <SHT4x.h>
#include <GxEPD2_3C.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSans9pt7b.h>
#include <math.h>
#include <esp_sleep.h>
#include <esp_attr.h>
#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include "board_config.h"

#ifndef DISPLAY_PORTRAIT
#define DISPLAY_PORTRAIT 0
#endif

// RTC-persisted state across deep sleep
RTC_DATA_ATTR bool showHumidity = false;
RTC_DATA_ATTR float tempHistoryC[TREND_SAMPLES];
RTC_DATA_ATTR float humHistory[TREND_SAMPLES];
RTC_DATA_ATTR uint16_t historyCount = 0;
RTC_DATA_ATTR uint16_t historyHead = 0; // Points to next write index
RTC_DATA_ATTR time_t lastNtpSyncEpoch = 0;
RTC_DATA_ATTR bool timeValid = false;

bool sensorOk = false;
bool useFahrenheit = false; // Loaded from NVS Preferences
Preferences prefs;

// WeAct 2.9" red/black/white e-paper (296x128 landscape when rotated)
GxEPD2_3C<GxEPD2_290_C90c, GxEPD2_290_C90c::HEIGHT> display(
    GxEPD2_290_C90c(SPI_CS_PIN, EPAPER_DC_PIN, EPAPER_RST_PIN, EPAPER_BUSY_PIN));
SHT4x sht4;

enum class ButtonAction
{
  NONE,
  SHORT_PRESS,
  LONG_PRESS
};

// Forward declarations
ButtonAction evaluateButtonPress();
void initSensor();
bool readSensorData(float &tempC, float &humidity);
int readBatteryPercent();
float formatTempUnit(float tempC);
void pushHistorySample(float tempC, float humidity);
float getHistoryValue(uint16_t chronologicalIndex);
bool syncTimeWithNTP(const String &ssid, const String &pass, const String &tz);
void runConfigPortal();
void showPortalScreen();
void drawDashboard(float tempC, float humidity, int batteryPercent, const struct tm &timeinfo);
void drawBatteryIcon(int16_t x, int16_t y, int percent);
void drawTrendArrow(int16_t x, int16_t y, float delta);
void drawDashedLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color);
void drawThickRedLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1);
uint64_t calculateSleepMicroseconds();
void setupSleep(uint64_t sleepUs);

void setup()
{
  Serial.begin(115200);
  delay(50);
  if (Serial.isPlugged())
  {
    const unsigned long waitStart = millis();
    while (!Serial && millis() - waitStart < 2000)
    {
      delay(10);
    }
  }

  Serial.println("\n=== E-Paper Trend Clock & Thermometer/Hygrometer ===");

  // Release RTC hold on D9 so standard digitalRead works immediately
  rtc_gpio_deinit(BUTTON_WAKE_PIN);
  pinMode(BUTTON_WAKE_PIN, INPUT_PULLUP);

  // Check wake cause
  uint32_t wakeup_causes = esp_sleep_get_wakeup_causes();
  bool buttonWake = wakeup_causes & (1UL << ESP_SLEEP_WAKEUP_EXT0);
  bool timerWake = wakeup_causes & (1UL << ESP_SLEEP_WAKEUP_TIMER);

  // Measure button duration immediately on button wake or cold boot
  ButtonAction btnAction = ButtonAction::NONE;
  if (buttonWake || digitalRead(BUTTON_WAKE_PIN) == LOW)
  {
    btnAction = evaluateButtonPress();
  }

  // Load saved Wi-Fi, Units & Timezone settings from NVS
  prefs.begin("thermo_cfg", true);
  String ssid = prefs.getString("ssid", "");
  String pass = prefs.getString("pass", "");
  String tz = prefs.getString("tz", DEFAULT_TZ_INFO);
  useFahrenheit = prefs.getBool("useF", false);
  prefs.end();

  // Launch Wi-Fi Setup AP if unconfigured OR on D9 Long Press (>= 2.5s)
  if (ssid.isEmpty() || btnAction == ButtonAction::LONG_PRESS)
  {
    Serial.println("Launching Wi-Fi, Units & Timezone setup portal...");
    runConfigPortal(); // Saves settings and reboots
  }

  // Short Press on D9 toggles Temperature <-> Humidity mode
  if (btnAction == ButtonAction::SHORT_PRESS)
  {
    showHumidity = !showHumidity;
    Serial.printf("Short press: switched display mode to %s\n",
                  showHumidity ? "Humidity (%)" : "Temperature");
  }
  else if (timerWake)
  {
    Serial.println("Wake cause: 5-minute timer");
  }
  else
  {
    Serial.println("Wake cause: Cold boot");
  }

  // Apply saved timezone to internal RTC immediately
  setenv("TZ", tz.c_str(), 1);
  tzset();

  // Sync NTP on cold boot, invalid clock, or every NTP_SYNC_INTERVAL_SEC
  time_t nowEpoch;
  time(&nowEpoch);
  if (!timeValid || nowEpoch < 1700000000 || (nowEpoch - lastNtpSyncEpoch) >= NTP_SYNC_INTERVAL_SEC)
  {
    if (syncTimeWithNTP(ssid, pass, tz))
    {
      time(&lastNtpSyncEpoch);
      timeValid = true;
    }
  }

  // Read SHT40 sensor
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN, I2C_FREQ);
  initSensor();

  float tempC = 0.0f;
  float humidity = 0.0f;
  if (readSensorData(tempC, humidity))
  {
    Serial.printf("Temp: %.2f°C (%.2f°F) | RH: %.2f%%\n",
                  tempC, tempC * 9.0f / 5.0f + 32.0f, humidity);

    // Push sample to history on timer wakes or initial boot (avoid double-pushing on short press)
    if (btnAction != ButtonAction::SHORT_PRESS || historyCount == 0)
    {
      pushHistorySample(tempC, humidity);
    }

    struct tm timeinfo;
    getLocalTime(&timeinfo, 100);
    const int batteryPercent = readBatteryPercent();

    SPI.begin(SPI_CLK_PIN, -1, SPI_DIN_PIN, SPI_CS_PIN);
    display.init(115200, true, 2, false);
    display.setRotation(DISPLAY_PORTRAIT ? 0 : 1);
    drawDashboard(tempC, humidity, batteryPercent, timeinfo);
    display.hibernate();
  }
  else
  {
    Serial.println("Sensor read failed; skipping display update.");
  }

  uint64_t sleepUs = calculateSleepMicroseconds();
  setupSleep(sleepUs);

  Serial.printf("Sleeping for %llu seconds...\n", sleepUs / 1000000ULL);
  delay(50);
  esp_deep_sleep_start();
}

void loop() {}

// ============================================================================
// Button Press Classifier (Short < 2.5s vs Long >= 2.5s)
// ============================================================================
ButtonAction evaluateButtonPress()
{
  const unsigned long pressStart = millis();
  delay(25); // Debounce
  if (digitalRead(BUTTON_WAKE_PIN) != LOW)
  {
    return ButtonAction::SHORT_PRESS;
  }

  while (digitalRead(BUTTON_WAKE_PIN) == LOW)
  {
    if (millis() - pressStart >= LONG_PRESS_MS)
    {
      return ButtonAction::LONG_PRESS;
    }
    delay(10);
  }
  return ButtonAction::SHORT_PRESS;
}

// ============================================================================
// Unit Conversion & Ring Buffer
// ============================================================================
float formatTempUnit(float tempC)
{
  return useFahrenheit ? (tempC * 9.0f / 5.0f + 32.0f) : tempC;
}

void pushHistorySample(float tempC, float humidity)
{
  tempHistoryC[historyHead] = tempC;
  humHistory[historyHead] = humidity;
  historyHead = (historyHead + 1) % TREND_SAMPLES;
  if (historyCount < TREND_SAMPLES)
  {
    historyCount++;
  }
}

float getHistoryValue(uint16_t chronologicalIndex)
{
  uint16_t idx = (historyCount < TREND_SAMPLES)
                     ? chronologicalIndex
                     : ((historyHead + chronologicalIndex) % TREND_SAMPLES);

  if (showHumidity)
  {
    return humHistory[idx];
  }
  return formatTempUnit(tempHistoryC[idx]);
}

// ============================================================================
// Wi-Fi NTP Sync & Captive Portal Setup AP
// ============================================================================
bool syncTimeWithNTP(const String &ssid, const String &pass, const String &tz)
{
  Serial.printf("Connecting to Wi-Fi '%s' for NTP sync...\n", ssid.c_str());
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid.c_str(), pass.c_str());

  unsigned long startAttempt = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startAttempt < 10000)
  {
    delay(100);
  }

  if (WiFi.status() != WL_CONNECTED)
  {
    Serial.println("Wi-Fi connection failed.");
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    return false;
  }

  configTzTime(tz.c_str(), "pool.ntp.org", "time.nist.gov");

  struct tm timeinfo;
  bool synced = false;
  for (int i = 0; i < 20; ++i)
  {
    if (getLocalTime(&timeinfo, 250) && timeinfo.tm_year >= (2024 - 1900))
    {
      synced = true;
      break;
    }
  }

  if (synced)
  {
    char buf[32];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S %Z", &timeinfo);
    Serial.printf("NTP Synced: %s\n", buf);
  }
  else
  {
    Serial.println("NTP sync timed out.");
  }

  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  return synced;
}

void showPortalScreen()
{
  SPI.begin(SPI_CLK_PIN, -1, SPI_DIN_PIN, SPI_CS_PIN);
  display.init(115200, true, 2, false);
  display.setRotation(DISPLAY_PORTRAIT ? 0 : 1);
  display.setFullWindow();
  display.firstPage();
  do
  {
    display.fillScreen(GxEPD_WHITE);
    display.setTextColor(GxEPD_BLACK);
    display.setFont(&FreeSansBold9pt7b);
    display.setCursor(16, 28);
    display.print("Wi-Fi, Units & TZ Setup");

    display.setFont(&FreeSans9pt7b);
    display.setCursor(16, 56);
    display.print("1. Join Wi-Fi AP:");
    display.setTextColor(GxEPD_RED);
    display.setCursor(28, 76);
    display.print("Thermometer-Setup");

    display.setTextColor(GxEPD_BLACK);
    display.setCursor(16, 102);
    display.print("2. Open http://192.168.4.1");
  } while (display.nextPage());
  display.hibernate();
}

void runConfigPortal()
{
  showPortalScreen();

  WiFi.mode(WIFI_AP);
  WiFi.softAP("Thermometer-Setup");
  delay(200);

  DNSServer dnsServer;
  dnsServer.start(53, "*", WiFi.softAPIP());

  WebServer server(80);

  auto handleRoot = [&]()
  {
    prefs.begin("thermo_cfg", true);
    String curSsid = prefs.getString("ssid", "");
    String curTz = prefs.getString("tz", DEFAULT_TZ_INFO);
    bool curUseF = prefs.getBool("useF", false);
    prefs.end();

    String html = R"rawliteral(
<!DOCTYPE html><html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Thermometer Setup</title>
<style>
body{font-family:sans-serif;max-width:400px;margin:24px auto;padding:0 16px;background:#f7f7f7}
.card{background:#fff;padding:20px;border-radius:8px;box-shadow:0 2px 6px rgba(0,0,0,.1)}
label{display:block;margin-top:12px;font-weight:bold;font-size:14px}
input,select{width:100%;padding:8px;margin-top:4px;box-sizing:border-box;border:1px solid #ccc;border-radius:4px}
button{margin-top:18px;width:100%;padding:10px;background:#c62828;color:#fff;border:none;border-radius:4px;font-size:16px}
</style></head><body><div class="card">
<h2>E-Paper Thermometer Setup</h2>
<form method="POST" action="/save">
<label>Wi-Fi SSID</label>
<input name="ssid" required value=")rawliteral" +
                  curSsid + R"rawliteral(">
<label>Wi-Fi Password (leave blank to keep existing)</label>
<input name="pass" type="password">
<label>Temperature Units</label>
<select name="unit">
<option value="C")rawliteral" +
                  String(!curUseF ? " selected" : "") + R"rawliteral(>Celsius (°C)</option>
<option value="F")rawliteral" +
                  String(curUseF ? " selected" : "") + R"rawliteral(>Fahrenheit (°F)</option>
</select>
<label>Timezone Preset</label>
<select id="tzPreset" onchange="document.getElementById('tz').value=this.value">
<option value="PST8PDT,M3.2.0,M11.1.0">US Pacific (Los Angeles / Gilroy)</option>
<option value="MST7MDT,M3.2.0,M11.1.0">US Mountain (Denver)</option>
<option value="CST6CDT,M3.2.0,M11.1.0">US Central (Chicago)</option>
<option value="EST5EDT,M3.2.0,M11.1.0">US Eastern (New York)</option>
<option value="AEST-10AEDT,M10.1.0,M4.1.0/3">Australia Eastern (Melbourne)</option>
<option value="GMT0BST,M3.5.0/1,M10.5.0">UK (London)</option>
<option value="CET-1CEST,M3.5.0,M10.5.0/3">Central Europe (Paris / Berlin)</option>
<option value="UTC0">UTC</option>
</select>
<label>POSIX Timezone String</label>
<input id="tz" name="tz" required value=")rawliteral" +
                  curTz + R"rawliteral(">
<button type="submit">Save & Sync</button>
</form></div></body></html>)rawliteral";
    server.send(200, "text/html; charset=utf-8", html);
  };

  server.on("/", HTTP_GET, handleRoot);
  server.onNotFound(handleRoot);

  server.on("/save", HTTP_POST, [&]()
            {
    String newSsid = server.arg("ssid");
    String newPass = server.arg("pass");
    String newUnit = server.arg("unit");
    String newTz   = server.arg("tz");
    newSsid.trim();
    newTz.trim();

    prefs.begin("thermo_cfg", false);
    prefs.putString("ssid", newSsid);
    if (newPass.length() > 0)
    {
      prefs.putString("pass", newPass);
    }
    prefs.putBool("useF", newUnit == "F");
    prefs.putString("tz", newTz.length() > 0 ? newTz : DEFAULT_TZ_INFO);
    prefs.end();

    server.send(200, "text/html", "<html><body><h2>Saved!</h2><p>Rebooting and syncing time...</p></body></html>");
    delay(1200);
    ESP.restart(); });

  server.begin();
  while (true)
  {
    dnsServer.processNextRequest();
    server.handleClient();
    delay(5);
  }
}

// ============================================================================
// Landscape Dashboard Renderer (296 x 128)
// ============================================================================
// ============================================================================
// Dashboard Renderer (Supports Landscape 296x128 & Portrait 128x296)
// ============================================================================
void drawDashboard(float tempC, float humidity, int batteryPercent, const struct tm &timeinfo)
{
  const float currentVal = showHumidity ? humidity : formatTempUnit(tempC);
  const char unitLetter = showHumidity ? '%' : (useFahrenheit ? 'F' : 'C');

  // Compute 6-hour min/max in active mode (Temp in °C/°F or Humidity in %)
  float minVal = currentVal;
  float maxVal = currentVal;
  for (uint16_t i = 0; i < historyCount; ++i)
  {
    float v = getHistoryValue(i);
    if (v < minVal)
      minVal = v;
    if (v > maxVal)
      maxVal = v;
  }

  // Delta over the past 1 hour (12 samples) or oldest available sample
  uint16_t lookback = (historyCount > 12) ? 12 : (historyCount > 0 ? historyCount - 1 : 0);
  float pastVal = (historyCount > 0) ? getHistoryValue(historyCount - 1 - lookback) : currentVal;
  float deltaVal = currentVal - pastVal;

  // Integer Y-axis bounds with at least a 2-unit span
  int yAxisMin = (int)floorf(minVal);
  int yAxisMax = (int)ceilf(maxVal);
  if (yAxisMax - yAxisMin < 2)
  {
    yAxisMax = yAxisMin + 2;
  }

  // Format date & time strings
  char dateBuf[24];
  char timeBuf[8];
  if (timeValid)
  {
    strftime(dateBuf, sizeof(dateBuf), "%A, %b %d", &timeinfo);
    for (char *p = dateBuf; *p; ++p)
      *p = toupper(*p);
    strftime(timeBuf, sizeof(timeBuf), "%H:%M", &timeinfo);
  }
  else
  {
    snprintf(dateBuf, sizeof(dateBuf), "NO TIME SYNC");
    snprintf(timeBuf, sizeof(timeBuf), "--:--");
  }

  // Common formatted strings
  char batBuf[8];
  if (batteryPercent < 0)
    snprintf(batBuf, sizeof(batBuf), "--%%");
  else
    snprintf(batBuf, sizeof(batBuf), "%d%%", batteryPercent);

  char valBuf[16];
  if (currentVal >= 100.0f)
    snprintf(valBuf, sizeof(valBuf), "%.0f", currentVal);
  else
    snprintf(valBuf, sizeof(valBuf), "%.1f", currentVal);

  char subBuf[20];
  if (showHumidity)
    snprintf(subBuf, sizeof(subBuf), "TEMP %.1f%c", formatTempUnit(tempC), useFahrenheit ? 'F' : 'C');
  else
    snprintf(subBuf, sizeof(subBuf), "RH %.0f%%", humidity);

  char axisMaxBuf[10], axisMinBuf[10];
  snprintf(axisMaxBuf, sizeof(axisMaxBuf), "%d%c", yAxisMax, unitLetter);
  snprintf(axisMinBuf, sizeof(axisMinBuf), "%d%c", yAxisMin, unitLetter);

  char footerBuf[32];
  snprintf(footerBuf, sizeof(footerBuf), "Lo %.1f / Hi %.1f", minVal, maxVal);

  char deltaBuf[12];
  snprintf(deltaBuf, sizeof(deltaBuf), "%+.1f", deltaVal);

  display.setFullWindow();
  display.firstPage();
  do
  {
    display.fillScreen(GxEPD_WHITE);
    display.setTextColor(GxEPD_BLACK);
    int16_t x1, y1;
    uint16_t w, h;

#if DISPLAY_PORTRAIT
    // ========================================================================
    // PORTRAIT MODE (128 x 296): Panel 1 Top (y: 0..138), Panel 2 Bottom (y: 148..295)
    // ========================================================================
    const int16_t paneW = 128;

    // --- TOP PANEL ---
    display.setFont();
    display.setTextSize(1);
    display.getTextBounds(dateBuf, 0, 14, &x1, &y1, &w, &h);
    display.setCursor(max(2, (paneW - (int)w) / 2), 12);
    display.print(dateBuf);

    display.setFont(&FreeSansBold18pt7b);
    display.getTextBounds(timeBuf, 0, 60, &x1, &y1, &w, &h);
    display.setCursor(max(2, (paneW - (int)w) / 2), 58);
    display.print(timeBuf);

    // Top-panel internal divider
    display.drawFastHLine(6, 72, 116, GxEPD_BLACK);

    // Battery Icon + Percentage
    drawBatteryIcon(8, 82, batteryPercent);
    display.setFont(&FreeSansBold9pt7b);
    display.setCursor(4, 126);
    display.print(batBuf);

    // Current Value + Unit + Trend Arrow (with guaranteed clearance)
    display.setFont(&FreeSansBold18pt7b);
    display.setCursor(32, 110);
    display.print(valBuf);

    int16_t afterValX = display.getCursorX();
    if (!showHumidity)
    {
      display.drawCircle(afterValX + 3, 88, 2, GxEPD_BLACK);
      display.setFont(&FreeSansBold9pt7b);
      display.setCursor(afterValX + 7, 98);
      display.print(unitLetter);
    }
    else
    {
      display.setFont(&FreeSansBold9pt7b);
      display.setCursor(afterValX + 3, 98);
      display.print("%");
    }

    drawTrendArrow(afterValX + 6, 103, deltaVal);

    // Secondary metric sub-label
    display.setFont();
    display.setTextSize(1);
    display.setCursor(54, 120);
    display.print(subBuf);

    // Panel 1 / Panel 2 Separator
    display.drawFastHLine(4, 140, 120, GxEPD_BLACK);

    // --- BOTTOM PANEL (6h TREND) ---
    const int16_t plotX0 = 6;
    const int16_t plotY0 = 166;
    const int16_t plotW = 92;
    const int16_t plotH = 100;
    const int16_t plotX1 = plotX0 + plotW;
    const int16_t plotY1 = plotY0 + plotH;

    display.setFont();
    display.setTextSize(1);
    display.setCursor(plotX0, 150);
    display.print(showHumidity ? "6h RH TREND" : "6h TREND");

#else
    // ========================================================================
    // LANDSCAPE MODE (296 x 128): Panel 1 Left (x: 0..136), Panel 2 Right (x: 146..295)
    // ========================================================================
    display.setFont();
    display.setTextSize(1);
    display.getTextBounds(dateBuf, 0, 10, &x1, &y1, &w, &h);
    display.setCursor(max(4, (134 - (int)w) / 2), 8);
    display.print(dateBuf);

    display.setFont(&FreeSansBold18pt7b);
    display.getTextBounds(timeBuf, 0, 56, &x1, &y1, &w, &h);
    display.setCursor(max(4, (134 - (int)w) / 2), 54);
    display.print(timeBuf);

    display.drawFastHLine(8, 66, 120, GxEPD_BLACK);

    drawBatteryIcon(10, 74, batteryPercent);
    display.setFont(&FreeSansBold9pt7b);
    display.setCursor(4, 118);
    display.print(batBuf);

    display.setFont(&FreeSansBold18pt7b);
    display.setCursor(36, 102);
    display.print(valBuf);

    int16_t afterValX = display.getCursorX();
    if (!showHumidity)
    {
      display.drawCircle(afterValX + 3, 80, 2, GxEPD_BLACK);
      display.setFont(&FreeSansBold9pt7b);
      display.setCursor(afterValX + 7, 90);
      display.print(unitLetter);
    }
    else
    {
      display.setFont(&FreeSansBold9pt7b);
      display.setCursor(afterValX + 3, 90);
      display.print("%");
    }

    int16_t afterUnitX = display.getCursorX();
    drawTrendArrow(max((int16_t)125, (int16_t)(afterUnitX + 5)), 82, deltaVal);

    display.setFont();
    display.setTextSize(1);
    display.setCursor(54, 112);
    display.print(subBuf);

    const int16_t plotX0 = 146;
    const int16_t plotY0 = 22;
    const int16_t plotW = 112;
    const int16_t plotH = 84;
    const int16_t plotX1 = plotX0 + plotW;
    const int16_t plotY1 = plotY0 + plotH;

    display.setFont();
    display.setTextSize(1);
    display.setCursor(plotX0, 8);
    display.print(showHumidity ? "6h RH TREND" : "6h TREND");
#endif

    // ========================================================================
    // SHARED CHART RENDERER (Uses plotX0, plotY0, plotW, plotH)
    // ========================================================================
    display.drawFastVLine(plotX0, plotY0, plotH + 1, GxEPD_BLACK);
    display.drawFastHLine(plotX0, plotY1, plotW + 1, GxEPD_BLACK);

    // 3x3 Dashed Grid Lines
    for (int i = 1; i <= 3; ++i)
    {
      int16_t gx = plotX0 + (plotW * i) / 3;
      drawDashedLine(gx, plotY0, gx, plotY1, GxEPD_BLACK);
    }
    for (int i = 0; i < 3; ++i)
    {
      int16_t gy = plotY0 + (plotH * i) / 3;
      drawDashedLine(plotX0, gy, plotX1, gy, GxEPD_BLACK);
    }

    // Y-Axis Max & Min Labels on Right
    display.setCursor(plotX1 + 4, plotY0 - 3);
    display.print(axisMaxBuf);
    display.setCursor(plotX1 + 4, plotY1 - 6);
    display.print(axisMinBuf);

    // Plot Trend Polyline in GxEPD_RED
    if (historyCount >= 2)
    {
      int16_t prevX = 0, prevY = 0;
      for (uint16_t i = 0; i < historyCount; ++i)
      {
        float v = getHistoryValue(i);
        float normY = (v - (float)yAxisMin) / (float)(yAxisMax - yAxisMin);
        normY = constrain(normY, 0.0f, 1.0f);

        int16_t px = plotX0 + (int16_t)((float)i / (float)(TREND_SAMPLES - 1) * plotW + 0.5f);
        int16_t py = plotY1 - (int16_t)(normY * plotH + 0.5f);

        if (i > 0)
        {
          drawThickRedLine(prevX, prevY, px, py);
        }
        prevX = px;
        prevY = py;
      }
      display.fillCircle(prevX, prevY, 3, GxEPD_RED);
    }
    else if (historyCount == 1)
    {
      float v = getHistoryValue(0);
      float normY = constrain((v - (float)yAxisMin) / (float)(yAxisMax - yAxisMin), 0.0f, 1.0f);
      int16_t py = plotY1 - (int16_t)(normY * plotH + 0.5f);
      display.fillCircle(plotX0, py, 3, GxEPD_RED);
    }

    // Bottom Footer: Low / High & Delta
// Bottom Footer: Low / High on line 1, Red Trend Delta on line 2
#if DISPLAY_PORTRAIT
    display.setCursor(plotX0, 273);
    display.print(footerBuf);

    display.setTextColor(GxEPD_RED);
    char trendFooterBuf[20];
    snprintf(trendFooterBuf, sizeof(trendFooterBuf), "1h Trend: %+.1f%c", deltaVal, unitLetter);
    display.setCursor(plotX0, 285);
    display.print(trendFooterBuf);
#else
    display.setCursor(plotX0, 114);
    display.print(footerBuf);

    display.setTextColor(GxEPD_RED);
    display.setCursor(258, 114);
    display.print(deltaBuf);
#endif
    display.setTextColor(GxEPD_BLACK);

  } while (display.nextPage());
}

// ============================================================================
// Graphics Helpers
// ============================================================================
void drawBatteryIcon(int16_t x, int16_t y, int percent)
{
  display.fillRect(x + 4, y, 6, 3, GxEPD_BLACK);
  display.drawRect(x, y + 3, 14, 24, GxEPD_BLACK);
  display.drawRect(x + 1, y + 4, 12, 22, GxEPD_BLACK);

  if (percent > 0)
  {
    int fillH = (constrain(percent, 0, 100) * 18) / 100;
    uint16_t fillColor = (percent <= 20) ? GxEPD_RED : GxEPD_BLACK;
    display.fillRect(x + 3, y + 24 - fillH, 8, fillH, fillColor);
  }
}

void drawTrendArrow(int16_t x, int16_t y, float delta)
{
  const float threshold = showHumidity ? 1.0f : (useFahrenheit ? 0.4f : 0.2f);
  if (delta >= threshold)
  {
    display.drawLine(x, y + 8, x + 8, y, GxEPD_BLACK);
    display.drawLine(x + 1, y + 8, x + 9, y, GxEPD_BLACK);
    display.drawFastHLine(x + 3, y, 6, GxEPD_BLACK);
    display.drawFastVLine(x + 8, y, 6, GxEPD_BLACK);
  }
  else if (delta <= -threshold)
  {
    display.drawLine(x, y, x + 8, y + 8, GxEPD_BLACK);
    display.drawLine(x + 1, y, x + 9, y + 8, GxEPD_BLACK);
    display.drawFastHLine(x + 3, y + 8, 6, GxEPD_BLACK);
    display.drawFastVLine(x + 8, y + 3, 6, GxEPD_BLACK);
  }
  else
  {
    display.drawFastHLine(x, y + 4, 9, GxEPD_BLACK);
    display.drawFastHLine(x, y + 5, 9, GxEPD_BLACK);
    display.drawLine(x + 5, y + 1, x + 9, y + 4, GxEPD_BLACK);
    display.drawLine(x + 5, y + 8, x + 9, y + 5, GxEPD_BLACK);
  }
}

void drawDashedLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color)
{
  if (x0 == x1)
  {
    for (int16_t y = y0; y <= y1; y += 4)
    {
      display.drawPixel(x0, y, color);
      if (y + 1 <= y1)
        display.drawPixel(x0, y + 1, color);
    }
  }
  else
  {
    for (int16_t x = x0; x <= x1; x += 4)
    {
      display.drawPixel(x, y0, color);
      if (x + 1 <= x1)
        display.drawPixel(x + 1, y0, color);
    }
  }
}

void drawThickRedLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1)
{
  display.drawLine(x0, y0, x1, y1, GxEPD_RED);
  display.drawLine(x0, y0 + 1, x1, y1 + 1, GxEPD_RED);
  display.drawLine(x0 + 1, y0, x1 + 1, y1, GxEPD_RED);
}

// ============================================================================
// Sensor, Battery & Boundary-Aligned Deep Sleep
// ============================================================================
void initSensor()
{
  if (!sht4.begin())
  {
    Serial.println("ERROR: Could not find SHT40 sensor!");
    sensorOk = false;
    return;
  }
  sensorOk = true;
}

bool readSensorData(float &tempC, float &humidity)
{
  if (!sensorOk || !sht4.read())
    return false;
  tempC = sht4.getTemperature();
  humidity = sht4.getHumidity();
  return true;
}

uint8_t lipoVoltsToPercent(float volts)
{
  constexpr uint8_t numPoints = 16;
  constexpr float voltsTable[numPoints] = {3.20f, 3.35f, 3.45f, 3.54f, 3.66f, 3.72f, 3.73f, 3.75f,
                                           3.78f, 3.80f, 3.84f, 3.86f, 3.89f, 3.92f, 3.98f, 4.05f};
  constexpr float percentTable[numPoints] = {0.0f, 1.8f, 3.3f, 5.0f, 10.0f, 20.0f, 25.0f, 30.0f,
                                             40.0f, 50.0f, 60.0f, 70.0f, 75.0f, 80.0f, 90.0f, 100.0f};
  if (volts <= voltsTable[0])
    return 0;
  if (volts >= voltsTable[numPoints - 1])
    return 100;
  for (uint8_t i = 0; i < numPoints - 1; ++i)
  {
    if (volts <= voltsTable[i + 1])
    {
      float fraction = (volts - voltsTable[i]) / (voltsTable[i + 1] - voltsTable[i]);
      return static_cast<uint8_t>(percentTable[i] + fraction * (percentTable[i + 1] - percentTable[i]) + 0.5f);
    }
  }
  return 100;
}

int readBatteryPercent()
{
  analogReadResolution(12);
  analogSetPinAttenuation(BATTERY_ADC_PIN, ADC_11db);
  (void)analogReadMilliVolts(BATTERY_ADC_PIN);
  uint32_t totalMillivolts = 0;
  for (uint8_t i = 0; i < 8; ++i)
  {
    const int32_t sample = analogReadMilliVolts(BATTERY_ADC_PIN);
    if (sample <= 0)
      return -1;
    totalMillivolts += sample;
    delayMicroseconds(200);
  }
  const float batteryVolts = (totalMillivolts / 8.0f) * 2.0f / 1000.0f;
  return lipoVoltsToPercent(batteryVolts);
}

uint64_t calculateSleepMicroseconds()
{
  struct tm timeinfo;
  if (timeValid && getLocalTime(&timeinfo, 50))
  {
    uint32_t secIntoWindow = (timeinfo.tm_min % 5) * 60 + timeinfo.tm_sec;
    uint32_t sleepSec = WAKE_INTERVAL_SEC - secIntoWindow;
    if (sleepSec < 15)
    {
      sleepSec += WAKE_INTERVAL_SEC;
    }
    return (uint64_t)sleepSec * 1000000ULL;
  }
  return (uint64_t)WAKE_INTERVAL_SEC * 1000000ULL;
}

void setupSleep(uint64_t sleepUs)
{
  rtc_gpio_init(BUTTON_WAKE_PIN);
  rtc_gpio_set_direction(BUTTON_WAKE_PIN, RTC_GPIO_MODE_INPUT_ONLY);
  rtc_gpio_pullup_en(BUTTON_WAKE_PIN);
  rtc_gpio_pulldown_dis(BUTTON_WAKE_PIN);

  esp_sleep_enable_ext0_wakeup(BUTTON_WAKE_PIN, 0);
  esp_sleep_enable_timer_wakeup(sleepUs);
}