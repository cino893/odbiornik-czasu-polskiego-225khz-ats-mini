#ifndef ECZAS_ATS_MINI_FONT_H
#define ECZAS_ATS_MINI_FONT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Crisp 5x10 embedded UTF-8 bitmap font stored entirely in Flash .rodata
 * (0 bytes SRAM). Rows 0..1 hold Polish top accents, rows 2..8 hold the 7px
 * glyph body, and row 9 holds descenders and Polish ogonki. Simplified
 * Chinese ideographs use separate 11x10 glyphs of the same 10 px height. */
#define ATS_FONT_W    5
#define ATS_FONT_H    10
#define ATS_FONT_ADV  6

/* Simplified Chinese glyphs (only the ideographs the ZH LCD texts use, see
 * scripts/gen_cjk_font.py): 11x10 px, same 10 px line height as the 5x10
 * font, 12 px advance, sorted by codepoint in Flash .rodata. */
#define ATS_FONT_CJK_W    11
#define ATS_FONT_CJK_ADV  12

typedef struct {
    uint8_t rows[ATS_FONT_H]; /* Bit 4 = leftmost pixel (x=0), Bit 0 = rightmost (x=4) */
} ats_glyph_t;

typedef struct {
    uint16_t cp;              /* BMP codepoint (U+3000..U+9FFF, U+FF00..U+FFEF) */
    uint16_t rows[ATS_FONT_H];/* Bit 10 = leftmost pixel (x=0), Bit 0 = rightmost (x=10) */
} ats_cjk_glyph_t;

/* Decode next UTF-8 codepoint from *p and advance *p.
 * Returns 0 at NUL terminator, '?' on malformed UTF-8 sequences. */
uint32_t ats_utf8_next(const char **p);

/* Lookup glyph bitmap for Unicode codepoint (ASCII 0x20..0x7E, all 18 Polish
 * diacritic letters, degree '°', micro 'µ', arrow '→', bullet '•').
 * Anything else (incl. CJK, see ats_font_lookup_cjk) falls back to '?'. */
const ats_glyph_t *ats_font_lookup(uint32_t codepoint);

/* 11x10 CJK glyph of a codepoint, or NULL when the CJK table has none. */
const ats_cjk_glyph_t *ats_font_lookup_cjk(uint32_t codepoint);

/* Number of CJK glyphs and the i-th one (host tests / tooling). */
unsigned ats_font_cjk_count(void);
const ats_cjk_glyph_t *ats_font_cjk_at(unsigned index);

/* true when the codepoint has its own glyph (no '?' fallback). */
int ats_font_has_glyph(uint32_t codepoint);

/* Unscaled advance: ATS_FONT_CJK_ADV for CJK glyphs, ATS_FONT_ADV otherwise. */
int ats_font_advance(uint32_t codepoint);

/* Exact pixel width of a mixed UTF-8 string at integer scale >= 1:
 * sum of the advances * scale minus the trailing 1 px gap * scale. */
int ats_font_measure_px(const char *utf8, int scale);

#ifdef __cplusplus
}
#endif

#endif /* ECZAS_ATS_MINI_FONT_H */
