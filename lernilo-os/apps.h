// Apps on the SD card: the list of apps, the home screen, running the app in front, the
// sleep screen, and the web side (app pages, installing and removing apps).
//
// An app is a folder /apoj/<id>/ (see APP-GUIDE.md):
//   app.txt     name=, name.<language>=, version=, order=, access=, page=, api=
//   main.lua    the app        icon.lua   its icon     sleep.lua  optional sleep screen
//   web.lua     optional web requests      web/        optional web page files
//   data/       what the app saves (kept when the app is updated)
#pragma once

struct AppInfo {
  String id, name, baseName, version, page;
  int order = 100;
  std::vector<String> access, api;
  bool sleepScreen = false;
  String names[LANG_N];  // name.<language>= in app.txt
};
std::vector<AppInfo> apps;

String appDir(const String& id) { return String(APPS_DIR) + "/" + id; }

bool validAppId(const String& id) {
  if (id.length() == 0 || id.length() > 32) return false;
  for (size_t i = 0; i < id.length(); i++) if (!islower((uint8_t)id[i]) && !isdigit((uint8_t)id[i]) && id[i] != '-') return false;
  return true;
}

AppInfo* findApp(const String& id) {
  for (auto& a : apps) if (a.id == id) return &a;
  return nullptr;
}

std::vector<String> splitList(const String& s) {
  std::vector<String> out;
  int pos = 0;
  while (pos <= (int)s.length()) {
    int c = s.indexOf(',', pos);
    if (c < 0) c = s.length();
    String p = s.substring(pos, c);
    p.trim();
    if (p.length() > 1 && p[0] == '/' && p.indexOf("..") < 0) out.push_back(p);
    pos = c + 1;
  }
  return out;
}

String readSmallFile(const String& path) {
  File f = SD.open(path, FILE_READ);
  if (!f || f.isDirectory() || f.size() > 20000) return String();
  return f.readString();
}

void scanApps() {
  apps.clear();
  if (!sdOk) return;
  if (!SD.exists(APPS_DIR)) SD.mkdir(APPS_DIR);
  File dir = SD.open(APPS_DIR);
  while (dir) {
    File f = dir.openNextFile();
    if (!f) break;
    if (!f.isDirectory()) continue;
    String id = f.name();
    id = id.substring(id.lastIndexOf('/') + 1);
    String base = appDir(id);
    if (!validAppId(id) || !SD.exists(base + "/main.lua")) continue;
    AppInfo a;
    a.id = a.baseName = id;
    String t = readSmallFile(base + "/app.txt");
    int pos = 0;
    while (pos < (int)t.length()) {
      int nl = t.indexOf('\n', pos);
      if (nl < 0) nl = t.length();
      String line = t.substring(pos, nl);
      pos = nl + 1;
      int eq = line.indexOf('=');
      if (line[0] == '#' || eq < 1) continue;
      String k = line.substring(0, eq), v = line.substring(eq + 1);
      k.trim();
      v.trim();
      if (k == "name" && v.length()) a.baseName = v;
      else if (k.startsWith("name.")) { int l = langIndex(k.substring(5)); if (l >= 0) a.names[l] = v; }
      else if (k == "version") a.version = v;
      else if (k == "order") a.order = v.toInt();
      else if (k == "page" && v.startsWith("/")) a.page = v;
      else if (k == "access") a.access = splitList(v);
      else if (k == "api") a.api = splitList(v);
    }
    // apps may not touch other apps' files
    a.access.erase(std::remove_if(a.access.begin(), a.access.end(), [](const String& p) { return p.startsWith(APPS_DIR); }), a.access.end());
    a.sleepScreen = SD.exists(base + "/sleep.lua");
    if (!SD.exists(base + "/data")) SD.mkdir(base + "/data");
    apps.push_back(a);
  }
  nameApps();
}

// Gives the apps their names in the chosen language, and sorts them.
void nameApps() {
  for (auto& a : apps) a.name = a.names[uiLang].length() ? a.names[uiLang] : a.baseName;
  std::sort(apps.begin(), apps.end(), [](const AppInfo& a, const AppInfo& b) { return a.order != b.order ? a.order < b.order : a.id < b.id; });
}

// ---------- short scripts: icon.lua, sleep.lua ----------
// Runs a drawing script with integer arguments. *badge gets its result, if any.
String runScript(const AppInfo& info, const char* file, std::initializer_list<int> args, String* badge, uint32_t limitMs) {
  LuaApp a;
  a.id = info.id;
  a.access = info.access;
  String e = luaStart(a);
  if (e.length()) return e;
  lua_pushstring(a.L, "script");
  lua_pushstring(a.L, file);
  lua_createtable(a.L, args.size(), 0);
  int i = 0;
  for (int v : args) { lua_pushinteger(a.L, v); lua_rawseti(a.L, -2, ++i); }
  e = luaEvent(a, 3, 1, limitMs);
  if (!e.length() && badge && (lua_isstring(a.L, -1))) *badge = lua_tostring(a.L, -1);
  luaClose(a);
  if (e.length()) logLine(info.id + "/" + file + ": " + e);
  return e;
}

// ---------- the app in front ----------
LuaApp front;          // front.L == nullptr: no app running
String appError;       // shown on the error screen
struct { bool down = false, mine = false, held = false; int x0, y0, x, y; uint32_t t0; } finger;

bool appRunning() { return front.L != nullptr; }

void appFailed(const String& e) {
  logLine(front.id + ": " + e);
  appError = e;
  luaClose(front);
  appFullscreen = false;
  screen = SCR_ERROR;
  drawErrorScreen();
}

// Sends an event to the app; returns whether the handler returned true.
bool appEvent(const char* kind, int nargs = 0, int x = 0, int y = 0) {
  if (!front.L) return false;
  lua_pushstring(front.L, kind);
  if (nargs > 0) lua_pushinteger(front.L, x);
  if (nargs > 1) lua_pushinteger(front.L, y);
  String e = luaEvent(front, nargs + 1, 1);
  if (e.length()) { appFailed(e); return false; }
  bool r = lua_toboolean(front.L, -1);
  lua_settop(front.L, 0);
  return r;
}
bool appEventStr(const char* kind, const char* arg) {
  if (!front.L) return false;
  lua_pushstring(front.L, kind);
  lua_pushstring(front.L, arg);
  String e = luaEvent(front, 2, 0);
  if (e.length()) { appFailed(e); return false; }
  lua_settop(front.L, 0);
  return true;
}

void closeApp() {
  if (front.L) appEvent("save");
  if (front.L) appEvent("close");
  luaClose(front);
  front.id = "";
  appFullscreen = appWantsHome = false;
  keepAwakeUntil = 0;
  finger.down = false;
}

void openApp(const String& id, bool resumed = false) {
  closeApp();
  AppInfo* info = findApp(id);
  if (!info) { showHome(); return; }
  screen = SCR_APP;
  front.id = info->id;
  front.access = info->access;
  front.onScreen = true;
  String e = luaStart(front);
  if (e.length()) { appFailed(e); return; }
  lua_pushstring(front.L, "open");
  lua_pushboolean(front.L, resumed);
  e = luaEvent(front, 2, 0);
  if (e.length()) appFailed(e);
}

// Goes (back) to the app in use, for example after the WiFi or power screen.
void showAppScreen() {
  finger.down = false;
  if (front.L) { screen = SCR_APP; appEventStr("redraw", "full"); }
  else showHome();
}

// Turns raw touches into tap / hold / swipe / press-move-release events.
void handleApp(const m5::touch_detail_t& t) {
  auto& f = finger;
  if (t.wasPressed() && (appFullscreen || t.y >= HEADER_H)) {
    f.down = true;
    f.held = false;
    f.x0 = f.x = t.x;
    f.y0 = f.y = t.y;
    f.t0 = millis();
    f.mine = appEvent("press", 2, t.x, t.y);
  } else if (f.down && t.isPressed()) {
    if (f.mine) {
      if (abs(t.x - f.x) + abs(t.y - f.y) >= 3) { f.x = t.x; f.y = t.y; appEvent("move", 2, t.x, t.y); }
    } else {
      f.x = t.x;
      f.y = t.y;
      if (!f.held && millis() - f.t0 > 600 && abs(f.x - f.x0) < 30 && abs(f.y - f.y0) < 30) {
        f.t0 = millis() + 100000;  // ask only once
        f.held = appEvent("hold", 2, f.x0, f.y0);
      }
    }
  } else if (f.down) {  // finger lifted
    f.down = false;
    int dx = f.x - f.x0, dy = f.y - f.y0;
    if (f.mine) appEvent("release", 2, f.x, f.y);
    else if (f.held) {}
    else if (abs(dx) > 60 || abs(dy) > 60) appEventStr("swipe", abs(dx) > abs(dy) ? (dx < 0 ? "left" : "right") : (dy < 0 ? "up" : "down"));
    else if (abs(dx) < 40 && abs(dy) < 40) appEvent("tap", 2, f.x0, f.y0);
  }
  if (front.L && front.wake >= 0 && (int64_t)millis() >= front.wake) appEvent("tick");
  if (appWantsHome) showHome();
}

// ---------- error screen ----------
void drawErrorScreen() {
  auto& d = M5.Display;
  beginScreen(true);
  d.fillScreen(TFT_WHITE);
  drawHeader();
  AppInfo* a = findApp(front.id);
  TextStyle st;
  st.book = true;
  st.size = 2;
  String title = tr(T_APP_STOPPED);
  title.replace("%s", a ? a->name : front.id);
  drawStyled(title, 24, HEADER_H + 40, st);
  st.size = 0;
  int y = HEADER_H + 110;
  for (auto& l : wrapStyled(appError, st, W - 48, 16)) { drawStyled(l, 24, y, st); y += st.lineH(); }
  int bw = (W - 60) / 2;
  drawButton(20, H - 120, bw, 90, tr(T_HOME), false, 1.5);
  drawButton(40 + bw, H - 120, bw, 90, tr(T_RETRY), true, 1.5);
  d.endWrite();
}

void handleError(const m5::touch_detail_t& t) {
  if (!t.wasClicked() || t.y < H - 130) return;
  if (t.x < W / 2) showHome();
  else { String id = front.id; openApp(id); }
}

// ---------- home screen ----------
const int ICON = 150, ICON_Y = HEADER_H + 60, HOME_ROW = 230, HOME_N = 9;
int homePage = 0;
int homePages() { return (apps.size() + HOME_N) / HOME_N; }  // + 1 for the settings
int iconX(int i) { int gap = (W - 3 * ICON) / 4; return gap + (i % 3) * (ICON + gap); }
int iconY(int i) { return ICON_Y + (i / 3) * HOME_ROW; }

void drawGear(int cx, int cy) {
  auto& d = M5.Display;
  for (int k = 0; k < 8; k++) {
    float a = k * PI / 4;
    d.drawWideLine(cx + 30 * cosf(a), cy + 30 * sinf(a), cx + 45 * cosf(a), cy + 45 * sinf(a), 8, TFT_BLACK);
  }
  d.fillCircle(cx, cy, 36, TFT_BLACK);
  d.fillCircle(cx, cy, 16, grey(ICON_TILE));
}

void drawHome() {
  auto& d = M5.Display;
  homePage = constrain(homePage, 0, homePages() - 1);
  beginScreen(true);
  d.fillScreen(TFT_WHITE);
  drawHeader();
  for (int k = 0; k < HOME_N; k++) {
    int i = homePage * HOME_N + k;
    if (i > (int)apps.size()) break;
    int x = iconX(k), y = iconY(k);
    d.fillRoundRect(x, y, ICON, ICON, 34, grey(ICON_TILE));
    String badge, name = tr(T_SETTINGS);
    if (i == (int)apps.size()) {
      drawGear(x + ICON / 2, y + ICON / 2);
    } else {
      name = apps[i].name;
      String e = "-";
      if (SD.exists(appDir(apps[i].id) + "/icon.lua")) {
        d.setClipRect(x, y, ICON, ICON);
        e = runScript(apps[i], "icon.lua", {x, y, ICON}, &badge, 3000);
        d.clearClipRect();
      }
      if (e.length()) {  // no icon: the first letter
        d.fillRoundRect(x, y, ICON, ICON, 34, grey(ICON_TILE));
        uint32_t n = 0;
        utf8Next(name.c_str(), n, name.length());
        TextStyle st;
        st.size = 4;
        st.align = st.valign = 1;
        drawStyled(name.substring(0, n), x + ICON / 2, y + ICON / 2, st);
      }
    }
    drawText(name, 0, x + ICON / 2, y + ICON + 36, ICON + 20, 1);
    if (badge.length() && badge != "0") {
      int cx = x + ICON - 14, cy = y + 6;
      int hw = max(24, mixedWidth(badge.c_str(), 0, badge.length(), 0) / 2 + 12);
      d.fillRoundRect(cx - hw - 4, cy - 28, 2 * hw + 8, 56, 28, TFT_WHITE);
      d.fillRoundRect(cx - hw, cy - 24, 2 * hw, 48, 24, TFT_BLACK);
      drawText(badge, 0, cx, cy + 8, 100, 1, 0xFFFFFF);
    }
  }
  if (homePages() > 1) {
    for (int p = 0; p < homePages(); p++) {
      int cx = W / 2 + (2 * p - homePages() + 1) * 18;
      if (p == homePage) d.fillCircle(cx, H - 70, 8, TFT_BLACK); else d.drawCircle(cx, H - 70, 8, TFT_BLACK);
    }
  }
  if (apps.empty()) {
    drawText(tr(sdOk ? T_NO_APPS : T_NO_SD), 2, W / 2, 480, W - 40, 1);
    drawText(tr(sdOk ? T_INSTALL_WEB : T_INSERT_SD), 0, W / 2, 530, W - 40, 1);
    if (sdOk) drawText(shownIp.length() ? "http://" + shownIp + "/" : String("http://lernilo.local/"), 1, W / 2, 580, W - 40, 1);
  }
  d.endWrite();
}

void showHome() {
  closeApp();
  screen = SCR_HOME;
  drawHome();
}

void handleHome(const m5::touch_detail_t& t) {
  if (t.wasFlicked() || t.wasDragged()) {
    int dx = t.distanceX();
    int p = constrain(homePage + (dx < -60 ? 1 : dx > 60 ? -1 : 0), 0, homePages() - 1);
    if (p != homePage) { homePage = p; drawHome(); }
    return;
  }
  if (!t.wasClicked() || t.y < HEADER_H) return;
  for (int k = 0; k < HOME_N; k++) {
    int i = homePage * HOME_N + k;
    if (i > (int)apps.size()) return;
    if (!inRect(t.x, t.y, iconX(k) - 10, iconY(k) - 20, ICON + 20, ICON + 75)) continue;
    if (i == (int)apps.size()) showSettings();
    else { String id = apps[i].id; openApp(id); }
    return;
  }
}

// ---------- sleep screen ----------
// Drawn by the app chosen in the settings (its sleep.lua); it stays on the e-ink while off.
void drawSleepFooter(const char* text) {
  auto& d = M5.Display;
  d.fillRect(0, H - 90, W, 90, TFT_WHITE);
  d.drawFastHLine(40, H - 90, W - 80, TFT_LIGHTGREY);
  TextStyle st;
  st.align = st.valign = 1;
  st.color = grey(123);
  drawStyled(text, W / 2, H - 45, st);
}

void drawSleepScreen(const char* footer) {
  auto& d = M5.Display;
  beginScreen(true);
  d.fillScreen(TFT_WHITE);
  AppInfo* a = findApp(sleepApp);
  if (!a || !a->sleepScreen || runScript(*a, "sleep.lua", {H - 90}, nullptr, 8000).length()) {
    d.fillScreen(TFT_WHITE);
    drawText("Lernilo", 3, W / 2, 400, W - 40, 1);
    if (timeValid()) drawText(dayToDate(todayNum()), 1, W / 2, 470, W - 40, 1);
  }
  drawSleepFooter(footer);
  d.endWrite();
  d.waitDisplay();
}

// Remember what was open when going to sleep, to continue there after switching on.
void saveResume() {
  if (front.L) appEvent("save");
  prefs.begin("ui", false);
  prefs.putString("resumeapp", front.L ? front.id : String());
  prefs.end();
}

void startFirstScreen() {
  prefs.begin("ui", false);
  String id = prefs.getString("resumeapp", "");
  prefs.remove("resumeapp");  // only once, so an app that fails can't block starting
  prefs.end();
  if (id.length() && findApp(id)) openApp(id, true);
  else showHome();
}

// ---------- web: app pages and app requests ----------
String mimeOf(const String& p) {
  static const char* const M[][2] = {{".html", "text/html; charset=utf-8"}, {".css", "text/css"}, {".js", "text/javascript"},
    {".json", "application/json"}, {".png", "image/png"}, {".jpg", "image/jpeg"}, {".svg", "image/svg+xml"}, {".txt", "text/plain; charset=utf-8"}};
  for (auto& m : M) if (p.endsWith(m[0])) return m[1];
  return "application/octet-stream";
}

String upPath, upErr;   // file sent with a request to an app (multipart)
size_t upSize = 0;
File upFile;

class AppWeb : public RequestHandler {
  // The app that owns a web address: exactly its page=, a file below it, or an api= prefix.
  AppInfo* owner(const String& uri, bool& api) {
    for (auto& a : apps) {
      for (auto& p : a.api) if (uri == p || uri.startsWith(p + "/")) { api = true; return &a; }
      if (a.page.length() > 1 && (uri == a.page || uri.startsWith(a.page + "/"))) { api = false; return &a; }
    }
    return nullptr;
  }

 public:
  bool canHandle(HTTPMethod m, const String& uri) override {
    bool api;
    AppInfo* a = owner(uri, api);
    return a && (api || m == HTTP_GET);
  }
  bool canHandle(WebServer&, HTTPMethod m, const String& uri) override { return canHandle(m, uri); }
  bool canUpload(const String& uri) override { bool api; return owner(uri, api) && api; }
  bool canUpload(WebServer&, const String& uri) override { return canUpload(uri); }

  void upload(WebServer&, const String& uri, HTTPUpload& up) override {
    lastActivity = millis();
    if (up.status == UPLOAD_FILE_START) {
      bool api;
      AppInfo* a = owner(uri, api);
      upErr = "";
      upSize = 0;
      if (!a || !sdOk) { upErr = tr(T_NO_SD_IN); return; }
      upPath = appDir(a->id) + "/data/.upload";
      upFile = SD.open(upPath, FILE_WRITE);
      if (!upFile) upErr = tr(T_SD_WRITE);
    } else if (up.status == UPLOAD_FILE_WRITE) {
      if (upErr.length()) return;
      upSize += up.currentSize;
      if (upSize > MAX_DOC) upErr = tr(T_FILE_BIG);
      else if (upFile.write(up.buf, up.currentSize) != up.currentSize) upErr = tr(T_SD_FULL);
    } else {
      if (upFile) upFile.close();
      if (up.status == UPLOAD_FILE_ABORTED) { SD.remove(upPath); upPath = ""; }
    }
  }

  bool handle(WebServer& s, HTTPMethod m, const String& uri) override {
    bool api = false;
    AppInfo* found = owner(uri, api);
    if (!found) return false;
    AppInfo info = *found;
    lastActivity = millis();
    if (!api) return sendFile(s, info, uri.substring(info.page.length()));

    String up = upPath, err = upErr;
    upPath = upErr = "";
    if (err.length()) {
      if (up.length()) SD.remove(up);
      s.send(400, "text/plain; charset=utf-8", err);
      return true;
    }
    LuaApp a;
    a.id = info.id;
    a.access = info.access;
    String e = luaStart(a);
    if (!e.length()) {
      // the script returns a function; call it with the request
      lua_State* L = a.L;
      lua_pushstring(L, "web");
      lua_newtable(L);
      auto field = [&](const char* k, const String& v) { lua_pushlstring(L, v.c_str(), v.length()); lua_setfield(L, -2, k); };
      field("path", uri);
      field("method", m == HTTP_GET ? "GET" : m == HTTP_POST ? "POST" : m == HTTP_PUT ? "PUT" : m == HTTP_DELETE ? "DELETE" : "OTHER");
      field("body", s.arg("plain"));
      if (up.length()) field("file", ".upload");
      lua_newtable(L);
      for (int i = 0; i < s.args(); i++) if (s.argName(i) != "plain") field(s.argName(i).c_str(), s.arg(i));
      lua_setfield(L, -2, "args");
      e = luaEvent(a, 2, 4, 20000);
    }
    if (e.length()) {
      logLine(info.id + "/web.lua: " + e);
      s.send(500, "text/plain; charset=utf-8", tr(T_APP_ERROR) + e);
    } else {
      lua_State* L = a.L;  // status, body, type, headers
      size_t n = 0;
      const char* body = lua_tolstring(L, 2, &n);
      const char* type = lua_tostring(L, 3);
      if (lua_istable(L, 4)) {
        for (lua_pushnil(L); lua_next(L, 4); lua_pop(L, 1)) {
          if (lua_type(L, -2) == LUA_TSTRING && lua_isstring(L, -1)) s.sendHeader(lua_tostring(L, -2), lua_tostring(L, -1));
        }
      }
      s.sendHeader("Cache-Control", "no-store");
      int code = lua_tointeger(L, 1);
      s.setContentLength(n);
      s.send(code >= 100 && code < 600 ? code : 200, type ? type : "text/plain; charset=utf-8", "");
      for (size_t at = 0; at < n; at += 8192) s.sendContent(body + at, min<size_t>(8192, n - at));
    }
    luaClose(a);
    if (up.length() && SD.exists(up)) SD.remove(up);  // the app didn't take the file
    if (m != HTTP_GET) {
      if (front.L && front.id == info.id && screen == SCR_APP) appEvent("changed");
      else if (front.L && front.id == info.id) appChanged = true;  // tell it when it's back on screen
      else if (screen == SCR_HOME) homeChanged = true;             // its badge may have changed
    }
    return true;
  }

  bool sendFile(WebServer& s, const AppInfo& info, String rest) {
    if (rest.length() == 0 || rest == "/") rest = "/index.html";
    String path = appDir(info.id) + "/web" + rest;
    File f;
    if (rest.indexOf("..") < 0) f = SD.open(path, FILE_READ);
    if (!f || f.isDirectory()) { s.send(404, "text/plain; charset=utf-8", tr(T_NOT_FOUND)); return true; }
    s.streamFile(f, mimeOf(path));
    return true;
  }

  static bool appChanged, homeChanged;
};
bool AppWeb::appChanged = false, AppWeb::homeChanged = false;

void checkAppsChanged() {  // from loop()
  if (AppWeb::appChanged && screen == SCR_APP) { AppWeb::appChanged = false; appEvent("changed"); }
  if (AppWeb::homeChanged) { AppWeb::homeChanged = false; if (screen == SCR_HOME) drawHome(); }
}

// ---------- web: installing apps ----------
// GET  /                       page of the OS (ospage.h)
// GET  /api/apps               JSON list
// The others need ?key=<key from the settings>:
// POST /api/apps/file?app=<id>&path=<name>   one file (multipart)
// POST /api/apps/finish?app=<id>             body: all file names, one per line; other files are removed
// POST /api/apps/open?app=<id>               open it (or restart it)
// POST /api/apps/remove?app=<id>             remove the app and its data
// GET  /api/log[?clear=1]                    print() output and errors
// GET  /api/screen                           the screen as a PGM image
// POST /api/touch?x=&y=[&x2=&y2=][&ms=]      simulated tap, swipe or long press
// POST /api/fonts                            assets/fonts.bin (multipart)
int wrongKeys = 0;
uint32_t wrongKeyAt = 0;
bool keyOk() {  // at most 5 wrong keys a minute
  if (wrongKeys >= 5 && millis() - wrongKeyAt < 60000) return false;
  if (wrongKeys >= 5) wrongKeys = 0;
  if (otaKey.length() == 6 && server.arg("key") == otaKey) { wrongKeys = 0; return true; }
  wrongKeys++;
  wrongKeyAt = millis();
  return false;
}
bool needKey() {
  lastActivity = millis();
  if (keyOk()) return true;
  server.send(403, "text/plain; charset=utf-8", tr(wrongKeys >= 5 ? T_MANY_KEYS : T_WRONG_KEY));
  return false;
}
void reply(int code, const String& s) { server.send(code, "text/plain; charset=utf-8", s); }

bool validAppFile(const String& p) {
  if (p.length() == 0 || p.length() > 100 || p.indexOf("..") >= 0 || p.indexOf("//") >= 0 || p[0] == '/' || p[0] == '.' || p.startsWith("data/") || p.endsWith("/")) return false;
  for (size_t i = 0; i < p.length(); i++) if (!isalnum((uint8_t)p[i]) && !strchr("._-/", p[i])) return false;
  return true;
}

// Deletes what is in a folder, except the files in keep and (at the top) data/.
void cleanDir(const String& dir, const String& rel, const std::set<String>* keep) {
  std::vector<std::pair<String, bool>> es;
  {
    File d = SD.open(dir);
    while (d) {
      File f = d.openNextFile();
      if (!f) break;
      String n = f.name();
      es.push_back({n.substring(n.lastIndexOf('/') + 1), f.isDirectory()});
    }
  }
  for (auto& e : es) {
    String r = rel + e.first, p = dir + "/" + e.first;
    if (e.second) {
      if (keep && r == "data") continue;
      cleanDir(p, r + "/", keep);
      SD.rmdir(p);  // stays when it isn't empty
    } else if (!keep || !keep->count(r)) {
      SD.remove(p);
    }
  }
}

std::vector<m5::touch_detail_t> simTouch;  // played back by loop()

void simulateTouch(int x, int y, int x2, int y2, int ms) {
  int steps = max(x == x2 && y == y2 ? 1 : 12, ms / 10);
  m5::touch_detail_t t;
  t.base_x = t.prev_x = t.x = x;
  t.base_y = t.prev_y = t.y = y;
  bool moved = x != x2 || y != y2;
  t.state = m5::touch_state_t::touch_begin;
  simTouch.push_back(t);
  for (int i = 1; i <= steps; i++) {
    t.prev_x = t.x;
    t.prev_y = t.y;
    t.x = x + (x2 - x) * i / steps;
    t.y = y + (y2 - y) * i / steps;
    t.state = moved ? m5::touch_state_t::drag : m5::touch_state_t::touch;
    simTouch.push_back(t);
  }
  t.state = moved ? m5::touch_state_t::drag_end : m5::touch_state_t::touch_end;
  simTouch.push_back(t);
  std::reverse(simTouch.begin(), simTouch.end());  // taken from the back
}

String instErr;
String instPath;
File instFile;
bool fontUp = false;
uint32_t fontAt = 0;
uint8_t fontFirst[32];

void setupAppServer() {
  instErr = tr(T_NO_FILE);
  server.on("/api/apps", HTTP_GET, []() {
    lastActivity = millis();
    String j = "[";
    for (auto& a : apps) {
      if (j.length() > 1) j += ",";
      j += "{\"id\":\"" + a.id + "\",\"name\":\"" + jsonEscape(a.name) + "\",\"version\":\"" + jsonEscape(a.version) + "\",\"page\":\"" +
           jsonEscape(a.page) + "\",\"running\":" + (front.L && front.id == a.id ? "true" : "false") + "}";
    }
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json; charset=utf-8", j + "]");
  });

  server.on("/api/apps/file", HTTP_POST, []() {
    lastActivity = millis();
    String e = instErr;
    instErr = tr(T_NO_FILE);
    if (e.length()) { if (instPath.length()) SD.remove(instPath + ".tmp"); instPath = ""; reply(e == tr(T_WRONG_KEY) ? 403 : 400, e); return; }
    SD.remove(instPath);
    bool ok = SD.rename(instPath + ".tmp", instPath);
    instPath = "";
    reply(ok ? 200 : 500, ok ? "ok" : tr(T_FILE_SAVE));
  }, []() {
    HTTPUpload& up = server.upload();
    lastActivity = millis();
    if (up.status == UPLOAD_FILE_START) {
      String id = server.arg("app"), p = server.arg("path");
      instErr = "";
      instPath = "";
      if (!keyOk()) { instErr = tr(T_WRONG_KEY); return; }
      if (!sdOk) { instErr = tr(T_NO_SD_IN); return; }
      if (!validAppId(id) || !validAppFile(p)) { instErr = tr(T_BAD_NAME); return; }
      instPath = appDir(id) + "/" + p;
      for (int i = 1; (i = instPath.indexOf('/', i)) > 0; i++) {
        String d = instPath.substring(0, i);
        if (!SD.exists(d)) SD.mkdir(d);
      }
      instFile = SD.open(instPath + ".tmp", FILE_WRITE);
      if (!instFile) instErr = tr(T_SD_WRITE);
    } else if (up.status == UPLOAD_FILE_WRITE) {
      if (!instErr.length() && instFile.write(up.buf, up.currentSize) != up.currentSize) instErr = tr(T_SD_FULL);
    } else {
      if (instFile) instFile.close();
      if (up.status == UPLOAD_FILE_ABORTED) { if (instPath.length()) SD.remove(instPath + ".tmp"); instPath = ""; instErr = tr(T_NO_FILE); }
    }
  });

  server.on("/api/apps/finish", HTTP_POST, []() {
    if (!needKey()) return;
    String id = server.arg("app"), body = server.arg("plain") + "\n";
    std::set<String> keep;
    for (int pos = 0, nl; (nl = body.indexOf('\n', pos)) >= 0; pos = nl + 1) {
      String n = body.substring(pos, nl);
      n.trim();
      if (n.length()) keep.insert(n);
    }
    if (!validAppId(id) || !keep.count("main.lua")) { reply(400, tr(T_NEED_MAIN)); return; }
    for (auto& n : keep) if (!SD.exists(appDir(id) + "/" + n)) { reply(400, tr(T_FILE_MISSING) + n); return; }
    cleanDir(appDir(id), "", &keep);
    scanApps();
    reply(200, "ok");
    if (screen == SCR_HOME) AppWeb::homeChanged = true;
  });

  server.on("/api/apps/open", HTTP_POST, []() {
    if (!needKey()) return;
    String id = server.arg("app");
    if (!findApp(id)) { reply(404, tr(T_APP_UNKNOWN)); return; }
    openApp(id);
    reply(screen == SCR_ERROR ? 500 : 200, screen == SCR_ERROR ? appError : String("ok"));
  });

  server.on("/api/apps/remove", HTTP_POST, []() {
    if (!needKey()) return;
    String id = server.arg("app");
    if (!validAppId(id) || !SD.exists(appDir(id))) { reply(404, tr(T_APP_UNKNOWN)); return; }
    bool wasFront = front.id == id;
    if (wasFront) closeApp();
    cleanDir(appDir(id), "", nullptr);
    SD.rmdir(appDir(id));
    scanApps();
    reply(200, "ok");
    if (wasFront || screen == SCR_HOME) showHome();
  });

  server.on("/api/log", HTTP_GET, []() {
    if (!needKey()) return;
    String s = appLog;
    if (server.hasArg("clear")) appLog = "";
    if (server.hasArg("status")) {
      s += "app=" + (front.L ? front.id : String("-")) + " screen=" + String((int)screen) + " luaMemory=" + String(front.used) +
           " heap=" + String(ESP.getFreeHeap()) + " minHeap=" + String(ESP.getMinFreeHeap()) + " psram=" + String(ESP.getFreePsram()) +
           " stackLeft=" + String(uxTaskGetStackHighWaterMark(nullptr)) + "\n";
    }
    reply(200, s);
  });

  server.on("/api/screen", HTTP_GET, []() {
    if (!needKey()) return;
    if (screen == SCR_WIFI_PASS) { reply(403, "no pictures of the WiFi password screen"); return; }
    char head[32];
    int n = snprintf(head, sizeof(head), "P5\n%d %d\n255\n", W, H);
    server.setContentLength(n + W * H);
    server.send(200, "image/x-portable-graymap", "");
    server.sendContent(head, n);
    std::vector<lgfx::rgb888_t> row(W);
    const int N = 32;  // lines per packet
    std::vector<char> g(W * N);
    for (int y = 0; y < H; y++) {
      M5.Display.readRect(0, y, W, 1, row.data());
      for (int x = 0; x < W; x++) g[(y % N) * W + x] = row[x].g;
      if (y % N == N - 1 || y == H - 1) server.sendContent(g.data(), (y % N + 1) * W);
    }
  });

  server.on("/api/touch", HTTP_POST, []() {
    if (!needKey()) return;
    if (!simTouch.empty()) { reply(409, "busy"); return; }
    int x = constrain((int)server.arg("x").toInt(), 0, W - 1), y = constrain((int)server.arg("y").toInt(), 0, H - 1);
    int x2 = server.hasArg("x2") ? constrain((int)server.arg("x2").toInt(), 0, W - 1) : x;
    int y2 = server.hasArg("y2") ? constrain((int)server.arg("y2").toInt(), 0, H - 1) : y;
    simulateTouch(x, y, x2, y2, constrain((int)server.arg("ms").toInt(), 0, 3000));
    reply(200, "ok");
  });

  server.on("/api/fonts", HTTP_POST, []() {
    if (!fontUp) { reply(400, instErr); instErr = tr(T_NO_FILE); return; }
    fontUp = false;
    bool ok = esp_partition_write(fontPartition(), FONT_AT, fontFirst, sizeof(fontFirst)) == ESP_OK && loadFonts();
    reply(ok ? 200 : 500, ok ? "ok" : "Bad font file.");
    if (screen == SCR_HOME) AppWeb::homeChanged = true;
  }, []() {
    HTTPUpload& up = server.upload();
    auto* part = fontPartition();
    lastActivity = millis();
    if (up.status == UPLOAD_FILE_START) {
      fontUp = false;
      if (!keyOk()) { instErr = tr(T_WRONG_KEY); return; }
      if (!part) { instErr = "No font area."; return; }
      if (!strcmp(fontState(), "other")) { instErr = "The font area holds something else."; return; }
      unloadFonts();
      fontUp = true;
      fontAt = 0;
    } else if (up.status == UPLOAD_FILE_WRITE && fontUp) {
      // the first 32 bytes (the header) are written last
      uint32_t end = fontAt + up.currentSize;
      if (end > part->size - FONT_AT) { fontUp = false; instErr = tr(T_FILE_BIG); return; }
      for (uint32_t s = (fontAt + 4095) / 4096 * 4096; s < end; s += 4096) esp_partition_erase_range(part, FONT_AT + s, 4096);
      uint32_t skip = 0;
      if (fontAt < sizeof(fontFirst)) {
        skip = min<uint32_t>(sizeof(fontFirst) - fontAt, up.currentSize);
        memcpy(fontFirst + fontAt, up.buf, skip);
      }
      if (up.currentSize > skip && esp_partition_write(part, FONT_AT + fontAt + skip, up.buf + skip, up.currentSize - skip) != ESP_OK) {
        fontUp = false;
        instErr = "Error while writing.";
      }
      fontAt = end;
    } else if (up.status == UPLOAD_FILE_ABORTED) {
      fontUp = false;
      loadFonts();
    }
  });
#ifdef LERNILO_DEBUG  // read the font area, to see what is in it: ?key=&at=&n=
  server.on("/api/fonts", HTTP_GET, []() {
    if (!needKey()) return;
    auto* part = fontPartition();
    uint32_t at = strtoul(server.arg("at").c_str(), nullptr, 10), n = strtoul(server.arg("n").c_str(), nullptr, 10);
    if (!part || at > part->size || n > part->size - at) { reply(400, "range"); return; }
    std::vector<uint8_t> b(8192);
    server.setContentLength(n);
    server.send(200, "application/octet-stream", "");
    while (n > 0) {
      uint32_t k = min<uint32_t>(n, b.size());
      if (esp_partition_read(part, at, b.data(), k) != ESP_OK) break;
      server.sendContent((const char*)b.data(), k);
      at += k;
      n -= k;
    }
  });
#endif
  server.addHandler(new AppWeb());
}
