#!/usr/bin/env python3
"""Makes assets/fonts.bin, the 24 px bitmap font the OS keeps in the "ffat" flash partition.

  python3 tools/makefonts.py <M5GFX>/src/lgfx/Fonts/efont assets/fonts.bin [preview.png "text" ...]

One u8g2 font with every character of the bundled efonts, merged:
  Latin, kana, symbols   Japanese font, bold
  Hangul                 Korean font
  Chinese characters     bold: mainland font, else Taiwan font, else Japanese font
  Vietnamese letters     composed here from Latin letters and tone marks
File: "LERNFNT2", total size, CRC32 of what follows the header, offset, length, 8 zero bytes, font.
Needs a C compiler (to read the .c font tables), nothing else.
"""
import struct, subprocess, sys, tempfile, zlib
import unicodedata as U

# ---------------------------------------------------------------- reading the efonts
def load(folder, name):
    lang = name.split('_')[0]
    with tempfile.TemporaryDirectory() as t:
        with open(t + '/d.c', 'w') as f:
            f.write('#include <stdint.h>\n#include <stdio.h>\n#include "lgfx_efont_%s.c"\n'
                    'int main(){fwrite(lgfx_efont_%s,1,sizeof lgfx_efont_%s,stdout);return 0;}\n' % (lang, name, name))
        subprocess.run(['cc', '-w', '-I', folder, t + '/d.c', '-o', t + '/d'], check=True)
        return subprocess.run([t + '/d'], check=True, capture_output=True).stdout

class Bits:
    def __init__(self, b): self.v, self.p = int.from_bytes(b, 'little'), 0
    def u(self, n): r = self.v >> self.p & (1 << n) - 1; self.p += n; return r
    def i(self, n): return self.u(n) - (1 << n - 1)

def decode(h, data):
    """-> (advance, set of (x, y) pixels with y going up)"""
    b = Bits(data)
    w, hh, x, y, adv = b.u(h[4]), b.u(h[5]), b.i(h[6]), b.i(h[7]), b.i(h[8])
    px = []
    while len(px) < w * hh:
        zeros, ones = b.u(h[2]), b.u(h[3])
        px += [0] * zeros + [1] * ones
        while b.u(1): px += [0] * zeros + [1] * ones
    return adv, {(x + i % w, y + hh - 1 - i // w) for i, v in enumerate(px[:w * hh]) if v}

def glyphs(folder, name):
    b = load(folder, name)
    h, out, i = b[:23], {}, 23
    while b[i + 1]:
        out[b[i]] = decode(h, b[i + 2:i + b[i + 1]])
        i += b[i + 1]
    i = 23 + (h[21] << 8 | h[22])
    i += b[i] << 8 | b[i + 1]
    while b[i] << 8 | b[i + 1]:
        out[b[i] << 8 | b[i + 1]] = decode(h, b[i + 3:i + b[i + 2]])
        i += b[i + 2]
    return h, out

# ---------------------------------------------------------------- Vietnamese
def art(rows, top):
    return {(x, top - r) for r, row in enumerate(rows) for x, c in enumerate(row) if c == '#'}

def shift(px, dx, dy): return {(x + dx, y + dy) for x, y in px}

def vietnamese(g):
    P = lambda c: set(g[ord(c)][1])
    above = lambda c: {p for p in P(c) if p[1] >= 16}
    # tone marks, bottom row at 16 (lower case letters end at 12 or 13)
    TONES = {
        '\u0300': above('à'), '\u0301': above('á'), '\u0303': above('ã'),
        '\u0309': art(['...#####....', '......###...', '.....###....', '.....##.....'], 19),
    }
    horn = art(['.......... ##'.replace(' ', ''), '..........##', '..........##', '.........##.'], 15)
    base = {c: P(c) for c in 'aăâeêoôuyAĂÂEÊOÔUYI'}
    base['i'] = {p for p in P('i') if p[1] <= 12}
    base['ơ'], base['ư'] = P('o') | horn, P('u') | horn
    base['Ơ'], base['Ư'] = P('O') | shift(horn, 0, 3), P('U') | shift(horn, 0, 4)
    out = {c: base[c] for c in 'ơưƠƯ'}
    out['Đ'] = P('D') | {(x, y) for x in range(6) for y in (9, 10)}
    missing = [c for c in (0x128, 0x129, 0x168, 0x169) if c not in g]
    for code in [*range(0x1EA0, 0x1EFA), *missing]:
        d = U.normalize('NFD', chr(code))
        tone = next(t for t in d[1:] if t in '\u0300\u0301\u0303\u0309\u0323')
        letter = U.normalize('NFC', d.replace(tone, ''))
        px = set(base[letter])
        if tone == '\u0323':                        # dot below
            if letter == 'i': px = P('i')
            y = -4 if letter == 'y' else 0
            px |= {(x, y - k) for x in (4, 5, 6) for k in (0, 1, 2)}
        else:
            top = max(y for x, y in px if 2 <= x <= 9)
            hat = letter in 'ăâêôĂÂÊÔ'
            px |= shift(TONES[tone], 0, top + (2 if hat else 3 if top <= 13 else 2) - 16)
        out[chr(code)] = px
    return {ord(c): (12, px) for c, px in out.items()}

# ---------------------------------------------------------------- writing one font
BITS = (5, 5, 6, 6, 6)                              # width, height, x, y, advance

def encode(adv, px, m0, m1):
    v = n = 0
    def put(value, bits):
        nonlocal v, n
        assert 0 <= value < 1 << bits, (value, bits)
        v |= value << n
        n += bits
    if px:
        x0, x1 = min(x for x, y in px), max(x for x, y in px)
        y0, y1 = min(y for x, y in px), max(y for x, y in px)
        w, h = x1 - x0 + 1, y1 - y0 + 1
    else: x0 = y0 = w = h = 0
    put(w, BITS[0]); put(h, BITS[1]); put(x0 + 32, BITS[2]); put(y0 + 32, BITS[3]); put(adv + 32, BITS[4])
    runs, cur, cnt = [], 0, 0                       # alternating zeros, ones, zeros ...
    for y in range(h):
        for x in range(w):
            p = (x0 + x, y0 + h - 1 - y) in px
            if p == cur: cnt += 1
            else: runs.append(cnt); cur, cnt = p, 1
    if px: runs.append(cnt)
    if len(runs) % 2: runs.append(0)
    M0, M1, pairs = (1 << m0) - 1, (1 << m1) - 1, []
    for zeros, ones in zip(runs[::2], runs[1::2]):
        while zeros > M0: pairs.append((M0, 0)); zeros -= M0
        while True:
            k = min(ones, M1)
            pairs.append((zeros, k))
            zeros, ones = 0, ones - k
            if not ones: break
    i = 0
    while i < len(pairs):
        j = i
        while j < len(pairs) and pairs[j] == pairs[i]: j += 1
        put(pairs[i][0], m0); put(pairs[i][1], m1)
        for _ in range(j - i - 1): put(1, 1)
        put(0, 1)
        i = j
    return v.to_bytes((n + 7) // 8, 'little')

def build(g, m0, m1, like):
    data = {c: encode(*g[c], m0, m1) for c in sorted(g)}
    low, pos = b'', {}
    for c in [c for c in data if c <= 255]:
        pos[c] = len(low)
        low += bytes([c, len(data[c]) + 2]) + data[c]
    low += b'\0\0'
    uni, groups = [c for c in data if c > 255], []
    for i in range(0, len(uni), 100):
        part = b''
        for c in uni[i:i + 100]:
            assert len(data[c]) + 3 < 256, hex(c)
            part += struct.pack('>HB', c, len(data[c]) + 3) + data[c]
        groups.append((uni[i:i + 100][-1], part))
    lut, before = b'', 4 * len(groups)              # offset from the previous group, last character
    for k, (last, part) in enumerate(groups):
        lut += struct.pack('>HH', before, last if k < len(groups) - 1 else 0xFFFF)
        before = len(part)
    head = bytes([len(g) & 255, 0, m0, m1, *BITS]) + like[9:17] + struct.pack('>HHH', pos[ord('A')], pos[ord('a')], len(low))
    return head + low + lut + b''.join(p for _, p in groups) + b'\0\0'

# ---------------------------------------------------------------- check and preview
def lookup(font, c):
    """Finds a character the way M5GFX does."""
    h, i = font[:23], 23
    if c <= 255:
        i += (h[19] << 8 | h[20]) if c >= 97 else (h[17] << 8 | h[18]) if c >= 65 else 0
        while font[i + 1]:
            if font[i] == c: return decode(h, font[i + 2:i + font[i + 1]])
            i += font[i + 1]
        return None
    i += h[21] << 8 | h[22]
    t = i
    while True:
        i += font[t] << 8 | font[t + 1]
        last = font[t + 2] << 8 | font[t + 3]
        t += 4
        if last >= c: break
    while font[i] << 8 | font[i + 1]:
        if font[i] << 8 | font[i + 1] == c: return decode(h, font[i + 3:i + font[i + 2]])
        i += font[i + 2]
    return None

def preview(font, path, lines, scale=2):
    W, LH = 540, 34
    img = [bytearray(b'\xff' * W) for _ in range(LH * len(lines) + 10)]
    for r, line in enumerate(lines):
        x = 6
        for ch in line:
            adv, px = lookup(font, ord(ch)) or (24, {(i, j) for i in range(2, 20) for j in (2, 18)})
            for a, b in px:
                X, Y = x + a, r * LH + 30 - b
                if 0 <= X < W and 0 <= Y < len(img): img[Y][X] = 0
            x += adv
    raw = b''.join((b'\0' + bytes(v for v in row for _ in range(scale))) * scale for row in img)
    chunk = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', W * scale, len(img) * scale, 8, 0, 0, 0, 0)) +
                chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))

def main():
    folder, out = sys.argv[1:3]
    like, g = glyphs(folder, 'ja_24_b')
    han = lambda c: 0x3400 <= c <= 0x9FFF or 0xF900 <= c <= 0xFAFF
    for name in ('tw_24_b', 'cn_24_b'):   # the last one wins
        for c, v in glyphs(folder, name)[1].items():
            if han(c) or c not in g: g[c] = v
    for c, v in glyphs(folder, 'kr_24')[1].items():
        if c not in g or 0xAC00 <= c <= 0xD7A3 or 0x3131 <= c <= 0x318E: g[c] = v
    g.update(vietnamese(g))
    for a in 'aăâeêioôơuưy':                        # the whole Vietnamese alphabet is there
        for t in ('', '\u0300', '\u0301', '\u0303', '\u0309', '\u0323'):
            for c in (a, a.upper()): assert ord(U.normalize('NFC', c + t)) in g, c + t
    assert ord('đ') in g and ord('Đ') in g
    font = min((build(g, a, b, like) for a, b in ((4, 2), (3, 2), (4, 3))), key=len)
    for c in g:
        assert lookup(font, c) == g[c], hex(c)      # reads back exactly
    body = font + b'\0' * (-len(font) % 16)
    with open(out, 'wb') as f:
        f.write(b'LERNFNT2' + struct.pack('<IIIIII', len(body) + 32, zlib.crc32(body), 32, len(font), 0, 0) + body)
    print(len(g), 'characters,', len(body) + 32, 'bytes')
    if len(sys.argv) > 4: preview(font, sys.argv[3], sys.argv[4:])

if __name__ == '__main__': main()
