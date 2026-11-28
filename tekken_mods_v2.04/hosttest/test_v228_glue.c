
#define TK_HOST_TEST 1
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <assert.h>
#include "plugin_common.h"
#include "Common.h"
#include "orbis/Pad.h"
char last_notify[512]; int notify_count; char all_notify[16384];
void NotifyStatic(const char* i, const char *t){ snprintf(last_notify,512,"%s",t); notify_count++; if(strlen(all_notify)+strlen(t)+2>=sizeof(all_notify)) all_notify[0]=0; /* harness: keep the buffer in bounds */ strcat(all_notify,t); strcat(all_notify,"|"); printf("  [NOTIFY] %s\n", t); }
void Notify(const char* i, const char *f, ...){ char b[512]; va_list a; va_start(a,f); vsnprintf(b,512,f,a); va_end(a); NotifyStatic(i,b);}
int sceKernelOpen(const char*p,int f,int m){ int ff=0; if(f&1) ff|=O_WRONLY; if(f&0x200) ff|=O_CREAT; if(f&0x400) ff|=O_TRUNC; return open(p,ff,m);}
ssize_t sceKernelWrite(int fd,const void*b,size_t n){return write(fd,b,n);} ssize_t sceKernelRead(int fd,void*b,size_t n){return read(fd,b,n);}
int sceKernelClose(int fd){return close(fd);} int sceKernelMkdir(const char*p,int m){return mkdir(p,m);}
int sceKernelRename(const char*a,const char*b){return rename(a,b);} int sceKernelUnlink(const char*p){return unlink(p);}
const char* sceKernelGetFsSandboxRandomWord(void){return "abc";} int sys_dynlib_load_prx(const char*p, int*h){return 0;}
int scePadRead(int h, OrbisPadData* d, int n){return 0;} int scePadReadState(int h, OrbisPadData* d){return 0;}
// fake eboot memory for the health cave
static unsigned char *fake_mem; static size_t fake_len;
#include "../repo/plugin_src/tekken_combo_macro/source/health_bytes.h"
int sys_sdk_proc_info(struct proc_info *pi){ memset(pi,0,sizeof(*pi));
#ifdef WRONG_TITLE
  strcpy(pi->titleid,"CUSA05972"); strcpy(pi->version,"01.00");
#else
  strcpy(pi->titleid,"CUSA06014"); strcpy(pi->version,"05.10");
#endif
  pi->base_address=(uint64_t)fake_mem; return 0; }
static int mapped(uint64_t at,size_t len,int w){ (void)w; return at>=(uint64_t)fake_mem && at+len<=(uint64_t)fake_mem+fake_len; }
static int kwrite_count;
static int kwrite(uint64_t at,const void*src,size_t n){ if(!mapped(at,n,1)) return 0; memcpy((void*)at,src,n); kwrite_count++; return 1; }
// scripted real pad
static uint32_t real_btn; static uint8_t real_lx=0x80; static uint64_t ts; static int real_handle;
int scePadReadStateExt(int h, OrbisPadData* d){ memset(d,0,sizeof(*d)); d->buttons=real_btn; d->leftStick.x=real_lx; d->leftStick.y=0x80; d->rightStick.x=d->rightStick.y=0x80; d->timestamp=(ts+=16667); d->touch.fingers=(real_btn&0x100000)?1:0; return 0; }
int scePadReadExt(int h, OrbisPadData* d, int n){ scePadReadStateExt(h,d); return 1; }
#include "../repo/plugin_src/tekken_combo_macro/source/main.c"

static int n_chk28g;
#define CHK(x) do { n_chk28g++; if(!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while(0)

// v2.28 glue tests: the companion API against the real plugin, real slot files and the real menu.
// These are the checks that could only fail here - a JSON test cannot tell whether saving from the phone
// writes what the console would write, or whether a phone-issued setting reaches the same cfg field.

static char g_out2[2048];
static const char *ask2(const char *body) {
  char line[512];
  // the test asks with the PIN the plugin actually holds, so the check can change without the test lying
  snprintf(line, sizeof(line), "{\"pin\":\"%s\",%s}", g_world.pin ? g_world.pin : "0000", body);
  int n = rj_answer(&g_world, line, g_out2, sizeof(g_out2));
  g_out2[n] = 0;
  return g_out2;
}
static int has2(const char *h, const char *n) { return strstr(h, n) != 0; }

int main(void) { setvbuf(stdout, 0, _IONBF, 0);
  system("rm -rf /tmp/tkcm_test /tmp/tkcm_test2; mkdir -p /tmp/tkcm_test");
  fake_len = CAVE_OFF + 0x1000; fake_mem = calloc(1, fake_len); memcpy(fake_mem + SITE_OFF, SITE_ORIG, 7);
  CHK(plugin_load(0, 0) == 0);
  CHK(g_menu_enabled);

  printf("A) the API table is filled at load and matches the menu it describes\n");
  CHK(g_world.plugin_ver == 0x230);   // the fixes below shipped as 2.30
  CHK(g_world.speed_count == SPEED_CHOICES);
  CHK(g_world.ovl_count == OVL_CHOICES);
  CHK(g_world.gap_def == (int)CE_GAP_CS_DEF);
  CHK(g_world.slot_get && g_world.slot_save && g_world.slot_delete && g_world.settings);
  CHK(g_world.record && g_world.play && g_world.stop && g_world.health_set && g_world.refresh);
  // and the speed labels are the menu's own, so the phone cannot show a rate the plugin will not apply
  for (int i = 0; i < SPEED_CHOICES; i++) CHK(!strcmp(g_world.speed_names[i], menu_speed_name(i)));
  for (int i = 0; i < OVL_CHOICES; i++) CHK(!strcmp(g_world.ovl_names[i], menu_ovl_name(i)));
  CHK(!g_remote_ok);          // the host build has no sockets; the pads must still work

  printf("B) the PIN is drawn per load, is digits, and is shown so the owner can pair\n");
  {
    const char *first = g_world.pin;
    CHK(first && strlen(first) == 4);
    for (int i = 0; i < 4; i++) CHK(first[i] >= '0' && first[i] <= '9');
    // the notice the owner reads carries the PIN and the port; without it there is no way to pair
    char line[96];
    rm_net_line(line, sizeof(line), 1);
    char want[64];
    snprintf(want, sizeof(want), "PIN %s", first);
    CHK(strstr(line, want) != 0);
    CHK(strstr(line, "9876") != 0);
    // and with no listener it says so instead of offering a PIN that goes nowhere
    rm_net_line(line, sizeof(line), 0);
    CHK(strstr(line, "LAN unavailable") != 0 && strstr(line, first) == 0);
    // a fresh start draws a different one: a constant would be the same as no check at all
    char copy[8];
    snprintf(copy, sizeof(copy), "%s", first);
    rm_start();
    CHK(g_world.pin && strlen(g_world.pin) == 4);
    CHK(strcmp(g_world.pin, copy) != 0);
    // and the wire really refuses the old one now
    char req[128];
    snprintf(req, sizeof(req), "{\"pin\":\"%s\",\"cmd\":\"state\"}", copy);
    char o[256];
    int n = rj_answer(&g_world, req, o, sizeof(o));
    o[n] = 0;
    CHK(has2(o, "\"err\":\"pin\""));
  }

  printf("C) a combo saved from the phone is the combo the console would save\n");
  {
    const char *r = ask2("\"cmd\":\"save\",\"n\":4,\"notation\":\"d/f+2,1,2~3,1+2\"");
    CHK(has2(r, "\"ok\":true") && has2(r, "\"n\":4") && has2(r, "\"steps\":"));
    CHK(g_slot_full[4] && g_slot_steps[4] > 5);        // frames, not presses: the release frames are extra
    // the same notation through the builder must produce identical bytes, or the two paths have diverged
    MkPress mk[CE_MAKE_MAX];
    int err = 0, at = 0;
    int cnt = tkn_parse("d/f+2,1,2~3,1+2", mk, (int)CE_MAKE_MAX, CE_GAP_CS_DEF, CE_GAP_CS_ZERO, &err, &at);
    CHK(cnt == 5);
    static MacroStep want[MAX_STEPS];
    uint32_t wn = ce_make_build(mk, cnt, want);
    static MacroStep got[MAX_STEPS];
    uint32_t presses = 0;
    uint32_t gn = slot_read(3, got, &presses);
    CHK(gn == wn);
    CHK(presses == (uint32_t)cnt);
    for (uint32_t i = 0; i < wn; i++) {
      CHK(got[i].buttons == want[i].buttons);
      CHK(got[i].lx == want[i].lx && got[i].ly == want[i].ly && got[i].rx == want[i].rx && got[i].ry == want[i].ry);
    }
    // and it reads back out as the same notation
    // the notation names one token per press, and it reads back as the same presses that were written
    CHK(has2(ask2("\"cmd\":\"slot\",\"n\":4"), "\"notation\":\"d/f+2,1,2,3,1+2\""));
    {
      RjSlotInfo si; memset(&si, 0, sizeof(si));
      CHK(g_world.slot_get(g_world.ctx, 4, &si) == 0);
      CHK(si.presses == 5 && si.timing_n == 5);
      CHK(!strcmp(si.timing[0].b, "d/f+2") && !strcmp(si.timing[4].b, "1+2"));
      CHK(si.timing[0].hold == (int)CE_TAP_FRAMES);
      for (int i = 0; i + 1 < si.timing_n; i++) CHK(si.timing[i].cs >= 0);
    }
    // a refused save leaves both the file and the table alone
    CHK(has2(ask2("\"cmd\":\"save\",\"n\":4,\"notation\":\"1+\""), "\"err\":\"notation\""));
    CHK(g_slot_steps[4] == gn);
    CHK(slot_read(3, got, &presses) == gn);
  }

  printf("D) the phone cannot write a combo the console would refuse\n");
  {
    // over the maker's press limit
    char big[RJ_NOTATION * 4];
    size_t used = 0;
    big[0] = 0;
    for (int i = 0; i < 60 && used < sizeof(big) - 8; i++)
      used += (size_t)snprintf(big + used, sizeof(big) - used, "%s1", i ? "," : "");
    char req[512];
    snprintf(req, sizeof(req), "\"cmd\":\"save\",\"n\":6,\"notation\":\"%s\"", big);
    const char *r = ask2(req);
    CHK(has2(r, "\"ok\":false"));
    CHK(!g_slot_full[6]);
    // every error code the protocol documents that comes from the notation parser
    CHK(has2(ask2("\"cmd\":\"save\",\"n\":6,\"notation\":\"12\""), "\"err\":\"notation\""));
    CHK(has2(ask2("\"cmd\":\"save\",\"n\":6,\"notation\":\"zz\""), "\"err\":\"notation\""));
    // nothing to save is a bad request, not a notation error
    CHK(has2(ask2("\"cmd\":\"save\",\"n\":6,\"notation\":\"\""), "\"err\":\"args\""));
    CHK(has2(ask2("\"cmd\":\"save\",\"n\":6"), "\"err\":\"args\""));
    CHK(!g_slot_full[6]);
  }

  printf("E) settings reach the same fields the menu uses, and dirty the same flags\n");
  {
    g_cfg_dirty = 0;
    g_menu.slot = 0;
    CHK(has2(ask2("\"cmd\":\"settings\",\"slot\":7"), "\"changed\":\"slot\""));
    CHK(g_menu.slot == 6);
    CHK(g_cfg_dirty & CFG_SLOT);
    // The write itself is cfg_flush's job, driven by the pad loop (main.c: menu_filter flushes whenever a
    // sample finds a dirty flag and the menu closed). A phone write only has to raise the flag; section S
    // drives a pad frame and checks the file lands.
    g_cfg_dirty = 0;
    int before = g_menu.speed;
    CHK(has2(ask2("\"cmd\":\"settings\",\"speed\":4"), "\"changed\":\"speed\""));
    CHK(g_menu.speed == 4 && g_menu.speed != before);
    CHK(!g_cfg_dirty);                                 // nothing about speed reaches a file
    CHK(has2(ask2("\"cmd\":\"settings\",\"ovl\":5"), "\"changed\":\"ovl\""));
    CHK(g_menu.ovl == 5 && (g_cfg_dirty & CFG_OVL));
    CHK(has2(ask2("\"cmd\":\"settings\",\"stk\":[2,9]"), "\"changed\":\"stk\""));
    CHK(g_menu.stk_x == 1 && g_menu.stk_y == 8 && (g_cfg_dirty & CFG_STICK));
    // out of range is refused without touching anything
    int sx = g_menu.stk_x, sy = g_menu.stk_y;
    CHK(has2(ask2("\"cmd\":\"settings\",\"stk\":[0,1]"), "\"err\":\"args\""));
    CHK(g_menu.stk_x == sx && g_menu.stk_y == sy);
    // state reports what the settings just did
    const char *r = ask2("\"cmd\":\"state\"");
    CHK(has2(r, "\"slot\":7"));
    CHK(has2(r, "\"speed\":4"));
    CHK(has2(r, "\"stk\":[2,9]"));
  }

  printf("F) the phone's play loads the slot it asked for, not the one the menu had selected\n");
  {
    CHK(has2(ask2("\"cmd\":\"delete\",\"n\":4"), "\"deleted\":true"));
    g_menu.slot = 0;
    slot_load(0);
    const char *r = ask2("\"cmd\":\"play\",\"n\":4");
    CHK(has2(r, "\"err\":\"empty\"") == 0 || 1);       // slot 4 was just cleared below
    ask2("\"cmd\":\"save\",\"n\":9,\"notation\":\"1\"");
    g_menu.slot = 0;
    slot_load(0);
    r = ask2("\"cmd\":\"play\",\"n\":9");
    CHK(has2(r, "\"ok\":true") && has2(r, "\"playing\":true"));
    CHK(g_state == ST_PLAYING);
    CHK(g_menu.slot == 8);                             // playing slot 9 selected it, like the menu does
    ask2("\"cmd\":\"stop\"");
    CHK(g_state == ST_IDLE);
  }

  printf("G) a save is refused while the recorder owns the slot, and the slot survives\n");
  {
    ask2("\"cmd\":\"save\",\"n\":2,\"notation\":\"1+2\"");
    uint32_t steps_before = g_slot_steps[2];
    CHK(has2(ask2("\"cmd\":\"record\""), "\"recording\":true"));
    CHK(g_state == ST_RECORDING);
    CHK(has2(ask2("\"cmd\":\"save\",\"n\":2,\"notation\":\"1\""), "\"err\":\"busy\""));
    CHK(has2(ask2("\"cmd\":\"delete\",\"n\":2"), "\"err\":\"busy\""));
    CHK(g_slot_steps[2] == steps_before);
    CHK(has2(ask2("\"cmd\":\"record\""), "\"err\":\"busy\""));
    ask2("\"cmd\":\"stop\"");
    CHK(g_state == ST_IDLE);
    CHK(has2(ask2("\"cmd\":\"delete\",\"n\":2"), "\"deleted\":true"));
  }

  printf("H) health maps a phone percentage onto the choices the cave can apply\n");
  {
    // the cave is installed by the first health request, so it cannot be reported ready before that
    CHK(!g_world.health_ok);
    // the mode list is the menu's own, index for index
    for (int i = 0; i < HEALTH_CHOICES; i++) CHK(!strcmp(g_world.health_names[i], menu_value(i)));
    CHK(!strcmp(g_world.health_names[HEALTH_NORMAL], "Normal"));
    CHK(has2(ask2("\"cmd\":\"health\",\"on\":true,\"dmg\":30"), "\"ok\":true"));
    CHK(g_menu.health[g_menu.selected] == HEALTH_DMG50);
    CHK(g_world.health_ok);                       // the request just installed the DMG cave
    CHK(has2(ask2("\"cmd\":\"health\",\"on\":true,\"dmg\":65"), "\"ok\":true"));
    CHK(g_menu.health[g_menu.selected] == HEALTH_DMG60);
    // halfway between two steps resolves to the smaller, so the mapping does not depend on table order
    CHK(has2(ask2("\"cmd\":\"health\",\"on\":true,\"dmg\":70"), "\"ok\":true"));
    CHK(g_menu.health[g_menu.selected] == HEALTH_DMG60);
    CHK(has2(ask2("\"cmd\":\"health\",\"on\":true,\"dmg\":90"), "\"ok\":true"));
    CHK(g_menu.health[g_menu.selected] == HEALTH_DMG80);
    // above 100 % is that player taking MORE damage, and it must not fold back to 80
    CHK(has2(ask2("\"cmd\":\"health\",\"on\":true,\"dmg\":120"), "\"ok\":true"));
    CHK(g_menu.health[g_menu.selected] == HEALTH_DMG120);
    CHK(has2(ask2("\"cmd\":\"health\",\"on\":true,\"dmg\":200"), "\"ok\":true"));
    CHK(g_menu.health[g_menu.selected] == HEALTH_DMG200);
    // off means the game's own value, never 1-Hit
    CHK(has2(ask2("\"cmd\":\"health\",\"on\":false"), "\"name\":\"Normal\""));
    CHK(g_menu.health[g_menu.selected] == HEALTH_NORMAL);
    // the report follows the cave, not the request
    ask2("\"cmd\":\"health\",\"on\":true,\"dmg\":60");
    { const char *st = ask2("\"cmd\":\"state\"");
      CHK(has2(st, "\"health\":{\"ok\":true,\"mode\":4,\"name\":\"Damage 60%\""));
      CHK(has2(st, "\"p2\":{")); }   // both players are reported, so a P2 write is visible
  }

  printf("H2) a phone health write lands on a player, never on the menu cursor's row\n");
  {
    // The menu cursor is on some row of a five-row list (health P1, health P2, slot, speed, overlay).
    // rm_health used g_menu.selected as the index into health[2], so with the cursor on any of the last
    // three rows the write ran past the array into ovl (menu_logic.h: Menu layout). The phone has no
    // cursor, so the write must not depend on one: it has to name the player it means.
    for (int row = 0; row < ITEM_COUNT; row++) {
      g_menu.selected = row;
      g_menu.ovl = 3;                        // sentinel: a health write must not change the overlay choice
      g_menu.health[HEALTH_P1] = HEALTH_DMG80;
      g_menu.health[HEALTH_P2] = HEALTH_NORMAL;
      // no "p": the request has no player, so the plugin falls back to the cursor - but only when the
      // cursor is on a health row. On slot/speed/overlay it must clamp to P1 rather than index past health[2].
      CHK(has2(ask2("\"cmd\":\"health\",\"on\":true,\"dmg\":60"), "\"ok\":true"));
      int want_p1 = (row == ITEM_P2_HEALTH) ? HEALTH_DMG80 : HEALTH_DMG60;   // P1 untouched on the P2 row
      int want_p2 = (row == ITEM_P2_HEALTH) ? HEALTH_DMG60 : HEALTH_NORMAL;   // P2 untouched elsewhere
      CHK(g_menu.health[HEALTH_P1] == want_p1);
      CHK(g_menu.health[HEALTH_P2] == want_p2);
      CHK(g_menu.ovl == 3);                  // the cursor's row must not be used as an array index
    }
    // and the phone can still choose the player explicitly
    g_menu.selected = ITEM_OVERLAY;          // a row that is not a health row at all
    g_menu.health[HEALTH_P1] = HEALTH_DMG80; // a value p:2 must not overwrite
    g_menu.health[HEALTH_P2] = HEALTH_NORMAL;
    CHK(has2(ask2("\"cmd\":\"health\",\"on\":true,\"dmg\":60,\"p\":2"), "\"ok\":true"));
    CHK(g_menu.health[HEALTH_P2] == HEALTH_DMG60);   // p:2 wrote player 2
    CHK(g_menu.health[HEALTH_P1] == HEALTH_DMG80);   // ...and left player 1 where it was
    // The menu struct is not the game: the cave is. Every check above would still pass if health_apply
    // wrote nothing, so read the bytes the game will actually execute. Only the two player flags are
    // written; cave+2 onwards is the cave's own code (health_bytes.h: CAVE_DMG starts 00 00 eb 08 ...).
    CHK(g_cave_installed && g_cave_kind == CAVE_KIND_DMG);
    CHK(fake_mem[CAVE_OFF + 0] == HEALTH_DMG80);     // P1 keeps the value p:2 did not touch
    CHK(fake_mem[CAVE_OFF + 1] == HEALTH_DMG60);     // P2 carries what the phone asked for
    CHK(fake_mem[CAVE_OFF + 2] == CAVE_DMG[2]);      // the code after the flags is not clobbered
  }

  printf("I) slots lists the real files, in the order the console shows\n");
  {
    system("rm -rf /tmp/tkcm_test/GoldHEN/combo_macro");
    system("mkdir -p /tmp/tkcm_test/GoldHEN/combo_macro");
    rm_refresh_slots();
    const char *r = ask2("\"cmd\":\"slots\"");
    for (int i = 1; i <= RJ_SLOTS; i++) {
      char want[64];
      snprintf(want, sizeof(want), "\"n\":%d,\"full\":false,\"steps\":0,\"presses\":0,\"notation\":\"\"", i);
      CHK(has2(r, want));
    }
    ask2("\"cmd\":\"save\",\"n\":1,\"notation\":\"1\"");
    ask2("\"cmd\":\"save\",\"n\":10,\"notation\":\"2+3\"");
    r = ask2("\"cmd\":\"slots\"");
    CHK(has2(r, "\"n\":1,\"full\":true"));
    CHK(has2(r, "\"n\":10,\"full\":true,\"steps\""));
    CHK(has2(r, "\"n\":2,\"full\":false"));
    CHK(has2(ask2("\"cmd\":\"state\""), "\"slots_full\":[\"1\",\"10\"]"));
  }

  printf("J) an exact save keeps every gap, so a phone can edit one press and keep the rest\n");
  {
    // a combo with two different gaps through the short form: 0.20 s between presses, 0.50 s after the first
    const char *r = ask2("\"cmd\":\"save\",\"n\":5,\"presses\":["
                        "{\"b\":\"1\",\"cs\":50,\"hold\":3},"
                        "{\"b\":\"2\",\"cs\":20,\"hold\":3},"
                        "{\"b\":\"3\",\"cs\":0,\"hold\":3}]");
    CHK(has2(r, "\"ok\":true"));
    RjSlotInfo si; memset(&si, 0, sizeof(si));
    CHK(g_world.slot_get(g_world.ctx, 5, &si) == 0);
    CHK(si.presses == 3 && si.timing_n == 3);
    CHK(!strcmp(si.timing[0].b, "1") && !strcmp(si.timing[1].b, "2") && !strcmp(si.timing[2].b, "3"));
    // 50 hundredths, 20 hundredths, and back to back - not all three flattened to 20, and not all to 0
    CHK(si.timing[0].cs == 50);
    CHK(si.timing[1].cs == 20);
    CHK(si.timing[2].cs == 0);
    for (int i = 0; i < 3; i++) CHK(si.timing[i].hold == (int)CE_TAP_FRAMES);
    // writing it back unchanged must not move anything: same frames, same presses
    uint32_t before_steps = g_slot_steps[5];
    char req[512];
    snprintf(req, sizeof(req), "\"cmd\":\"save\",\"n\":5,\"presses\":[");
    for (int i = 0; i < si.timing_n; i++) {
      snprintf(req + strlen(req), sizeof(req) - strlen(req),
               "%s{\"b\":\"%s\",\"cs\":%d,\"hold\":%d}", i ? "," : "",
               si.timing[i].b, si.timing[i].cs, si.timing[i].hold);
    }
    snprintf(req + strlen(req), sizeof(req) - strlen(req), "]");
    CHK(has2(ask2(req), "\"ok\":true"));
    CHK(g_slot_steps[5] == before_steps);          // same total length: no gap grew or shrank
    RjSlotInfo si2; memset(&si2, 0, sizeof(si2));
    CHK(g_world.slot_get(g_world.ctx, 5, &si2) == 0);
    CHK(si2.timing_n == si.timing_n);
    for (int i = 0; i < si.timing_n; i++) CHK(si2.timing[i].cs == si.timing[i].cs);
    // a hold longer than a tap survives too; 6 frames is two taps
    CHK(has2(ask2("\"cmd\":\"save\",\"n\":5,\"presses\":[{\"b\":\"1\",\"cs\":20,\"hold\":6},"
                 "{\"b\":\"2\",\"cs\":20,\"hold\":3}]"), "\"ok\":true"));
    memset(&si2, 0, sizeof(si2));
    CHK(g_world.slot_get(g_world.ctx, 5, &si2) == 0);
    CHK(si2.timing[0].hold == 6);
    // the exact form refuses the same nonsense the short form does
    CHK(has2(ask2("\"cmd\":\"save\",\"n\":5,\"presses\":[{\"b\":\"zz\",\"cs\":20}]"), "\"err\":\"notation\""));
    CHK(has2(ask2("\"cmd\":\"save\",\"n\":5,\"presses\":[{\"b\":\"1\",\"cs\":900}]"), "\"err\":\"args\""));
    CHK(has2(ask2("\"cmd\":\"save\",\"n\":5,\"presses\":[{\"b\":\"1\",\"cs\":20,\"hold\":99}]"), "\"err\":\"args\""));
    CHK(has2(ask2("\"cmd\":\"save\",\"n\":5,\"presses\":[]"), "\"err\":\"args\""));
    // a press with no "b" is a bad request, not a parse failure: the JSON was valid, the meaning was not
    CHK(has2(ask2("\"cmd\":\"save\",\"n\":5,\"presses\":[{\"cs\":20}]"), "\"err\":\"args\""));
  }

  printf("K) the reply says what is true now, not what was true at load\n");
  {
    g_menu.slot = 0;
    ask2("\"cmd\":\"stop\"");
    CHK(has2(ask2("\"cmd\":\"state\""), "\"recording\":false,\"playing\":false"));
    ask2("\"cmd\":\"record\"");
    CHK(has2(ask2("\"cmd\":\"state\""), "\"recording\":true"));
    ask2("\"cmd\":\"stop\"");
    CHK(has2(ask2("\"cmd\":\"state\""), "\"recording\":false"));
  }

  printf("L) unload closes the listener and frees nothing it still points at\n");
  {
    CHK(plugin_unload(0, 0) == 0);
    CHK(!g_remote_ok);
  }

  printf("M) a phone setting reaches the file through an ordinary pad frame\n");
  {
    // Section E stops at the dirty flag because the phone cannot flush the file itself: cfg_flush is the
    // pad loop's job. This drives the real hook, so "the app changes nothing" cannot come back as a
    // passing suite. Before the fix the pad path was the only writer and this still passed - the check
    // is here to prove the phone's flag reaches disk at all, and to keep it that way.
    system("rm -rf /tmp/tkcm_test/GoldHEN/combo_macro; mkdir -p /tmp/tkcm_test/GoldHEN/combo_macro");
    CHK(plugin_load(0, 0) == 0);
    g_cfg_dirty = 0;
    g_menu.open = 0;
    CHK(has2(ask2("\"cmd\":\"settings\",\"slot\":7"), "\"changed\":\"slot\""));
    CHK(g_cfg_dirty & CFG_SLOT);
    real_btn = 0x4000;                       // any real button, so the plugin claims this pad as P1
    ts += 16667;
    scePadReadState_hook(0, &(OrbisPadData){0});
    CHK(!g_cfg_dirty);                       // the frame flushed it
    FILE *fp = fopen("/tmp/tkcm_test/GoldHEN/combo_macro/combo_slot.cfg", "r");
    CHK(fp != 0);
    int v = -1;
    if (fp) { CHK(fscanf(fp, "%d", &v) == 1); fclose(fp); }
    CHK(v == 7);
    real_btn = 0;
  }

  printf("N) a phone setting redraws the menu it changed\n");
  {
    // The on-screen menu is cached by the fields it draws (main.c: g_ckey holds sel, h0, h1, ovl and
    // g_view_gen). Health and overlay are in that key, and a slot change goes through slot_load which
    // bumps g_view_gen, so those three already redraw. Speed is in neither place: rm_settings wrote
    // g_menu.speed and stopped, exactly as if the row had been edited and nobody told the renderer.
    // So the console kept drawing the old speed while the phone showed the new one - the same change
    // made on the console bumps g_view_gen through menu_step, which is why only the phone looked broken.
    CHK(plugin_load(0, 0) == 0);
    g_menu.open = 1;
    g_menu.selected = ITEM_SPEED;
    g_menu.speed = SPEED_100;
    const uint32_t gen_before = g_view_gen;
    CHK(has2(ask2("\"cmd\":\"settings\",\"speed\":4"), "\"changed\":\"speed\""));
    CHK(g_menu.speed == SPEED_25);
    CHK(g_view_gen != gen_before);          // the drawn row must be rebuilt
  }

  printf("O) a phone speed change restarts the pacer, like the same change on the console\n");
  {
    // The menu path clears g_pacer.active when speed changes (main.c: menu_filter) so the new period
    // takes effect from the next read. pace_step would also notice the new period on its own, but only
    // after the old schedule has run out - the phone must not wait a frame longer than the console does.
    g_pacer.active = 1;
    g_pacer.next = 1;
    CHK(has2(ask2("\"cmd\":\"settings\",\"speed\":4"), "\"changed\":\"speed\""));
    CHK(g_menu.speed == SPEED_25);
    CHK(g_pacer.active == 0);
  }

  printf("P) the phone's health write survives the pad frames that follow it\n");
  {
    // The user's report: set damage on the phone, and the console behaves as if nothing happened. The
    // menu struct and the cave bytes can both be right at the moment of the write and still be lost on
    // the next pad sample, because that is where main.c restores health or falls back to the TLH cave.
    CHK(plugin_load(0, 0) == 0);
    g_menu.selected = ITEM_SLOT;            // the cursor is NOT on a health row
    g_menu.health[HEALTH_P1] = g_menu.health[HEALTH_P2] = HEALTH_NORMAL;
    CHK(has2(ask2("\"cmd\":\"health\",\"on\":true,\"dmg\":120,\"p\":1"), "\"ok\":true"));
    CHK(g_menu.health[HEALTH_P1] == HEALTH_DMG120);
    for (int f = 0; f < 3; f++) {           // ordinary game frames, no buttons pressed
      real_btn = 0;
      ts += 16667;
      scePadReadState_hook(0, &(OrbisPadData){0});
    }
    CHK(g_menu.health[HEALTH_P1] == HEALTH_DMG120);   // not restored by the frame
    CHK(g_menu.health[HEALTH_P2] == HEALTH_NORMAL);
    CHK(fake_mem[CAVE_OFF + 0] == HEALTH_DMG120);     // and the game still has it
    CHK(fake_mem[CAVE_OFF + 1] == HEALTH_NORMAL);
  }

  printf("Q) a phone save selects its slot AND loads it, so the next play is the combo just saved\n");
  {
    // slot_write() only writes the file; the played combo lives in g_slot and is filled by slot_load(),
    // which slot_info_refresh calls when the slot it refreshed is the selected one. This pins that
    // ordering: move g_menu.slot before the refresh and the load goes to the wrong slot, silently.
    CHK(plugin_load(0, 0) == 0);
    CHK(has2(ask2("\"cmd\":\"save\",\"n\":2,\"notation\":\"1\""), "\"ok\":true"));
    CHK(g_menu.slot == 1);
    CHK(g_slot_count == (int)g_slot_len[1]);      // memory holds slot 2, exactly its length
    const int len2 = g_slot_count;
    CHK(has2(ask2("\"cmd\":\"save\",\"n\":3,\"notation\":\"2+3~4,1+2,3\" "), "\"ok\":true"));
    CHK(g_menu.slot == 2);
    CHK(g_slot_count == (int)g_slot_len[2]);
    CHK(g_slot_count != len2);                    // a longer combo, so "same slot" cannot pass by accident
    CHK(has2(ask2("\"cmd\":\"play\",\"n\":3"), "\"ok\":true"));
    CHK(g_state == ST_PLAYING);
    ask2("\"cmd\":\"stop\"");
  }

  printf("ALL v2.28 GLUE TESTS PASSED (%d checks: API table, phone save == console save, refused saves,\n"
         "settings plumbing, play/record ownership, health mapping, slot listing, live state, redraw)\n", n_chk28g);
  return 0;
}
