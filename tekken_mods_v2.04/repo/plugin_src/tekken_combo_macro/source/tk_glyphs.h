#ifndef TK_GLYPHS_H
#define TK_GLYPHS_H
// v2.26: pad buttons and directions drawn as shapes. The menu font is basic ASCII (U+0000..U+007F), so the
// shapes cannot be characters; they are addressed by bytes 0x80..0x90, which no ASCII string contains.
// The codes live here because the screens (main.c) and the renderer (overlay_draw.h) must agree on them, and
// main.c includes the menu headers long before it includes the renderer.
//
// Only *display* text carries these bytes. What is stored and parsed stays plain notation ("d/f+2"), so the
// parser, the saved slots and every keyboard-ish path are untouched: tk_g_text() converts one to the other
// at the moment the row is drawn.
//
// Direction and button glyphs get their shapes in overlay_draw.h (ov_glyph), indexed by these same codes.

#define TK_G_BASE 0x80
enum {
    TK_G_SQUARE, TK_G_TRIANGLE, TK_G_CROSS, TK_G_CIRCLE,
    TK_G_L1, TK_G_R1, TK_G_L2, TK_G_R2,
    TK_G_UP, TK_G_DOWN, TK_G_LEFT, TK_G_RIGHT,
    TK_G_UR, TK_G_DR, TK_G_DL, TK_G_UL, TK_G_NEUTRAL,
    TK_G_COUNT
};
#define TK_GCH(c) ((char)(TK_G_BASE + (c)))

// One notation character as the shape a player sees on the pad.
static inline char tk_g_char(char c) {
    switch (c) {
    case '1': return TK_GCH(TK_G_SQUARE);
    case '2': return TK_GCH(TK_G_TRIANGLE);
    case '3': return TK_GCH(TK_G_CROSS);
    case '4': return TK_GCH(TK_G_CIRCLE);
    case '5': return TK_GCH(TK_G_L1);
    case '6': return TK_GCH(TK_G_R1);
    case '7': return TK_GCH(TK_G_L2);
    case '8': return TK_GCH(TK_G_R2);
    case 'u': return TK_GCH(TK_G_UP);
    case 'd': return TK_GCH(TK_G_DOWN);
    case 'f': return TK_GCH(TK_G_RIGHT);
    case 'b': return TK_GCH(TK_G_LEFT);
    case 'n': return TK_GCH(TK_G_NEUTRAL);
    default:  return c;                 // ',', '~', '+' and spaces stay as they are
    }
}

// A whole notation string as shapes. "d/f+2" becomes [up-right][+][triangle], one glyph instead of three
// characters, because a diagonal is one thing the player does with one thumb.
static inline const char *tk_g_text(char *out, size_t n, const char *s) {
    size_t used = 0;
    if (!n) return out;
    for (; s && *s && used + 1 < n; s++) {
        if (s[0] == 'd' && s[1] == '/') {
            char d = s[2];
            int g = d == 'f' ? TK_G_DR : d == 'b' ? TK_G_DL : 0;
            if (g) { out[used++] = TK_GCH(g); s += 2; continue; }
        }
        if (s[0] == 'u' && s[1] == '/') {
            char d = s[2];
            int g = d == 'f' ? TK_G_UR : d == 'b' ? TK_G_UL : 0;
            if (g) { out[used++] = TK_GCH(g); s += 2; continue; }
        }
        out[used++] = tk_g_char(*s);
    }
    out[used] = 0;
    return out;
}

// True when the byte is one of these glyphs (used by tests and by width counting).
static inline int tk_g_is_glyph(unsigned char c) { return c >= TK_G_BASE && c < TK_G_BASE + TK_G_COUNT; }

#endif
