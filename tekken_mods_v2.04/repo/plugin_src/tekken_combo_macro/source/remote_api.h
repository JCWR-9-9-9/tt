// v2.28 companion API, part 2: what a request means.
//
// The socket layer (remote_net.c) knows nothing about slots or speeds; this file knows nothing about
// sockets. Everything the answer depends on comes through RjWorld, so the host test can answer a
// request with made-up slots and a made-up menu and assert the exact bytes the phone would receive.
#ifndef TK_REMOTE_API_H
#define TK_REMOTE_API_H

#include "remote_json.h"

#define RJ_MIN_OUT    32      // smallest buffer that can hold an error line; below it nothing is written
#define RJ_SLOTS      10
#define RJ_NOTATION   96      // one line of combo notation, digits and separators only
#define RJ_MAX_STEPS  256     // the /slot command reports at most this many presses
#define RJ_PIN_LEN    4
// The port is part of the protocol the phone is written against, so it is named here, once. The socket
// layer binds it and the load notification prints it.
#define RJ_PORT       9876

typedef struct {
  int n;                      // 1..10
  int full;
  int steps;                  // frames on disk
  int presses;                // presses, i.e. what the notation has separated by , or ~
  char notation[RJ_NOTATION]; // "" when empty
  RjPress timing[RJ_MAX_PRESSES];  // exact gaps, for a client that will save the slot back
  int timing_n;
  const char *src;            // "pad" / "maker" / "" - whether a pad recorded it or the builder made it
} RjSlotInfo;

typedef struct {
  int plugin_ver;             // 0x228 for v2.28
  const char *installer;      // "02.09", the PKG's VERSION
  const char *tid;            // "CUSA06014"
  int game;                   // the plugin is attached to Tekken right now
  int menu_open;

  // menu state
  int slot;                   // 1..10
  int speed, ovl;
  int stk_x, stk_y;
  int recording, playing;
  const char *pin;            // the four characters the console shows; a request must quote them
  int health_ok;              // a percentage can be applied here (the DMG cave is up)
  int health_dmg;             // the chosen mode for P1, as the menu's own index
  int health_dmg2;            // the chosen mode for P2, as the menu's own index
  const char **health_names;  // the menu's mode list, index for index, so the reply can name it
  int health_count;
  int cfg_dirty;

  // capabilities the phone needs to draw labels; NULL entries end the list
  const char *const *speed_names; int speed_count;
  const char *const *ovl_names;   int ovl_count;
  int gap_def, gap_zero, gap_max;

  // actions. Each returns 0 on success, or an err code string.
  const char *(*slot_get)(void *ctx, int n, RjSlotInfo *out);
  // notation is the short form; presses (already validated by rj_presses when non-NULL) is the exact one.
  const char *(*slot_save)(void *ctx, int n, const char *notation, const RjPressList *presses,
                           int *steps, int *press_count);
  const char *(*slot_delete)(void *ctx, int n);
  const char *(*settings)(void *ctx, RjObj *req, char *changed, size_t chn);
  const char *(*record)(void *ctx);
  const char *(*play)(void *ctx, int n);
  const char *(*stop)(void *ctx);
  const char *(*health_set)(void *ctx, int on, int dmg, int p);
  // Called after any action that can change state, so the answer reports what happened rather than what
  // was true when the request arrived. main.c re-reads the menu and the slot table here.
  void (*refresh)(void *ctx);
  void *ctx;
} RjWorld;

// Fills getters so a caller reads the live values at answer time instead of a stale copy.
static inline int rj_slot_valid(int n) { return n >= 1 && n <= RJ_SLOTS; }

// One error line. Kept in one place so every refusal has the same shape, and so an error whose own
// message is a caller-supplied code cannot smuggle a quote into the JSON.
static inline int rj_fail(char *out, size_t outcap, const char *err) {
  char safe[32];
  size_t i = 0;
  for (; err && err[i] && i + 1 < sizeof(safe); i++)
    safe[i] = (err[i] >= 'a' && err[i] <= 'z') ? err[i] : '_';
  safe[i] = 0;
  snprintf(out, outcap, "{\"ok\":false,\"err\":\"%s\"}", safe);
  return (int)strlen(out);
}

// Builds the response line (without the trailing \n) for one parsed request. Returns the number of bytes
// written, or 0 when outcap is below RJ_MIN_OUT. A caller with a tiny buffer gets an empty string rather
// than a half-written object: the phone cannot tell a truncated line from a broken plugin. `out` must hold at least 512 bytes for /slots.
// The health reply names the mode the way the menu does: "Damage 60%" is what the user picked, and a bare
// 4 means nothing to the phone. health_names is the menu's list, index for index.
static inline void rj_health_obj(RjBuf *b, RjWorld *w) {
  char h[240];
  char esc[RJ_STR_MAX * 2];
  const char *n1 = (w->health_names && w->health_dmg >= 0 && w->health_dmg < w->health_count)
                   ? w->health_names[w->health_dmg] : "Normal";
  const char *n2 = (w->health_names && w->health_dmg2 >= 0 && w->health_dmg2 < w->health_count)
                   ? w->health_names[w->health_dmg2] : "Normal";
  esc[0] = 0;
  rj_esc(esc, sizeof(esc), n1);
  char esc2[RJ_STR_MAX * 2];
  esc2[0] = 0;
  rj_esc(esc2, sizeof(esc2), n2);
  // Both players are reported, so a phone that set P2 is not looking at P1's mode and concluding the
  // write did nothing. "mode"/"name" stay as player 1's, which is what a phone that sends no "p" changes.
  snprintf(h, sizeof(h), "{\"ok\":%s,\"mode\":%d,\"name\":\"%s\",\"p2\":{\"mode\":%d,\"name\":\"%s\"}}",
           w->health_ok ? "true" : "false", w->health_dmg, esc, w->health_dmg2, esc2);
  rj_kv_raw(b, "health", h);
}

static inline int rj_answer(RjWorld *w, const char *line, char *out, size_t outcap) {
  if (outcap < RJ_MIN_OUT) { if (outcap) out[0] = 0; return 0; }
  RjObj req;
  rj_parse(line, &req);
  RjBuf b;
  rj_buf_init(&b, out, outcap);

  // The PIN is what makes this safe to leave listening on a home network, so it has to be COMPARED, not
  // just counted: checking the length alone would accept any four characters and protect nothing.
  const char *pin = rj_str(&req, "pin", 0);
  if (!w->pin || strlen(w->pin) != RJ_PIN_LEN) { return rj_fail(out, outcap, "unsupported"); }
  if (!pin || strlen(pin) != RJ_PIN_LEN || memcmp(pin, w->pin, RJ_PIN_LEN) != 0)
    return rj_fail(out, outcap, "pin");
  if (req.err) { return rj_fail(out, outcap, "args"); }

  const char *cmd = rj_str(&req, "cmd", "");
  rj_buf_add(&b, "{\"ok\":true");

  if (!strcmp(cmd, "hello")) {
    rj_kv_str(&b, "svc", "tkcm");
    {  // 0x228 -> "2.28". The version word is hex nibbles ("2.27" is 0x227), so printing the low byte
       // as decimal would say 2.40 - the phone would then gate features on a version that does not exist.
      char v[16];
      snprintf(v, sizeof(v), "%d.%02X", (w->plugin_ver >> 8) & 0xFF, w->plugin_ver & 0xFF);
      rj_kv_str(&b, "plugin", v);
    }
    rj_kv_str(&b, "installer", w->installer);
    rj_kv_int(&b, "proto", 1);
    rj_kv_str(&b, "tid", w->tid);
    rj_kv_raw(&b, "game", w->game ? "true" : "false");
  } else if (!strcmp(cmd, "cap")) {
    char arr[256];
    size_t used = 0;
    arr[0] = 0;
    used += (size_t)snprintf(arr + used, sizeof(arr) - used, "[");
    for (int i = 0; i < w->speed_count; i++)
      used += (size_t)snprintf(arr + used, sizeof(arr) - used, "%s\"%s\"", i ? "," : "", w->speed_names[i]);
    snprintf(arr + used, sizeof(arr) - used, "]");
    rj_kv_raw(&b, "speeds", arr);

    used = 0; arr[0] = 0;
    used += (size_t)snprintf(arr + used, sizeof(arr) - used, "[");
    for (int i = 0; i < w->ovl_count; i++)
      used += (size_t)snprintf(arr + used, sizeof(arr) - used, "%s\"%s\"", i ? "," : "", w->ovl_names[i]);
    snprintf(arr + used, sizeof(arr) - used, "]");
    rj_kv_raw(&b, "ovls", arr);

    {
      char g[96];
      snprintf(g, sizeof(g), "{\"def\":%d,\"zero\":0,\"frames_per_cs\":1,\"max\":%d}", w->gap_def, w->gap_max);
      rj_kv_raw(&b, "gaps", g);
    }
    {
      char l[96];
      snprintf(l, sizeof(l), "{\"steps\":18000,\"slots\":%d,\"notation\":%d}", RJ_SLOTS, RJ_NOTATION);
      rj_kv_raw(&b, "limits", l);
    }
    rj_kv_raw(&b, "buttons", "[\"1\",\"2\",\"3\",\"4\",\"5\",\"6\",\"7\",\"8\"]");
  } else if (!strcmp(cmd, "state")) {
    char mask[64];
    size_t used = 0;
    mask[0] = 0;
    used += (size_t)snprintf(mask + used, sizeof(mask) - used, "[");
    int first = 1;
    for (int i = 1; i <= RJ_SLOTS; i++) {
      RjSlotInfo si;
      memset(&si, 0, sizeof(si));
      if (w->slot_get && !w->slot_get(w->ctx, i, &si) && si.full) {
        used += (size_t)snprintf(mask + used, sizeof(mask) - used, "%s\"%d\"", first ? "" : ",", i);
        first = 0;
      }
    }
    snprintf(mask + used, sizeof(mask) - used, "]");
    rj_kv_int(&b, "slot", w->slot);
    rj_kv_raw(&b, "slots_full", mask);
    rj_kv_int(&b, "speed", w->speed);
    rj_kv_int(&b, "ovl", w->ovl);
    {
      char s[32];
      snprintf(s, sizeof(s), "[%d,%d]", w->stk_x, w->stk_y);
      rj_kv_raw(&b, "stk", s);
    }
    rj_kv_raw(&b, "recording", w->recording ? "true" : "false");
    rj_kv_raw(&b, "playing", w->playing ? "true" : "false");
    rj_kv_raw(&b, "menu_open", w->menu_open ? "true" : "false");
    rj_health_obj(&b, w);
    rj_kv_raw(&b, "cfg_dirty", w->cfg_dirty ? "true" : "false");
  } else if (!strcmp(cmd, "slots")) {
    // One line per slot would be cleaner, but one answer per request is the whole protocol; 10 slots of
    // notation fit comfortably in the 4096-byte line limit.
    char arr[1800];
    size_t used = 0;
    arr[0] = 0;
    used += (size_t)snprintf(arr + used, sizeof(arr) - used, "[");
    for (int i = 1; i <= RJ_SLOTS; i++) {
      RjSlotInfo si;
      memset(&si, 0, sizeof(si));
      si.n = i;
      if (w->slot_get) w->slot_get(w->ctx, i, &si);
      char one[RJ_NOTATION * 2 + 96];
      char esc[RJ_NOTATION * 2];
      esc[0] = 0;
      rj_esc(esc, sizeof(esc), si.notation);
      snprintf(one, sizeof(one), "%s{\"n\":%d,\"full\":%s,\"steps\":%d,\"presses\":%d,\"notation\":\"%s\"%s%s%s}",
               i == 1 ? "" : ",", i, si.full ? "true" : "false", si.steps, si.presses, esc,
               si.full && si.src ? ",\"src\":\"" : "", si.full && si.src ? si.src : "",
               si.full && si.src ? "\"" : "");
      if (used + strlen(one) + 2 >= sizeof(arr)) break;
      used += (size_t)snprintf(arr + used, sizeof(arr) - used, "%s", one);
    }
    snprintf(arr + used, sizeof(arr) - used, "]");
    rj_kv_raw(&b, "slots", arr);
  } else if (!strcmp(cmd, "slot")) {
    int n = w->slot;
    if (!rj_int(&req, "n", &n)) n = w->slot;
    if (!rj_slot_valid(n)) { return rj_fail(out, outcap, "slot"); }
    RjSlotInfo si;
    memset(&si, 0, sizeof(si));
    si.n = n;
    if (w->slot_get) w->slot_get(w->ctx, n, &si);
    rj_kv_int(&b, "n", n);
    rj_kv_raw(&b, "full", si.full ? "true" : "false");
    rj_kv_int(&b, "steps", si.steps);
    rj_kv_str(&b, "notation", si.notation);
    if (si.full && si.src) rj_kv_str(&b, "src", si.src);
    if (si.full && si.timing_n) {
      char arr[RJ_OBJS_MAX];
      size_t used = 0;
      arr[0] = 0;
      used += (size_t)snprintf(arr + used, sizeof(arr) - used, "[");
      for (int i = 0; i < si.timing_n; i++) {
        char esc[RJ_STR_MAX * 2];
        esc[0] = 0;
        rj_esc(esc, sizeof(esc), si.timing[i].b);
        used += (size_t)snprintf(arr + used, sizeof(arr) - used,
                                 "%s{\"b\":\"%s\",\"cs\":%d,\"hold\":%d}",
                                 i ? "," : "", esc, si.timing[i].cs, si.timing[i].hold);
      }
      snprintf(arr + used, sizeof(arr) - used, "]");
      rj_kv_raw(&b, "presses", arr);
    }
  } else if (!strcmp(cmd, "save")) {
    int n = w->slot;
    if (!rj_int(&req, "n", &n)) n = w->slot;
    if (!rj_slot_valid(n)) { return rj_fail(out, outcap, "slot"); }
    const char *nt = rj_str(&req, "notation", 0);
    RjPressList pl;
    pl.n = 0;
    const int exact = rj_presses(&req, "presses", &pl) > 0;
    if (!nt && !exact) { return rj_fail(out, outcap, "args"); }   // neither form given
    if (nt && !exact && !*nt) { return rj_fail(out, outcap, "args"); }
    int steps = 0, npress = 0;
    const char *e = w->slot_save ? w->slot_save(w->ctx, n, nt, exact ? &pl : 0, &steps, &npress) : "argf";
    if (e && *e) { return rj_fail(out, outcap, e); }
    rj_kv_int(&b, "n", n);
    rj_kv_int(&b, "steps", steps);      // frames on disk, like the slots list
    rj_kv_int(&b, "presses", npress);   // and how many presses those frames came from
  } else if (!strcmp(cmd, "delete")) {
    int n = w->slot;
    if (!rj_int(&req, "n", &n)) n = w->slot;
    if (!rj_slot_valid(n)) { return rj_fail(out, outcap, "slot"); }
    const char *e = w->slot_delete ? w->slot_delete(w->ctx, n) : 0;
    if (e && *e) { return rj_fail(out, outcap, e); }
    rj_kv_int(&b, "n", n);
    rj_kv_raw(&b, "deleted", "true");
  } else if (!strcmp(cmd, "settings")) {
    char changed[64];
    changed[0] = 0;
    const char *e = w->settings ? w->settings(w->ctx, &req, changed, sizeof(changed)) : 0;
    if (e && *e) { return rj_fail(out, outcap, e); }
    rj_kv_str(&b, "changed", changed);
  } else if (!strcmp(cmd, "record")) {
    const char *e = w->record ? w->record(w->ctx) : 0;
    if (e && *e) { return rj_fail(out, outcap, e); }
    rj_kv_raw(&b, "recording", "true");
  } else if (!strcmp(cmd, "play")) {
    int n = w->slot;
    if (!rj_int(&req, "n", &n)) n = w->slot;
    if (!rj_slot_valid(n)) { return rj_fail(out, outcap, "slot"); }
    const char *e = w->play ? w->play(w->ctx, n) : 0;
    if (e && *e) { return rj_fail(out, outcap, e); }
    rj_kv_int(&b, "n", n);
    rj_kv_raw(&b, "playing", "true");
  } else if (!strcmp(cmd, "stop")) {
    const char *e = w->stop ? w->stop(w->ctx) : 0;
    if (e && *e) { return rj_fail(out, outcap, e); }
    rj_kv_raw(&b, "recording", "false");
    rj_kv_raw(&b, "playing", "false");
  } else if (!strcmp(cmd, "health")) {
    int on = 0, dmg = 0, p = 0;
    if (!rj_int(&req, "on", &on)) { return rj_fail(out, outcap, "args"); }
    rj_int(&req, "dmg", &dmg);
    rj_int(&req, "p", &p);          // 1 or 2 = the player; absent = the row the console menu is on
    if (p < 0 || p > 2) { return rj_fail(out, outcap, "args"); }
    const char *e = w->health_set ? w->health_set(w->ctx, on, dmg, p) : 0;
    if (e && *e) { return rj_fail(out, outcap, e); }
    if (w->refresh) w->refresh(w->ctx);   // report the damage the cave now has, not the one it had
    rj_health_obj(&b, w);
  } else if (!strcmp(cmd, "ping")) {
    rj_kv_int(&b, "t", 0);
  } else {
    return rj_fail(out, outcap, "cmd");
  }

  if (w->refresh) w->refresh(w->ctx);
  rj_buf_add(&b, "}");
  // A truncated object is worse than no answer: the phone would see a line it cannot parse and could not
  // tell it from a broken plugin. Say the answer did not fit instead.
  if (b.over) return rj_fail(out, outcap, "args");
  return (int)b.n;
}

#endif
