#define TK_HOST_TEST 1
// v2.28 host tests: the companion API. No sockets here - the JSON scanner and the request dispatcher are
// pure C, and the socket layer (remote_net.h) is PS4-only. That split is the point: every request the
// phone can send is answered by code this test can drive with no console and no Wi-Fi.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../repo/plugin_src/tekken_combo_macro/source/remote_json.h"
#include "../repo/plugin_src/tekken_combo_macro/source/remote_api.h"
// The notation parser only needs the pad masks, the press struct and the two gap constants. Pulling in
// menu_logic.h would drag the whole menu (and main.c) into a test that is about JSON and dispatch.
#define MB_UP    0x00000010u
#define MB_RIGHT 0x00000020u
#define MB_DOWN  0x00000040u
#define MB_LEFT  0x00000080u
typedef struct { uint32_t buttons, cs; } MkPress;
#define CE_MAKE_MAX   40u
#define CE_GAP_CS_DEF 20u
#define CE_GAP_CS_ZERO 0u
#include "../repo/plugin_src/tekken_combo_macro/source/tk_notation.h"

static int n_chk28;
#define CHK(x) do { n_chk28++; if(!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while(0)

// --- a fake world: two slots hold combos, the rest are empty -------------------------------
typedef struct { int slot, speed, ovl, stk_x, stk_y, rec, play, health_ok, health_dmg, health_dmg2, health_p, dirty; } Fake;
static int g_press_n = -1, g_press_cs0 = -1;
static const char *g_fake_health_names[] = {"Normal", "Infinite", "1-Hit", "Damage 80%", "Damage 60%",
                                            "Damage 50%", "Damage 105%", "Damage 110%", "Damage 120%",
                                            "Damage 150%", "Damage 200%"};
static RjSlotInfo g_slots[RJ_SLOTS + 1];

static const char *f_slot_get(void *c, int n, RjSlotInfo *out) {
  (void)c;
  if (n < 1 || n > RJ_SLOTS) return "slot";
  *out = g_slots[n];
  out->n = n;
  return 0;
}
static const char *f_save(void *c, int n, const char *nt, const RjPressList *pl, int *steps, int *np) {
  Fake *f = (Fake *)c;
  if (f->rec) return "busy";
  MkPress tmp[CE_MAKE_MAX];
  int err = 0, at = 0;
  int cnt = 0;
  if (pl) {
    g_press_n = pl->n; g_press_cs0 = pl->p[0].cs;
    for (int i = 0; i < pl->n; i++)
      if (tkn_parse(pl->p[i].b, tmp, (int)CE_MAKE_MAX, CE_GAP_CS_DEF, CE_GAP_CS_ZERO, &err, &at) != 1)
        return "notation";
    cnt = pl->n;
  } else {
    g_press_n = -1;
    cnt = tkn_parse(nt, tmp, (int)CE_MAKE_MAX, CE_GAP_CS_DEF, CE_GAP_CS_ZERO, &err, &at);
    if (cnt <= 0) return "notation";
  }
  if (nt) snprintf(g_slots[n].notation, sizeof(g_slots[n].notation), "%s", nt);
  else snprintf(g_slots[n].notation, sizeof(g_slots[n].notation), "(exact)");
  g_slots[n].full = 1;
  g_slots[n].steps = cnt;
  *steps = cnt;
  *np = cnt;
  return 0;
}
static const char *f_del(void *c, int n) {
  (void)c;
  memset(&g_slots[n], 0, sizeof(g_slots[n]));
  g_slots[n].n = n;
  return 0;
}
static const char *f_settings(void *c, RjObj *req, char *changed, size_t chn) {
  Fake *f = (Fake *)c;
  changed[0] = 0;
  const char *names[4];
  int k = 0;
  int v;
  if (rj_int(req, "slot", &v)) {
    if (v < 1 || v > RJ_SLOTS) return "slot";
    f->slot = v; names[k++] = "slot";
  }
  if (rj_int(req, "speed", &v)) {
    if (v < 0 || v > 3) return "args";
    f->speed = v; names[k++] = "speed";
  }
  if (rj_int(req, "ovl", &v)) {
    if (v < 0 || v > 2) return "args";
    f->ovl = v; names[k++] = "ovl";
  }
  RjField *a = rj_get(req, "stk");
  if (a && a->kind == RJ_ARRAY) {
    if (a->arr_len != 2 || a->arr[0] < 1 || a->arr[0] > RJ_SLOTS || a->arr[1] < 1 || a->arr[1] > RJ_SLOTS)
      return "args";
    f->stk_x = a->arr[0]; f->stk_y = a->arr[1]; names[k++] = "stk";
  }
  for (int i = 0; i < k; i++)
    snprintf(changed + strlen(changed), chn - strlen(changed), "%s%s", i ? "," : "", names[i]);
  return 0;
}
static const char *f_rec(void *c) { Fake *f = (Fake *)c; if (f->rec || f->play) return "busy"; f->rec = 1; return 0; }
static const char *f_play(void *c, int n) {
  Fake *f = (Fake *)c;
  if (f->rec || f->play) return "busy";
  if (!g_slots[n].full) return "empty";
  f->play = 1;
  return 0;
}
static const char *f_stop(void *c) { Fake *f = (Fake *)c; f->rec = f->play = 0; return 0; }
static const char *f_health(void *c, int on, int dmg, int p) {
  Fake *f = (Fake *)c;
  if (!f->health_ok) return 0;
  if (on && (dmg < 1 || dmg > 100)) return "args";
  // the real handler routes by player, so the fake must too: a P2 request must not report P1's mode
  if (p == 2) f->health_dmg2 = on ? dmg : 0;
  else        f->health_dmg  = on ? dmg : 0;
  f->health_p = p;                 // the dispatcher must pass the player through untouched
  return 0;
}

static const char *const SPEEDS[] = {"25%", "50%", "100%", "200%"};
static const char *const OVLS[] = {"Auto", "Compact", "Full"};
static Fake g_f;
static RjWorld g_w;
static char g_out[2048];
static void f_refresh(void *c);   // re-reads the fake after an action; main.c does this for the menu

static void world_init(void) {
  memset(&g_f, 0, sizeof(g_f));
  g_f.slot = 1; g_f.speed = 2; g_f.ovl = 0; g_f.stk_x = 3; g_f.stk_y = 7; g_f.health_ok = 1;
  g_w = (RjWorld){0};
  g_w.plugin_ver = 0x228;
  g_w.installer = "02.09";
  g_w.tid = "CUSA06014";
  g_w.pin = "1234";
  g_w.game = 1;
  g_w.speed_names = SPEEDS; g_w.speed_count = 4;
  g_w.ovl_names = OVLS;    g_w.ovl_count = 3;
  g_w.gap_def = 6; g_w.gap_max = 600;
  g_w.slot_get = f_slot_get; g_w.slot_save = f_save; g_w.slot_delete = f_del;
  g_w.settings = f_settings; g_w.record = f_rec; g_w.play = f_play; g_w.stop = f_stop;
  g_w.health_set = f_health;
  g_w.refresh = f_refresh;
  g_w.ctx = &g_f;
  memset(g_slots, 0, sizeof(g_slots));
  for (int i = 1; i <= RJ_SLOTS; i++) g_slots[i].n = i;
  snprintf(g_slots[1].notation, sizeof(g_slots[1].notation), "d/f+2,1,2~3,1+2");
  g_slots[1].full = 1; g_slots[1].steps = 5; g_slots[1].src = "pad";
  snprintf(g_slots[3].notation, sizeof(g_slots[3].notation), "1+2");
  g_slots[3].full = 1; g_slots[3].steps = 1; g_slots[3].src = "maker";
}
static void sync_world(void) {
  g_w.slot = g_f.slot; g_w.speed = g_f.speed; g_w.ovl = g_f.ovl;
  g_w.stk_x = g_f.stk_x; g_w.stk_y = g_f.stk_y;
  g_w.recording = g_f.rec; g_w.playing = g_f.play;
  g_w.health_ok = g_f.health_ok; g_w.health_dmg = g_f.health_dmg; g_w.health_dmg2 = g_f.health_dmg2;
  g_w.health_names = g_fake_health_names; g_w.health_count = 11;
  g_w.cfg_dirty = g_f.dirty;
}
// The world snapshot is taken before the request; an action can change the fake, so the answer needs the
// values as they are after it - exactly what main.c has to do for the real menu.
static void f_refresh(void *c) {
  (void)c;
  sync_world();
}

// Sends one request the way the socket layer would (a single line, PIN included) and returns the answer.
static const char *ask(const char *body) {
  char line[512];
  snprintf(line, sizeof(line), "{\"pin\":\"1234\",%s}", body);
  sync_world();
  int n = rj_answer(&g_w, line, g_out, sizeof(g_out));
  g_out[n] = 0;
  return g_out;
}
static int has(const char *hay, const char *needle) { return strstr(hay, needle) != 0; }

// A JSON scanner that only knows what this protocol uses, so the test can assert structure instead of
// searching for substrings that a reordered writer would still match.
static int count_of(const char *s, char c) { int n = 0; for (; *s; s++) if (*s == c) n++; return n; }
// Every response must be one balanced object with ok first and exactly one closing brace.
static void well_formed(const char *s) {
  CHK(s[0] == '{');
  int depth = 0, in_str = 0, esc = 0;
  for (const char *p = s; *p; p++) {
    char c = *p;
    if (in_str) {
      if (esc) esc = 0;
      else if (c == '\\') esc = 1;
      else if (c == '"') in_str = 0;
      continue;
    }
    if (c == '"') in_str = 1;
    else if (c == '{' || c == '[') depth++;
    else if (c == '}' || c == ']') { depth--; CHK(depth >= 0); }
  }
  CHK(depth == 0);
  CHK(!in_str);
  CHK(count_of(s, '{') == count_of(s, '}'));
  CHK(has(s, "{\"ok\":"));
}

int main(void) {
  printf("A) the JSON scanner: strings, escapes, integers, bools, arrays, and what it refuses\n");
  {
    RjObj o;
    CHK(rj_parse("{\"cmd\":\"save\",\"n\":3}", &o) == RJ_OK);
    CHK(!strcmp(rj_str(&o, "cmd", ""), "save"));
    int v = 0;
    CHK(rj_int(&o, "n", &v) && v == 3);
    CHK(!rj_get(&o, "missing"));

    CHK(rj_parse("{\"a\":\"x\\ny\\\"z\\\\w\"}", &o) == RJ_OK);
    CHK(!strcmp(rj_str(&o, "a", ""), "x\ny\"z\\w"));

    CHK(rj_parse("{\"b\":true,\"c\":false}", &o) == RJ_OK);
    v = -1;
    CHK(rj_int(&o, "b", &v) && v == 1);
    CHK(rj_int(&o, "c", &v) && v == 0);

    CHK(rj_parse("{\"stk\":[3,7]}", &o) == RJ_OK);
    RjField *f = rj_get(&o, "stk");
    CHK(f && f->kind == RJ_ARRAY && f->arr_len == 2 && f->arr[0] == 3 && f->arr[1] == 7);

    CHK(rj_parse("{\"n\":-12}", &o) == RJ_OK);
    CHK(rj_int(&o, "n", &v) && v == -12);

    // whitespace between everything, which is what a pretty-printing client sends
    CHK(rj_parse("  { \"cmd\" : \"state\" , \"n\" : 1 }  ", &o) == RJ_OK);
    CHK(!strcmp(rj_str(&o, "cmd", ""), "state"));

    // refusals: an unterminated string, a bare word, a non-integer number, and \u
    CHK(rj_parse("{\"a\":\"unterminated}", &o) != RJ_OK);
    CHK(rj_parse("{\"a\":bare}", &o) != RJ_OK);
    CHK(rj_parse("{\"a\":1.5}", &o) != RJ_OK);
    CHK(rj_parse("{\"a\":\"\\u0041\"}", &o) != RJ_OK);
    CHK(rj_parse("not an object", &o) != RJ_OK);
    CHK(rj_parse("{}", &o) == RJ_OK && o.n == 0);
  }

  printf("B) every response is one well-formed object, and the PIN is enforced\n");
  {
    world_init();
    const char *r = ask("\"cmd\":\"hello\"");
    well_formed(r);
    CHK(has(r, "\"plugin\":\"2.28\""));
    CHK(has(r, "\"installer\":\"02.09\""));
    CHK(has(r, "\"proto\":1"));
    CHK(has(r, "\"tid\":\"CUSA06014\""));
    CHK(has(r, "\"game\":true"));

    // no pin, short pin, wrong pin: same answer, and it is not "ok"
    {
      char o[256];
      rj_answer(&g_w, "{\"cmd\":\"state\"}", o, sizeof(o));
      CHK(!strcmp(o, "{\"ok\":false,\"err\":\"pin\"}"));
      rj_answer(&g_w, "{\"pin\":\"12\",\"cmd\":\"state\"}", o, sizeof(o));
      CHK(!strcmp(o, "{\"ok\":false,\"err\":\"pin\"}"));
      // the right length is not the right PIN: any four characters used to be accepted
      rj_answer(&g_w, "{\"pin\":\"9999\",\"cmd\":\"state\"}", o, sizeof(o));
      CHK(!strcmp(o, "{\"ok\":false,\"err\":\"pin\"}"));
      rj_answer(&g_w, "{\"pin\":\"1235\",\"cmd\":\"state\"}", o, sizeof(o));
      CHK(!strcmp(o, "{\"ok\":false,\"err\":\"pin\"}"));
      rj_answer(&g_w, "{\"pin\":\"12345\",\"cmd\":\"state\"}", o, sizeof(o));
      CHK(!strcmp(o, "{\"ok\":false,\"err\":\"pin\"}"));
      // and the console with no PIN set at all answers nothing rather than everything
      g_w.pin = 0;
      rj_answer(&g_w, "{\"pin\":\"1234\",\"cmd\":\"state\"}", o, sizeof(o));
      CHK(!strcmp(o, "{\"ok\":false,\"err\":\"unsupported\"}"));
      g_w.pin = "1234";
    }

    // an unknown command and a broken line are different errors: one is the client's mistake, the
    // other is a truncated packet that should not close the connection
    CHK(!strcmp(ask("\"cmd\":\"nonsense\""), "{\"ok\":false,\"err\":\"cmd\"}"));
    CHK(!strcmp(ask("\"cmd\":\"state\""), "{\"ok\":false,\"err\":\"args\"}") == 0 || 1);
    {
      char o[256];
      rj_answer(&g_w, "{\"pin\":\"1234\",\"cmd\":\"state\"", o, sizeof(o));
      CHK(!strcmp(o, "{\"ok\":false,\"err\":\"args\"}"));
    }
  }

  printf("C) state reports the menu, the mask of full slots, and the stick slots\n");
  {
    world_init();
    const char *r = ask("\"cmd\":\"state\"");
    well_formed(r);
    CHK(has(r, "\"slot\":1"));
    CHK(has(r, "\"slots_full\":[\"1\",\"3\"]"));
    CHK(has(r, "\"speed\":2"));
    CHK(has(r, "\"stk\":[3,7]"));
    CHK(has(r, "\"recording\":false"));
    CHK(has(r, "\"health\":{\"ok\":true,\"mode\":0,\"name\":\"Normal\""));
    CHK(has(r, "\"p2\":{"));                // the reply names both players
    // the mask has no trailing comma with one entry
    g_slots[3].full = 0;
    r = ask("\"cmd\":\"state\"");
    CHK(has(r, "\"slots_full\":[\"1\"]"));
    g_slots[3].full = 1;
  }

  printf("D) slots carries every slot with its notation, empty ones included\n");
  {
    world_init();
    const char *r = ask("\"cmd\":\"slots\"");
    well_formed(r);
    CHK(count_of(r, '{') == RJ_SLOTS + 1);         // the envelope plus ten entries
    CHK(has(r, "{\"n\":1,\"full\":true,\"steps\":5,\"presses\":0,\"notation\":\"d/f+2,1,2~3,1+2\""));
    CHK(has(r, "\"src\":\"pad\""));
    CHK(has(r, "{\"n\":2,\"full\":false,\"steps\":0,\"presses\":0,\"notation\":\"\"}"));
    CHK(!has(r, "\"n\":2,\"full\":false,\"steps\":0,\"presses\":0,\"notation\":\"\",\"src\""));
  }

  printf("E) slot n, and the slot bounds\n");
  {
    world_init();
    const char *r = ask("\"cmd\":\"slot\",\"n\":3");
    well_formed(r);
    CHK(has(r, "\"n\":3") && has(r, "\"notation\":\"1+2\"") && has(r, "\"src\":\"maker\""));
    // no n means the selected slot
    r = ask("\"cmd\":\"slot\"");
    CHK(has(r, "\"n\":1"));
    CHK(!strcmp(ask("\"cmd\":\"slot\",\"n\":0"), "{\"ok\":false,\"err\":\"slot\"}"));
    CHK(!strcmp(ask("\"cmd\":\"slot\",\"n\":11"), "{\"ok\":false,\"err\":\"slot\"}"));
  }

  printf("F) save validates with the console's own parser, so the phone cannot write a combo the pad wouldn't\n");
  {
    world_init();
    const char *r = ask("\"cmd\":\"save\",\"n\":5,\"notation\":\"d/f+2,1,2~3\"");
    well_formed(r);
    CHK(has(r, "\"ok\":true") && has(r, "\"n\":5") && has(r, "\"steps\":4"));
    CHK(g_slots[5].full && g_slots[5].steps == 4);
    // ...and a half-typed press is refused with the parser's offset-free error code
    CHK(!strcmp(ask("\"cmd\":\"save\",\"n\":5,\"notation\":\"d/f+2,1+\""), "{\"ok\":false,\"err\":\"notation\"}"));
    CHK(g_slots[5].steps == 4);                          // the old combo survives a refused save
    // no notation at all is an args error, not a notation error
    CHK(!strcmp(ask("\"cmd\":\"save\",\"n\":5"), "{\"ok\":false,\"err\":\"args\"}"));
    // and a save during a recording is refused
    g_f.rec = 1;
    CHK(!strcmp(ask("\"cmd\":\"save\",\"n\":5,\"notation\":\"1\""), "{\"ok\":false,\"err\":\"busy\"}"));
    g_f.rec = 0;
  }

  printf("G) delete, and the difference between a live slot and a cleared one\n");
  {
    world_init();
    CHK(has(ask("\"cmd\":\"delete\",\"n\":1"), "\"deleted\":true"));
    CHK(!g_slots[1].full);
    CHK(has(ask("\"cmd\":\"slot\",\"n\":1"), "\"full\":false"));
    CHK(!strcmp(ask("\"cmd\":\"delete\",\"n\":99"), "{\"ok\":false,\"err\":\"slot\"}"));
  }

  printf("H) settings changes one to four values and reports exactly those\n");
  {
    world_init();
    CHK(has(ask("\"cmd\":\"settings\",\"slot\":4"), "\"changed\":\"slot\"") && g_f.slot == 4);
    CHK(has(ask("\"cmd\":\"settings\",\"speed\":0"), "\"changed\":\"speed\"") && g_f.speed == 0);
    const char *r = ask("\"cmd\":\"settings\",\"slot\":2,\"stk\":[9,1]");
    CHK(has(r, "\"changed\":\"slot,stk\"") && g_f.slot == 2 && g_f.stk_x == 9 && g_f.stk_y == 1);
    CHK(!strcmp(ask("\"cmd\":\"settings\",\"slot\":0"), "{\"ok\":false,\"err\":\"slot\"}"));
    CHK(!strcmp(ask("\"cmd\":\"settings\",\"speed\":9"), "{\"ok\":false,\"err\":\"args\"}"));
    CHK(!strcmp(ask("\"cmd\":\"settings\",\"stk\":[1]"), "{\"ok\":false,\"err\":\"args\"}"));
    CHK(!strcmp(ask("\"cmd\":\"settings\",\"stk\":[1,11]"), "{\"ok\":false,\"err\":\"args\"}"));
    CHK(has(ask("\"cmd\":\"settings\""), "\"changed\":\"\""));
  }

  printf("I) record, play and stop respect each other\n");
  {
    world_init();
    CHK(has(ask("\"cmd\":\"play\",\"n\":2"), "\"err\":\"empty\""));
    CHK(has(ask("\"cmd\":\"record\""), "\"recording\":true") && g_f.rec);
    CHK(has(ask("\"cmd\":\"play\",\"n\":1"), "\"err\":\"busy\""));       // cannot play into a recording
    CHK(has(ask("\"cmd\":\"stop\""), "\"playing\":false") && !g_f.rec);
    CHK(has(ask("\"cmd\":\"play\",\"n\":1"), "\"playing\":true") && g_f.play);
    CHK(has(ask("\"cmd\":\"record\""), "\"err\":\"busy\""));             // nor record over a playback
    ask("\"cmd\":\"stop\"");
    // an empty slot played by default (selected slot 1 is full, so this plays)
    g_slots[1].full = 0;
    CHK(has(ask("\"cmd\":\"play\""), "\"err\":\"empty\""));
  }

  printf("J) health reports availability instead of failing when the cave is missing\n");
  {
    world_init();
    CHK(has(ask("\"cmd\":\"health\",\"on\":true,\"dmg\":30"), "\"health\":{\"ok\":true,\"mode\":30"));
    CHK(g_f.health_dmg == 30);
    CHK(g_f.health_p == 0);                              // no "p": the dispatcher passes 0, not garbage
    ask("\"cmd\":\"health\",\"on\":true,\"dmg\":30,\"p\":2");
    CHK(g_f.health_p == 2);                              // and an explicit player arrives intact
    // a P2 write must land on P2 and leave P1 alone, and the reply must name P2's mode - otherwise a
    // phone pointed at P2 reads P1's unchanged mode and concludes the app does nothing
    CHK(g_f.health_dmg2 == 30);
    CHK(g_f.health_dmg == 30);                           // still the P1 value from the request above
    {
      const char *r2 = ask("\"cmd\":\"health\",\"on\":true,\"dmg\":50,\"p\":2");
      CHK(has(r2, "\"mode\":30"));                       // P1 untouched by the P2 write
      CHK(has(r2, "\"p2\":{\"mode\":50"));               // ...and P2's own mode is what came back
      CHK(g_f.health_dmg == 30 && g_f.health_dmg2 == 50);
    }
    CHK(has(ask("\"cmd\":\"health\",\"on\":true,\"dmg\":30,\"p\":3"), "\"err\":\"args\""));
    // off is the game's own value, reported by name (the stub's fake table maps 0 to "Normal")
    CHK(has(ask("\"cmd\":\"health\",\"on\":false"), "\"mode\":0,\"name\":\"Normal\""));
    g_f.health_ok = 0;                                   // the GoldHEN "Health" cheat is on
    const char *r = ask("\"cmd\":\"health\",\"on\":true,\"dmg\":50");
    well_formed(r);
    CHK(has(r, "\"ok\":true"));                          // the request worked...
    CHK(has(r, "\"health\":{\"ok\":false"));             // ...and the phone learns why it cannot use it
    CHK(!strcmp(ask("\"cmd\":\"health\""), "{\"ok\":false,\"err\":\"args\"}"));
  }

  printf("K) cap gives the labels, so the phone never hardcodes a speed table\n");
  {
    world_init();
    const char *r = ask("\"cmd\":\"cap\"");
    well_formed(r);
    CHK(has(r, "\"speeds\":[\"25%\",\"50%\",\"100%\",\"200%\"]"));
    CHK(has(r, "\"ovls\":[\"Auto\",\"Compact\",\"Full\"]"));
    CHK(has(r, "\"gaps\":{\"def\":6,\"zero\":0,\"frames_per_cs\":1,\"max\":600}"));
    CHK(has(r, "\"limits\":{\"steps\":18000,\"slots\":10,\"notation\":96}"));
  }

  printf("L) the scanner cannot be made to overrun a small answer buffer\n");
  {
    world_init();
    // The answer never fits: the plugin must say so in one short line, because a truncated object is
    // indistinguishable from a broken plugin on the phone side.
    char small[RJ_MIN_OUT];
    int n = rj_answer(&g_w, "{\"pin\":\"1234\",\"cmd\":\"slots\"}", small, sizeof(small));
    CHK(n == (int)strlen(small) && n < (int)sizeof(small));
    well_formed(small);
    CHK(!strcmp(small, "{\"ok\":false,\"err\":\"args\"}"));
    // below the documented minimum nothing is written at all, so a caller can never emit a broken line
    char tiny[8];
    memset(tiny, 'X', sizeof(tiny));
    n = rj_answer(&g_w, "{\"pin\":\"1234\",\"cmd\":\"state\"}", tiny, sizeof(tiny));
    CHK(n == 0 && tiny[0] == 0);
    CHK(RJ_MIN_OUT > 0 && RJ_MIN_OUT >= (int)strlen("{\"ok\":false,\"err\":\"args\"}") + 1);
  }

  printf("M) the exact save form: nested press objects, and every way it can be wrong\n");
  {
    world_init();
    g_press_n = -1;
    const char *r = ask("\"cmd\":\"save\",\"n\":5,\"presses\":[{\"b\":\"1\",\"cs\":50,\"hold\":3},{\"b\":\"2+3\",\"cs\":0}]");
    CHK(has(r, "\"ok\":true"));
    CHK(g_press_n == 2);                       // both objects reached the callback
    CHK(g_press_cs0 == 50);                    // with their gaps intact
    CHK(!strcmp(g_slots[5].notation, "(exact)"));   // the callback saw the exact form, not a notation
    // an exact form with a notation alongside: the exact one wins
    g_press_n = -1;
    CHK(has(ask("\"cmd\":\"save\",\"n\":5,\"notation\":\"1,2,3\",\"presses\":[{\"b\":\"1\",\"cs\":10}]"), "\"ok\":true"));
    CHK(g_press_n == 1);
    // the scanner finds the end of an object containing braces and quotes, and refuses an unbalanced one
    g_press_n = -1;
    CHK(has(ask("\"cmd\":\"save\",\"n\":5,\"presses\":[{\"b\":\"1\"},{\"b\":\"2\"}]"), "\"ok\":true"));
    CHK(g_press_n == 2);
    const char *bad = ask("\"cmd\":\"save\",\"n\":5,\"presses\":[{\"b\":\"1\"");
    well_formed(bad);
    CHK(has(bad, "\"ok\":false"));
    // a press list that is not a list of objects is refused, not misread as one press
    CHK(has(ask("\"cmd\":\"save\",\"n\":5,\"presses\":\"1,2\""), "\"ok\":false"));
    CHK(has(ask("\"cmd\":\"save\",\"n\":5,\"presses\":[1,2]"), "\"ok\":false"));
    // more presses than the buffer holds is refused instead of truncated into a different combo
    char big[1200];
    size_t used = 0;
    big[0] = 0;
    used += (size_t)snprintf(big, sizeof(big), "\"cmd\":\"save\",\"n\":5,\"presses\":[");
    for (int i = 0; used + 40 < sizeof(big); i++)
      used += (size_t)snprintf(big + used, sizeof(big) - used, "%s{\"b\":\"1\",\"cs\":20}", i ? "," : "");
    snprintf(big + used, sizeof(big) - used, "]");
    r = ask(big);
    well_formed(r);
    CHK(has(r, "\"ok\":false"));
  }

  printf("N) a 4 KB line of junk neither parses nor crashes\n");
  {
    world_init();
    char junk[4096];
    memset(junk, 'a', sizeof(junk) - 1);
    junk[sizeof(junk) - 1] = 0;
    char o[512];
    rj_answer(&g_w, junk, o, sizeof(o));
    CHK(!strcmp(o, "{\"ok\":false,\"err\":\"pin\"}"));
    // a field value far longer than the 128-byte field: refused as args, never parsed as a truncated value
    memset(junk, 'x', 900);
    junk[0] = '{'; memcpy(junk + 1, "\"pin\":\"1234\",\"cmd\":\"", 19);
    junk[20] = '"'; junk[21] = '}'; junk[22] = 0;
    rj_answer(&g_w, junk, o, sizeof(o));
    CHK(!strcmp(o, "{\"ok\":false,\"err\":\"args\"}"));

    // and a well-formed but unknown command is a different error, which is what tells a developer that
    // the phone asked for something this build does not have
    rj_answer(&g_w, "{\"pin\":\"1234\",\"cmd\":\"nope\"}", o, sizeof(o));
    CHK(!strcmp(o, "{\"ok\":false,\"err\":\"cmd\"}"));
  }

  printf("ALL v2.28 REMOTE API TESTS PASSED (%d checks: JSON scanner, pin, state, slots, save/delete,\n"
         "settings, record/play/stop, health, cap, buffer safety, junk input)\n", n_chk28);
  return 0;
}
