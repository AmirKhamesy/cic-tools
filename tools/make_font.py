#!/usr/bin/env python3
"""Makes apps/monitor/screen/font.h: the letters and digits of the monitor, cut into rectangles.

Run:   python3 tools/make_font.py        (needs Pillow, only after a change of the sizes below)
The font is Barlow Semi Condensed, SIL Open Font License, see apps/monitor/screen/font/OFL.txt
"""
import os
from PIL import Image, ImageDraw, ImageFont

SCREEN = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'apps', 'monitor', 'screen')
FONTS = os.path.join(SCREEN, 'font')
LEVELS = 4  # background, two shades for the edge, ink
CAP = 0.7  # height of a capital in the font's own size
LETTERS = [chr(c) for c in range(32, 127)] + ['\u00b0']
DIGITS = list('0123456789.- I')  # I = a 1 in front, closer to the digit after it
SIZES = [('text', 'Medium', 22, LETTERS), ('head', 'SemiBold', 30, LETTERS)]
SIZES += [('digits%d' % c, 'SemiBold', c, DIGITS) for c in (48, 64, 72, 84, 108, 160, 220)]


def cut(px, w, h):
    """Runs of one shade in a row, joined with the same run in the row above."""
    done, open_runs = [], {}
    for y in range(h):
        runs, x = {}, 0
        while x < w:
            x0, v = x, px[y][x]
            while x < w and px[y][x] == v and x - x0 < 255:
                x += 1
            runs[(x0, x - x0, v)] = y
        for key in list(open_runs):
            if key not in runs:
                x0, wide, v = key
                done.append((v, x0, open_runs[key], wide, y - open_runs[key]))
                del open_runs[key]
        for key in runs:
            open_runs.setdefault(key, y)
    done += [(v, x0, y, wide, h - y) for (x0, wide, v), y in open_runs.items()]
    return sorted(done)


def main():
    out = ['/* made by tools/make_font.py, do not change it here. The sizes are in there too */',
           '/* Barlow Semi Condensed, Copyright 2017 The Barlow Project Authors, SIL Open Font License 1.1 (font/OFL.txt) */',
           '#define SHADES %d' % LEVELS,
           'struct piece { unsigned char x, y, w, h; };',
           'struct glyph { int first; short n[SHADES]; unsigned char wide; }; /* its pieces, sorted by shade */',
           '/* digits: only 0 to 9 . - a blank and a narrow 1, all but the . equally wide */',
           'struct font { const struct glyph *glyphs; int cap, above, h, digits; };', '']
    pieces, fonts = [], []
    for name, face, cap, letters in SIZES:
        font = ImageFont.truetype(os.path.join(FONTS, 'BarlowSemiCondensed-%s.ttf' % face), round(cap / CAP))
        only_digits = letters is DIGITS
        above = 2 if only_digits else round(cap * 0.32)  # room for what sticks out over a capital, and below the line
        below = 2 if only_digits else round(cap * 0.32)
        cell = round(max(font.getlength(c) for c in '0123456789') * 0.95)  # a little tighter than the widest digit
        glyphs, h = [], above + cap + below
        for letter in letters:
            c = '1' if letter == 'I' and only_digits else letter
            wide = cell if c in '0123456789- ' and only_digits else round(font.getlength(c))
            im = Image.new('L', (wide, h))
            left = (wide - font.getlength(c)) / 2 if only_digits else 0
            if only_digits and letter == 'I':
                left += cell * 0.08
            ImageDraw.Draw(im).text((left, above + cap), c, font=font, fill=255, anchor='ls')
            get = im.load()
            px = [[(get[x, y] * (LEVELS - 1) + 127) // 255 for x in range(wide)] for y in range(h)]
            cuts = cut(px, wide, h)
            glyphs.append((len(pieces), [sum(1 for k in cuts if k[0] == v) for v in range(LEVELS)], wide))
            pieces += [k[1:] for k in cuts]
        fonts.append((name, cap, above, h, only_digits, glyphs))
    out.append('static const struct piece pieces[%d] = {' % len(pieces))
    for i in range(0, len(pieces), 16):
        out.append(' ' + ' '.join('{%d,%d,%d,%d},' % p for p in pieces[i:i + 16]))
    out.append('};')
    for name, cap, above, h, only_digits, glyphs in fonts:
        out.append('static const struct glyph %s_glyphs[%d] = {' % (name, len(glyphs)))
        for first_piece, n, wide in glyphs:
            out.append(' {%d, {%s}, %d},' % (first_piece, ', '.join(map(str, n)), wide))
        out.append('};')
        out.append('static const struct font %s = {%s_glyphs, %d, %d, %d, %d};' % (name, name, cap, above, h, only_digits))
    open(os.path.join(SCREEN, 'font.h'), 'w').write('\n'.join(out) + '\n')
    print(len(pieces), 'pieces,', len(pieces) * 4 // 1024, 'KB')


main()
