// Long texts (books): loads a UTF-8 text file into memory, splits it into pages and draws
// them. Apps use it through textdoc.open(). Besides plain text a file can contain:
//   \f    at the start of a line: begin on a new page (chapter)
//   \x01  at the start of a line: the line is a heading
// One line is one paragraph.
#pragma once

const size_t MAX_DOC = 4 * 1024 * 1024;

struct TextDoc {
  char* text = nullptr;  // whole file, in PSRAM
  uint32_t len = 0;
  std::vector<uint32_t> pages;  // byte offset where each page starts
  std::vector<uint32_t> chaps;  // offsets of headings
  int size = 1;                 // book font 0..3
  int x = 30, top = 34, bottom = 54;  // margins

  struct Line {
    uint32_t a, b, next;  // text range, start of the following line
    bool heading, blank, first, newPage;
  };

  ~TextDoc() { free(text); }

  Line nextLine(uint32_t pos) {
    Line l = {pos, pos, pos, false, false, false, false};
    l.first = pos == 0 || text[pos - 1] == '\n';
    uint32_t p = pos;
    if (l.first) {
      while (p < len && ((uint8_t)text[p] <= 0x20) && text[p] != '\n') {
        if (text[p] == '\f') l.newPage = true;
        if (text[p] == 1) l.heading = true;
        p++;
      }
    } else {  // continuing a paragraph: is it a heading? (headings are short)
      uint32_t q = pos, stop = pos > 400 ? pos - 400 : 0;
      while (q > stop && text[q - 1] != '\n') q--;
      if (q == 0 || text[q - 1] == '\n') while (q < pos && (uint8_t)text[q] <= 0x20) if (text[q++] == 1) l.heading = true;
    }
    l.a = p;
    if (p >= len || text[p] == '\n') {
      l.blank = true;
      l.b = p;
      l.next = min(p + 1, len);
      return l;
    }
    int f = l.heading ? min(size + 1, 3) : size;
    int room = W - 2 * x - (l.first && !l.heading ? BF_LINE[f] * 2 / 3 : 0);
    int w = 0;
    uint32_t i = p, brk = 0, brkNext = 0;
    while (i < len) {
      uint32_t j = i;
      uint32_t u = utf8Next(text, j, len);
      if (u == '\n') { l.b = i; l.next = j; return l; }
      int cw = charW(f, u);
      if (u == ' ') {
        brk = i;
        brkNext = j;
      } else if (w + cw > room && i > p) {
        if (brk > p) { l.b = brk; l.next = brkNext; }  // at the last space
        else { l.b = i; l.next = i; }                  // a very long word: cut it
        return l;
      }
      w += cw;
      i = j;
      if (isIdeograph(u) || u == '-' || u == 0x2013 || u == 0x2014) { brk = i; brkNext = i; }
    }
    l.b = l.next = len;
    return l;
  }

  // Lays out the page starting at pos and returns where the next one starts.
  uint32_t doPage(uint32_t pos, bool draw, bool findChaps = false) {
    int y = top, end = H - bottom;
    bool any = false;
    while (pos < len) {
      Line l = nextLine(pos);
      if (l.newPage && any) break;
      if (l.blank) {
        if (any) y += BF_LINE[size] / 2;
        pos = l.next;
        continue;
      }
      int f = l.heading ? min(size + 1, 3) : size;
      int h = BF_LINE[f];
      if (l.heading && l.first && any) y += h / 2;
      // keep a heading together with the text after it
      if (y + h + (l.heading ? 2 * BF_LINE[size] : 0) > end && any) break;
      if (l.heading && l.first && findChaps) chaps.push_back(l.a);
      if (draw) {
        int lx = x;
        if (l.heading) lx = (W - mixedWidth(text, l.a, l.b, f)) / 2;
        else if (l.first) lx += h * 2 / 3;
        drawMixed(text, l.a, l.b, f, lx, y + h * 3 / 4);
      }
      y += h;
      any = true;
      pos = l.next;
      if (l.heading && pos > 0 && text[pos - 1] == '\n') y += h / 3;
    }
    return pos;
  }

  int pageAt(uint32_t offset) {
    auto it = std::upper_bound(pages.begin(), pages.end(), offset);
    return it == pages.begin() ? 0 : it - pages.begin() - 1;
  }

  void layout() {
    pages.clear();
    chaps.clear();
    uint32_t pos = 0;
    while (pos < len) {
      uint32_t next = doPage(pos, false, true);
      if (next <= pos) break;
      // don't add a page for blank lines at the very end
      bool any = false;
      for (uint32_t i = pos; i < next && !any; i++) any = (uint8_t)text[i] > 0x20;
      if (any || pages.empty()) pages.push_back(pos);
      pos = next;
      if ((pages.size() & 63) == 0) yield();
    }
    if (pages.empty()) pages.push_back(0);
  }

  // Returns an error text or nullptr.
  const char* load(const char* path) {
    File f = SD.open(path, FILE_READ);
    if (!f || f.isDirectory()) return tr(T_FILE_OPEN);
    size_t n = f.size();
    if (n > MAX_DOC) return tr(T_FILE_BIG);
    text = (char*)heap_caps_malloc(n + 1, MALLOC_CAP_SPIRAM);
    if (!text) return tr(T_NO_MEMORY);
    size_t got = 0;
    while (got < n) {
      int r = f.read((uint8_t*)text + got, min<size_t>(n - got, 32768));
      if (r <= 0) break;
      got += r;
    }
    f.close();
    if (got != n) return tr(T_SD_READ);
    text[n] = 0;
    if (n >= 3 && !memcmp(text, "\xEF\xBB\xBF", 3)) memset(text, ' ', 3);  // BOM
    for (size_t i = 0; i < n; i++) if (text[i] == '\t' || text[i] == '\r') text[i] = ' ';
    len = n;
    layout();
    return nullptr;
  }
};
