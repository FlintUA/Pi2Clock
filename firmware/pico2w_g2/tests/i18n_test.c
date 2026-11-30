// Every OLED text: present in each language, valid UTF-8, drawable with the OLED font, at most one
// screen line (36 characters), and with the same printf conversions as English.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "i18n.h"
#include "oled_font.h"

static int next_cp(const char **s) {
    const unsigned char *p = (const unsigned char *)*s;
    int c = *p++, extra = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : -1;
    assert(extra >= 0);
    c &= extra == 0 ? 0x7F : extra == 1 ? 0x1F : 0x0F;
    for (int i = 0; i < extra; ++i) { assert((*p & 0xC0) == 0x80); c = (c << 6) | (*p++ & 0x3F); }
    *s = (const char *)p;
    return c;
}

static int in_font(int cp) {
    for (int i = 0; i < FONT_SMALL_COUNT; ++i) if (font_small_cp[i] == cp) return 1;
    return 0;
}

static void conversions(const char *s, char *out) {        // "%s%lu%02u" -> "sluu"
    size_t n = 0;
    for (; *s; ++s) {
        if (*s != '%') continue;
        ++s;
        if (*s == '%') continue;
        while (*s && strchr("0123456789.-", *s)) ++s;
        out[n++] = *s;                                       // no strcat: MSVC /WX rejects it (C4996)
        if (*s == 'l') out[n++] = *++s;
    }
    out[n] = 0;
}

int main(void) {
    char ref[32], got[32];
    int bad = 0;
    setvbuf(stdout, NULL, _IONBF, 0);
    for (int id = 0; id < T_COUNT; ++id) {
        conversions(i18n_text(LANG_EN, (ui_text_t)id), ref);
        for (int l = 0; l < LANG_COUNT; ++l) {
            const char *s = i18n_text((ui_lang_t)l, (ui_text_t)id), *p = s;
            assert(s && *s);
            int n = 0;
            while (*p) {
                int cp = next_cp(&p);
                if (!in_font(cp)) { printf("missing glyph U+%04X in \"%s\"\n", cp, s); ++bad; }
                ++n;
            }
            if (n > 36) { printf("too long (%d): \"%s\"\n", n, s); ++bad; }
            // capital first letter, except fragments that continue a line
            {
                const char *q = s;
                int first = next_cp(&q);
                int lower = (first >= 'a' && first <= 'z') || (first >= 0x430 && first <= 0x44F) || first == 0x451 ||
                            first == 0xE4 || first == 0xF6 || first == 0xFC || first == 0xDF;
                if (lower && id != T_FADE_SUFFIX) { printf("lower-case start: \"%s\"\n", s); ++bad; }
            }
            conversions(s, got);
            if (strcmp(ref, got)) { printf("conversions differ: \"%s\"\n", s); ++bad; }
        }
    }
    assert(bad == 0);
    i18n_set(LANG_DE);
    assert(!strcmp(T(T_VOLUME), "Lautstärke") && !strcmp(i18n_weekday(1), "Mo"));
    i18n_set(LANG_RU);
    assert(!strcmp(i18n_weekday(7), "Вс"));
    return 0;
}
