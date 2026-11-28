// v2.28: the companion API wired to the real plugin. Included at the end of main.c, after the slot IO,
// the recorder and the menu, so it can use all of them without new declarations.
//
// The split of responsibility: remote_json.h scans, remote_api.h decides what a request means,
// remote_net.h carries the bytes. This file is the only one that touches plugin state, and it does so
// through the same functions the pads use - slot_write, slot_read, slot_clear, record_start, play_start.
// Nothing here invents a second way to save a combo, because two writers would eventually disagree.
#ifndef TK_REMOTE_GLUE_H
#define TK_REMOTE_GLUE_H

#include "remote_json.h"
#include "remote_api.h"

// The rate the phone cannot exceed. A hostile or buggy client on the LAN must not be able to starve the
// game: the request path allocates nothing and does no file IO for a read, but a slot save does write, and
// this is what keeps that bounded.
#define RM_RATE_PER_SEC 20
// The installer version is not a symbol in the plugin build (it lives in the PKG's Makefile, VERSION), so
// the phone is told it here by hand. It said 02.10 while the PKG built 02.09; a phone that trusted it
// would tell the player to reinstall an installer that does not exist.
#define RM_INSTALLER_VER "02.09"

static RjWorld g_world;
static char g_remote_pin[RJ_PIN_LEN + 1];
static uint64_t g_remote_boot_ms;
static char g_slot_note[RJ_SLOTS + 1][RJ_NOTATION];   // what each slot holds, as notation
static RjPress g_slot_tim[RJ_SLOTS + 1][RJ_MAX_PRESSES];   // and as presses, with their exact gaps
static int g_slot_tim_n[RJ_SLOTS + 1];
static uint32_t g_slot_steps[RJ_SLOTS + 1];
static uint8_t g_slot_full[RJ_SLOTS + 1];

static const char *const RM_SPEEDS[] = {"100%", "75%", "50%", "33%", "25%"};
static const char *const RM_OVLS[] = {"Auto", "PS4", "Pro A", "Pro B", "Linear", "Off"};

// --- notation for a slot --------------------------------------------------------------------------
// The builder's words are the format the phone sees; the file holds one entry per frame. Both directions
// go through ce_parse / ce_make_build, so what the phone reads and what it writes are the same presses:
// naming a step per frame would turn "d/f+2" into "d/f+2,d/f+2,d/f+2" and "1" into ten tokens.
// `tim`/`tim_n` receive the presses with the gap that follows each one, so the phone can send a slot back
// unaltered. `cs` is 0 for back to back, which is the only gap the notation can name besides 0.20 s.
static void rm_steps_to_notation(const MacroStep *st, uint32_t n, char *out, size_t on,
                                 RjPress *tim, int *tim_n) {
    static CePress cs[ED_MAX_PRESSES];
    const int P = ce_parse(st, n, cs, ED_MAX_PRESSES);
    char one[RJ_NOTATION];
    size_t used = 0;
    out[0] = 0;
    *tim_n = 0;
    for (int i = 0; i < P && used + 2 < on; i++) {
        tkn_format(one, sizeof(one), cs[i].buttons);
        const int w = snprintf(out + used, on - used, "%s%s", i ? "," : "", one);
        if (w < 0) break;
        used += (size_t)w;
        if (tim && i < RJ_MAX_PRESSES) {
            // ce_gap_frames is the distance to the next press, hold included, in frames; the phone works in
            // hundredths of a second like the builder, so a second of gap reads as "100"
            const uint32_t gap = ce_gap_frames(cs, P, n, i) - cs[i].hold;
            snprintf(tim[i].b, sizeof(tim[i].b), "%s", one);
            tim[i].hold = (int)cs[i].hold;
            tim[i].cs = (int)((uint64_t)gap * 100u / CE_HZ_FRAMES);
            (*tim_n)++;
        }
    }
}

// Reads every slot once at start, then keeps the table current on save/delete. slot_read is the only
// reader, so an empty file, a half-written one and a missing one all become "not full".
static void rm_refresh_slots(void) {
    static MacroStep *buf;
    if (!buf) buf = (MacroStep *)malloc(MAX_STEPS * sizeof(MacroStep));
    memset(g_slot_full, 0, sizeof(g_slot_full));
    memset(g_slot_steps, 0, sizeof(g_slot_steps));
    memset(g_slot_tim_n, 0, sizeof(g_slot_tim_n));
    for (int i = 0; i < RJ_SLOTS; i++) g_slot_note[i + 1][0] = 0;
    if (!buf) return;
    for (int i = 0; i < RJ_SLOTS; i++) {
        uint32_t presses = 0;
        const uint32_t n = slot_read(i, buf, &presses);
        if (!n) continue;
        g_slot_full[i + 1] = 1;
        g_slot_steps[i + 1] = n;
        rm_steps_to_notation(buf, n, g_slot_note[i + 1], sizeof(g_slot_note[i + 1]),
                             g_slot_tim[i + 1], &g_slot_tim_n[i + 1]);
    }
}

static void rm_refresh_one(int n) {
    if (n < 1 || n > RJ_SLOTS) return;
    static MacroStep *buf;
    if (!buf) buf = (MacroStep *)malloc(MAX_STEPS * sizeof(MacroStep));
    uint32_t presses = 0;
    uint32_t steps = buf ? slot_read(n - 1, buf, &presses) : 0;
    if (!steps) {
        g_slot_full[n] = 0; g_slot_steps[n] = 0; g_slot_note[n][0] = 0; g_slot_tim_n[n] = 0;
        return;
    }
    g_slot_full[n] = 1;
    g_slot_steps[n] = steps;
    rm_steps_to_notation(buf, steps, g_slot_note[n], sizeof(g_slot_note[n]),
                         g_slot_tim[n], &g_slot_tim_n[n]);
}

// --- the callbacks the dispatcher calls -----------------------------------------------------------
static const char *rm_slot_get(void *ctx, int n, RjSlotInfo *out) {
    (void)ctx;
    if (n < 1 || n > RJ_SLOTS) return "slot";
    out->n = n;
    out->full = g_slot_full[n];
    out->steps = (int)g_slot_steps[n];
    out->presses = g_slot_tim_n[n];
    snprintf(out->notation, sizeof(out->notation), "%s", g_slot_note[n]);
    out->timing_n = g_slot_full[n] ? g_slot_tim_n[n] : 0;
    for (int i = 0; i < out->timing_n; i++) out->timing[i] = g_slot_tim[n][i];
    out->src = 0;
    return 0;
}

static const char *rm_save(void *ctx, int n, const char *notation, const RjPressList *presses,
                           int *steps, int *press_count) {
    (void)ctx;
    if (g_state != ST_IDLE) return "busy";     // never write a slot the recorder is filling
    static MkPress mk[CE_MAKE_MAX];
    if (!ed_buffers()) return "io";
    int cnt = 0;
    uint32_t total;
    if (presses) {
        // The exact form: each press carries its own gap and hold, so nothing is retimed. This is the path a
        // client takes when it fetched a slot and did not edit the timing - going through ce_make_build here
        // would rewrite every hold to 3 frames and every gap to the nearest hundredth.
        if (presses->n > (int)CE_MAKE_MAX) return "full";
        uint32_t o = 0;
        for (int i = 0; i < presses->n; i++) {
            MkPress tmp[2];
            int e = 0, a = 0;
            if (tkn_parse(presses->p[i].b, tmp, 2, CE_GAP_CS_DEF, CE_GAP_CS_ZERO, &e, &a) != 1) return "notation";
            if (presses->p[i].cs < 0 || presses->p[i].cs > (int)CE_GAP_CS_MAX) return "args";
            if (presses->p[i].hold < 0 || presses->p[i].hold > (int)CE_TAP_FRAMES + 27) return "args";
            const int hold = presses->p[i].hold ? presses->p[i].hold : (int)CE_TAP_FRAMES;
            const uint32_t idle = ce_cs_frames((uint32_t)presses->p[i].cs);
            const uint32_t span = (uint32_t)hold + idle;
            if (o + span > CE_MAX_STEPS) return "full";
            for (uint32_t j = 0; j < span; j++, o++) {
                memset(&g_ed_work[o], 0, sizeof(g_ed_work[o]));
                g_ed_work[o].lx = g_ed_work[o].ly = g_ed_work[o].rx = g_ed_work[o].ry = 0x80;
                if (j < (uint32_t)hold) g_ed_work[o].buttons = tmp[0].buttons;
            }
        }
        total = o;
        cnt = presses->n;
    } else {
        int err = 0, at = 0;
        cnt = tkn_parse(notation, mk, (int)CE_MAKE_MAX, CE_GAP_CS_DEF, CE_GAP_CS_ZERO, &err, &at);
        if (cnt <= 0) return "notation";
        // the same builder the Save row uses, so a combo typed on the phone becomes exactly the step list a
        // combo tapped on the console would - gaps in frames, one release between presses, no second format
        total = ce_make_build(mk, cnt, g_ed_work);
    }
    if (!total) return "full";
    for (uint32_t i = 0; i < total; i++) g_ed_work[i].t_us = (uint32_t)((uint64_t)i * 1000000u / CE_HZ_FRAMES);
    if (slot_write(n - 1, g_ed_work, total, (uint32_t)cnt, 0) != 0) return "io";
    g_menu.slot = n - 1;
    g_cfg_dirty |= CFG_SLOT;
    slot_info_refresh(n - 1, total, (uint32_t)cnt);
    rm_refresh_one(n);
    *steps = (int)total;                 // frames, the same unit the slots list reports
    *press_count = cnt;                   // how many presses made them
    return 0;
}

static const char *rm_delete(void *ctx, int n) {
    (void)ctx;
    if (g_state != ST_IDLE) return "busy";
    if (slot_clear(n - 1) != 0) return "io";
    g_slot_full[n] = 0; g_slot_steps[n] = 0; g_slot_note[n][0] = 0;
    return 0;
}

static const char *rm_settings(void *ctx, RjObj *req, char *changed, size_t chn) {
    (void)ctx;
    changed[0] = 0;
    int v = 0;
    if (rj_int(req, "slot", &v)) {
        if (v < 1 || v > SLOT_COUNT) return "slot";
        g_menu.slot = v - 1;
        slot_load(g_menu.slot);
        g_cfg_dirty |= CFG_SLOT;
        snprintf(changed + strlen(changed), chn - strlen(changed), "%sslot", changed[0] ? "," : "");
    }
    if (rj_int(req, "speed", &v)) {
        if (v < 0 || v >= SPEED_CHOICES) return "args";
        // deliberately not saved: the console starts every launch at 100 %, and a phone that silently
        // changed that would make the console and the phone disagree about what R3 does
        g_menu.speed = v;
        g_pacer.active = 0;   // same restart the menu's own speed change does (main.c: menu_filter), so the
                              // phone cannot be a frame behind the console on the new schedule
        g_view_gen++;         // the row is drawn from g_menu.speed, which the overlay cache does not key on
        snprintf(changed + strlen(changed), chn - strlen(changed), "%sspeed", changed[0] ? "," : "");
    }
    if (rj_int(req, "ovl", &v)) {
        if (v < 0 || v >= OVL_CHOICES) return "args";
        g_menu.ovl = v;
        g_cfg_dirty |= CFG_OVL;
        snprintf(changed + strlen(changed), chn - strlen(changed), "%sovl", changed[0] ? "," : "");
    }
    RjField *a = rj_get(req, "stk");
    if (a && a->kind == RJ_ARRAY) {
        if (a->arr_len != 2 || a->arr[0] < 1 || a->arr[0] > SLOT_COUNT ||
            a->arr[1] < 1 || a->arr[1] > SLOT_COUNT) return "args";
        g_menu.stk_x = a->arr[0] - 1;
        g_menu.stk_y = a->arr[1] - 1;
        g_cfg_dirty |= CFG_STICK;
        snprintf(changed + strlen(changed), chn - strlen(changed), "%sstk", changed[0] ? "," : "");
    }
    return 0;
}

static const char *rm_record(void *ctx) {
    (void)ctx;
    if (g_state != ST_IDLE) return "busy";
    if (!g_menu_enabled) return "unsupported";
    // the recorded combo belongs to a pad handle; -1 makes the recorder accept the samples without
    // claiming a controller, which is what "the phone started it" means
    record_start(-1, 0);
    return 0;
}

static const char *rm_play(void *ctx, int n) {
    (void)ctx;
    if (g_state != ST_IDLE) return "busy";
    if (!g_slot_full[n]) return "empty";
    if (n - 1 != g_menu.slot) {           // the phone may play any slot, so load it the way the menu does
        g_menu.slot = n - 1;
        slot_load(g_menu.slot);
        g_cfg_dirty |= CFG_SLOT;
    }
    play_start(-1, CE_MIRROR_NONE);
    return g_state == ST_PLAYING ? 0 : "empty";
}

static const char *rm_stop(void *ctx) {
    (void)ctx;
    if (g_state == ST_RECORDING) record_stop();
    else if (g_state == ST_PLAYING) play_stop();
    return 0;
}

// The percent the phone sends has to land on one of the choices the cave can actually write, and the menu
// offers both below 100 % (that player takes less) and above it (that player takes more), so a plain
// nearest-number guess is wrong across the middle: 120 must not become 80. The menu's own list is the
// table, read by name, and the choice is reported back so the phone can show what it really got. A number
// halfway between two steps picks the smaller, so 70 is 60 rather than 80.
static int rm_health_choice(int dmg) {
    static const struct { int dmg, value; } tbl[] = {
        {80, HEALTH_DMG80}, {60, HEALTH_DMG60}, {50, HEALTH_DMG50},
        {105, HEALTH_DMG105}, {110, HEALTH_DMG110}, {120, HEALTH_DMG120},
        {150, HEALTH_DMG150}, {200, HEALTH_DMG200},
    };
    int best = HEALTH_NORMAL, dist = 1 << 30;
    for (int i = 0; i < (int)(sizeof(tbl) / sizeof(tbl[0])); i++) {
        const int d = tbl[i].dmg > dmg ? tbl[i].dmg - dmg : dmg - tbl[i].dmg;
        if (d <= dist) { dist = d; best = tbl[i].value; }   // <= : a tie keeps the earlier, smaller step
    }
    return best;
}

static const char *rm_health(void *ctx, int on, int dmg, int p) {
    (void)ctx;
    if (!g_menu_enabled) return "unsupported";
    // `p` names the player, because the phone has no menu cursor. v2.28 used g_menu.selected here, so a
    // phone write with the console's cursor on the slot, speed or overlay row indexed past health[2] and
    // landed on ovl (the Menu struct's next member). 0 = no player given, which keeps the old "the row the
    // player is looking at" meaning for a request that really does come from the console's own menu.
    if (p < 0 || p > 2) return "args";
    const int who = p ? p - 1 : (g_menu.selected <= ITEM_P2_HEALTH ? g_menu.selected : HEALTH_P1);
    const int was = g_menu.health[who];
    // HEALTH_NORMAL is the game's own value. Using HEALTH_MIN here would mean "1-Hit", i.e. turning the
    // feature off would kill the player on the next hit.
    g_menu.health[who] = on ? rm_health_choice(dmg) : HEALTH_NORMAL;
    if (!health_apply()) {
        g_menu.health[who] = was;
        return "unsupported";
    }
    return 0;
}

// Called by the dispatcher before it writes the answer, and by the actions above through refresh, so the
// reported state is always the state the console is in right now - not a snapshot taken at load.
static void rm_refresh(void *ctx) {
    (void)ctx;
    g_world.slot = g_menu.slot + 1;
    g_world.speed = g_menu.speed;
    g_world.ovl = g_menu.ovl;
    g_world.stk_x = g_menu.stk_x + 1;
    g_world.stk_y = g_menu.stk_y + 1;
    g_world.recording = g_state == ST_RECORDING;
    g_world.playing = g_state == ST_PLAYING;
    g_world.menu_open = g_menu.open;
    // Damage % needs the DMG cave. The TLH cave carries the modes but not a percentage, and health_apply
    // refuses one there, so claiming the slider works would show the user a control that always bounces
    // back to what it was. The mode is reported as the menu's own value word, never as a number.
    g_world.health_ok = g_menu_enabled && g_cave_installed && g_cave_kind == CAVE_KIND_DMG;
    // Both players, by index, never through g_menu.selected: the cursor is on one of five rows and only
    // the first two are health rows, so reading health[selected] ran past the array into ovl.
    g_world.health_dmg = g_menu.health[HEALTH_P1];
    g_world.health_dmg2 = g_menu.health[HEALTH_P2];
    g_world.cfg_dirty = g_cfg_dirty != 0;
    g_world.game = 1;                       // this plugin only attaches to Tekken
}

// The PIN is the only thing between a home network and the player's combos, so it cannot be a constant:
// a phone (or a script) that guessed "0000" would own every slot. Six digits from the microsecond clock at
// load is not cryptographic, but it is unguessable in the time a stranger would need, and it is shown on
// screen so the owner can read it. It is drawn once, at load, and never changes under a paired phone.
static void rm_pin_make(void) {
    const uint64_t us = sceKernelGetProcessTime();
    static uint32_t seed;
    seed += 1;
    seed = (uint32_t)(us ^ (us >> 17) ^ 0x9e3779b9u ^ (seed * 2654435761u));
    for (int i = 0; i < RJ_PIN_LEN; i++) {
        seed = seed * 1103515245u + 12345u;
        g_remote_pin[i] = (char)('0' + (int)((seed >> 16) % 10u));
    }
    g_remote_pin[RJ_PIN_LEN] = 0;
}

// The line the load notification shows. Kept here, not in main.c, so the phone's only way to learn the PIN
// can be tested: a PIN the owner cannot read is a PIN nobody can pair with.
static void rm_net_line(char *buf, size_t cap, int listener_up) {
    if (listener_up) snprintf(buf, cap, "\nPhone: port %d, PIN %s", RJ_PORT, g_remote_pin);
    else snprintf(buf, cap, "\nPhone app: LAN unavailable");
}

static int rm_start(void) {
    memset(&g_world, 0, sizeof(g_world));
    g_world.plugin_ver = (int)g_pluginVersion;
    g_world.installer = RM_INSTALLER_VER;
    rm_pin_make();
    g_world.pin = g_remote_pin;
    g_world.tid = "CUSA06014";
    g_world.speed_names = RM_SPEEDS; g_world.speed_count = SPEED_CHOICES;
    g_world.ovl_names = RM_OVLS;     g_world.ovl_count = OVL_CHOICES;
    // name the modes from the menu itself, so the phone can never show a label the console would not
    static const char *RM_HEALTH[HEALTH_CHOICES];
    for (int i = 0; i < HEALTH_CHOICES; i++) RM_HEALTH[i] = menu_value(i);
    g_world.health_names = RM_HEALTH; g_world.health_count = HEALTH_CHOICES;
    g_world.gap_def = (int)CE_GAP_CS_DEF;
    g_world.gap_max = (int)CE_GAP_CS_MAX;
    g_world.slot_get = rm_slot_get;
    g_world.slot_save = rm_save;
    g_world.slot_delete = rm_delete;
    g_world.settings = rm_settings;
    g_world.record = rm_record;
    g_world.play = rm_play;
    g_world.stop = rm_stop;
    g_world.health_set = rm_health;
    g_world.refresh = rm_refresh;
    rm_refresh_slots();
    rm_refresh(0);
    return 1;
}

#endif
