#!/usr/bin/env python3
"""Generate the 11x10 Simplified Chinese LCD glyphs of the ATS-Mini V4 font.

Collects every CJK codepoint (U+3000..U+9FFF, U+FF00..U+FFEF) used by the LCD
texts in ats_mini_render.c / ats_mini_ui.c, takes its hand-hinted 12 px
bitmap strike from SimSun (C:\\Windows\\Fonts\\simsun.ttc, EBDT ppem 12,
11 px wide) and squeezes it to the 10 px line height of the 5x10 font by
dropping the two rows that carry the least information (empty margins first,
then rows that only continue vertical strokes). The table is written between
the GENERATED markers of ats_mini_font.c (C, Flash .rodata) and
site/ats_sim.js (JS port, pixel-identical).

    python ESP32/firmware/scripts/gen_cjk_font.py            # regenerate (needs simsun.ttc + fontTools)
    python ESP32/firmware/scripts/gen_cjk_font.py --check    # CI-friendly: tables match the texts
    python ESP32/firmware/scripts/gen_cjk_font.py --preview out.png   # 8x zoom sheet (needs Pillow)
"""
import argparse
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..'))
SRC = os.path.join(ROOT, 'ESP32', 'firmware', 'src')
TEXT_SOURCES = [os.path.join(SRC, 'ats_mini_render.c'), os.path.join(SRC, 'ats_mini_ui.c')]
FONT_C = os.path.join(SRC, 'ats_mini_font.c')
SIM_JS = os.path.join(ROOT, 'site', 'ats_sim.js')
SIMSUN = r'C:\Windows\Fonts\simsun.ttc'

GLYPH_W = 11
GLYPH_H = 10
STRIKE_PPEM = 12
STRIKE_ASCENT = 10
C_BEGIN = '/* BEGIN GENERATED CJK FONT (scripts/gen_cjk_font.py) */'
C_END = '/* END GENERATED CJK FONT */'
JS_BEGIN = '// BEGIN GENERATED CJK FONT (ESP32/firmware/scripts/gen_cjk_font.py)'
JS_END = '// END GENERATED CJK FONT'


def is_cjk(cp):
    return 0x3000 <= cp <= 0x9FFF or 0xFF00 <= cp <= 0xFFEF


def used_codepoints():
    cps = set()
    for path in TEXT_SOURCES:
        with open(path, encoding='utf-8') as f:
            for lit in re.findall(r'"((?:[^"\\\n]|\\.)*)"', f.read()):
                cps.update(ord(ch) for ch in lit if is_cjk(ord(ch)))
    return sorted(cps)


def strike_bitmap(font, cp):
    """12x12 grid of the SimSun 12 ppem EBDT bitmap (row 0 = ascent line)."""
    gname = font.getBestCmap()[cp]
    idx = next(i for i, s in enumerate(font['EBLC'].strikes) if s.bitmapSizeTable.ppemY == STRIKE_PPEM)
    glyph = font['EBDT'].strikeData[idx][gname]
    metrics = getattr(glyph, 'metrics', None)
    if metrics is None:
        for sub in font['EBLC'].strikes[idx].indexSubTables:
            if gname in sub.names:
                metrics = sub.metrics
                break
    bx = getattr(metrics, 'BearingX', getattr(metrics, 'horiBearingX', 0))
    by = getattr(metrics, 'BearingY', getattr(metrics, 'horiBearingY', 0))
    grid = [[0] * 12 for _ in range(12)]
    top = STRIKE_ASCENT - by
    for r in range(metrics.height):
        bits = ''.join(format(b, '08b') for b in glyph.getRow(r, bitDepth=1, metrics=metrics))[:metrics.width]
        for x, b in enumerate(bits):
            if b == '1' and 0 <= top + r < 12 and 0 <= bx + x < 12:
                grid[top + r][bx + x] = 1
    return grid


def squeeze_rows(grid, target=GLYPH_H):
    """Drop rows until `target` remain: empty margins first (from the larger
    side, so short glyphs like 一 stay centred), then the row whose loss
    changes the least (pixels not continued above and below cost 3, gaps
    that would merge two strokes cost 2)."""
    g = [row[:] for row in grid]
    while len(g) > target and (not any(g[0]) or not any(g[-1])):
        top = next((i for i, row in enumerate(g) if any(row)), len(g))
        bottom = next((i for i, row in enumerate(reversed(g)) if any(row)), len(g))
        if bottom >= top and bottom > 0:
            g.pop()
        else:
            g.pop(0)
    while len(g) > target:
        best = None
        for r in range(len(g)):
            up = g[r - 1] if r > 0 else [0] * 12
            dn = g[r + 1] if r + 1 < len(g) else [0] * 12
            cost = 0
            for x in range(12):
                if g[r][x] and not (up[x] and dn[x]):
                    cost += 3
                if not g[r][x] and up[x] and dn[x]:
                    cost += 2
            if best is None or cost < best[0]:
                best = (cost, r)
        g.pop(best[1])
    while len(g) < target:
        g.append([0] * 12)
    return g


def glyph_rows(grid):
    rows = []
    for row in grid:
        v = 0
        for x in range(GLYPH_W):
            if row[x]:
                v |= 1 << (GLYPH_W - 1 - x)
        rows.append(v)
    return rows


# Hand-drawn 11x10 replacements where squeezing a dense 12 px glyph would make
# it ambiguous (量 would read as 重).
HAND_GLYPHS = {
    '量': ['..#######..',
          '..#.....#..',
          '..#######..',
          '###########',
          '.#########.',
          '.#...#...#.',
          '.#########.',
          '.#...#...#.',
          '.#########.',
          '###########'],
}


def hand_rows(art):
    assert len(art) == GLYPH_H and all(len(r) == GLYPH_W for r in art)
    return glyph_rows([[1 if c == '#' else 0 for c in r] + [0] for r in art])


def rasterize(cps):
    from fontTools.ttLib import TTCollection
    font = TTCollection(SIMSUN).fonts[0]
    return {cp: hand_rows(HAND_GLYPHS[chr(cp)]) if chr(cp) in HAND_GLYPHS
            else glyph_rows(squeeze_rows(strike_bitmap(font, cp))) for cp in cps}


def c_table(glyphs):
    lines = [C_BEGIN,
             '/* %d Simplified Chinese glyphs (11x10, bit 10 = x=0) from the SimSun 12 px bitmap strike,' % len(glyphs),
             ' * squeezed to 10 rows; only the ideographs the LCD texts use. Sorted for binary search. */',
             'static const ats_cjk_glyph_t FONT_CJK[] = {']
    for cp in sorted(glyphs):
        rows = ', '.join('0x%03X' % v for v in glyphs[cp])
        lines.append('    /* %s */ {0x%04Xu, {%s}},' % (chr(cp), cp, rows))
    lines.append('};')
    lines.append(C_END)
    return '\n'.join(lines)


def js_table(glyphs):
    lines = [JS_BEGIN, 'const FONT_CJK = [']
    for cp in sorted(glyphs):
        rows = ', '.join('0x%03X' % v for v in glyphs[cp])
        lines.append('  [0x%04X, [%s]], // %s' % (cp, rows, chr(cp)))
    lines.append('];')
    lines.append(JS_END)
    return '\n'.join(lines)


def splice(path, begin, end, block):
    with open(path, encoding='utf-8') as f:
        text = f.read()
    a = text.index(begin)
    b = text.index(end, a) + len(end)
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text[:a] + block + text[b:])


def table_in(path, begin, end, pattern):
    with open(path, encoding='utf-8') as f:
        text = f.read()
    block = text[text.index(begin):text.index(end)]
    return {int(m.group(1), 16): [int(v, 16) for v in m.group(2).split(',')]
            for m in re.finditer(pattern, block)}


def check():
    want = used_codepoints()
    c = table_in(FONT_C, C_BEGIN, C_END, r'\{0x([0-9A-F]{4})u, \{([^}]*)\}\}')
    js = table_in(SIM_JS, JS_BEGIN, JS_END, r'\[0x([0-9A-F]{4}), \[([^\]]*)\]\]')
    missing = [chr(cp) for cp in want if cp not in c]
    extra = [chr(cp) for cp in c if cp not in want]
    ok = not missing and not extra and c == js
    print('CJK glyphs: %d used, %d in ats_mini_font.c, %d in ats_sim.js, missing=%s extra=%s js_match=%s'
          % (len(want), len(c), len(js), ''.join(missing) or '-', ''.join(extra) or '-', c == js))
    return 0 if ok else 1


def preview(glyphs, out):
    from PIL import Image
    sc, per = 8, 16
    cps = sorted(glyphs)
    img = Image.new('RGB', (per * 13 * sc, ((len(cps) + per - 1) // per) * 12 * sc), (9, 15, 29))
    for i, cp in enumerate(cps):
        ox, oy = (i % per) * 13 * sc, (i // per) * 12 * sc
        for y, row in enumerate(glyphs[cp]):
            for x in range(GLYPH_W):
                if row & (1 << (GLYPH_W - 1 - x)):
                    for dy in range(sc):
                        for dx in range(sc):
                            img.putpixel((ox + x * sc + dx, oy + y * sc + dy), (244, 248, 255))
    img.save(out)
    print('preview:', out)


def main():
    if hasattr(sys.stdout, 'reconfigure'):
        sys.stdout.reconfigure(encoding='utf-8')
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--check', action='store_true', help='verify the generated tables (no font needed)')
    ap.add_argument('--preview', metavar='PNG', help='also write an 8x zoom sheet of the glyphs')
    args = ap.parse_args()
    if args.check:
        return check()
    cps = used_codepoints()
    glyphs = rasterize(cps)
    splice(FONT_C, C_BEGIN, C_END, c_table(glyphs))
    splice(SIM_JS, JS_BEGIN, JS_END, js_table(glyphs))
    print('generated %d CJK glyphs (%d bytes .rodata): %s'
          % (len(glyphs), len(glyphs) * 22, ''.join(chr(cp) for cp in cps)))
    if args.preview:
        preview(glyphs, args.preview)
    return check()


if __name__ == '__main__':
    sys.exit(main())
