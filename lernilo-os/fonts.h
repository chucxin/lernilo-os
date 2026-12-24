// Fonts and text drawing.
//
// The big bitmap font (1.5 MB, 20,000 characters, 24 px) is not in the firmware. It lives in
// the flash partition "ffat", sent by ota.sh when it changes (POST /api/fonts with
// assets/fonts.bin, made by tools/makefonts.py). It has Esperanto, Vietnamese, Korean,
// simplified and traditional Chinese, and Japanese. Until it is there the built-in book
// font is used, which has only Latin letters.
#pragma once
#include <esp_partition.h>
#include <esp_rom_crc.h>
#include "bookfont.h"

const lgfx::IFont* FONT_UI = &BookXS;
bool fontsOk = false;
esp_partition_mmap_handle_t fontMap = 0;

// Where it starts in the partition. The first 7.4 MB hold data that was on the device
// before Lernilo (it looks like graphics of the factory demo), so that part is left alone.
const uint32_t FONT_AT = 0x800000;

struct FontHead { char magic[8]; uint32_t total, crc, at, len, spare[2]; };

const esp_partition_t* fontPartition() {
  return esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_FAT, "ffat");
}

void unloadFonts() {
  FONT_UI = &BookXS;
  M5.Display.setFont(FONT_UI);
  if (fontMap) esp_partition_munmap(fontMap);
  fontMap = 0;
  fontsOk = false;
}

bool loadFonts() {
  unloadFonts();
  auto* part = fontPartition();
  FontHead h;
  if (!part || esp_partition_read(part, FONT_AT, &h, sizeof(h)) != ESP_OK) return false;
  if (memcmp(h.magic, "LERNFNT2", 8) || h.total > part->size - FONT_AT || h.total <= sizeof(h) ||
      h.at < sizeof(h) || h.at > h.total || h.len > h.total - h.at) return false;
  const void* p = nullptr;
  if (esp_partition_mmap(part, FONT_AT, h.total, ESP_PARTITION_MMAP_DATA, &p, &fontMap) != ESP_OK) return false;
  auto* b = (const uint8_t*)p;
  if (esp_rom_crc32_le(0, b + sizeof(h), h.total - sizeof(h)) != h.crc) { unloadFonts(); return false; }
  static lgfx::U8g2font* f = nullptr;
  delete f;
  FONT_UI = f = new lgfx::U8g2font(b + h.at);
  return fontsOk = true;
}

// What the partition holds: "ok", "blank" (safe to write), "old" (an earlier or broken
// font file, safe to write) or "other" (something else: not touched).
const char* fontState() {
  if (fontsOk) return "ok";
  auto* part = fontPartition();
  uint8_t b[256];
  if (!part) return "none";
  if (esp_partition_read(part, FONT_AT, b, sizeof(b)) == ESP_OK && !memcmp(b, "LERNFNT", 7)) return "old";
  for (uint32_t at = FONT_AT; at < part->size; at += sizeof(b)) {
    if (esp_partition_read(part, at, b, sizeof(b)) != ESP_OK) return "other";
    for (uint8_t c : b) if (c != 0xFF) return "other";
  }
  return "blank";
}

// ---------- UTF-8 ----------
uint32_t utf8Next(const char* s, uint32_t& i, uint32_t end) {
  uint8_t c = s[i++];
  if (c < 0x80) return c;
  int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
  if (n == 0) return 0xFFFD;
  uint32_t u = c & (0x3F >> n);
  while (n-- > 0) {
    if (i >= end || ((uint8_t)s[i] & 0xC0) != 0x80) return 0xFFFD;
    u = (u << 6) | (s[i++] & 0x3F);
  }
  return u;
}

bool isHangul(uint32_t u) {
  return (u >= 0xAC00 && u <= 0xD7A3) || (u >= 0x3131 && u <= 0x318E) || (u >= 0x1100 && u <= 0x11FF);
}
// Scripts written without spaces: a line may break after any character.
bool isIdeograph(uint32_t u) { return (u >= 0x3000 && u <= 0x30FF) || (u >= 0x3400 && u <= 0x9FFF) || (u >= 0xFF00 && u <= 0xFFEF); }

// Punctuation that may not begin a line.
bool closesLine(uint32_t u) {
  for (uint32_t c : {0x3001, 0x3002, 0xFF0C, 0xFF01, 0xFF1F, 0xFF1A, 0xFF1B, 0xFF09, 0x300D, 0x300F, 0x300B, 0x3011}) if (u == c) return true;
  return false;
}

// ---------- book font: Literata, with the bitmap font for other scripts ----------
const lgfx::GFXfont* const BF[4] = {&BookXS, &BookS, &BookM, &BookL};
const int BF_LINE[4] = {31, 40, 48, 59};            // line height
const float BF_CJK[4] = {1.0f, 1.0f, 1.25f, 1.5f};  // scale of the 24 px bitmap font

const lgfx::GFXglyph* latinGlyph(int f, uint32_t u) {
  const lgfx::GFXfont* font = BF[f];
  for (int r = 0; r < font->range_num; r++) {
    auto& e = font->range[r];
    if (u >= e.start && u <= e.end) {
      auto* g = &font->glyph[e.base + u - e.start];
      return g->xAdvance ? g : nullptr;
    }
  }
  return nullptr;
}

bool inBookFont(int f, uint32_t u) { return u < 0x20 || latinGlyph(f, u); }

int charW(int f, uint32_t u) {
  if (u < 0x20 || u == 0xFEFF) return 0;
  if (auto* g = latinGlyph(f, u)) return g->xAdvance;
  if (isHangul(u) || isIdeograph(u)) return 24 * BF_CJK[f];
  lgfx::FontMetrics m;
  FONT_UI->getDefaultMetric(&m);
  FONT_UI->updateFontMetric(&m, u > 0xFFFF ? 0x25A1 : u);
  return m.x_advance * BF_CJK[f];
}

int mixedWidth(const char* s, uint32_t a, uint32_t b, int f) {
  int w = 0;
  while (a < b) w += charW(f, utf8Next(s, a, b));
  return w;
}

// Draws s[a..b) from x on the given baseline.
void drawMixed(const char* s, uint32_t a, uint32_t b, int f, int x, int baseline, uint32_t color = 0) {
  auto& d = M5.Display;
  d.setTextDatum(baseline_left);
  d.setTextColor(color);
  char buf[200];
  while (a < b) {
    // a run: same font, ends after a space so rounding can't add up
    uint32_t i = a, runStart = a;
    bool lit = inBookFont(f, utf8Next(s, i, b));
    int w = 0;
    i = a;
    while (i < b && i - runStart < sizeof(buf) - 8) {
      uint32_t j = i;
      uint32_t u = utf8Next(s, j, b);
      if (inBookFont(f, u) != lit) break;
      w += charW(f, u);
      i = j;
      if (u == ' ') break;
    }
    int n = 0;
    for (uint32_t k = runStart; k < i; k++) if ((uint8_t)s[k] >= 0x20) buf[n++] = s[k];
    buf[n] = 0;
    if (n > 0 && !(n == 1 && buf[0] == ' ')) {
      if (lit) { d.setFont(BF[f]); d.setTextSize(1); }
      else { d.setFont(FONT_UI); d.setTextSize(BF_CJK[f]); }
      d.drawString(buf, x, baseline);
    }
    x += w;
    a = i;
  }
}

// ---------- one way to measure, wrap and draw text in either font ----------
struct TextStyle {
  bool book = false;   // false: the UI font (24 px x size); true: the book font (size 0..3)
  float size = 1;
  int align = 0;       // 0 left, 1 centre, 2 right (of x)
  int valign = 0;      // 0 top, 1 middle, 2 bottom, 3 baseline
  uint32_t color = 0;  // 0xRRGGBB
  int maxW = 0;        // shorten with … to this width, 0 = no limit
  int bf() const { return constrain((int)size, 0, 3); }
  int lineH() const { return book ? BF_LINE[bf()] : (int)(size * 30 + 0.5f); }
};

int textW(const String& s, const TextStyle& st) {
  if (st.book) return mixedWidth(s.c_str(), 0, s.length(), st.bf());
  M5.Display.setFont(FONT_UI);
  M5.Display.setTextSize(st.size);
  return M5.Display.textWidth(s.c_str());
}

// Cuts s so that it fits maxW together with "…".
String fitStyled(const String& s, const TextStyle& st, int maxW) {
  if (textW(s, st) <= maxW) return s;
  const char* dots = st.book ? "…" : "...";
  // binary search over the character starts
  std::vector<uint32_t> at;
  uint32_t i = 0;
  while (i < s.length()) { at.push_back(i); utf8Next(s.c_str(), i, s.length()); }
  int lo = 0, hi = (int)at.size() - 1;
  while (lo < hi) {
    int mid = (lo + hi + 1) / 2;
    if (textW(s.substring(0, at[mid]) + dots, st) <= maxW) lo = mid; else hi = mid - 1;
  }
  return (at.empty() ? String() : s.substring(0, at[lo])) + dots;
}

// Draws one line and returns its width.
int drawStyled(const String& text, int x, int y, const TextStyle& st) {
  String s = st.maxW > 0 ? fitStyled(text, st, st.maxW) : text;
  int w = textW(s, st);
  int x0 = x - (st.align == 1 ? w / 2 : st.align == 2 ? w : 0);
  if (st.book) {
    int h = st.lineH();
    int base = st.valign == 0 ? y + h * 3 / 4 : st.valign == 1 ? y + h / 4 : st.valign == 2 ? y - h / 4 : y;
    drawMixed(s.c_str(), 0, s.length(), st.bf(), x0, base, st.color);
  } else {
    const textdatum_t dt[4] = {top_left, middle_left, bottom_left, baseline_left};
    auto& d = M5.Display;
    d.setFont(FONT_UI);
    d.setTextSize(st.size);
    d.setTextColor(st.color);
    d.setTextDatum(dt[st.valign & 3]);
    d.drawString(s.c_str(), x0, y);
  }
  return w;
}

// Wraps at spaces (and between ideographs) into lines of maxW; long words are cut.
// maxLines 0 = no limit; otherwise the last line gets "…" when text is left over.
std::vector<String> wrapStyled(const String& s, const TextStyle& st, int maxW, int maxLines) {
  std::vector<String> lines;
  const char* c = s.c_str();
  uint32_t n = s.length(), pos = 0;
  while (pos <= n && (maxLines == 0 || (int)lines.size() <= maxLines) && lines.size() < 500) {
    uint32_t end = pos;
    while (end < n && c[end] != '\n') end++;
    if (pos == end) lines.push_back(String());
    while (pos < end) {
      while (pos < end && c[pos] == ' ') pos++;
      if (pos >= end) break;
      uint32_t i = pos, brk = pos, fit = pos;
      while (true) {  // extend unit by unit (a word, or one ideograph)
        uint32_t j = i;
        while (j < end && c[j] == ' ') j++;
        while (j < end && c[j] != ' ') {
          uint32_t u = utf8Next(c, j, end), k = j;
          if (isIdeograph(u) && !(j < end && closesLine(utf8Next(c, k, end)))) break;
        }
        if (j == i) break;
        if (textW(s.substring(pos, j), st) > maxW) { fit = j; break; }
        i = brk = j;
      }
      if (brk == pos) {  // a single word that is too long
        uint32_t j = pos;
        utf8Next(c, j, end);
        while (j < fit) { uint32_t k = j; utf8Next(c, k, end); if (textW(s.substring(pos, k), st) > maxW) break; j = k; }
        brk = j;
      }
      lines.push_back(s.substring(pos, brk));
      pos = brk;
    }
    pos = end + 1;
  }
  if (maxLines > 0 && (int)lines.size() > maxLines) {
    String joined = lines[maxLines - 1] + " " + lines[maxLines];
    lines.resize(maxLines);
    lines.back() = fitStyled(joined, st, maxW);
    if (lines.back() == joined) lines.back() += "...";
  }
  return lines;
}

// Shorthand for the book font, on a baseline. align: 0 left, 1 centre, 2 right (of x).
void drawText(const String& s, int f, int x, int baseline, int maxW, int align = 0, uint32_t color = 0) {
  TextStyle st;
  st.book = true;
  st.size = f;
  st.align = align;
  st.valign = 3;
  st.color = color;
  st.maxW = maxW;
  drawStyled(s, x, baseline, st);
}
