// v2.28 companion API, part 1: just enough JSON for one flat request object.
//
// The phone sends one object per line: {"pin":"1234","cmd":"save","n":3,"notation":"d/f+2"}. Writing a
// real parser for that would be hundreds of lines and a lifetime of bugs, and a full parser is not what
// this needs: every field is a top-level scalar, so a scanner that walks the object and reports
// (key, kind, value) is enough, and it can be read and tested on the host.
//
// Deliberately NOT supported, because the protocol does not use them: nested objects as request values,
// \u escapes, duplicate keys (first wins). Numbers are integers only - the protocol has no floats.
#ifndef TK_REMOTE_JSON_H
#define TK_REMOTE_JSON_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>

#define RJ_MAX_FIELDS 12
#define RJ_STR_MAX   128
#define RJ_MAX_PRESSES 32     // presses in one exact save: the maker's 40 would need a 2 KB line anyway
#define RJ_OBJS_MAX   1400    // the press objects of one save, as text

enum { RJ_NONE = 0, RJ_STR, RJ_INT, RJ_BOOL, RJ_ARRAY, RJ_OBJECTS };

typedef struct {
  char key[24];
  int  kind;
  char str[RJ_STR_MAX];      // RJ_STR: decoded value. RJ_ARRAY: kept only if every element is an int.
  int64_t num;               // RJ_INT / RJ_BOOL
  int  arr[8], arr_len;      // RJ_ARRAY of integers ("stk":[3,7])
  char objs[RJ_OBJS_MAX];    // RJ_OBJECTS: the objects as text, SOH-separated
  size_t objs_len;
  int  present;
} RjField;

typedef struct { RjField f[RJ_MAX_FIELDS]; int n; int err; } RjObj;

typedef struct {
  char b[24];               // the press in notation ("d/f+2", "1+2")
  int cs;                   // gap after this press, hundredths of a second, 0 = back to back
  int hold;                 // frames held, 0 = not given
} RjPress;
typedef struct { RjPress p[RJ_MAX_PRESSES]; int n; int err; } RjPressList;

enum { RJ_OK = 0, RJ_E_TRUNC, RJ_E_SYNTAX };

static inline const char *rj_skip_ws(const char *p) {
  while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
  return p;
}

// Reads a quoted string into out, decoding \" \\ \/ \b \f \n \r \t. \u is refused as RJ_E_SYNTAX: the
// protocol is ASCII, and silently mangling a non-ASCII name would be worse than saying no.
static inline const char *rj_read_str(const char *p, char *out, size_t on, int *err) {
  size_t used = 0;
  if (*p != '"') { *err = RJ_E_SYNTAX; return 0; }
  p++;
  while (*p && *p != '"') {
    char c = *p;
    if (c == '\\') {
      p++;
      switch (*p) {
        case '"': c = '"'; break;  case '\\': c = '\\'; break; case '/': c = '/'; break;
        case 'b': c = '\b'; break; case 'f': c = '\f'; break;  case 'n': c = '\n'; break;
        case 'r': c = '\r'; break; case 't': c = '\t'; break;
        default: *err = RJ_E_SYNTAX; return 0;
      }
      p++;
    } else {
      p++;
    }
    if (used + 1 >= on) { *err = RJ_E_TRUNC; return 0; }
    out[used++] = c;
  }
  if (*p != '"') { *err = RJ_E_SYNTAX; return 0; }
  out[used] = 0;
  return p + 1;
}

static inline RjField *rj_add(RjObj *o, const char *key) {
  if (o->n >= RJ_MAX_FIELDS) { o->err = RJ_E_TRUNC; return 0; }
  RjField *f = &o->f[o->n++];
  memset(f, 0, sizeof(*f));
  snprintf(f->key, sizeof(f->key), "%s", key);
  f->present = 1;
  return f;
}

// Parses one flat object. On any error o->err is set and the fields read so far are still there, so a
// handler can report "args" instead of dropping the connection: a truncated line from a slow phone
// should not look like a protocol violation.
static inline int rj_parse(const char *p, RjObj *o) {
  memset(o, 0, sizeof(*o));
  p = rj_skip_ws(p);
  if (*p != '{') { o->err = RJ_E_SYNTAX; return o->err; }
  p = rj_skip_ws(p + 1);
  if (*p == '}') return RJ_OK;
  for (;;) {
    char key[24];
    p = rj_read_str(p, key, sizeof(key), &o->err);
    if (!p) return o->err;
    p = rj_skip_ws(p);
    if (*p != ':') { o->err = RJ_E_SYNTAX; return o->err; }
    p = rj_skip_ws(p + 1);

    RjField *f = rj_add(o, key);
    if (!f) return o->err;

    if (*p == '"') {
      f->kind = RJ_STR;
      p = rj_read_str(p, f->str, sizeof(f->str), &o->err);
      if (!p) return o->err;
    } else if (*p == '[') {
      // An array of integers ("stk") or of objects ("presses"). The objects are copied verbatim and parsed
      // by rj_presses(); the scanner does not need to understand them, only to find their ends, which is
      // what keeps this file small without making the protocol's one nested value a special case.
      p = rj_skip_ws(p + 1);
      if (*p == '{') {
        f->kind = RJ_OBJECTS;
        while (*p == '{') {
          const char *start = p;
          int depth = 0, in_str = 0, esc = 0;
          for (; *p; p++) {
            const char c = *p;
            if (in_str) {
              if (esc) esc = 0;
              else if (c == '\\') esc = 1;
              else if (c == '"') in_str = 0;
              continue;
            }
            if (c == '"') in_str = 1;
            else if (c == '{' || c == '[') depth++;
            else if (c == '}' || c == ']') { depth--; if (!depth) { p++; break; } }
          }
          if (depth) { o->err = RJ_E_SYNTAX; return o->err; }
          // keep the objects glued together with an SOH separator so they fit one field's worth of text
          size_t len = (size_t)(p - start);
          if (f->objs_len + len + 2 >= sizeof(f->objs)) { o->err = RJ_E_TRUNC; return o->err; }
          memcpy(f->objs + f->objs_len, start, len);
          f->objs_len += len;
          f->objs[f->objs_len++] = '\x01';
          p = rj_skip_ws(p);
          if (*p == ',') { p = rj_skip_ws(p + 1); continue; }
          break;
        }
        if (*p != ']') { o->err = RJ_E_SYNTAX; return o->err; }
        p++;
      } else {
        f->kind = RJ_ARRAY;
        while (*p && *p != ']') {
          int neg = 0; int64_t v = 0;
          if (*p == '-') { neg = 1; p++; }
          if (*p < '0' || *p > '9') { o->err = RJ_E_SYNTAX; return o->err; }
          while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); p++; }
          if (f->arr_len < 8) f->arr[f->arr_len++] = (int)(neg ? -v : v);
          p = rj_skip_ws(p);
          if (*p == ',') { p = rj_skip_ws(p + 1); continue; }
          break;
        }
        if (*p != ']') { o->err = RJ_E_SYNTAX; return o->err; }
        p++;
      }
    } else if (!strncmp(p, "true", 4)) {
      f->kind = RJ_BOOL; f->num = 1; p += 4;
    } else if (!strncmp(p, "false", 5)) {
      f->kind = RJ_BOOL; f->num = 0; p += 5;
    } else if (!strncmp(p, "null", 4)) {
      f->kind = RJ_NONE; p += 4;
    } else if (*p == '-' || (*p >= '0' && *p <= '9')) {
      int neg = 0;
      if (*p == '-') { neg = 1; p++; }
      if (*p < '0' || *p > '9') { o->err = RJ_E_SYNTAX; return o->err; }
      f->kind = RJ_INT;
      while (*p >= '0' && *p <= '9') { f->num = f->num * 10 + (*p - '0'); p++; }
      if (neg) f->num = -f->num;
    } else {
      o->err = RJ_E_SYNTAX;
      return o->err;
    }

    p = rj_skip_ws(p);
    if (*p == ',') { p = rj_skip_ws(p + 1); continue; }
    if (*p == '}') { p++; break; }
    o->err = RJ_E_SYNTAX;
    return o->err;
  }
  return RJ_OK;
}

static inline RjField *rj_get(RjObj *o, const char *key) {
  for (int i = 0; i < o->n; i++) if (!strcmp(o->f[i].key, key) && o->f[i].present) return &o->f[i];
  return 0;
}
static inline const char *rj_str(RjObj *o, const char *key, const char *dflt) {
  RjField *f = rj_get(o, key);
  return f && f->kind == RJ_STR ? f->str : dflt;
}
// Returns 1 and writes *out when the field is an integer (or a bool, which is an integer with 0/1).
static inline int rj_int(RjObj *o, const char *key, int *out) {
  RjField *f = rj_get(o, key);
  if (!f || (f->kind != RJ_INT && f->kind != RJ_BOOL)) return 0;
  *out = (int)f->num;
  return 1;
}

// Reads an RJ_OBJECTS field back as presses. Each object must be flat and carry "b" (a notation press);
// "cs" and "hold" are optional. Anything else is refused rather than guessed at, because a save with a
// misread gap writes a combo that plays at the wrong speed and the phone has no way to notice.
static inline int rj_presses(RjObj *o, const char *key, RjPressList *out) {
  memset(out, 0, sizeof(*out));
  RjField *f = rj_get(o, key);
  if (!f || f->kind != RJ_OBJECTS) { out->err = RJ_E_SYNTAX; return -1; }
  size_t at = 0;
  while (at < f->objs_len) {
    if (out->n >= RJ_MAX_PRESSES) { out->err = RJ_E_TRUNC; return -1; }
    size_t end = at;
    while (end < f->objs_len && f->objs[end] != '\x01') end++;
    char one[RJ_OBJS_MAX];
    const size_t len = end - at;
    if (len + 1 >= sizeof(one)) { out->err = RJ_E_TRUNC; return -1; }
    memcpy(one, f->objs + at, len);
    one[len] = 0;
    at = end + 1;

    RjObj po;
    if (rj_parse(one, &po) != RJ_OK) { out->err = RJ_E_SYNTAX; return -1; }
    const char *b = rj_str(&po, "b", 0);
    if (!b || !*b) { out->err = RJ_E_SYNTAX; return -1; }
    RjPress *pr = &out->p[out->n];
    snprintf(pr->b, sizeof(pr->b), "%s", b);
    int v = 0;
    pr->cs = rj_int(&po, "cs", &v) ? v : -1;    // -1 = not given, the caller decides the default
    v = 0;
    pr->hold = rj_int(&po, "hold", &v) ? v : 0;
    out->n++;
  }
  if (!out->n) { out->err = RJ_E_SYNTAX; return -1; }
  return out->n;
}

// Appends one JSON string field. Escapes exactly the characters that would break the line, plus any
// control byte: the phone reads these lines one at a time, so a stray \n inside a value would
// desynchronise the whole stream.
static inline void rj_esc(char *out, size_t on, const char *s) {
  size_t used = strlen(out);
  for (const unsigned char *q = (const unsigned char *)s; *q && used + 8 < on; q++) {
    unsigned char c = *q;
    if (c == '"' || c == '\\') { out[used++] = '\\'; out[used++] = (char)c; }
    else if (c == '\n') { out[used++] = '\\'; out[used++] = 'n'; }
    else if (c == '\r') { out[used++] = '\\'; out[used++] = 'r'; }
    else if (c == '\t') { out[used++] = '\\'; out[used++] = 't'; }
    else if (c < 0x20) { out[used++] = '?'; }
    else out[used++] = (char)c;
  }
  out[used] = 0;
}

// An output buffer that remembers whether it overflowed. snprintf truncating silently is how a response
// ends up as a half-written object, which the phone cannot parse and which looks like a dead plugin;
// `over` lets the answer be replaced by an error line instead.
typedef struct { char *p; size_t cap, n; int over; } RjBuf;

static inline void rj_buf_init(RjBuf *b, char *p, size_t cap) { b->p = p; b->cap = cap; b->n = 0; b->over = 0; if (cap) p[0] = 0; }
static inline void rj_buf_add(RjBuf *b, const char *fmt, ...) {
  if (b->over || b->n + 1 >= b->cap) { b->over = 1; return; }
  va_list ap;
  va_start(ap, fmt);
  int w = vsnprintf(b->p + b->n, b->cap - b->n, fmt, ap);
  va_end(ap);
  if (w < 0 || b->n + (size_t)w >= b->cap) { b->over = 1; return; }
  b->n += (size_t)w;
}
static inline void rj_kv_str(RjBuf *b, const char *key, const char *val) {
  char esc[RJ_STR_MAX * 2];
  esc[0] = 0;
  rj_esc(esc, sizeof(esc), val);
  rj_buf_add(b, ",\"%s\":\"%s\"", key, esc);
}
static inline void rj_kv_int(RjBuf *b, const char *key, long long val) {
  rj_buf_add(b, ",\"%s\":%lld", key, val);
}
static inline void rj_kv_raw(RjBuf *b, const char *key, const char *raw) {
  rj_buf_add(b, ",\"%s\":%s", key, raw);
}

#endif
