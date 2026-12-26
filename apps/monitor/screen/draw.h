/* rectangles, letters and digits. Every changed dot is painted once, in its final colour, so one picture on the screen does not flicker */
#include "font.h"

#define W 1280
#define H 480
#define BACK 0x0b0c0eu
#define TILE 0x191b1fu
#define INK 0xffffffu
#define DIM 0xa4a6abu
#define OFF 0x6f7176u
#define BLUE 0x338cedu
#define ORANGE 0xe76624u
#define TRACK 0x22364du /* the empty part of a bar, a dark step of the same blue */
#define WARN 0xff6a4du /* always with the word HIGH or LOW */
#define FOCUS 0xf39b3fu /* what the knob is on, as in the CIC's own menus */
#define FOCUS_FILL 0x3a3c41u

static int clip_left, clip_top, clip_right = W, clip_bottom = H; /* nothing is painted outside */

static void clip(int left, int top, int right, int bottom)
{
    clip_left = left < 0 ? 0 : left; clip_right = right > W ? W : right;
    clip_top = top < 0 ? 0 : top; clip_bottom = bottom > H ? H : bottom;
}

static void color(unsigned c) { gf_context_set_fgcolor(ctx, 0xff000000u | c); }

static void box(int x, int y, int w, int h)
{
    if (x < clip_left) { w -= clip_left - x; x = clip_left; }
    if (y < clip_top) { h -= clip_top - y; y = clip_top; }
    if (x + w > clip_right) w = clip_right - x;
    if (y + h > clip_bottom) h = clip_bottom - y;
    if (w > 0 && h > 0) gf_draw_rect(ctx, x, y, x + w - 1, y + h - 1);
}

static void fill(unsigned c, int x, int y, int w, int h) { color(c); box(x, y, w, h); }

static void frame(unsigned c, int x, int y, int w, int h, int thick)
{
    color(c);
    box(x, y, w, thick); box(x, y + h - thick, w, thick);
    box(x, y + thick, thick, h - 2 * thick); box(x + w - thick, y + thick, thick, h - 2 * thick);
}

static unsigned mix(unsigned from, unsigned to, int k, int n)
{
    unsigned c = 0;
    int s;
    for (s = 0; s < 24; s += 8) {
        int a = from >> s & 0xff, b = to >> s & 0xff;
        c |= (unsigned)(a + (b - a) * k / n) << s;
    }
    return c;
}

#define NARROW_1 'I' /* in the digits: a 1 in front, closer to the next digit */

static const struct glyph *glyph_of(const struct font *f, unsigned char ch)
{
    int i;
    if (f->digits) i = ch >= '0' && ch <= '9' ? ch - '0' : ch == '.' ? 10 : ch == '-' ? 11 : ch == NARROW_1 ? 13 : 12;
    else i = ch >= 32 && ch < 127 ? ch - 32 : ch == 0xb0 ? 95 : '?' - 32;
    return &f->glyphs[i];
}

/* y is the top of a capital. on = the colour behind it, it is painted too when solid */
static int letter(const struct font *f, int x, int y, unsigned c, unsigned on, int solid, unsigned char ch)
{
    const struct glyph *g = glyph_of(f, ch);
    const struct piece *p = &pieces[g->first];
    int shade, i;
    if (x >= clip_right || x + g->wide <= clip_left || y - f->above >= clip_bottom || y - f->above + f->h <= clip_top) return g->wide;
    for (shade = 0; shade < SHADES; ++shade) {
        if (shade == 0 && !solid) { p += g->n[0]; continue; }
        if (g->n[shade]) color(mix(on, c, shade, SHADES - 1));
        for (i = 0; i < g->n[shade]; ++i, ++p) box(x + p->x, y - f->above + p->y, p->w, p->h);
    }
    return g->wide;
}

static int width(const struct font *f, const char *s)
{
    int w = 0;
    for (; *s; ++s) w += glyph_of(f, (unsigned char)*s)->wide;
    return w;
}

/* stops before right */
static int text_at(const struct font *f, int x, int y, unsigned c, unsigned on, const char *s, int right)
{
    for (; *s && x + glyph_of(f, (unsigned char)*s)->wide <= right; ++s) x += letter(f, x, y, c, on, 0, (unsigned char)*s);
    return x;
}

static void text_to(const struct font *f, int right, int y, unsigned c, unsigned on, const char *s) { text_at(f, right - width(f, s), y, c, on, s, right); }

static void text_mid(const struct font *f, int middle, int y, unsigned c, unsigned on, const char *s) { text_at(f, middle - width(f, s) / 2, y, c, on, s, W); }

/* texts are put together piece by piece, each returns the new end */
static char *add(char *to, const char *s) { while ((*to = *s++)) ++to; return to; }

static char *add_number(char *to, int v, int decimals)
{
    char t[14];
    int n = 0, minus = v < 0;
    unsigned u = minus ? -(unsigned)v : (unsigned)v;
    do { t[n++] = (char)('0' + u % 10); u /= 10; if (n == decimals) t[n++] = '.'; } while (u || (decimals && n <= decimals + 1));
    if (minus) t[n++] = '-';
    while (n) *to++ = t[--n];
    *to = 0;
    return to;
}

static char *add_clock(char *to, int s) /* 2:05 */
{
    to = add_number(to, s / 60, 0);
    *to++ = ':'; *to++ = (char)('0' + s % 60 / 10); *to++ = (char)('0' + s % 10); *to = 0;
    return to;
}

static int same(const char *a, const char *b) { while (*a && *a == *b) ++a, ++b; return *a == *b; }

static int starts(const char *s, const char *with) { while (*with) if (*s++ != *with++) return 0; return 1; }

static const char *next_word(const char *s) { while (*s && *s != ' ' && *s != '\n') ++s; return *s == ' ' ? s + 1 : s; }
