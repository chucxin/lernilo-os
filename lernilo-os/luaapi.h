// Lua runtime for apps: the functions apps can call, and safe calling with a memory
// limit, a time limit and error reports. The Lua side of the API is in prelude.h; the
// documentation for app developers is APP-GUIDE.md.
#pragma once
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include "prelude.h"
#include "textdoc.h"
extern "C" {
#include "src/lua/lua.h"
#include "src/lua/lauxlib.h"
#include "src/lua/lualib.h"
}

const char* APPS_DIR = "/apoj";
const size_t LUA_MEM_MAX = 4 * 1024 * 1024;  // per script
extern const uint8_t caBundle[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t caBundleEnd[] asm("_binary_x509_crt_bundle_end");

// ---------- log (GET /api/log) ----------
String appLog;
void logLine(const String& s) {
  appLog += clockText() + " " + s + "\n";
  if (appLog.length() > 6000) {
    int nl = appLog.indexOf('\n', appLog.length() - 5000);
    appLog = appLog.substring(nl + 1);
  }
}

// One script environment: the app on screen, or a short-lived icon / sleep / web script.
struct LuaApp {
  lua_State* L = nullptr;
  String id;                   // app folder name
  std::vector<String> access;  // absolute paths the app may use besides its data folder
  int eventRef = LUA_NOREF;
  size_t used = 0;
  uint32_t deadline = 0;       // millis() when the running call is stopped
  int64_t wake = -1;           // millis() of the next timer, -1 = none
  int painting = 0;
  bool onScreen = false;       // the app in front (may redraw the bar, go home...)
};

bool appFullscreen = false;    // the app in front hides the top bar
bool appWantsHome = false;
uint32_t keepAwakeUntil = 0;

LuaApp& self(lua_State* L) { return **(LuaApp**)lua_getextraspace(L); }

void* luaAlloc(void* ud, void* p, size_t osize, size_t nsize) {
  auto* a = (LuaApp*)ud;
  if (!p) osize = 0;
  if (nsize == 0) {
    free(p);
    a->used -= osize;
    return nullptr;
  }
  if (nsize > osize && a->used + nsize - osize > LUA_MEM_MAX) return nullptr;
  void* q = heap_caps_realloc(p, nsize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (q) a->used += nsize - osize;
  return q;
}

void luaTimeHook(lua_State* L, lua_Debug*) {
  if ((int32_t)(millis() - self(L).deadline) <= 0) return;
  // From now on every instruction fails, so a script can't catch the error and go on.
  lua_sethook(L, luaTimeHook, LUA_MASKCOUNT, 1);
  luaL_error(L, "the script took too long and was stopped");
}

// Time spent waiting (network, layout) doesn't count against the script.
struct NotCounted {
  LuaApp& a;
  uint32_t t0 = millis();
  NotCounted(lua_State* L) : a(self(L)) {}
  ~NotCounted() { a.deadline += millis() - t0; lastActivity = millis(); }
};

// ---------- argument helpers ----------
// Note: luaL_error jumps out without running destructors, so arguments are checked
// before any String or File is made.
int argI(lua_State* L, int i) {
  double v = luaL_checknumber(L, i);
  return v < -10000 ? -10000 : v > 10000 ? 10000 : (int)floor(v + 0.5);
}
int optI(lua_State* L, int i, int def) { return lua_isnoneornil(L, i) ? def : argI(L, i); }
const int ICON_TILE = 221;  // grey of the icon tiles on the home screen
uint32_t grey(int g) { g = constrain(g, 0, 255); return g * 0x010101u; }
uint32_t optColor(lua_State* L, int i) { return grey(optI(L, i, 0)); }

void fieldOption(lua_State* L, int t, const char* key, const char* const* names, int& out) {
  if (lua_getfield(L, t, key) != LUA_TNIL) {
    const char* s = lua_tostring(L, -1);
    int k = 0;
    while (names[k] && (!s || strcmp(names[k], s))) k++;
    if (!names[k]) luaL_error(L, "bad text option %s = %s", key, s ? s : "?");
    out = k;
  }
  lua_pop(L, 1);
}

TextStyle argStyle(lua_State* L, int i, int* lines = nullptr) {
  static const char* const AL[] = {"left", "center", "right", nullptr};
  static const char* const VA[] = {"top", "middle", "bottom", "baseline", nullptr};
  static const char* const FO[] = {"ui", "book", nullptr};
  TextStyle st;
  if (lua_isnoneornil(L, i)) return st;
  luaL_checktype(L, i, LUA_TTABLE);
  int font = 0;
  fieldOption(L, i, "align", AL, st.align);
  fieldOption(L, i, "valign", VA, st.valign);
  fieldOption(L, i, "font", FO, font);
  st.book = font == 1;
  if (lua_getfield(L, i, "size") == LUA_TNUMBER) st.size = constrain((float)lua_tonumber(L, -1), 0.5f, 20.0f);
  if (st.book) st.size = constrain((int)st.size, 1, 4) - 1;
  lua_getfield(L, i, "color");
  st.color = grey(lua_tointeger(L, -1));
  lua_getfield(L, i, "max");
  st.maxW = constrain((int)lua_tonumber(L, -1), 0, 5000);
  if (lines) { lua_getfield(L, i, "lines"); *lines = constrain((int)lua_tonumber(L, -1), 0, 500); lua_pop(L, 1); }
  lua_pop(L, 3);
  return st;
}

const char* argStr(lua_State* L, int i) { return luaL_tolstring(L, i, nullptr); }  // leaves it on the stack

// ---------- gfx ----------
int gClear(lua_State* L) { M5.Display.fillScreen(grey(optI(L, 1, 255))); return 0; }
int gRect(lua_State* L) {
  int x = argI(L, 1), y = argI(L, 2), w = argI(L, 3), h = argI(L, 4), r = optI(L, 6, 0);
  uint32_t c = optColor(L, 5);
  if (w <= 0 || h <= 0) return 0;
  if (r > 0) M5.Display.fillRoundRect(x, y, w, h, min(r, min(w, h) / 2), c);
  else M5.Display.fillRect(x, y, w, h, c);
  return 0;
}
int gFrame(lua_State* L) {
  int x = argI(L, 1), y = argI(L, 2), w = argI(L, 3), h = argI(L, 4), r = optI(L, 6, 0), t = optI(L, 7, 2);
  uint32_t c = optColor(L, 5);
  for (int i = 0; i < t && w - 2 * i > 0 && h - 2 * i > 0; i++) {
    int ri = min(max(r - i, 0), min(w, h) / 2 - i);
    if (ri > 0) M5.Display.drawRoundRect(x + i, y + i, w - 2 * i, h - 2 * i, ri, c);
    else M5.Display.drawRect(x + i, y + i, w - 2 * i, h - 2 * i, c);
  }
  return 0;
}
int gLine(lua_State* L) {
  int x0 = argI(L, 1), y0 = argI(L, 2), x1 = argI(L, 3), y1 = argI(L, 4);
  float w = luaL_optnumber(L, 5, 2);
  uint32_t c = optColor(L, 6);
  if (w <= 1) M5.Display.drawLine(x0, y0, x1, y1, c);
  else if (x0 == x1 && y0 == y1) M5.Display.fillCircle(x0, y0, w / 2, c);
  else M5.Display.drawWideLine(x0, y0, x1, y1, w / 2, c);
  return 0;
}
int gCircle(lua_State* L) {
  int x = argI(L, 1), y = argI(L, 2), r = argI(L, 3);
  if (r >= 0) M5.Display.fillCircle(x, y, r, optColor(L, 4));
  return 0;
}
int gRing(lua_State* L) {
  int x = argI(L, 1), y = argI(L, 2), r = argI(L, 3), t = optI(L, 5, 2);
  uint32_t c = optColor(L, 4);
  if (r > 0) M5.Display.fillArc(x, y, max(0, r - t), r, 0, 360, c);
  return 0;
}
int gArc(lua_State* L) {
  M5.Display.fillArc(argI(L, 1), argI(L, 2), max(0, argI(L, 3)), max(0, argI(L, 4)), (float)luaL_checknumber(L, 5),
                     (float)luaL_checknumber(L, 6), optColor(L, 7));
  return 0;
}
int gTriangle(lua_State* L) {
  M5.Display.fillTriangle(argI(L, 1), argI(L, 2), argI(L, 3), argI(L, 4), argI(L, 5), argI(L, 6), optColor(L, 7));
  return 0;
}
int gText(lua_State* L) {
  int x = argI(L, 2), y = argI(L, 3);
  TextStyle st = argStyle(L, 4);
  const char* s = argStr(L, 1);
  int w = drawStyled(s, x, y, st);
  lua_pushinteger(L, w);
  return 1;
}
int gWidth(lua_State* L) {
  TextStyle st = argStyle(L, 2);
  int w = textW(argStr(L, 1), st);
  lua_pushinteger(L, w);
  return 1;
}
int gLineHeight(lua_State* L) { lua_pushinteger(L, argStyle(L, 1).lineH()); return 1; }
int gWrap(lua_State* L) {
  int w = argI(L, 2), n = 0;
  TextStyle st = argStyle(L, 3, &n);
  const char* s = argStr(L, 1);
  if (w < 10) return luaL_error(L, "gfx.wrap: the width is too small");
  auto lines = wrapStyled(s, st, w, n);
  lua_createtable(L, lines.size(), 0);
  for (size_t i = 0; i < lines.size(); i++) {
    lua_pushlstring(L, lines[i].c_str(), lines[i].length());
    lua_rawseti(L, -2, i + 1);
  }
  return 1;
}

// ---------- files ----------
// Relative names are in the app's data folder; absolute ones must be listed in the
// app's app.txt ("access="). Returns nullptr when not allowed.
bool hasParentDir(const char* p) {  // a ".." part ("Wait... what.txt" is fine)
  for (const char* q = p; (q = strstr(q, "..")); q += 2) {
    if ((q == p || q[-1] == '/') && (q[2] == 0 || q[2] == '/')) return true;
  }
  return false;
}
const char* appPath(LuaApp& a, const char* p) {
  static char buf[320];
  size_t n = strlen(p);
  if (n == 0 || n > 220 || hasParentDir(p) || strchr(p, '\\')) return nullptr;
  if (p[0] != '/') {
    snprintf(buf, sizeof(buf), "%s/%s/data/%s", APPS_DIR, a.id.c_str(), p);
    return buf;
  }
  for (auto& ok : a.access) {
    size_t k = ok.length();
    if (!strncmp(p, ok.c_str(), k) && (p[k] == 0 || p[k] == '/')) { strcpy(buf, p); return buf; }
  }
  return nullptr;
}
const char* argPath(lua_State* L, int i) {
  const char* name = luaL_checkstring(L, i);
  const char* p = appPath(self(L), name);
  if (!p) luaL_error(L, "no access to file %s", name);
  return p;
}
int fail(lua_State* L, const char* msg) { lua_pushnil(L); lua_pushstring(L, msg); return 2; }

// Pushes the whole file as a string, or returns false.
bool pushFile(lua_State* L, const char* path) {
  size_t n = 0;
  bool ok = false;
  { File f = SD.open(path, FILE_READ); if (f && !f.isDirectory()) { ok = true; n = f.size(); } }
  if (!ok || n > MAX_DOC) return false;
  luaL_Buffer b;
  char* p = luaL_buffinitsize(L, &b, n);
  size_t got = 0;
  {
    File f = SD.open(path, FILE_READ);
    while (f && got < n) {
      int r = f.read((uint8_t*)p + got, min<size_t>(n - got, 32768));
      if (r <= 0) break;
      got += r;
    }
  }
  luaL_pushresultsize(&b, got);
  if (got != n) lua_pop(L, 1);
  return got == n;
}

int fRead(lua_State* L) {
  const char* p = argPath(L, 1);
  if (!SD.exists(p)) {  // power was cut while replacing it: the new version is complete
    String tmp = String(p) + ".tmp";
    if (SD.exists(tmp)) SD.rename(tmp, p);
  }
  return pushFile(L, p) ? 1 : fail(L, "can't read the file");
}

// Writes to a temporary file first, so a power cut can't leave a half-written file.
bool writeWhole(const char* path, const char* data, size_t n) {
  String tmp = String(path) + ".tmp";
  {
    File f = SD.open(tmp, FILE_WRITE);
    if (!f) return false;
    size_t done = 0;
    while (done < n) {
      size_t w = f.write((const uint8_t*)data + done, min<size_t>(n - done, 16384));
      if (w == 0) break;
      done += w;
    }
    f.close();
    if (done != n) { SD.remove(tmp); return false; }
  }
  SD.remove(path);
  return SD.rename(tmp, path);
}
int fWrite(lua_State* L) {
  size_t n;
  const char* s = luaL_checklstring(L, 2, &n);
  if (!writeWhole(argPath(L, 1), s, n)) return fail(L, "can't write to the SD card");
  lua_pushboolean(L, 1);
  return 1;
}
int fAppend(lua_State* L) {
  size_t n;
  const char* s = luaL_checklstring(L, 2, &n);
  const char* p = argPath(L, 1);
  bool ok = false;
  { File f = SD.open(p, FILE_APPEND); ok = f && f.write((const uint8_t*)s, n) == n; }
  if (!ok) return fail(L, "can't write to the SD card");
  lua_pushboolean(L, 1);
  return 1;
}
int fExists(lua_State* L) { lua_pushboolean(L, SD.exists(argPath(L, 1))); return 1; }
int fRemove(lua_State* L) { lua_pushboolean(L, SD.remove(argPath(L, 1))); return 1; }
int fMkdir(lua_State* L) { const char* p = argPath(L, 1); lua_pushboolean(L, SD.exists(p) || SD.mkdir(p)); return 1; }
int fRename(lua_State* L) {
  char from[320];
  strcpy(from, argPath(L, 1));
  const char* to = argPath(L, 2);
  SD.remove(to);
  lua_pushboolean(L, SD.rename(from, to));
  return 1;
}
int fList(lua_State* L) {
  const char* p = lua_isnoneornil(L, 1) ? appPath(self(L), ".") : argPath(L, 1);
  if (lua_isnoneornil(L, 1)) { static char d[320]; strcpy(d, p); d[strlen(d) - 2] = 0; p = d; }
  struct E { String name; uint32_t size; bool dir; };
  std::vector<E> es;
  {
    File dir = SD.open(p);
    while (dir && dir.isDirectory()) {
      File f = dir.openNextFile();
      if (!f) break;
      String n = f.name();
      n = n.substring(n.lastIndexOf('/') + 1);
      if (!n.startsWith(".")) es.push_back({n, (uint32_t)f.size(), f.isDirectory()});
    }
  }
  std::sort(es.begin(), es.end(), [](const E& a, const E& b) { return a.name < b.name; });
  lua_createtable(L, es.size(), 0);
  for (size_t i = 0; i < es.size(); i++) {
    lua_createtable(L, 0, 3);
    lua_pushstring(L, es[i].name.c_str());
    lua_setfield(L, -2, "name");
    lua_pushinteger(L, es[i].size);
    lua_setfield(L, -2, "size");
    lua_pushboolean(L, es[i].dir);
    lua_setfield(L, -2, "dir");
    lua_rawseti(L, -2, i + 1);
  }
  return 1;
}

const char* assetPath(lua_State* L, int i) {
  static char buf[320];
  const char* n = luaL_checkstring(L, i);
  if (!*n || strlen(n) > 150 || hasParentDir(n) || n[0] == '/' || strchr(n, '\\')) luaL_error(L, "bad file name %s", n);
  snprintf(buf, sizeof(buf), "%s/%s/%s", APPS_DIR, self(L).id.c_str(), n);
  return buf;
}
int sAsset(lua_State* L) { return pushFile(L, assetPath(L, 1)) ? 1 : fail(L, "no such file in the app"); }

// gfx.image(name, x, y, maxW, maxH): PNG or JPG from the app folder, scaled down to fit
int gImage(lua_State* L) {
  int x = argI(L, 2), y = argI(L, 3), w = optI(L, 4, 0), h = optI(L, 5, 0);
  if (!pushFile(L, assetPath(L, 1)) && !pushFile(L, argPath(L, 1))) return luaL_error(L, "image not found: %s", lua_tostring(L, 1));
  size_t n;
  auto* p = (const uint8_t*)lua_tolstring(L, -1, &n);
  float scale = w > 0 || h > 0 ? 0.0f : 1.0f;  // 0 = fit
  bool ok = n > 4 && p[0] == 0x89 ? M5.Display.drawPng(p, n, x, y, w, h, 0, 0, scale, scale)
                                  : M5.Display.drawJpg(p, n, x, y, w, h, 0, 0, scale, scale);
  lua_pushboolean(L, ok);
  return 1;
}

// ---------- json ----------
struct JsonIn { const char *p, *end; };
void jsonWs(JsonIn& j) { while (j.p < j.end && (uint8_t)*j.p <= ' ') j.p++; }
bool jsonValue(lua_State* L, JsonIn& j, int depth);

bool jsonString(lua_State* L, JsonIn& j) {  // at the opening quote; pushes the string
  const char* s = ++j.p;
  while (j.p < j.end && *j.p != '"' && *j.p != '\\') j.p++;
  if (j.p < j.end && *j.p == '"') { lua_pushlstring(L, s, j.p++ - s); return true; }  // the usual case
  luaL_Buffer b;
  luaL_buffinit(L, &b);
  luaL_addlstring(&b, s, j.p - s);
  bool ok = false;
  while (j.p < j.end) {
    char c = *j.p++;
    if (c == '"') { ok = true; break; }
    if (c != '\\') { luaL_addchar(&b, c); continue; }
    if (j.p >= j.end) break;
    c = *j.p++;
    const char* e = strchr("n\nt\tr\rb\bf\f", c);
    if (c == 'u') {
      auto hex4 = [&](uint32_t& u) {
        if (j.end - j.p < 4) return false;
        char h[5] = {j.p[0], j.p[1], j.p[2], j.p[3], 0}, *stop;
        u = strtoul(h, &stop, 16);
        j.p += 4;
        return *stop == 0;
      };
      uint32_t u, v;
      if (!hex4(u)) break;
      if (u >= 0xD800 && u < 0xDC00 && j.end - j.p >= 6 && j.p[0] == '\\' && j.p[1] == 'u') {
        j.p += 2;
        if (!hex4(v)) break;
        u = 0x10000 + ((u - 0xD800) << 10) + ((v - 0xDC00) & 0x3FF);
      }
      char o[4];
      int n = 0;
      if (u < 0x80) o[n++] = u;
      else if (u < 0x800) { o[n++] = 0xC0 | u >> 6; o[n++] = 0x80 | (u & 63); }
      else if (u < 0x10000) { o[n++] = 0xE0 | u >> 12; o[n++] = 0x80 | (u >> 6 & 63); o[n++] = 0x80 | (u & 63); }
      else { o[n++] = 0xF0 | u >> 18; o[n++] = 0x80 | (u >> 12 & 63); o[n++] = 0x80 | (u >> 6 & 63); o[n++] = 0x80 | (u & 63); }
      luaL_addlstring(&b, o, n);
    } else if (c && e && strchr("ntrbf", c)) {
      luaL_addchar(&b, e[1]);
    } else {
      luaL_addchar(&b, c);
    }
  }
  luaL_pushresult(&b);
  return ok;
}

bool jsonValue(lua_State* L, JsonIn& j, int depth) {
  jsonWs(j);
  if (j.p >= j.end || depth > 40) return false;
  luaL_checkstack(L, 6, "json");
  char c = *j.p;
  if (c == '"') return jsonString(L, j);
  if (c == '{' || c == '[') {
    bool obj = c == '{';
    char close = obj ? '}' : ']';
    j.p++;
    lua_newtable(L);
    jsonWs(j);
    if (j.p < j.end && *j.p == close) { j.p++; return true; }
    for (lua_Integer i = 1;; i++) {
      jsonWs(j);
      if (obj) {
        if (j.p >= j.end || *j.p != '"' || !jsonString(L, j)) return false;
        jsonWs(j);
        if (j.p >= j.end || *j.p++ != ':') return false;
      }
      if (!jsonValue(L, j, depth + 1)) return false;
      if (obj) lua_rawset(L, -3); else lua_rawseti(L, -2, i);
      jsonWs(j);
      if (j.p >= j.end) return false;
      if (*j.p == ',') { j.p++; continue; }
      return *j.p++ == close;
    }
  }
  const char* s = j.p;
  while (j.p < j.end && (isalnum((uint8_t)*j.p) || strchr("+-.", *j.p))) j.p++;
  size_t n = j.p - s;
  char w[40];
  if (n == 0 || n >= sizeof(w)) return false;
  memcpy(w, s, n);
  w[n] = 0;
  if (!strcmp(w, "true")) lua_pushboolean(L, 1);
  else if (!strcmp(w, "false")) lua_pushboolean(L, 0);
  else if (!strcmp(w, "null")) lua_pushnil(L);
  else return (isdigit((uint8_t)w[0]) || w[0] == '-') && lua_stringtonumber(L, w) != 0;
  return true;
}
int jDecode(lua_State* L) {
  size_t n;
  const char* s = luaL_checklstring(L, 1, &n);
  JsonIn j = {s, s + n};
  int top = lua_gettop(L);
  bool ok = jsonValue(L, j, 0);
  if (ok) { jsonWs(j); ok = j.p == j.end; }
  if (ok) return 1;
  lua_settop(L, top);
  lua_pushnil(L);
  lua_pushfstring(L, "bad JSON at character %d", (int)(j.p - s) + 1);
  return 2;
}

// ---------- http ----------
struct MemStream : Stream {  // collects a reply in PSRAM, up to a limit
  char* buf = nullptr;
  size_t n = 0, cap = 0;
  const size_t MAX = 1024 * 1024;
  ~MemStream() { free(buf); }
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* p, size_t len) override {
    if (n + len > MAX) return 0;
    if (n + len > cap) {
      size_t c = max<size_t>(cap * 2, n + len + 4096);
      char* q = (char*)heap_caps_realloc(buf, c, MALLOC_CAP_SPIRAM);
      if (!q) return 0;
      buf = q;
      cap = c;
    }
    memcpy(buf + n, p, len);
    n += len;
    return len;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
};

// Returns the HTTP status, or 0 with an error text.
int httpDo(const char* url, const char* body, size_t bodyLen, std::vector<std::pair<String, String>>& heads, int timeoutMs,
           MemStream& out, String& err) {
  if (WiFi.status() != WL_CONNECTED) { err = "no WiFi"; return 0; }
  NetworkClient plain;
  NetworkClientSecure tls;
  HTTPClient http;
  bool https = !strncmp(url, "https://", 8);
  if (https) {
    tls.setCACertBundle(caBundle, caBundleEnd - caBundle);
    tls.setHandshakeTimeout(max(1, timeoutMs / 1000));
  }
  http.setConnectTimeout(timeoutMs);
  http.setTimeout(timeoutMs);
  http.setUserAgent("LerniloOS");
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  if (!(https ? http.begin(tls, url) : http.begin(plain, url))) { err = "bad address"; return 0; }
  for (auto& h : heads) http.addHeader(h.first, h.second);
  int code = body ? http.POST((uint8_t*)body, bodyLen) : http.GET();
  if (code <= 0) { err = HTTPClient::errorToString(code); http.end(); return 0; }
  int r = http.writeToStream(&out);
  http.end();
  if (r < 0 && http.getSize() != 0) { err = out.n + 4096 > out.MAX ? String("the reply is too big") : HTTPClient::errorToString(r); return 0; }
  return code;
}

int httpCall(lua_State* L, bool post) {
  const char* url = luaL_checkstring(L, 1);
  size_t n = 0;
  const char* body = post ? luaL_checklstring(L, 2, &n) : nullptr;
  int oi = post ? 3 : 2, timeout = 10000;
  if (strncmp(url, "http://", 7) && strncmp(url, "https://", 8)) return luaL_error(L, "the address must start with http:// or https://");
  MemStream* out = nullptr;
  int code;
  static String err;
  err = "";
  {
    std::vector<std::pair<String, String>> heads;
    if (lua_istable(L, oi)) {
      if (lua_getfield(L, oi, "timeout") == LUA_TNUMBER) timeout = constrain((int)(lua_tonumber(L, -1) * 1000), 1000, 30000);
      lua_pop(L, 1);
      if (lua_getfield(L, oi, "headers") == LUA_TTABLE) {
        for (lua_pushnil(L); lua_next(L, -2); lua_pop(L, 1)) {
          if (lua_type(L, -2) == LUA_TSTRING && lua_isstring(L, -1)) heads.push_back({lua_tostring(L, -2), lua_tostring(L, -1)});
        }
      }
      lua_pop(L, 1);
    }
    NotCounted pause(L);
    out = new MemStream();
    code = httpDo(url, body, n, heads, timeout, *out, err);
  }
  if (code == 0) { delete out; return fail(L, err.c_str()); }
  if (self(L).used + out->n + 65536 > LUA_MEM_MAX) { delete out; return fail(L, "not enough memory"); }
  lua_pushlstring(L, out->buf ? out->buf : "", out->n);
  delete out;
  lua_pushinteger(L, code);
  return 2;
}
int hGet(lua_State* L) { return httpCall(L, false); }
int hPost(lua_State* L) { return httpCall(L, true); }

// ---------- sys ----------
int sPrint(lua_State* L) {
  int n = lua_gettop(L);
  luaL_Buffer b;
  luaL_buffinit(L, &b);
  for (int i = 1; i <= n; i++) {
    luaL_tolstring(L, i, nullptr);
    if (i > 1) { luaL_addstring(&b, " "); }
    luaL_addvalue(&b);
  }
  luaL_pushresult(&b);
  logLine(self(L).id + ": " + String(lua_tostring(L, -1)).substring(0, 1000));
  return 0;
}
int sMillis(lua_State* L) { lua_pushinteger(L, millis()); return 1; }
int sToday(lua_State* L) { int d = todayNum(); if (d < 0) lua_pushnil(L); else lua_pushinteger(L, d); return 1; }
int sDayToDate(lua_State* L) { lua_pushstring(L, dayToDate(luaL_checkinteger(L, 1)).c_str()); return 1; }
int sDateToDay(lua_State* L) {
  int d = dateToDay(luaL_checkstring(L, 1));
  if (d < 0) lua_pushnil(L); else lua_pushinteger(L, d);
  return 1;
}
int sOnline(lua_State* L) { lua_pushboolean(L, WiFi.status() == WL_CONNECTED); return 1; }
int sIp(lua_State* L) { String ip = readIp(); if (ip.length()) lua_pushstring(L, ip.c_str()); else lua_pushnil(L); return 1; }
int sBattery(lua_State* L) {
  int level;
  bool ch;
  readBattery(level, ch);
  lua_pushinteger(L, level);
  lua_pushboolean(L, ch);
  return 2;
}
int sKeepAwake(lua_State* L) {
  double sec = constrain((double)luaL_checknumber(L, 1), 0.0, 7200.0);
  if (self(L).onScreen) keepAwakeUntil = millis() + (uint32_t)(sec * 1000);
  return 0;
}
int sBeep(lua_State* L) {
  M5.Speaker.tone(constrain(optI(L, 1, 2000), 50, 10000), constrain(optI(L, 2, 80), 10, 2000));
  return 0;
}
int sMemory(lua_State* L) { lua_pushinteger(L, self(L).used); lua_pushinteger(L, LUA_MEM_MAX); return 2; }

// ---------- textdoc ----------
#define DOC_MT "textdoc"
TextDoc& argDoc(lua_State* L) {
  auto** d = (TextDoc**)luaL_checkudata(L, 1, DOC_MT);
  if (!*d) luaL_error(L, "the document is closed");
  return **d;
}
int dGc(lua_State* L) {
  auto** d = (TextDoc**)luaL_checkudata(L, 1, DOC_MT);
  delete *d;
  *d = nullptr;
  return 0;
}
int dOpen(lua_State* L) {
  const char* p = argPath(L, 1);
  int size = 2;
  if (lua_istable(L, 2)) {
    if (lua_getfield(L, 2, "size") == LUA_TNUMBER) size = constrain((int)lua_tonumber(L, -1), 1, 4);
    lua_pop(L, 1);
  }
  auto** u = (TextDoc**)lua_newuserdatauv(L, sizeof(TextDoc*), 0);
  *u = nullptr;
  luaL_setmetatable(L, DOC_MT);
  const char* err;
  {
    NotCounted pause(L);
    *u = new TextDoc();
    (*u)->size = size - 1;
    err = (*u)->load(p);
    if (err) { delete *u; *u = nullptr; }
  }
  return err ? fail(L, err) : 1;
}
int dPages(lua_State* L) { lua_pushinteger(L, argDoc(L).pages.size()); return 1; }
int dLength(lua_State* L) { lua_pushinteger(L, argDoc(L).len); return 1; }
int dDraw(lua_State* L) {
  auto& d = argDoc(L);
  d.doPage(d.pages[constrain((int)luaL_checkinteger(L, 2), 1, (int)d.pages.size()) - 1], true);
  return 0;
}
int dOffset(lua_State* L) {
  auto& d = argDoc(L);
  lua_pushinteger(L, d.pages[constrain((int)luaL_checkinteger(L, 2), 1, (int)d.pages.size()) - 1]);
  return 1;
}
int dPageAt(lua_State* L) {
  auto& d = argDoc(L);
  lua_pushinteger(L, d.pageAt(max<lua_Integer>(0, luaL_checkinteger(L, 2))) + 1);
  return 1;
}
int dSetSize(lua_State* L) {
  auto& d = argDoc(L);
  d.size = constrain((int)luaL_checkinteger(L, 2), 1, 4) - 1;
  NotCounted pause(L);
  d.layout();
  return 0;
}
int dChapters(lua_State* L) {  // page numbers where a heading starts
  auto& d = argDoc(L);
  lua_newtable(L);
  int n = 0, last = -1;
  for (uint32_t c : d.chaps) {
    int p = d.pageAt(c);
    if (p == last) continue;
    last = p;
    lua_pushinteger(L, p + 1);
    lua_rawseti(L, -2, ++n);
  }
  return 1;
}

// ---------- private functions for the prelude ----------
int bBegin(lua_State* L) {
  const char* m = luaL_checkstring(L, 1);
  M5.Display.setEpdMode(m[0] == 'n' ? epd_mode_t::epd_fast : m[1] == 'u' ? epd_mode_t::epd_quality : epd_mode_t::epd_fastest);
  M5.Display.startWrite();
  self(L).painting++;
  return 0;
}
int bFinish(lua_State* L) {
  if (self(L).painting > 0) { self(L).painting--; M5.Display.endWrite(); }
  return 0;
}
int bBar(lua_State* L) { drawHeader(); return 0; }
int bButton(lua_State* L) {
  int x = argI(L, 1), y = argI(L, 2), w = argI(L, 3), h = argI(L, 4);
  bool filled = lua_toboolean(L, 6);
  float size = constrain((float)luaL_optnumber(L, 7, 1), 0.5f, 10.0f);
  drawButton(x, y, w, h, argStr(L, 5), filled, size);
  return 0;
}
int bFullscreen(lua_State* L) { if (self(L).onScreen) appFullscreen = lua_toboolean(L, 1); return 0; }
int bHome(lua_State* L) { if (self(L).onScreen) appWantsHome = true; return 0; }
int bTexts(lua_State* L) {  // the words of the keyboard
  lua_newtable(L);
  struct { const char* k; TextId t; } w[] = {{"cancel", T_CANCEL}, {"ok", T_OK}, {"space", T_KEY_SPACE}, {"delete", T_KEY_DELETE}};
  for (auto& e : w) { lua_pushstring(L, tr(e.t)); lua_setfield(L, -2, e.k); }
  return 1;
}
int sLang(lua_State* L) { lua_pushstring(L, LANGS[uiLang].code); return 1; }
int bWake(lua_State* L) { self(L).wake = (int64_t)luaL_checknumber(L, 1); return 0; }

// ---------- state ----------
int luaSetup(lua_State* L) {  // runs protected: any memory error ends up in pcall
  static const luaL_Reg libs[] = {{LUA_GNAME, luaopen_base}, {LUA_TABLIBNAME, luaopen_table}, {LUA_STRLIBNAME, luaopen_string},
                                  {LUA_MATHLIBNAME, luaopen_math}, {LUA_UTF8LIBNAME, luaopen_utf8}, {LUA_COLIBNAME, luaopen_coroutine},
                                  {LUA_OSLIBNAME, luaopen_os}, {nullptr, nullptr}};
  for (auto* l = libs; l->func; l++) { luaL_requiref(L, l->name, l->func, 1); lua_pop(L, 1); }
  for (const char* g : {"dofile", "loadfile"}) { lua_pushnil(L); lua_setglobal(L, g); }
  lua_pushcfunction(L, sPrint);
  lua_setglobal(L, "print");

  static const luaL_Reg gfxF[] = {{"clear", gClear}, {"rect", gRect}, {"frame", gFrame}, {"line", gLine}, {"circle", gCircle},
    {"ring", gRing}, {"arc", gArc}, {"triangle", gTriangle}, {"text", gText}, {"width", gWidth}, {"wrap", gWrap},
    {"lineHeight", gLineHeight}, {"image", gImage}, {nullptr, nullptr}};
  static const luaL_Reg fsF[] = {{"read", fRead}, {"write", fWrite}, {"append", fAppend}, {"exists", fExists}, {"remove", fRemove},
    {"rename", fRename}, {"mkdir", fMkdir}, {"list", fList}, {nullptr, nullptr}};
  static const luaL_Reg sysF[] = {{"log", sPrint}, {"millis", sMillis}, {"today", sToday}, {"dayToDate", sDayToDate},
    {"dateToDay", sDateToDay}, {"online", sOnline}, {"ip", sIp}, {"battery", sBattery}, {"keepAwake", sKeepAwake},
    {"beep", sBeep}, {"memory", sMemory}, {"asset", sAsset}, {"lang", sLang}, {nullptr, nullptr}};
  static const luaL_Reg httpF[] = {{"get", hGet}, {"post", hPost}, {nullptr, nullptr}};
  static const luaL_Reg jsonF[] = {{"decode", jDecode}, {nullptr, nullptr}};
  static const luaL_Reg docF[] = {{"open", dOpen}, {nullptr, nullptr}};
  static const luaL_Reg docM[] = {{"pages", dPages}, {"length", dLength}, {"draw", dDraw}, {"offset", dOffset}, {"pageAt", dPageAt},
    {"setSize", dSetSize}, {"chapters", dChapters}, {"close", dGc}, {nullptr, nullptr}};
  static const luaL_Reg bF[] = {{"begin", bBegin}, {"finish", bFinish}, {"bar", bBar}, {"button", bButton},
    {"fullscreen", bFullscreen}, {"home", bHome}, {"wake", bWake}, {"texts", bTexts}, {nullptr, nullptr}};
  auto lib = [&](const char* name, const luaL_Reg* f) { lua_newtable(L); luaL_setfuncs(L, f, 0); lua_setglobal(L, name); };
  lib("gfx", gfxF);
  lib("fs", fsF);
  lib("sys", sysF);
  lib("http", httpF);
  lib("json", jsonF);
  lib("textdoc", docF);
  lua_getglobal(L, "gfx");
  struct { const char* n; int v; } consts[] = {{"W", W}, {"H", H}, {"BLACK", 0}, {"DARK", 123}, {"LIGHT", 211}, {"WHITE", 255}, {"TILE", ICON_TILE}};
  for (auto& c : consts) { lua_pushinteger(L, c.v); lua_setfield(L, -2, c.n); }
  lua_pop(L, 1);
  luaL_newmetatable(L, DOC_MT);
  lua_pushcfunction(L, dGc);
  lua_setfield(L, -2, "__gc");
  lua_pushstring(L, "textdoc");
  lua_setfield(L, -2, "__metatable");
  lua_newtable(L);
  luaL_setfuncs(L, docM, 0);
  lua_setfield(L, -2, "__index");
  lua_pop(L, 1);

  if (luaL_loadbufferx(L, LUA_PRELUDE, sizeof(LUA_PRELUDE) - 1, "@OS", "t") != LUA_OK) return lua_error(L);
  lua_newtable(L);
  luaL_setfuncs(L, bF, 0);
  lua_call(L, 1, 1);
  self(L).eventRef = luaL_ref(L, LUA_REGISTRYINDEX);
  return 0;
}

int luaTrace(lua_State* L) {
  const char* m = luaL_tolstring(L, 1, nullptr);
  luaL_traceback(L, L, m, 1);
  return 1;
}

void luaClose(LuaApp& a) {
  if (!a.L) return;
  a.deadline = millis() + 2000;
  lua_close(a.L);
  a.L = nullptr;
  a.used = 0;
}

// After a failed call: finish a half-done drawing and take the error text.
String luaTakeError(LuaApp& a) {
  while (a.painting > 0) { a.painting--; M5.Display.endWrite(); }
  const char* m = lua_tostring(a.L, -1);
  String e = m ? m : "unknown error";
  lua_settop(a.L, 0);
  return e;
}

// Starts a Lua state for an app. Returns an error text or "".
String luaStart(LuaApp& a) {
  a.used = 0;
  a.wake = -1;
  a.painting = 0;
  a.L = lua_newstate(luaAlloc, &a);
  if (!a.L) return "not enough memory";
  *(LuaApp**)lua_getextraspace(a.L) = &a;
  a.deadline = millis() + 5000;
  lua_pushcfunction(a.L, luaSetup);
  if (lua_pcall(a.L, 0, 0, 0) != LUA_OK) {
    String e = luaTakeError(a);
    luaClose(a);
    return e;
  }
  return "";
}

// Calls the event function with the nargs values on the stack. Results stay on the stack.
String luaEvent(LuaApp& a, int nargs, int nres, uint32_t limitMs = 15000) {
  lua_State* L = a.L;
  int base = lua_gettop(L) - nargs + 1;
  lua_pushcfunction(L, luaTrace);
  lua_insert(L, base);
  lua_rawgeti(L, LUA_REGISTRYINDEX, a.eventRef);
  lua_insert(L, base + 1);
  a.deadline = millis() + limitMs;
  lua_sethook(L, luaTimeHook, LUA_MASKCOUNT, 5000);
  if (lua_pcall(L, nargs, nres, base) != LUA_OK) return luaTakeError(a);
  lua_remove(L, base);
  return "";
}
