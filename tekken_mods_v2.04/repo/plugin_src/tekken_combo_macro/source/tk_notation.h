#ifndef TK_NOTATION_H
#define TK_NOTATION_H
// v2.23 (menu v2.02): Tekken-style notation for the combo maker, plain C (host-testable).
// Typing "d/f+2" is one press instead of a trip through three menu rows, and notation expresses what the
// build screen cannot: two buttons on the same frame (1+2), the back buttons (7/8) and back-to-back links (~).
//
//   d/f+2      one press: Down-Right held together with Triangle
//   1+2        Square and Triangle on the same frame
//   b+1,3      Left+Square, then X, on the screen's gap
//   b+1~3      the same two presses, back to back (no released frame between them)
//   u/f,n,4    hop forward, let go for one gap, Circle
//
// Grammar: presses separated by ',' (screen gap) or '~' (back to back). Words inside a press are joined by '+'.
// A word is a direction (n f b u d, or two of them: d/f d/b u/f u/b) or one button (1..8). At most one
// direction and one button per press; 'n' alone is an empty step, which is just extra gap.
// Needs MkPress and the MB_* masks from menu_logic.h above it.

// Buttons are numbered the way Tekken players number them: 1 Square, 2 Triangle, 3 X, 4 Circle, then shoulders.
#define TKN_BTN_1 0x00008000u   // Square
#define TKN_BTN_2 0x00001000u   // Triangle
#define TKN_BTN_3 0x00004000u   // X
#define TKN_BTN_4 0x00002000u   // Circle
#define TKN_BTN_5 0x00000400u   // L1
#define TKN_BTN_6 0x00000800u   // R1
#define TKN_BTN_7 0x00000100u   // L2
#define TKN_BTN_8 0x00000200u   // R2

#define TKN_DIR_MASK 0x00F0u    // the four D-pad direction bits
#define TKN_BTN_MASK 0x0FF00u   // 1..8 above: L2 0x0100, R2 0x0200, L1 0x0400, R1 0x0800, Triangle 0x1000, Circle 0x2000, X 0x4000, Square 0x8000
#define TKN_MAX_LEN  64         // characters the input screen holds (the text box scrolls)

enum { TKN_OK = 0, TKN_ERR_EMPTY, TKN_ERR_BAD_CHAR, TKN_ERR_BAD_DIR, TKN_ERR_DIR_TWICE, TKN_ERR_NEED_PLUS,
       TKN_ERR_NEUTRAL_MIX, TKN_ERR_TOO_MANY, TKN_ERR_SEPARATOR, TKN_ERR_DANGLING_PLUS };

static inline const char *tkn_error_name(int e) {
    switch (e) {
    case TKN_OK:              return "ok";
    case TKN_ERR_EMPTY:       return "Type a combo first";
    case TKN_ERR_BAD_CHAR:    return "Unknown character";
    case TKN_ERR_BAD_DIR:     return "Bad direction: use u d f b or a diagonal";
    case TKN_ERR_DIR_TWICE:   return "Only one direction per press";
    case TKN_ERR_NEED_PLUS:   return "Put + between buttons (1+2, not 12)";
    case TKN_ERR_NEUTRAL_MIX: return "n cannot be combined with a button";
    case TKN_ERR_TOO_MANY:    return "Too many presses for the maker";
    case TKN_ERR_SEPARATOR:   return "Put the , or ~ between two presses";
    case TKN_ERR_DANGLING_PLUS: return "A + needs a direction or a button after it";
    default:                  return "?";
    }
}

static inline int tkn_dir_bit(char c) {
    return c == 'f' ? (int)MB_RIGHT : c == 'b' ? (int)MB_LEFT : c == 'u' ? (int)MB_UP : c == 'd' ? (int)MB_DOWN : 0;
}
static inline int tkn_btn_bit(char c) {
    switch (c) {
    case '1': return (int)TKN_BTN_1; case '2': return (int)TKN_BTN_2;
    case '3': return (int)TKN_BTN_3; case '4': return (int)TKN_BTN_4;
    case '5': return (int)TKN_BTN_5; case '6': return (int)TKN_BTN_6;
    case '7': return (int)TKN_BTN_7; case '8': return (int)TKN_BTN_8;
    default:  return 0;
    }
}
static inline int tkn_is_dir_char(char c) { return c == 'n' || c == 'f' || c == 'b' || c == 'u' || c == 'd'; }
static inline int tkn_is_btn_char(char c) { return c >= '1' && c <= '8'; }
static inline int tkn_is_sep(char c) { return c == ',' || c == '~'; }
static inline int tkn_opposite(int acc, int b) {
    // Up against Down, Left against Right, in either order: the pad cannot hold both.
    return ((acc & (int)MB_UP) && (b & (int)MB_DOWN)) || ((acc & (int)MB_DOWN) && (b & (int)MB_UP)) ||
           ((acc & (int)MB_LEFT) && (b & (int)MB_RIGHT)) || ((acc & (int)MB_RIGHT) && (b & (int)MB_LEFT));
}

// Parses one press, from *pp up to (not including) the next separator or the end. A press is one direction
// word and one or more button words joined by '+', all on the same frame ("d/f+1+2", "2+d/f"). On success
// *bits is the buttons word and *pp is left on the separator or the terminator. On error *err_at marks the
// offending character and the press is dropped.
static inline int tkn_parse_press(const char *s, int *pp, uint32_t *bits, int *err_at) {
    uint32_t dir = 0, btn = 0;
    int have_dir = 0, words = 0, neutral = 0;
    for (;;) {
        while (s[*pp] == ' ') (*pp)++;
        if (!s[*pp] || tkn_is_sep(s[*pp])) break;
        const int wstart = *pp;
        if (tkn_is_btn_char(s[*pp])) {
            const int bit = tkn_btn_bit(s[*pp]);
            if (btn & (uint32_t)bit) { *err_at = wstart; return TKN_ERR_NEED_PLUS; }     // 1+1
            if (neutral) { *err_at = wstart; return TKN_ERR_NEUTRAL_MIX; }               // n+1
            btn |= (uint32_t)bit; (*pp)++;
            if (tkn_is_btn_char(s[*pp])) { *err_at = *pp; return TKN_ERR_NEED_PLUS; }     // 12
        } else if (tkn_is_dir_char(s[*pp])) {
            if (have_dir) { *err_at = wstart; return TKN_ERR_DIR_TWICE; }
            if (s[*pp] == 'n') {
                if (btn) { *err_at = wstart; return TKN_ERR_NEUTRAL_MIX; }   // 1+n
                neutral = 1; have_dir = 1; (*pp)++;
            } else {
                int acc = 0;
                for (;;) {
                    if (s[*pp] == '/') {
                        (*pp)++;
                        if (!tkn_is_dir_char(s[*pp]) || s[*pp] == 'n') { *err_at = *pp; return TKN_ERR_BAD_DIR; }
                        continue;
                    }
                    if (!tkn_is_dir_char(s[*pp])) break;
                    if (s[*pp] == 'n') { *err_at = *pp; return TKN_ERR_NEUTRAL_MIX; }       // d/n, u/n
                    const int b = tkn_dir_bit(s[*pp]);
                    if (tkn_opposite(acc, b)) { *err_at = *pp; return TKN_ERR_BAD_DIR; }    // d/u, f/b
                    acc |= b; (*pp)++;
                }
                dir = (uint32_t)acc; have_dir = 1;
            }
        } else {
            *err_at = *pp; return TKN_ERR_BAD_CHAR;
        }
        words++;
        while (s[*pp] == ' ') (*pp)++;
        if (s[*pp] == '+') {
            (*pp)++;
            while (s[*pp] == ' ') (*pp)++;
            if (!s[*pp] || tkn_is_sep(s[*pp])) { *err_at = *pp; return TKN_ERR_DANGLING_PLUS; } // dangling +
            continue;
        }
        if (!s[*pp] || tkn_is_sep(s[*pp])) break;
        *err_at = *pp; return TKN_ERR_BAD_CHAR;                                  // "d/f 2" or "1 2" without a +
    }
    if (!words) { *err_at = *pp; return TKN_ERR_SEPARATOR; }                      // ",," or a leading separator
    *bits = dir | btn;
    return TKN_OK;
}

// Parses a whole combo into mk[]: buttons, and the gap of that press in hundredths of a second.
// def_cs is what ',' means, back_to_back is what '~' means. Returns the press count, or 0 with *err set.
static inline int tkn_parse(const char *s, MkPress *mk, int max, uint32_t def_cs, uint32_t back_to_back,
                            int *err, int *err_at) {
    int p = 0, n = 0;
    *err = TKN_OK; *err_at = 0;
    while (s[p] == ' ') p++;
    if (!s[p]) { *err = TKN_ERR_EMPTY; return 0; }
    for (;;) {
        uint32_t bits = 0;
        const int e = tkn_parse_press(s, &p, &bits, err_at);
        if (e != TKN_OK) { *err = e; return 0; }
        if (n >= max) { *err = TKN_ERR_TOO_MANY; *err_at = p; return 0; }
        mk[n].buttons = bits;
        mk[n].cs = def_cs;
        if (s[p] == '~') { mk[n].cs = back_to_back; p++; }
        else if (s[p] == ',') p++;
        n++;
        while (s[p] == ' ') p++;
        if (!s[p]) break;
        if (tkn_is_sep(s[p])) { *err = TKN_ERR_SEPARATOR; *err_at = p; return 0; }   // ",," or a trailing separator
    }
    return n;
}

// Names a buttons word back in the same notation ("d/f+2", "1+2", "n"). Shows what was parsed on screen and
// lets the host tests round-trip. Returns out.
static inline const char *tkn_format(char *out, size_t on, uint32_t buttons) {
    static const char *dirs[] = {"n", "u", "u/f", "f", "d/f", "d", "d/b", "b", "u/b"};
    static const uint32_t masks[] = {0u, MB_UP, MB_UP | MB_RIGHT, MB_RIGHT, MB_DOWN | MB_RIGHT, MB_DOWN,
                                     MB_DOWN | MB_LEFT, MB_LEFT, MB_UP | MB_LEFT};
    char buf[TKN_MAX_LEN];
    size_t used = 0;
    const uint32_t d = buttons & TKN_DIR_MASK;
    const char *dname = "?";
    for (size_t i = 0; i < sizeof(dirs) / sizeof(dirs[0]); i++) if (masks[i] == d) { dname = dirs[i]; break; }
    if (d) for (const char *q = dname; *q && used + 1 < sizeof(buf); q++) buf[used++] = *q;
    for (char c = '1'; c <= '8'; c++) {
        if (!(buttons & (uint32_t)tkn_btn_bit(c))) continue;
        if (used && used + 1 < sizeof(buf)) buf[used++] = '+';
        if (used + 1 < sizeof(buf)) buf[used++] = c;
    }
    if (buttons & ~(TKN_DIR_MASK | TKN_BTN_MASK) & 0x7FFFFFFFu) {                 // a bit the notation cannot name
        if (used && used + 1 < sizeof(buf)) buf[used++] = '+';
        if (used + 1 < sizeof(buf)) buf[used++] = '?';
    }
    buf[used] = 0;
    if (!used) { buf[0] = 'n'; buf[1] = 0; }
    snprintf(out, on, "%s", buf);
    return out;
}

#endif
