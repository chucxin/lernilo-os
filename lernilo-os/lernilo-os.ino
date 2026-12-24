// "Lernilo OS" for M5Stack PaperS3: a small phone-like system for e-ink. The UI is in six languages (lang.h).
//
// The firmware is the OS: home screen, top bar (clock, WiFi, battery), WiFi screens,
// power menu, settings, sleep, wireless updates, web server and a Lua runtime.
// Apps are Lua scripts on the SD card in /apoj/<id>/ (sources: ../apps).
// How to write one: ../APP-GUIDE.md. Installing: ../app.sh install <name>, or the web page.
//
//   lernilo-os.ino     system screens, clock, WiFi, power, web server, setup/loop (this file)
//   fonts.h            fonts and text drawing (the big fonts are in their own flash area)
//   textdoc.h          splits long texts (books) into pages
//   luaapi.h           functions for apps in C++      prelude.h  the ones written in Lua
//   apps.h             app list, home screen, running apps, installing, app web pages
//   ospage.h           web page at http://lernilo.local/
//
// The clock is set over the internet and kept in the built-in RTC. After a few minutes
// without use (see the settings) the device draws a sleep screen and turns off; the e-ink keeps
// the picture. On USB power it stays awake (optional) or sleeps until the screen is touched.
//
// Wireless updates: ../ota.sh, or POST the firmware .bin to /api/update?key=<key> (multipart
// field "firmware"); the key is shown in the settings.
//
// Board: M5PaperS3 (m5stack:esp32:m5stack_papers3), libraries: M5Unified, M5GFX.

#include <M5Unified.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Update.h>
#include "driver/usb_serial_jtag.h"
#include <SD.h>
#include <SPI.h>
#include <esp_sntp.h>
#include <time.h>
#include <sys/time.h>
#include <vector>
#include <set>
#include <algorithm>
#include "lang.h"
#include "fonts.h"
#include "ospage.h"

SET_LOOP_TASK_STACK_SIZE(32 * 1024);  // Lua and HTTPS need more than the usual 8 KB

const char* FW_VERSION = __DATE__ " " __TIME__;  // shown in the settings, to check updates

// Settings, kept in flash.
int sleepMin = 5;      // minutes without use before sleeping, 0 = never
bool usbAwake = true;  // don't sleep while on USB power
String sleepApp;       // app whose sleep.lua draws the sleep screen
String otaKey;         // key needed for updates and for installing apps

enum Screen { SCR_HOME, SCR_APP, SCR_ERROR, SCR_SETTINGS, SCR_LANG, SCR_WIFI_LIST, SCR_WIFI_PASS, SCR_POWER };
Screen screen = SCR_HOME;

Preferences prefs;
WebServer server(80);
bool sdOk = false;
uint32_t lastActivity = 0;
extern volatile uint32_t loopBeat;
extern volatile bool sleepingNow;
void startWatchdog();
String savedSsid, savedPass;  // WiFi network to reconnect to
volatile bool mdnsPending = false;  // set when WiFi gets an IP

int W, H;
const int HEADER_H = 70;   // black top bar: IP, clock, WiFi, battery

// In apps.h:
void showAppScreen();
void showHome();
void drawHome();
void drawErrorScreen();
void showSettings();
void nameApps();
void saveResume();
void drawSleepScreen(const char* footer);
void drawSleepFooter(const char* text);
String jsonEscape(const String& s);
extern bool appFullscreen;

// ---------- small helpers ----------
bool inRect(int px, int py, int x, int y, int w, int h) {
  return px >= x && px < x + w && py >= y && py < y + h;
}

void setUiFont(float size) {
  M5.Display.setFont(FONT_UI);
  M5.Display.setTextSize(size);
}

// Shorten a UTF-8 string with "..." so it fits maxW with the current font.
String fitText(String s, int maxW) {
  auto& d = M5.Display;
  if (d.textWidth(s.c_str()) <= maxW) return s;
  while (s.length() > 0) {
    int n = s.length() - 1;
    while (n > 0 && ((uint8_t)s[n] & 0xC0) == 0x80) n--;  // don't split a UTF-8 char
    s.remove(n);
    if (d.textWidth((s + "...").c_str()) <= maxW) break;
  }
  return s + "...";
}

// ---------- clock ----------
String tzSetting;            // POSIX TZ string from the web page, "" = not set (UTC)
volatile bool ntpSynced = false;

bool timeValid() { return time(nullptr) > 1700000000; }

void applyTz() {
  setenv("TZ", tzSetting.length() ? tzSetting.c_str() : "UTC0", 1);
  tzset();
}

// Days since 1970-01-01 for a civil date (Howard Hinnant's algorithm).
int daysFromCivil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int)doe - 719468;
}

// Inverse of daysFromCivil.
void civilFromDays(int z, int& y, unsigned& m, unsigned& d) {
  z += 719468;
  const int era = (z >= 0 ? z : z - 146096) / 146097;
  const unsigned doe = (unsigned)(z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  y = (int)yoe + era * 400;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  d = doy - (153 * mp + 2) / 5 + 1;
  m = mp < 10 ? mp + 3 : mp - 9;
  y += (m <= 2);
}

String dayToDate(int day) {
  if (day < 0) return String();
  int y;
  unsigned m, d;
  civilFromDays(day, y, m, d);
  char buf[12];
  snprintf(buf, sizeof(buf), "%04d-%02u-%02u", y, m, d);
  return buf;
}

int dateToDay(const String& s) {
  if (s.length() < 10) return -1;
  int y = s.substring(0, 4).toInt(), m = s.substring(5, 7).toInt(), d = s.substring(8, 10).toInt();
  if (y < 2000 || m < 1 || m > 12 || d < 1 || d > 31) return -1;
  return daysFromCivil(y, m, d);
}

// Local day number, or -1 when the clock isn't set.
int todayNum() {
  if (!timeValid()) return -1;
  time_t now = time(nullptr);
  struct tm lt;
  localtime_r(&now, &lt);
  return daysFromCivil(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday);
}

String clockText() {
  if (!timeValid()) return String();
  time_t now = time(nullptr);
  struct tm lt;
  localtime_r(&now, &lt);
  char buf[8];
  snprintf(buf, sizeof(buf), "%02d:%02d", lt.tm_hour, lt.tm_min);
  return buf;
}

// The RTC keeps UTC. Restore the system clock from it at boot.
void loadTimeFromRtc() {
  if (!M5.Rtc.isEnabled()) return;
  m5::rtc_datetime_t dt;
  if (!M5.Rtc.getDateTime(&dt) || dt.date.year < 2024) return;
  struct tm t = {};
  t.tm_year = dt.date.year - 1900;
  t.tm_mon = dt.date.month - 1;
  t.tm_mday = dt.date.date;
  t.tm_hour = dt.time.hours;
  t.tm_min = dt.time.minutes;
  t.tm_sec = dt.time.seconds;
  setenv("TZ", "UTC0", 1);
  tzset();
  struct timeval tv = {mktime(&t), 0};
  settimeofday(&tv, nullptr);
}

void saveTimeToRtc() {
  if (!M5.Rtc.isEnabled() || !timeValid()) return;
  time_t now = time(nullptr);
  struct tm g;
  gmtime_r(&now, &g);
  M5.Rtc.setDateTime(&g);
}

void onNtpSync(struct timeval*) { ntpSynced = true; }

void loadTz() {
  prefs.begin("ui", true);
  tzSetting = prefs.getString("tz", "");
  prefs.end();
}

void saveTz(const String& tz) {
  tzSetting = tz;
  prefs.begin("ui", false);
  prefs.putString("tz", tz);
  prefs.end();
  applyTz();
}

// ---------- settings ----------
void loadUi() {
  prefs.begin("ui", false);
  sleepMin = prefs.getInt("sleep", 5);
  usbAwake = prefs.getBool("usbawake", true);
  sleepApp = prefs.getString("sleepapp", "");
  otaKey = prefs.getString("otakey", "");
  uiLang = langIndex(prefs.getString("lang", ""));
  if (uiLang < 0) uiLang = LANG_DEFAULT;
  if (otaKey.length() != 6) {  // first start: make a random 6-digit key for updates
    char buf[8];
    snprintf(buf, sizeof(buf), "%06lu", (unsigned long)(esp_random() % 1000000));
    otaKey = buf;
    prefs.putString("otakey", otaKey);
  }
  prefs.end();
}

void saveSettings() {
  prefs.begin("ui", false);
  prefs.putInt("sleep", sleepMin);
  prefs.putBool("usbawake", usbAwake);
  prefs.putString("sleepapp", sleepApp);
  prefs.putString("lang", LANGS[uiLang].code);
  prefs.end();
}

// ---------- drawing helpers ----------
void beginScreen(bool quality) {
  M5.Display.setEpdMode(quality ? epd_mode_t::epd_quality : epd_mode_t::epd_fast);
  M5.Display.startWrite();
}

// Draws one line with the current datum and colour, smaller if it is too long for maxW.
void drawFit(const String& s, int x, int y, float size, int maxW) {
  auto& d = M5.Display;
  setUiFont(size);
  while (size > 1 && d.textWidth(s.c_str()) > maxW) setUiFont(size = max(1.0f, size - 0.25f));
  d.drawString(fitText(s, maxW).c_str(), x, y);
}

void drawButton(int x, int y, int w, int h, const char* label, bool filled, float size = 2) {
  auto& d = M5.Display;
  int r = h / 6;
  if (filled) {
    d.fillRoundRect(x, y, w, h, r, TFT_BLACK);
    d.setTextColor(TFT_WHITE, TFT_BLACK);
  } else {
    d.fillRoundRect(x, y, w, h, r, TFT_WHITE);
    d.drawRoundRect(x, y, w, h, r, TFT_BLACK);
    d.drawRoundRect(x + 1, y + 1, w - 2, h - 2, r - 1, TFT_BLACK);
    d.setTextColor(TFT_BLACK, TFT_WHITE);
  }
  d.setTextDatum(middle_center);
  drawFit(label, x + w / 2, y + h / 2, size, w - 16);
}

// Title row used by menu / stats / WiFi screens: title on the left, buttons on the right.
const int TITLE_H = 90;
const int TBTN_H = 56;
int tbtnY() { return HEADER_H + (TITLE_H - TBTN_H) / 2; }

void drawTitle(const char* title) {
  auto& d = M5.Display;
  d.setTextColor(TFT_BLACK, TFT_WHITE);
  d.setFont(FONT_UI);
  d.setTextSize(1.5);
  d.setTextDatum(middle_left);
  d.drawString(title, 20, HEADER_H + TITLE_H / 2);
  d.fillRect(0, HEADER_H + TITLE_H - 2, W, 2, TFT_BLACK);
}

void drawLabel(const char* text, int y) {
  auto& d = M5.Display;
  d.setFont(FONT_UI);
  d.setTextSize(1);
  d.setTextColor(TFT_DARKGREY, TFT_WHITE);
  d.setTextDatum(middle_left);
  d.drawString(text, 20, y);
}

// ---------- top bar: IP, clock, WiFi, battery ----------
int batLevel = -1;
bool batCharging = false;
int wifiBars = 0;   // 0 = not connected, 1..3
String shownIp;     // IP address shown in the settings ("" when offline)
String shownClock;  // "HH:MM" shown in the top bar ("" when the time is unknown)
uint32_t lastStatusCheck = 0;

// WiFi icon position (centre x, dot y) and its tap area
int wifiCx() { return W - 20 - 61 - 45; }
const int WIFI_DOT_Y = 52;
bool hitWifiIcon(int x, int y) { return y < HEADER_H && x > wifiCx() - 55 && x < wifiCx() + 40; }
// Battery icon tap area: opens the power menu.
bool hitBatteryIcon(int x, int y) { return y < HEADER_H && x > wifiCx() + 40; }

// Home icon at the left end of the top bar, on screens that belong to an app.
bool hasHomeIcon() {
  return screen == SCR_APP || screen == SCR_ERROR || screen == SCR_SETTINGS || screen == SCR_LANG;
}
bool hitHomeIcon(int x, int y) { return y < HEADER_H && x < 66; }

void drawHomeIcon(int cx, int cy) {
  auto& d = M5.Display;
  d.fillTriangle(cx, cy - 17, cx - 19, cy + 1, cx + 19, cy + 1, TFT_WHITE);
  d.fillRect(cx - 13, cy + 1, 27, 15, TFT_WHITE);
  d.fillRect(cx - 4, cy + 5, 9, 11, TFT_BLACK);
}

void readBattery(int& level, bool& charging) {
  level = constrain((int)M5.Power.getBatteryLevel(), 0, 100);
  charging = M5.Power.isCharging() == m5::Power_Class::is_charging;
}

int readWifiBars() {
  if (WiFi.status() != WL_CONNECTED) return 0;
  int rssi = WiFi.RSSI();
  if (rssi >= -60) return 3;
  if (rssi >= -72) return 2;
  return 1;
}

String readIp() {
  return WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : String();
}

// Lightning bolt made of two overlapping triangles, centred on (cx, cy).
void drawBolt(int cx, int cy, float s, uint16_t color) {
  auto& d = M5.Display;
  d.fillTriangle(cx + 4 * s, cy - 11 * s, cx - 6 * s, cy + 2 * s, cx + 1 * s, cy + 2 * s, color);
  d.fillTriangle(cx - 4 * s, cy + 11 * s, cx + 6 * s, cy - 2 * s, cx - 1 * s, cy - 2 * s, color);
}

// Battery icon in white on the black header; right edge at x, vertically centred on cy.
void drawBattery(int x, int cy, int level, bool charging) {
  auto& d = M5.Display;
  const int bw = 56, bh = 28, tipW = 5, tipH = 12, pad = 4;
  int bx = x - tipW - bw;
  int by = cy - bh / 2;

  d.fillRect(bx - 2, by - 2, bw + tipW + 4, bh + 4, TFT_BLACK);  // clear
  d.drawRect(bx, by, bw, bh, TFT_WHITE);
  d.drawRect(bx + 1, by + 1, bw - 2, bh - 2, TFT_WHITE);
  d.fillRect(bx + bw, cy - tipH / 2, tipW, tipH, TFT_WHITE);

  int innerW = bw - 2 * pad;
  int fillW = (innerW * level + 50) / 100;
  if (level > 0 && fillW < 2) fillW = 2;
  d.fillRect(bx + pad, by + pad, fillW, bh - 2 * pad, TFT_WHITE);

  if (charging) {
    // White halo first so the black bolt reads on both the filled and the empty part.
    int bcx = bx + bw / 2, bcy = cy;
    drawBolt(bcx, bcy, 1.35f, TFT_WHITE);
    drawBolt(bcx, bcy, 1.0f, TFT_BLACK);
  }
}

// WiFi fan: dot + 3 arcs. Lit arcs = signal strength; grey with a slash when offline.
void drawWifiIcon(int cx, int dotY, int bars) {
  auto& d = M5.Display;
  d.fillRect(cx - 30, dotY - 40, 60, 48, TFT_BLACK);  // clear
  const int r0[3] = {11, 20, 29};
  const int r1[3] = {16, 25, 34};
  bool on = bars > 0;
  for (int i = 0; i < 3; i++) {
    uint16_t c = (on && i < bars) ? TFT_WHITE : TFT_DARKGREY;
    d.fillArc(cx, dotY, r0[i], r1[i], 225, 315, c);
  }
  d.fillCircle(cx, dotY, 5, on ? TFT_WHITE : TFT_DARKGREY);
  if (!on) {
    d.drawWideLine(cx - 22, dotY - 34, cx + 22, dotY + 4, 3, TFT_BLACK);
    d.drawWideLine(cx - 22, dotY - 34, cx + 22, dotY + 4, 2, TFT_WHITE);
  }
}

void drawHeader() {
  auto& d = M5.Display;
  readBattery(batLevel, batCharging);
  wifiBars = readWifiBars();
  shownIp = readIp();
  shownClock = clockText();
  d.fillRect(0, 0, W, HEADER_H, TFT_BLACK);
  d.setFont(FONT_UI);
  d.setTextColor(TFT_WHITE, TFT_BLACK);
  if (hasHomeIcon()) drawHomeIcon(36, HEADER_H / 2);
  if (shownClock.length()) {
    d.setTextSize(1.5);
    d.setTextDatum(middle_center);
    d.drawString(shownClock.c_str(), W / 2, HEADER_H / 2);
  }
  drawWifiIcon(wifiCx(), WIFI_DOT_Y, wifiBars);
  drawBattery(W - 20, HEADER_H / 2, batLevel, batCharging);
}

// Redraw only the top bar when battery, WiFi or clock has changed.
void updateStatusIfChanged() {
  if (screen == SCR_APP && appFullscreen) return;  // the app hides the bar
  if (millis() - lastStatusCheck < 2000) return;
  lastStatusCheck = millis();
  int level;
  bool charging;
  readBattery(level, charging);
  if (charging == batCharging && abs(level - batLevel) < 2 && readWifiBars() == wifiBars &&
      readIp() == shownIp && clockText() == shownClock) return;

  beginScreen(false);
  drawHeader();
  M5.Display.endWrite();
}

const int CLOSE_W = 120;
int closeX() { return W - 20 - CLOSE_W; }

#include "luaapi.h"
#include "apps.h"

// ---------- settings screen ----------
const int SLEEP_OPTS[5] = {2, 5, 10, 30, 0};
const int SET_ROW_Y = HEADER_H + TITLE_H + 20, SET_ROW_H = 112, SET_BTN_H = 60;

int setRowY(int row) { return SET_ROW_Y + row * SET_ROW_H; }
int setBtnW(int n) { return (W - 40 - (n - 1) * 10) / n; }

void drawOptionRow(int row, const char* label, const char* const* opts, int n, int sel) {
  int y = setRowY(row);
  drawLabel(label, y + 18);
  int bw = setBtnW(n);
  for (int i = 0; i < n; i++) drawButton(20 + i * (bw + 10), y + 40, bw, SET_BTN_H, opts[i], i == sel, 1);
}

// Index of the option button at (x, y) in a row, or -1.
int optionAt(int row, int n, int x, int y) {
  int by = setRowY(row) + 40, bw = setBtnW(n);
  for (int i = 0; i < n; i++) if (inRect(x, y, 20 + i * (bw + 10), by, bw, SET_BTN_H)) return i;
  return -1;
}

// Apps that can draw the sleep screen (at most 3 fit in the row).
std::vector<AppInfo*> sleepApps() {
  std::vector<AppInfo*> v;
  for (auto& a : apps) if (a.sleepScreen && v.size() < 3) v.push_back(&a);
  return v;
}

void drawSettings() {
  auto& d = M5.Display;
  beginScreen(true);
  d.fillScreen(TFT_WHITE);
  drawHeader();
  drawTitle(tr(T_SETTINGS));

  // "Language" is always there in English too, for whoever ends up in one they can't read
  const char* lang = LANGS[uiLang].name;
  String langLabel = tr(T_LANGUAGE);
  if (langLabel != "Language") langLabel += " / Language";
  drawOptionRow(0, langLabel.c_str(), &lang, 1, -1);

  String sleepS[5];
  const char* sleepL[5];
  int sel = -1;
  for (int i = 0; i < 5; i++) {
    if (SLEEP_OPTS[i] == sleepMin) sel = i;
    sleepS[i] = SLEEP_OPTS[i] ? String(SLEEP_OPTS[i]) + " " + tr(T_MINUTES) : String(tr(T_NEVER));
    sleepL[i] = sleepS[i].c_str();
  }
  const char* usbL[2] = {tr(T_YES), tr(T_NO)};
  drawOptionRow(1, tr(T_SLEEP_AFTER), sleepL, 5, sel);
  drawOptionRow(2, tr(T_USB_AWAKE), usbL, 2, usbAwake ? 0 : 1);
  auto sa = sleepApps();
  const char* names[4];
  int n = 0, cur = sa.size();
  for (auto* a : sa) { if (a->id == sleepApp) cur = n; names[n++] = a->name.c_str(); }
  names[n++] = tr(T_PLAIN);
  drawOptionRow(3, tr(T_SLEEP_SCREEN), names, n, cur);

  int y = setRowY(4);
  drawLabel(tr(T_UPDATE_KEY), y + 18);
  d.setFont(FONT_UI);
  d.setTextSize(2.5);
  d.setTextColor(TFT_BLACK, TFT_WHITE);
  d.setTextDatum(middle_left);
  d.drawString(otaKey.c_str(), 20, y + 75);

  y = setRowY(5) + 30;
  drawLabel(tr(T_WEB_PAGE), y);
  drawText(shownIp.length() ? "http://" + shownIp + "/" : String(tr(T_NOT_ONLINE)), 1, 20, y + 50, W - 40);

  d.setFont(FONT_UI);
  d.setTextSize(1);
  d.setTextColor(TFT_DARKGREY, TFT_WHITE);
  d.setTextDatum(middle_center);
  d.drawString((String("Lernilo OS, ") + FW_VERSION).c_str(), W / 2, H - 40);
  d.endWrite();
}

void showSettings() {
  screen = SCR_SETTINGS;
  drawSettings();
}

// ---------- language list ----------
const int LANG_BTN_H = 90;
int langY(int i) { return HEADER_H + TITLE_H + 24 + i * (LANG_BTN_H + 20); }

void showLanguages() {
  screen = SCR_LANG;
  beginScreen(true);
  M5.Display.fillScreen(TFT_WHITE);
  drawHeader();
  drawTitle(tr(T_LANGUAGE));
  drawButton(closeX(), tbtnY(), CLOSE_W, TBTN_H, tr(T_CLOSE), true, 1);
  for (int i = 0; i < LANG_N; i++) drawButton(40, langY(i), W - 80, LANG_BTN_H, LANGS[i].name, i == uiLang, 1.5);
  M5.Display.endWrite();
}

void handleLanguages(const m5::touch_detail_t& t) {
  if (!t.wasClicked()) return;
  if (inRect(t.x, t.y, closeX(), tbtnY(), CLOSE_W, TBTN_H)) { showSettings(); return; }
  for (int i = 0; i < LANG_N; i++) {
    if (!inRect(t.x, t.y, 40, langY(i), W - 80, LANG_BTN_H)) continue;
    uiLang = i;
    saveSettings();
    nameApps();
    showSettings();
    return;
  }
}

void handleSettings(const m5::touch_detail_t& t) {
  if (!t.wasClicked()) return;
  auto sa = sleepApps();
  int i;
  if (optionAt(0, 1, t.x, t.y) >= 0) { showLanguages(); return; }
  if ((i = optionAt(1, 5, t.x, t.y)) >= 0) sleepMin = SLEEP_OPTS[i];
  else if ((i = optionAt(2, 2, t.x, t.y)) >= 0) usbAwake = i == 0;
  else if ((i = optionAt(3, sa.size() + 1, t.x, t.y)) >= 0) sleepApp = i < (int)sa.size() ? sa[i]->id : String();
  else return;
  saveSettings();
  drawSettings();
}

// ---------- wireless update screen ----------
void drawOtaScreen(const char* msg) {
  auto& d = M5.Display;
  beginScreen(true);
  d.fillScreen(TFT_WHITE);
  d.setFont(FONT_UI);
  d.setTextSize(2);
  d.setTextColor(TFT_BLACK, TFT_WHITE);
  d.setTextDatum(middle_center);
  drawFit(msg, W / 2, H / 2, 2, W - 40);
  d.endWrite();
}

// ---------- sleep ----------
// powerOff: turn off (press the power button to turn on); on USB power that isn't
// possible, so it falls back to sleeping. Otherwise sleep until the screen is touched.
void goToSleep(bool powerOff = true) {
  saveResume();
  drawSleepScreen(powerOff ? tr(T_PRESS_TO_ON) : tr(T_TOUCH_TO_WAKE));
  server.stop();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);

  if (powerOff) {
    // On battery: pulse the power-hold pin to cut the power (as M5.Power.powerOff() does).
    int hold = M5.getPin(m5::pin_name_t::power_hold);
    if (hold >= 0 && hold < GPIO_NUM_MAX) {
      pinMode(hold, OUTPUT);
      for (int i = 0; i < 5; i++) {
        digitalWrite(hold, LOW);
        delay(50);
        digitalWrite(hold, HIGH);
        delay(50);
      }
    }
    delay(1500);

    // Still running: we're on USB power. Sleep lightly until the screen is touched.
    beginScreen(false);
    drawSleepFooter(tr(T_TOUCH_TO_GO_ON));
    M5.Display.endWrite();
    M5.Display.waitDisplay();
  }
  // Let go of any touch still in progress so it doesn't wake us at once.
  for (int i = 0; i < 50 && (M5.update(), M5.Touch.getDetail().isPressed()); i++) delay(20);
  delay(200);
  sleepingNow = true;
  M5.Power.lightSleep(m5::Power_Class::sleep_no_timer, true);
  loopBeat = lastActivity = millis();
  sleepingNow = false;

  // Woke up again.
  M5.Display.wakeup();
  WiFi.mode(WIFI_STA);
  if (savedSsid.length()) WiFi.begin(savedSsid.c_str(), savedPass.c_str());
  server.begin();
  M5.update();
  lastActivity = millis();
  showAppScreen();
}

// ---------- power menu (tap the battery icon) ----------
// Like a phone's power screen: slide a knob to the right to confirm, or cancel.
enum PowerAction { PWR_OFF, PWR_SLEEP, PWR_RESTART, PWR_N };
const TextId PWR_TEXT[PWR_N] = {T_SLIDE_OFF, T_SLIDE_SLEEP, T_SLIDE_RESTART};
const int SL_X = 30, SL_H = 116, SL_PAD = 8;
const int SL_KNOB = SL_H - 2 * SL_PAD;  // knob diameter
int slY(int i) { return HEADER_H + 70 + i * (SL_H + 44); }
int slW() { return W - 2 * SL_X; }
int slTravel() { return slW() - 2 * SL_PAD - SL_KNOB; }
const int CANCEL_R = 56;
int cancelCy() { return H - 190; }

Screen powerPrev = SCR_HOME;
int dragSlider = -1;   // slider being dragged, -1 = none
int dragGrab = 0;      // finger x minus knob left edge when grabbed
int knobPos[PWR_N] = {0};

void drawPowerIcon(int i, int cx, int cy, uint16_t c, uint16_t bg) {
  auto& d = M5.Display;
  if (i == PWR_OFF) {          // circle open at the top + a line
    d.fillArc(cx, cy, 20, 25, 300, 360, c);  // gap at the top (270 = up)
    d.fillArc(cx, cy, 20, 25, 0, 240, c);
    d.fillRect(cx - 9, cy - 32, 18, 22, bg);
    d.fillRoundRect(cx - 3, cy - 30, 6, 28, 3, c);
  } else if (i == PWR_SLEEP) { // crescent moon
    d.fillCircle(cx, cy, 24, c);
    d.fillCircle(cx + 13, cy - 9, 21, bg);
  } else {                     // circular arrow
    d.fillArc(cx, cy, 19, 25, 330, 360, c);
    d.fillArc(cx, cy, 19, 25, 0, 270, c);
    d.fillTriangle(cx - 2, cy - 33, cx - 2, cy - 11, cx + 14, cy - 22, c);
  }
}

void drawSlider(int i) {
  auto& d = M5.Display;
  int y = slY(i), w = slW(), r = SL_H / 2;
  d.fillRoundRect(SL_X, y, w, SL_H, r, TFT_WHITE);
  d.drawRoundRect(SL_X, y, w, SL_H, r, TFT_BLACK);
  d.drawRoundRect(SL_X + 1, y + 1, w - 2, SL_H - 2, r - 1, TFT_BLACK);
  d.drawRoundRect(SL_X + 2, y + 2, w - 4, SL_H - 4, r - 2, TFT_BLACK);
  int kx = SL_X + SL_PAD + knobPos[i];
  int kcx = kx + SL_KNOB / 2, kcy = y + SL_H / 2;
  if (knobPos[i] == 0) {  // text only while the knob rests (it "fades" as you slide)
    d.setTextColor(TFT_BLACK, TFT_WHITE);
    d.setTextDatum(middle_center);
    int left = SL_X + SL_PAD + SL_KNOB + 10;
    drawFit(tr(PWR_TEXT[i]), (left + SL_X + w - 30) / 2, kcy, 1.5, SL_X + w - 30 - left);
  }
  d.fillCircle(kcx, kcy, SL_KNOB / 2, TFT_BLACK);
  drawPowerIcon(i, kcx, kcy, TFT_WHITE, TFT_BLACK);
}

void drawCancel() {
  auto& d = M5.Display;
  int cx = W / 2, cy = cancelCy();
  d.fillCircle(cx, cy, CANCEL_R, TFT_WHITE);
  d.drawCircle(cx, cy, CANCEL_R, TFT_BLACK);
  d.drawCircle(cx, cy, CANCEL_R - 1, TFT_BLACK);
  d.drawCircle(cx, cy, CANCEL_R - 2, TFT_BLACK);
  d.drawWideLine(cx - 18, cy - 18, cx + 18, cy + 18, 4, TFT_BLACK);
  d.drawWideLine(cx - 18, cy + 18, cx + 18, cy - 18, 4, TFT_BLACK);
  d.setFont(FONT_UI);
  d.setTextSize(1.5);
  d.setTextColor(TFT_BLACK, TFT_WHITE);
  d.setTextDatum(top_center);
  d.drawString(tr(T_CANCEL), cx, cy + CANCEL_R + 16);
}

void drawPowerMenu() {
  auto& d = M5.Display;
  beginScreen(true);
  d.fillScreen(TFT_WHITE);
  drawHeader();
  for (int i = 0; i < PWR_N; i++) drawSlider(i);

  // what each one does, in small grey text
  d.setTextColor(TFT_DARKGREY, TFT_WHITE);
  d.setTextDatum(middle_center);
  int noteY = slY(PWR_N - 1) + SL_H + 50;
  bool usb = M5.Power.isCharging() == m5::Power_Class::is_charging || usb_serial_jtag_is_connected();
  drawFit(tr(usb ? T_NOTE_USB : T_NOTE_OFF), W / 2, noteY, 1, W - 20);
  drawFit(tr(T_NOTE_SLEEP), W / 2, noteY + 34, 1, W - 20);
  drawCancel();
  d.endWrite();
}

void showPowerMenu() {
  if (screen != SCR_POWER) powerPrev = screen;
  screen = SCR_POWER;
  dragSlider = -1;
  for (int i = 0; i < PWR_N; i++) knobPos[i] = 0;
  drawPowerMenu();
}

void closePowerMenu() {
  dragSlider = -1;
  if (powerPrev == SCR_SETTINGS) showSettings();
  else if (powerPrev == SCR_LANG) showLanguages();
  else if (powerPrev == SCR_ERROR) { screen = SCR_ERROR; drawErrorScreen(); }
  else showAppScreen();
}

void redrawSliderFast(int i) {
  M5.Display.setEpdMode(epd_mode_t::epd_fastest);
  M5.Display.startWrite();
  drawSlider(i);
  M5.Display.endWrite();
}

void doPowerAction(int i) {
  if (i == PWR_RESTART) {
    auto& d = M5.Display;
    beginScreen(true);
    d.fillScreen(TFT_WHITE);
    d.setFont(FONT_UI);
    d.setTextSize(2);
    d.setTextColor(TFT_BLACK, TFT_WHITE);
    d.setTextDatum(middle_center);
    drawFit(tr(T_RESTARTING), W / 2, H / 2, 2, W - 40);
    d.endWrite();
    d.waitDisplay();
    ESP.restart();
  }
  goToSleep(i == PWR_OFF);  // returns after waking from sleep
}

// ---------- WiFi list screen ----------
struct Net {
  String ssid;
  int rssi;
  bool secure;
};
std::vector<Net> nets;
String listMsg;

void loadWifiCreds() {
  prefs.begin("wifi", true);
  savedSsid = prefs.getString("ssid", "");
  savedPass = prefs.getString("pass", "");
  prefs.end();
}

void saveWifiCreds(const String& ssid, const String& pass) {
  savedSsid = ssid;
  savedPass = pass;
  prefs.begin("wifi", false);
  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);
  prefs.end();
}

const int LIST_TOP = HEADER_H + TITLE_H;
const int ROW_H = 86;
const int LIST_MSG_H = 60;

int listRows() {
  int rows = (H - LIST_TOP - LIST_MSG_H) / ROW_H;
  return std::min<int>(rows, nets.size());
}

const int RESCAN_W = 150;
int rescanX() { return W - 20 - CLOSE_W - 16 - RESCAN_W; }

void drawSignalBars(int x, int bottom, int rssi) {
  auto& d = M5.Display;
  int level = rssi >= -55 ? 4 : rssi >= -65 ? 3 : rssi >= -75 ? 2 : 1;
  for (int i = 0; i < 4; i++) {
    int h = 8 + i * 6;
    int bx = x + i * 9;
    if (i < level) d.fillRect(bx, bottom - h, 6, h, TFT_BLACK);
    else d.drawRect(bx, bottom - h, 6, h, TFT_BLACK);
  }
}

void drawLock(int x, int y) {  // body top-left at (x, y)
  auto& d = M5.Display;
  d.fillArc(x + 9, y, 5, 8, 180, 360, TFT_BLACK);
  d.fillRect(x, y, 18, 14, TFT_BLACK);
}

void drawListMsg() {
  auto& d = M5.Display;
  int y = H - LIST_MSG_H;
  d.fillRect(0, y, W, LIST_MSG_H, TFT_WHITE);
  if (listMsg.length() == 0) return;
  setUiFont(1);
  d.setTextColor(TFT_BLACK, TFT_WHITE);
  d.setTextDatum(middle_center);
  d.drawString(fitText(listMsg, W - 40).c_str(), W / 2, y + LIST_MSG_H / 2);
}

void drawWifiList(bool quality) {
  auto& d = M5.Display;
  beginScreen(quality);
  d.fillScreen(TFT_WHITE);
  drawHeader();
  drawTitle(tr(T_WIFI_LIST));
  drawButton(rescanX(), tbtnY(), RESCAN_W, TBTN_H, tr(T_RESCAN), false, 1);
  drawButton(closeX(), tbtnY(), CLOSE_W, TBTN_H, tr(T_CLOSE), true, 1);

  String connected = WiFi.status() == WL_CONNECTED ? WiFi.SSID() : String();
  int rows = listRows();
  for (int i = 0; i < rows; i++) {
    const Net& n = nets[i];
    int y = LIST_TOP + i * ROW_H;
    bool isCur = n.ssid == connected;

    setUiFont(1.5);
    d.setTextColor(TFT_BLACK, TFT_WHITE);
    d.setTextDatum(isCur ? bottom_left : middle_left);
    String name = fitText(n.ssid, W - 20 - 110);
    d.drawString(name.c_str(), 20, isCur ? y + ROW_H / 2 + 6 : y + ROW_H / 2);
    if (isCur) {
      d.setFont(FONT_UI);
      d.setTextSize(1);
      d.setTextColor(TFT_DARKGREY, TFT_WHITE);
      d.setTextDatum(top_left);
      d.drawString(tr(T_CONNECTED), 20, y + ROW_H / 2 + 10);
    }

    if (n.secure) drawLock(W - 100, y + ROW_H / 2 - 4);
    drawSignalBars(W - 60, y + ROW_H / 2 + 13, n.rssi);
    d.drawFastHLine(20, y + ROW_H - 1, W - 40, TFT_LIGHTGREY);
  }

  drawListMsg();
  d.endWrite();
}

void setListMsg(const String& msg) {
  listMsg = msg;
  beginScreen(false);
  drawListMsg();
  M5.Display.endWrite();
}

void scanNetworks() {
  setListMsg(tr(T_SCANNING));
  // A pending (not yet successful) connection attempt blocks scanning.
  if (WiFi.status() != WL_CONNECTED) WiFi.disconnect();
  int n = WiFi.scanNetworks();
  nets.clear();
  for (int i = 0; i < n; i++) {
    String ssid = WiFi.SSID(i);
    if (ssid.length() == 0) continue;  // hidden network
    int rssi = WiFi.RSSI(i);
    bool secure = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
    bool dup = false;
    for (auto& e : nets) {
      if (e.ssid == ssid) {
        dup = true;
        if (rssi > e.rssi) e.rssi = rssi;
      }
    }
    if (!dup) nets.push_back({ssid, rssi, secure});
  }
  WiFi.scanDelete();
  std::sort(nets.begin(), nets.end(), [](const Net& a, const Net& b) { return a.rssi > b.rssi; });
  listMsg = nets.empty() ? tr(T_NO_NETWORK) : "";
  drawWifiList(false);
}

void showWifiList() {
  screen = SCR_WIFI_LIST;
  listMsg = "";
  nets.clear();
  drawWifiList(true);
  scanNetworks();
}

void closeWifiList() {
  // If we dropped a pending connection to scan, try the saved network again.
  if (WiFi.status() != WL_CONNECTED && savedSsid.length()) {
    WiFi.begin(savedSsid.c_str(), savedPass.c_str());
  }
  showAppScreen();
}

// ---------- WiFi password screen ----------
String passSsid;
String password;
bool useSavedPass = false;  // the saved password is used; it is never shown
String passMsg;
int kbLayer = 0;  // 0 = lower case, 1 = upper case, 2 = symbols

const char* KB_ROWS[3][4] = {
  {"1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm_.@"},
  {"1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM_.@"},
  {"!@#$%^&*()", "`~-_=+[]{}", "\\|;:'\",.<>", "/?"},
};
const int KB_KH = 84;
const int KEY_SHIFT = 1, KEY_SYM = 2, KEY_BS = 8;

int kbTop() { return H - 5 * KB_KH - 10; }
int kbKW() { return W / 10; }

const int PASS_FIELD_Y = HEADER_H + 120, PASS_FIELD_H = 72;
const int PASS_BTN_Y = PASS_FIELD_Y + PASS_FIELD_H + 24, PASS_BTN_H = 80;
const int PASS_MSG_Y = PASS_BTN_Y + PASS_BTN_H + 20, PASS_MSG_H = 60;

void drawKey(int x, int y, int w, int h, const char* label, bool active) {
  auto& d = M5.Display;
  d.fillRoundRect(x + 3, y + 3, w - 6, h - 6, 8, active ? TFT_BLACK : TFT_WHITE);
  d.drawRoundRect(x + 3, y + 3, w - 6, h - 6, 8, TFT_BLACK);
  d.setTextColor(active ? TFT_WHITE : TFT_BLACK, active ? TFT_BLACK : TFT_WHITE);
  d.setFont(FONT_UI);
  d.setTextSize(strlen(label) > 1 ? 1 : 1.5);
  d.setTextDatum(middle_center);
  d.drawString(label, x + w / 2, y + h / 2);
}

void drawKeyboard() {
  auto& d = M5.Display;
  int top = kbTop(), kw = kbKW();
  d.fillRect(0, top, W, H - top, TFT_WHITE);
  for (int r = 0; r < 4; r++) {
    const char* row = KB_ROWS[kbLayer][r];
    int len = strlen(row);
    int x0 = (W - len * kw) / 2;
    for (int i = 0; i < len; i++) {
      char s[2] = {row[i], 0};
      drawKey(x0 + i * kw, top + r * KB_KH, kw, KB_KH, s, false);
    }
  }
  int y = top + 4 * KB_KH;
  drawKey(0, y, 2 * kw, KB_KH, "Aa", kbLayer == 1);
  drawKey(2 * kw, y, 2 * kw, KB_KH, kbLayer == 2 ? "abc" : "#+=", false);
  drawKey(4 * kw, y, 3 * kw, KB_KH, tr(T_KEY_SPACE), false);
  drawKey(7 * kw, y, 3 * kw, KB_KH, tr(T_KEY_DELETE), false);
}

// Returns the character, KEY_SHIFT / KEY_SYM / KEY_BS, or 0 for no key.
int keyAt(int x, int y) {
  int top = kbTop(), kw = kbKW();
  if (y < top) return 0;
  int r = (y - top) / KB_KH;
  if (r < 4) {
    const char* row = KB_ROWS[kbLayer][r];
    int len = strlen(row);
    int x0 = (W - len * kw) / 2;
    if (x < x0) return 0;
    int i = (x - x0) / kw;
    return i < len ? row[i] : 0;
  }
  if (r == 4) {
    int c = x / kw;
    if (c < 2) return KEY_SHIFT;
    if (c < 4) return KEY_SYM;
    if (c < 7) return ' ';
    return KEY_BS;
  }
  return 0;
}

void drawPassField() {
  auto& d = M5.Display;
  d.fillRect(20, PASS_FIELD_Y, W - 40, PASS_FIELD_H, TFT_WHITE);
  d.drawRect(20, PASS_FIELD_Y, W - 40, PASS_FIELD_H, TFT_BLACK);
  d.drawRect(21, PASS_FIELD_Y + 1, W - 42, PASS_FIELD_H - 2, TFT_BLACK);
  d.setFont(FONT_UI);
  d.setTextSize(1.5);
  d.setTextColor(TFT_BLACK, TFT_WHITE);
  d.setTextDatum(middle_left);
  String shown = useSavedPass ? String("********") : password + "_";
  while (d.textWidth(shown.c_str()) > W - 80 && shown.length() > 1) shown.remove(0, 1);
  d.drawString(shown.c_str(), 36, PASS_FIELD_Y + PASS_FIELD_H / 2);
}

void drawPassMsg() {
  auto& d = M5.Display;
  d.fillRect(0, PASS_MSG_Y, W, PASS_MSG_H, TFT_WHITE);
  if (passMsg.length() == 0) return;
  d.setFont(FONT_UI);
  d.setTextSize(1);
  d.setTextColor(TFT_BLACK, TFT_WHITE);
  d.setTextDatum(middle_center);
  drawFit(passMsg, W / 2, PASS_MSG_Y + PASS_MSG_H / 2, 1, W - 20);
}

int passBtnW() { return (W - 60) / 2; }

void drawPassScreen() {
  auto& d = M5.Display;
  beginScreen(true);
  d.fillScreen(TFT_WHITE);
  drawHeader();

  d.setTextColor(TFT_DARKGREY, TFT_WHITE);
  d.setFont(FONT_UI);
  d.setTextSize(1);
  d.setTextDatum(middle_left);
  d.drawString(tr(T_PASSWORD_FOR), 20, HEADER_H + 30);
  d.setTextColor(TFT_BLACK, TFT_WHITE);
  setUiFont(1.5);
  d.drawString(fitText(passSsid, W - 40).c_str(), 20, HEADER_H + 80);

  drawPassField();
  drawButton(20, PASS_BTN_Y, passBtnW(), PASS_BTN_H, tr(T_CANCEL), false, 1.5);
  drawButton(40 + passBtnW(), PASS_BTN_Y, passBtnW(), PASS_BTN_H, tr(T_CONNECT), true, 1.5);
  drawPassMsg();
  drawKeyboard();
  d.endWrite();
}

void setPassMsg(const String& msg) {
  passMsg = msg;
  beginScreen(false);
  drawPassMsg();
  M5.Display.endWrite();
}

void showPassScreen(const String& ssid) {
  screen = SCR_WIFI_PASS;
  passSsid = ssid;
  password = "";
  useSavedPass = ssid == savedSsid && savedPass.length();
  passMsg = "";
  kbLayer = 0;
  drawPassScreen();
}

// Blocks up to ~15 s. Saves the network on success.
bool connectWifi(const String& ssid, const String& pass) {
  WiFi.disconnect();
  delay(100);
  WiFi.begin(ssid.c_str(), pass.c_str());
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) delay(100);
  if (WiFi.status() == WL_CONNECTED) {
    saveWifiCreds(ssid, pass);
    return true;
  }
  WiFi.disconnect();
  return false;
}

// ---------- touch handling ----------
void handlePower(const m5::touch_detail_t& t) {
  if (dragSlider < 0) {
    if (t.wasPressed()) {  // grab a knob
      for (int i = 0; i < PWR_N; i++) {
        int kcx = SL_X + SL_PAD + knobPos[i] + SL_KNOB / 2, kcy = slY(i) + SL_H / 2;
        if (abs(t.x - kcx) <= SL_KNOB / 2 + 20 && abs(t.y - kcy) <= SL_H / 2 + 10) {
          dragSlider = i;
          dragGrab = t.x - (SL_X + SL_PAD + knobPos[i]);
          return;
        }
      }
    }
    if (t.wasClicked()) {
      int dx = t.x - W / 2, dy = t.y - cancelCy();
      bool onCancel = dx * dx + dy * dy <= (CANCEL_R + 20) * (CANCEL_R + 20) ||
                      inRect(t.x, t.y, W / 2 - 80, cancelCy() + CANCEL_R, 160, 60);
      bool onSlider = false;
      for (int i = 0; i < PWR_N; i++) if (inRect(t.x, t.y, SL_X, slY(i), slW(), SL_H)) onSlider = true;
      if (onCancel || (!onSlider && t.y >= HEADER_H)) closePowerMenu();  // tap outside = cancel
    }
    return;
  }

  int i = dragSlider;
  if (t.isPressed()) {
    int pos = constrain(t.x - dragGrab - (SL_X + SL_PAD), 0, slTravel());
    if (abs(pos - knobPos[i]) >= 14 || (pos == slTravel() && knobPos[i] != pos)) {
      knobPos[i] = pos;
      redrawSliderFast(i);
    }
    return;
  }
  // finger lifted: confirm if the knob reached the end, otherwise it slides back
  dragSlider = -1;
  if (knobPos[i] >= slTravel() - 12) {
    doPowerAction(i);
    return;
  }
  knobPos[i] = 0;
  beginScreen(false);
  drawSlider(i);
  M5.Display.endWrite();
}

void handleList(const m5::touch_detail_t& t) {
  if (!t.wasClicked()) return;
  if (inRect(t.x, t.y, closeX(), tbtnY(), CLOSE_W, TBTN_H)) { closeWifiList(); return; }
  if (inRect(t.x, t.y, rescanX(), tbtnY(), RESCAN_W, TBTN_H)) { scanNetworks(); return; }

  if (t.y < LIST_TOP) return;
  int i = (t.y - LIST_TOP) / ROW_H;
  if (i >= listRows()) return;
  const Net n = nets[i];
  if (n.secure) {
    showPassScreen(n.ssid);
    return;
  }
  setListMsg(tr(T_CONNECTING));
  if (connectWifi(n.ssid, "")) showAppScreen();
  else setListMsg(tr(T_CONNECT_FAIL));
}

void handlePass(const m5::touch_detail_t& t) {
  if (!t.wasClicked()) return;

  if (inRect(t.x, t.y, 20, PASS_BTN_Y, passBtnW(), PASS_BTN_H)) {  // Cancel
    screen = SCR_WIFI_LIST;
    listMsg = "";
    drawWifiList(true);
    return;
  }
  if (inRect(t.x, t.y, 40 + passBtnW(), PASS_BTN_Y, passBtnW(), PASS_BTN_H)) {  // Connect
    setPassMsg(tr(T_CONNECTING));
    if (connectWifi(passSsid, useSavedPass ? savedPass : password)) {
      showAppScreen();
    } else {
      setPassMsg(tr(T_CHECK_PASSWORD));
    }
    return;
  }

  int k = keyAt(t.x, t.y);
  if (k == 0) return;
  if (k == KEY_SHIFT || k == KEY_SYM) {
    if (k == KEY_SHIFT) kbLayer = (kbLayer == 1) ? 0 : 1;
    else kbLayer = (kbLayer == 2) ? 0 : 2;
    beginScreen(false);
    drawKeyboard();
    M5.Display.endWrite();
    return;
  }
  if (useSavedPass) useSavedPass = false;  // the first key replaces the saved password
  if (k == KEY_BS) {
    if (password.length()) password.remove(password.length() - 1);
  } else if (password.length() < 63) {
    password += (char)k;
  }
  beginScreen(false);
  drawPassField();
  M5.Display.endWrite();
}

// ---------- web server ----------
// GET  /              page of the OS (ospage.h): apps, installing, time zone
// GET  /api/settings  "tz=<POSIX TZ>\nversion=...\ntime=<local time>\n"
// POST /api/tz        set the time zone (POSIX TZ string as body)
// POST /api/update    wireless update
// App pages and app requests, /api/apps...: see apps.h
String jsonEscape(const String& s) {
  String o;
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if ((uint8_t)c < 0x20) o += ' ';
    else o += c;
  }
  return o;
}

bool otaAuthorized = false, otaStarted = false;

void setupWebServer() {
  server.on("/", HTTP_GET, []() {
    lastActivity = millis();
    server.send_P(200, "text/html; charset=utf-8", OS_HTML);
  });
  // Wireless update: multipart upload of the firmware .bin, ?key=<key from the settings>.
  server.on("/api/update", HTTP_POST, []() {
    lastActivity = millis();
    if (!otaAuthorized) {
      server.send(403, "text/plain; charset=utf-8", tr(T_WRONG_KEY));
      return;
    }
    bool ok = otaStarted && !Update.hasError() && Update.isFinished();
    server.send(ok ? 200 : 500, "text/plain; charset=utf-8",
                ok ? String("ok") : String(tr(T_ERROR)) + Update.errorString());
    if (ok) {
      saveResume();  // continue in the same place after the update
      drawOtaScreen(tr(T_RESTARTING));
      delay(500);
      ESP.restart();
    } else {
      showAppScreen();
    }
  }, []() {
    HTTPUpload& up = server.upload();
    lastActivity = millis();
    if (up.status == UPLOAD_FILE_START) {
      otaAuthorized = keyOk();
      otaStarted = false;
      if (!otaAuthorized) return;
      drawOtaScreen(tr(T_UPDATING));
      otaStarted = Update.begin(UPDATE_SIZE_UNKNOWN);
    } else if (up.status == UPLOAD_FILE_WRITE) {
      if (otaAuthorized && otaStarted) Update.write(up.buf, up.currentSize);
    } else if (up.status == UPLOAD_FILE_END) {
      if (otaAuthorized && otaStarted) Update.end(true);
    } else if (up.status == UPLOAD_FILE_ABORTED) {
      if (otaStarted) Update.abort();
      otaStarted = false;
    }
  });
  server.on("/api/settings", HTTP_GET, []() {
    lastActivity = millis();
    String s = "tz=" + tzSetting + "\n";
    s += "version=" + String(FW_VERSION) + "\n";
    s += "lang=" + String(LANGS[uiLang].code) + "\n";
    s += "os=1\nfonts=" + String(fontState()) + "\n";
    if (timeValid()) {
      time_t now = time(nullptr);
      struct tm lt;
      localtime_r(&now, &lt);
      char buf[24];
      strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", &lt);
      s += "time=" + String(buf) + "\n";
    }
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "text/plain; charset=utf-8", s);
  });
  server.on("/api/tz", HTTP_POST, []() {
    lastActivity = millis();
    String tz = server.arg("plain");
    tz.trim();
    bool ok = tz.length() > 0 && tz.length() < 64;
    for (size_t i = 0; ok && i < tz.length(); i++) ok = tz[i] > ' ' && tz[i] < 127;
    if (!ok) {
      server.send(400, "text/plain; charset=utf-8", tr(T_BAD_TZ));
      return;
    }
    saveTz(tz);
    lastStatusCheck = 0;  // redraw the clock soon
    server.send(200, "text/plain; charset=utf-8", "ok");
  });
  setupAppServer();
  server.onNotFound([]() { server.send(404, "text/plain; charset=utf-8", tr(T_NOT_FOUND)); });
  server.begin();
}

// ---------- main ----------
void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  M5.Display.setRotation(0);  // portrait
  if (M5.Display.width() > M5.Display.height()) M5.Display.setRotation(1);
  W = M5.Display.width();
  H = M5.Display.height();

  randomSeed(esp_random());
  loadTz();
  loadTimeFromRtc();
  applyTz();
  loadUi();
  loadFonts();
  sdOk = SD.begin(SS, SPI, 20000000);
  scanApps();
  loadWifiCreds();

  WiFi.persistent(false);  // we keep the credentials ourselves
  WiFi.mode(WIFI_STA);
  WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t) { mdnsPending = true; }, ARDUINO_EVENT_WIFI_STA_GOT_IP);
  if (savedSsid.length()) WiFi.begin(savedSsid.c_str(), savedPass.c_str());

  // Internet time: syncs once WiFi is up, then every hour.
  sntp_set_time_sync_notification_cb(onNtpSync);
  configTzTime(tzSetting.length() ? tzSetting.c_str() : "UTC0", "pool.ntp.org", "time.google.com");

  setupWebServer();

  M5.Display.setEpdMode(epd_mode_t::epd_quality);
  M5.Display.fillScreen(TFT_WHITE);
  lastActivity = millis();
  startWatchdog();
  startFirstScreen();
}

// Charging, or plugged into a computer (the USB port is active).
bool onUsbPower() {
  return M5.Power.isCharging() == m5::Power_Class::is_charging || usb_serial_jtag_is_connected();
}

// Watchdog: restarts the device when loop() has been stuck for two minutes.
volatile uint32_t loopBeat = 0;
volatile bool sleepingNow = false;
void startWatchdog() {
  static esp_timer_handle_t timer;
  esp_timer_create_args_t args = {};
  args.callback = [](void*) {
    uint32_t now = millis();
    if (!sleepingNow && now - loopBeat > 120000 && now - lastActivity > 120000) esp_restart();
  };
  args.name = "watchdog";
  loopBeat = millis();
  if (esp_timer_create(&args, &timer) == ESP_OK) esp_timer_start_periodic(timer, 5000000);
}

void loop() {
  loopBeat = millis();
  M5.update();
  server.handleClient();
  auto t = M5.Touch.getDetail();
  if (t.isPressed()) lastActivity = millis();

  if (mdnsPending) {  // (re)announce http://lernilo.local after getting an IP
    mdnsPending = false;
    MDNS.end();
    if (MDNS.begin("lernilo")) MDNS.addService("http", "tcp", 80);
  }

  if (ntpSynced) {
    ntpSynced = false;
    saveTimeToRtc();
    lastStatusCheck = 0;  // show the clock right away
  }

  checkAppsChanged();

  if (!simTouch.empty()) {  // touches sent over the web (testing)
    t = simTouch.back();
    simTouch.pop_back();
  }

  // Top bar icons: home, WiFi, battery (= power menu)
  if (t.wasClicked() && t.y < HEADER_H && (screen == SCR_HOME || (hasHomeIcon() && !(screen == SCR_APP && appFullscreen)))) {
    if (hitBatteryIcon(t.x, t.y)) showPowerMenu();
    else if (hitWifiIcon(t.x, t.y)) showWifiList();
    else if (hasHomeIcon() && hitHomeIcon(t.x, t.y)) showHome();
    t = m5::touch_detail_t();  // this tap is used up
  }

  switch (screen) {
    case SCR_HOME: handleHome(t); break;
    case SCR_APP: handleApp(t); break;
    case SCR_ERROR: handleError(t); break;
    case SCR_SETTINGS: handleSettings(t); break;
    case SCR_LANG: handleLanguages(t); break;
    case SCR_POWER: handlePower(t); break;
    case SCR_WIFI_LIST: handleList(t); break;
    case SCR_WIFI_PASS: handlePass(t); break;
  }

  updateStatusIfChanged();

  if ((int32_t)(keepAwakeUntil - millis()) > 0 && keepAwakeUntil) lastActivity = millis();  // sys.keepAwake()
  if (sleepMin > 0 && millis() - lastActivity > (uint32_t)sleepMin * 60000UL && !(usbAwake && onUsbPower())) {
    goToSleep();
  }
  delay(10);
}
