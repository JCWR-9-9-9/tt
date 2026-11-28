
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

// v2.19 host tests: (1) a maker gap of 0.00 is back to back (encode, decode, play through the pad path);
// the other gap values decode as before; (2) right-stick edge detection (one trigger per push, dead zone,
// hysteresis, no repeat while held, all four directions); (3) the mirror transform, and twice = original;
// (4) the three shortcuts pick the right combo and the right mirror, the stick is overridden during a combo,
// nothing fires in the menu, while recording, or during a combo; (5) stick slots saved and loaded; (6) slots 1-9
// and the cancel path untouched by the new code.
static int n_chk19;
#define CHK(x) do { n_chk19++; if(!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while(0)
static char pth19[160];
static const char *slotp19(int i){ snprintf(pth19,sizeof pth19,"/tmp/tkcm_test/GoldHEN/combo_macro/slot%d.bin",i); return pth19; }
static int size19(const char *p){ struct stat st; if(stat(p,&st)!=0) return -1; return (int)st.st_size; }
static unsigned char *slurp19(const char *p, size_t *n){ FILE *f=fopen(p,"rb"); if(!f) return 0; fseek(f,0,SEEK_END); *n=ftell(f); fseek(f,0,SEEK_SET); unsigned char *b=malloc(*n+1); if(fread(b,1,*n,f)!=*n){} fclose(f); return b; }
static uint32_t seen_btn; static uint8_t seen_rx, seen_ry;
// One real pad sample: buttons, right stick. Returns what the game would see on this sample.
static uint32_t sample19(uint32_t btn, uint8_t rx, uint8_t ry){
  OrbisPadData d; memset(&d,0,sizeof d);
  d.buttons=btn; d.leftStick.x=d.leftStick.y=0x80; d.rightStick.x=rx; d.rightStick.y=ry;
  process_sample(1,&d,0);
  seen_btn=d.buttons; seen_rx=d.rightStick.x; seen_ry=d.rightStick.y;
  return d.buttons;
}
static void centre19(void){ sample19(0,0x80,0x80); }
static void press_r3_19(void){ sample19(BTN_R3,0x80,0x80); sample19(0,0x80,0x80); }
// Plays the stick combo to its end (sticks centred, no buttons). out[i] = buttons the game saw on step i.
static int play_out19(uint32_t *out, int max){
  int n = 0;
  while (g_state == ST_PLAYING && n < max) { out[n++] = sample19(0,0x80,0x80); }
  return n;
}
static void make_slot19(int slot, const MkPress *m, int M){
  static MacroStep buf[MAX_STEPS];
  const uint32_t n = ce_make_build(m, M, buf);
  CHK(n);
  CHK(slot_write(slot, buf, n, (uint32_t)M, 0) == 0);
}
static void menu_open19(void){ sample19(MB_L3,0x80,0x80); sample19(MB_L3|MB_OPTIONS,0x80,0x80); sample19(0,0x80,0x80); }

int main(void){ setvbuf(stdout,0,_IONBF,0);
  system("rm -rf /tmp/tkcm_test; mkdir -p /tmp/tkcm_test");
  fake_len=CAVE_OFF+0x1000; fake_mem=calloc(1,fake_len); memcpy(fake_mem+SITE_OFF,SITE_ORIG,7);
  CHK(plugin_load(0,0)==0); CHK(g_menu_enabled);
  CHK(g_pluginVersion==0x225);   // v2.25 made the notation screen navigable

  printf("G1) gap 0.00: encodes as back to back, decodes back, other gaps unchanged\n");
  CHK(ce_cs_frames(0)==0 && ce_cs_frames(7)==4 && ce_cs_frames(20)==12 && ce_cs_frames(500)==300);
  {
    static MacroStep w[MAX_STEPS]; static CePress pr[16];
    // Circle (gap 0.00), X (gap 0.00), Square (gap 0.20): Circle x3, X x3 back to back, Square x3 + 9 neutral
    const MkPress m1[3] = {{0x2000u,0},{0x4000u,0},{0x8000u,20}};
    const uint32_t n1 = ce_make_build(m1,3,w);
    CHK(n1 == 3+3+12);
    for(int i=0;i<3;i++) CHK(w[i].buttons==0x2000u);
    for(int i=3;i<6;i++) CHK(w[i].buttons==0x4000u);                    // no released frame between Circle and X
    for(int i=6;i<9;i++) CHK(w[i].buttons==0x8000u);
    for(int i=9;i<18;i++) CHK(w[i].buttons==0);
    for(uint32_t i=0;i<n1;i++) CHK(w[i].lx==0x80 && w[i].rx==0x80 && w[i].t_us==(uint32_t)((uint64_t)i*1000000u/60u));
    int P = ce_parse(w,n1,pr,16);
    CHK(P==3 && pr[0].start==0 && pr[1].start==3 && pr[2].start==6);
    CHK(pr[0].hold==3 && pr[1].hold==3 && pr[2].hold==3 && pr[0].buttons==0x2000u && pr[1].buttons==0x4000u);
    CHK(ce_gap_frames(pr,P,n1,0)==3 && ce_gap_frames(pr,P,n1,1)==3 && ce_gap_frames(pr,P,n1,2)==12);
    CHK(ce_min_gap(pr,P,0)==3);   // the parser's own minimum for a back-to-back press: its hold, no release
    // Same buttons with gap 0.00: one released frame is kept (the parser needs a change to see a second press)
    const MkPress m2[2] = {{0x4000u,0},{0x4000u,20}};
    const uint32_t n2 = ce_make_build(m2,2,w);
    CHK(n2 == 4+12);
    CHK(w[3].buttons==0 && w[4].buttons==0x4000u);
    P = ce_parse(w,n2,pr,16);
    CHK(P==2 && pr[0].start==0 && pr[1].start==4 && pr[0].hold==3 && pr[1].hold==3);
    // Last press with gap 0.00: still one released frame at the end, so every button is up when the combo ends
    const MkPress m3[1] = {{0x4000u,0}};
    const uint32_t n3 = ce_make_build(m3,1,w);
    CHK(n3 == 4 && w[2].buttons==0x4000u && w[3].buttons==0);
    CHK(ce_parse(w,n3,pr,16)==1 && pr[0].hold==3);
    // Diagonal step then its button: Up+Right back to back with X, no release (buttons differ)
    const MkPress m4[2] = {{0x0030u,0},{0x4030u,20}};
    const uint32_t n4 = ce_make_build(m4,2,w);
    CHK(n4 == 3+12 && w[2].buttons==0x0030u && w[3].buttons==0x4030u);
    CHK(ce_parse(w,n4,pr,16)==2 && pr[1].start==3);
    // Other gap values: the same frames as before v2.19 (rounded to the nearest frame, min 4)
    const uint32_t cs[5] = {7,8,20,25,500};
    const uint32_t fr[5] = {4,0,12,15,300};
    for(int k=0;k<5;k++){
      if (cs[k]==8) { CHK(ce_cs_frames(8)==5); continue; }   // 0.08 s = 4.8 -> 5 frames
      const MkPress m5[2] = {{0x2000u,cs[k]},{0x4000u,20}};
      const uint32_t n5 = ce_make_build(m5,2,w);
      CHK(n5 == fr[k] + 12);
      CHK(ce_parse(w,n5,pr,16)==2 && pr[1].start==fr[k]);
    }
  }
  printf("G2) gap 0.00 plays back to back through the pad: Circle, then X, no released frame between\n");
  {
    static MacroStep buf[MAX_STEPS];
    const MkPress m[3] = {{0x2000u,0},{0x4000u,0},{0x8000u,20}};
    make_slot19(6, m, 3);                                                   // slot 7
    g_menu.slot = 6; slot_load(6); CHK(g_slot_count==3+3+12 && g_slot_len[6]==18);
    press_r3_19();                                                          // R3 plays the selected slot
    CHK(g_state==ST_PLAYING);
    uint32_t out[64]; int n = play_out19(out, 64);
    CHK(n==18);
    for(int i=0;i<3;i++) CHK(out[i]==0x2000u);
    for(int i=3;i<6;i++) CHK(out[i]==0x4000u);                             // back to back: never a 0 frame between
    for(int i=6;i<9;i++) CHK(out[i]==0x8000u);
    for(int i=9;i<18;i++) CHK(out[i]==0);
    CHK(g_state==ST_IDLE);
    (void)buf;
  }

  printf("E1) right stick edge: one trigger per push, dead zone, hysteresis, all four directions\n");
  {
    int held = 0;
    CHK(rs_edge(&held,0x80,0x80)==RS_NONE && held==0);
    CHK(rs_edge(&held,0x80+RS_DEAD,0x80)==RS_NONE);                        // dead zone edge: no
    CHK(rs_edge(&held,0x80-RS_DEAD,0x80-RS_DEAD)==RS_NONE);
    CHK(rs_edge(&held,0x80+RS_FIRE-1,0x80)==RS_NONE && held==0);          // short of the fire point: no
    CHK(rs_edge(&held,0x80+RS_FIRE,0x80)==RS_RIGHT && held==1);            // one trigger
    for(int i=0;i<50;i++) CHK(rs_edge(&held,0xF8,0x80)==RS_NONE);          // held: no repeat
    CHK(rs_edge(&held,0x80+60,0x80)==RS_NONE && held==1);                  // between the zones: still latched
    CHK(rs_edge(&held,0x80+120,0x80)==RS_NONE);                            // still held: no
    CHK(rs_edge(&held,0x80,0x80)==RS_NONE && held==0);                     // centred: re-armed
    CHK(rs_edge(&held,0x00,0x80)==RS_LEFT && held==1);
    CHK(rs_edge(&held,0x00,0x80)==RS_NONE);
    CHK(rs_edge(&held,0x80,0x80)==RS_NONE && held==0);
    CHK(rs_edge(&held,0x80,0x00)==RS_UP && held==1);                       // Y axis: 0 = up
    CHK(rs_edge(&held,0x80,0x80)==RS_NONE && held==0);
    CHK(rs_edge(&held,0x80,0xFF)==RS_DOWN && held==1);                     // 255 = down
    CHK(rs_edge(&held,0x80,0x80)==RS_NONE && held==0);
    CHK(rs_edge(&held,0xFF,0x80)==RS_RIGHT);
    CHK(rs_edge(&held,0x80,0x80)==RS_NONE);
    // diagonal: the bigger deflection decides
    CHK(rs_edge(&held,0x20,0x10)==RS_UP && held==1);                       // dx -96, dy -112: up
    CHK(rs_edge(&held,0x80,0x80)==RS_NONE);
    CHK(rs_edge(&held,0x10,0x30)==RS_LEFT);                                // dx -112, dy -80: left
    CHK(rs_edge(&held,0x80,0x80)==RS_NONE);
    // a long sweep from centre to far left and back: exactly one trigger
    int trig = 0;
    for(int i=0;i<=120;i++){ int v = 0x80 - i; if (rs_edge(&held, (uint8_t)v, 0x80)!=RS_NONE) trig++; }
    for(int i=0;i<=120;i++){ int v = 0x00 + i; if (rs_edge(&held, (uint8_t)v, 0x80)!=RS_NONE) trig++; }
    CHK(trig==1);
  }

  printf("M1) mirror: H swaps Left and Right (and the X sticks), V swaps Up and Down; twice gives the input back\n");
  {
    static const uint32_t dirs[] = {0x10,0x20,0x40,0x80,0x30,0x60,0xC0,0x90};
    for(int a=0;a<8;a++) for(int b=0;b<8;b++) for(int m=0;m<3;m++){
      MacroStep s; memset(&s,0,sizeof s);
      s.buttons = dirs[a] | dirs[b] | ((m==1)?0x4000u:0) | ((m==2)?0x1000u:0);
      s.lx = (uint8_t)(a*31); s.ly = (uint8_t)(b*17); s.rx = (uint8_t)(m*50); s.ry = (uint8_t)(a*b);
      s.l2 = 7; s.r2 = 9;
      MacroStep h = s; ce_mirror_step(&h, CE_MIRROR_H);
      CHK((h.buttons & ~(MB_LEFT|MB_RIGHT)) == (s.buttons & ~(MB_LEFT|MB_RIGHT)));
      CHK(!!(h.buttons&MB_LEFT)==!!(s.buttons&MB_RIGHT) && !!(h.buttons&MB_RIGHT)==!!(s.buttons&MB_LEFT));
      CHK((h.buttons&(MB_UP|MB_DOWN))==(s.buttons&(MB_UP|MB_DOWN)));
      CHK(h.lx==(uint8_t)(255-s.lx) && h.rx==(uint8_t)(255-s.rx) && h.ly==s.ly && h.ry==s.ry);
      CHK(h.l2==s.l2 && h.r2==s.r2);
      ce_mirror_step(&h, CE_MIRROR_H); CHK(!memcmp(&h,&s,sizeof s));          // twice = original
      MacroStep v = s; ce_mirror_step(&v, CE_MIRROR_V);
      CHK((v.buttons & ~(MB_UP|MB_DOWN)) == (s.buttons & ~(MB_UP|MB_DOWN)));
      CHK(!!(v.buttons&MB_UP)==!!(s.buttons&MB_DOWN) && !!(v.buttons&MB_DOWN)==!!(s.buttons&MB_UP));
      CHK(v.ly==(uint8_t)(255-s.ly) && v.ry==(uint8_t)(255-s.ry) && v.lx==s.lx && v.rx==s.rx);
      ce_mirror_step(&v, CE_MIRROR_V); CHK(!memcmp(&v,&s,sizeof s));
      MacroStep n0 = s; ce_mirror_step(&n0, CE_MIRROR_NONE); CHK(!memcmp(&n0,&s,sizeof s));
    }
    MacroStep q; memset(&q,0,sizeof q); q.buttons = MB_LEFT|MB_UP; ce_mirror_step(&q, CE_MIRROR_H);
    CHK(q.buttons == (MB_RIGHT|MB_UP)); ce_mirror_step(&q, CE_MIRROR_V); CHK(q.buttons == (MB_RIGHT|MB_DOWN));
  }

  printf("S1) the three shortcuts: R3 (selected slot), right stick Left/Right (slot X, Right mirrored), Down/Up (slot Y, Up mirrored)\n");
  {
    // slot 3 (X): Left, Circle. slot 5 (Y): Up, Square. Built and saved as the maker does.
    const MkPress mx[2] = {{0x0080u,20},{0x2000u,20}};
    const MkPress my[2] = {{0x0010u,20},{0x8000u,20}};
    make_slot19(2, mx, 2);     // slot 3
    make_slot19(4, my, 2);     // slot 5
    make_slot19(0, mx, 1);     // slot 1 (the R3 slot below): Triangle only
    { static const MkPress t[1] = {{0x1000u,20}}; make_slot19(0, t, 1); }
    g_menu.slot = 0; slot_load(0);
    g_menu.stk_x = 2; g_menu.stk_y = 4;                // the stick slots (menu rows)
    uint32_t out[64]; int n;
    // stick left: slot 3 unmirrored
    CHK(g_state==ST_IDLE);
    CHK(sample19(0,0x00,0x80)==0 && g_state==ST_PLAYING);       // trigger sample passes with the stick centred
    CHK(seen_rx==0x80);
    n = play_out19(out,64);
    CHK(n==24 && out[0]==0x0080u && out[1]==0x0080u && out[2]==0x0080u && out[12]==0x2000u && out[14]==0x2000u);
    CHK(out[3]==0 && out[11]==0);
    centre19(); CHK(g_state==ST_IDLE);
    // stick right: slot 3 mirrored, so Right then Circle
    CHK(sample19(0,0xFF,0x80)==0 && g_state==ST_PLAYING);
    n = play_out19(out,64);
    CHK(n==24 && out[0]==0x0020u && out[2]==0x0020u && out[12]==0x2000u);
    CHK(out[0]!=0x0080u);
    centre19();
    // stick down: slot 5 unmirrored, Up then Square
    CHK(sample19(0,0x80,0xFF)==0 && g_state==ST_PLAYING);
    n = play_out19(out,64);
    CHK(n==24 && out[0]==0x0010u && out[12]==0x8000u);
    centre19();
    // stick up: slot 5 mirrored, Down then Square
    CHK(sample19(0,0x80,0x00)==0 && g_state==ST_PLAYING);
    n = play_out19(out,64);
    CHK(n==24 && out[0]==0x0040u && out[12]==0x8000u);
    centre19();
    // the R3 shortcut still plays its own slot (slot 1, Triangle) and is unchanged
    press_r3_19(); CHK(g_state==ST_PLAYING);
    n = play_out19(out,64); CHK(n==12 && out[0]==0x1000u && out[3]==0);
    CHK(g_state==ST_IDLE);
    // the L3 shortcut still mirrors the selected slot (slot 1: Triangle has no left/right, unchanged)
    sample19(BTN_L3,0x80,0x80); sample19(0,0x80,0x80); CHK(g_state==ST_PLAYING && g_play_mirror==CE_MIRROR_H);
    n = play_out19(out,64); CHK(n==12 && out[0]==0x1000u);
    centre19();
    // an empty stick slot says so and does nothing
    g_menu.stk_x = 7;   // slot 8: empty
    all_notify[0]=0;
    CHK(sample19(0,0x00,0x80)==0 && g_state==ST_IDLE);
    CHK(strstr(all_notify,"No combo in slot 8 yet"));
    centre19();
    g_menu.stk_x = 2;
  }

  printf("S2) the stick combo overrides the real stick for its duration; a held stick does not fire again\n");
  {
    // the real stick keeps being pushed Left during the combo: the game sees the combo's sticks, not the real ones
    CHK(sample19(0,0x00,0x80)==0 && g_state==ST_PLAYING);
    uint32_t out[64];
    int k = 0; int seen_real_stick = 0;
    while (g_state==ST_PLAYING && k < 64) { sample19(0,0x00,0x80); if (seen_rx != 0x80) seen_real_stick++; out[k++]=seen_btn; }
    CHK(k==24 && seen_real_stick==0);
    // still held after the combo: no second trigger
    for(int i=0;i<30;i++) { sample19(0,0x00,0x80); CHK(g_state==ST_IDLE); }
    centre19(); CHK(g_state==ST_IDLE);
    CHK(sample19(0,0x00,0x80)==0 && g_state==ST_PLAYING);            // a new push plays again
    centre19(); uint32_t o2[64]; (void)play_out19(o2,64);
    CHK(g_state==ST_IDLE);
  }

  printf("S3) the stick does not fire in the mod menu, while recording, or on a non-Tekken build\n");
  {
    all_notify[0]=0;
    menu_open19(); CHK(g_menu.open);
    sample19(0,0x00,0x80); CHK(g_state==ST_IDLE);                       // menu open: the sample is the menu's
    sample19(0,0x80,0x80);
    CHK(g_state==ST_IDLE);
    sample19(MB_CIRCLE,0x80,0x80); sample19(0,0x80,0x80);                 // close the menu with O
    CHK(!g_menu.open && g_state==ST_IDLE);
    sample19(0,0x00,0x80); CHK(g_state==ST_IDLE);                       // still held as the menu closed: no fire
    centre19();
    CHK(sample19(0,0x00,0x80)==0 && g_state==ST_PLAYING);               // centred, then pushed: fires
    centre19(); { uint32_t o[64]; (void)play_out19(o,64); }
    CHK(g_state==ST_IDLE);
    // recording: a push is part of the recording, not a combo
    record_start(1,0);
    CHK(g_state==ST_RECORDING);
    sample19(0,0x00,0x80); CHK(g_state==ST_RECORDING);
    sample19(0,0x80,0x80);
    g_state = ST_IDLE; g_owner = -1;
    // not the Tekken build: the stick does nothing
    const int was = g_menu_enabled; g_menu_enabled = 0;
    CHK(sample19(0,0x00,0x80)==0 && g_state==ST_IDLE);
    g_menu_enabled = was;
    centre19();
  }

  printf("S4) the stick slots are chosen in Combo tools, saved, and loaded back\n");
  {
    g_menu.stk_x = 9; g_menu.stk_y = 9; g_menu.page = PG_MAIN; g_menu.open = 0;
    menu_open19(); CHK(g_menu.open && g_menu.page==PG_MAIN);
    g_menu.selected = ITEM_SLOT; g_menu.slot = 0;
    sample19(MB_TRIANGLE,0x80,0x80); sample19(0,0x80,0x80);
    CHK(g_menu.page==PG_TOOLS && g_menu.sub==0);
    sample19(MB_DOWN,0x80,0x80); sample19(0,0x80,0x80); sample19(MB_DOWN,0x80,0x80); sample19(0,0x80,0x80);
    sample19(MB_DOWN,0x80,0x80); sample19(0,0x80,0x80);
    CHK(g_menu.sub==3);                                                  // v2.23: "Type a combo" took row 2
    sample19(MB_RIGHT,0x80,0x80); sample19(0,0x80,0x80);                  // 10 -> 1 (wraps)
    CHK(g_menu.stk_x==0 && g_menu.stk_changed==0);                        // reset on the next sample
    size_t n=0; unsigned char *b;
    // v2.22: the pair is written when the menu closes, not on the keypress
    b = slurp19("/tmp/tkcm_test/GoldHEN/combo_macro/stick_slots.cfg",&n);
    CHK(!b);
    menu_open19(); sample19(MB_CIRCLE,0x80,0x80); sample19(0,0x80,0x80); CHK(!g_menu.open);
    b = slurp19("/tmp/tkcm_test/GoldHEN/combo_macro/stick_slots.cfg",&n);
    CHK(b && n==5 && !memcmp(b,"1 10\n",5)); free(b);
    menu_open19();
    // opening resets to the main page (sub=0); Triangle on the Combo slot row re-enters the tools page
    sample19(MB_TRIANGLE,0x80,0x80); sample19(0,0x80,0x80);
    CHK(g_menu.page==PG_TOOLS && g_menu.sub==0);
    sample19(MB_DOWN,0x80,0x80); sample19(0,0x80,0x80);
    sample19(MB_DOWN,0x80,0x80); sample19(0,0x80,0x80);
    sample19(MB_DOWN,0x80,0x80); sample19(0,0x80,0x80);
    sample19(MB_DOWN,0x80,0x80); sample19(0,0x80,0x80);
    CHK(g_menu.sub==4);                                                  // v2.23: "Right stick U/D" moved to row 4
    sample19(MB_LEFT,0x80,0x80); sample19(0,0x80,0x80);                   // 10 -> 9
    CHK(g_menu.stk_y==8);
    menu_open19(); sample19(MB_CIRCLE,0x80,0x80); sample19(0,0x80,0x80); CHK(!g_menu.open);
    b = slurp19("/tmp/tkcm_test/GoldHEN/combo_macro/stick_slots.cfg",&n);
    CHK(b && n==4 && !memcmp(b,"1 9\n",4)); free(b);
    menu_open19();
    CHK(g_menu.page==PG_MAIN);                       // a fresh open always starts on the main page
    sample19(MB_TRIANGLE,0x80,0x80); sample19(0,0x80,0x80);   // Combo slot row -> tools
    sample19(MB_DOWN,0x80,0x80); sample19(0,0x80,0x80);
    sample19(MB_DOWN,0x80,0x80); sample19(0,0x80,0x80);
    sample19(MB_DOWN,0x80,0x80); sample19(0,0x80,0x80);
    sample19(MB_DOWN,0x80,0x80); sample19(0,0x80,0x80);
    CHK(g_menu.page==PG_TOOLS && g_menu.sub==4);
    // the rows read as plain words and show the slots
    { OvMenuView v; menu_view_fill(&v,"x");
      CHK(v.rows==TOOLS_ROWS && !strcmp(v.label[3],"Right stick L/R") && !strcmp(v.label[4],"Right stick U/D"));
      CHK(!strcmp(v.value[3],"slot 1 (R = mirror)") && !strcmp(v.value[4],"slot 9 (U = mirror)") && !strcmp(v.label[5],"Back"));
      CHK(v.selected==4); }
    // Back on the last row (X) returns to the main menu
    sample19(MB_DOWN,0x80,0x80); sample19(0,0x80,0x80);
    CHK(g_menu.sub==TOOLS_ROWS-1);
    sample19(MB_CROSS,0x80,0x80); sample19(0,0x80,0x80);
    CHK(g_menu.page==PG_MAIN);
    // the next game launch reads the saved pair back
    g_menu.stk_x = 9; g_menu.stk_y = 9; stick_cfg_load();
    CHK(g_menu.stk_x==0 && g_menu.stk_y==8);
    menu_open19(); sample19(MB_CIRCLE,0x80,0x80); sample19(0,0x80,0x80); CHK(!g_menu.open);
    // a bad file keeps the defaults
    g_menu.stk_x = 9; g_menu.stk_y = 9;
    { int fd = open("/tmp/tkcm_test/GoldHEN/combo_macro/stick_slots.cfg", O_WRONLY|O_CREAT|O_TRUNC, 0644); CHK(fd>=0); if(write(fd,"11 0\n",5)){} close(fd); }
    stick_cfg_load(); CHK(g_menu.stk_x==9 && g_menu.stk_y==9);
  }

  printf("Z1) slots 1-9 untouched by the new code; cancel writes nothing\n");
  {
    // slots 2, 4..9 hold files from before; a stick push and a cancel must not touch them
    const MkPress mq[1] = {{0x2000u,20}};
    make_slot19(1, mq, 1); make_slot19(7, mq, 1); make_slot19(8, mq, 1);
    size_t na=0,nb=0; unsigned char *a=slurp19(slotp19(2),&na), *b=slurp19(slotp19(8),&nb);
    CHK(a && b);        // slots 2 and 8 were written above and must stay as they are
    g_menu.stk_x = 1; g_menu.stk_y = 7;             // stick: slot 2 and slot 8
    CHK(sample19(0,0x00,0x80)==0 && g_state==ST_PLAYING); centre19(); { uint32_t o[64]; (void)play_out19(o,64); }
    CHK(sample19(0,0x80,0xFF)==0 && g_state==ST_PLAYING); centre19(); { uint32_t o[64]; (void)play_out19(o,64); }
    size_t m2=0; unsigned char *a2=slurp19(slotp19(2),&m2); CHK(a2 && m2==na && !memcmp(a,a2,na)); free(a2);
    size_t m8=0; unsigned char *b2=slurp19(slotp19(8),&m8); CHK(b2 && m8==nb && !memcmp(b,b2,nb)); free(b2);
    CHK(size19(slotp19(4))<0 && size19(slotp19(6))<0);   // slots 4 and 6 were never written
    free(a); free(b);
    // the maker cancel path writes nothing
    g_menu.page = PG_MAKE; g_menu.mk_n = 1; g_menu.mk[0].buttons = 0x2000u; g_menu.mk[0].cs = 20; g_menu.sub = 1;
    all_notify[0]=0;
    menu_open19(); CHK(g_menu.open); g_menu.page = PG_MAKE; g_menu.sub = 1;
    sample19(MB_CIRCLE,0x80,0x80); sample19(0,0x80,0x80);
    CHK(strstr(all_notify,"Combo maker cancelled") && strstr(all_notify,"Nothing was written"));
    CHK(g_menu.mk_n==0 && g_menu.page==PG_TOOLS);
    CHK(size19(slotp19(6))<0);
  }
  printf("U1) builder: Left/Right reach 0.00 (back to back) and come back to 0.07 with 0.01 steps above it; L1/R1 clamp\n");
  {
    static MenuPad mpu;
    g_menu.open = 1; g_menu.owner = 1; g_menu.page = PG_MAKE; g_menu.mk_n = 0; g_menu.sub = 2; g_menu.mk_gap = 20;
    #define UKEY(b) do { menu_step(&g_menu,&mpu,1,(b)); menu_step(&g_menu,&mpu,1,0); } while(0)
    for(int i=0;i<13;i++) UKEY(MB_LEFT);  CHK(g_menu.mk_gap==7);
    UKEY(MB_LEFT);                        CHK(g_menu.mk_gap==0);          // 0.07 -> 0.00
    UKEY(MB_LEFT);                        CHK(g_menu.mk_gap==0);          // clamped
    UKEY(MB_RIGHT);                       CHK(g_menu.mk_gap==7);          // 0.00 -> 0.07
    for(int i=0;i<3;i++) UKEY(MB_RIGHT);  CHK(g_menu.mk_gap==10);
    UKEY(MB_L1);                          CHK(g_menu.mk_gap==0);          // 0.10 - 0.10 = 0.00
    UKEY(MB_R1);                          CHK(g_menu.mk_gap==10);
    UKEY(MB_L1);                          CHK(g_menu.mk_gap==0);
    UKEY(MB_RIGHT);                       CHK(g_menu.mk_gap==7);
    { OvMenuView v; menu_view_fill(&v,"x"); CHK(!strcmp(v.value[CE_MAKE_VIS+2],"0.07s")); }
    UKEY(MB_LEFT); UKEY(MB_LEFT);         CHK(g_menu.mk_gap==0);
    { OvMenuView v; menu_view_fill(&v,"x"); CHK(!strcmp(v.value[CE_MAKE_VIS+2],"0.00s")); }
    g_menu.open = 0; g_menu.page = PG_MAIN;
    #undef UKEY
  }
  printf("ALL v2.19 TESTS PASSED (%d checks: gap 0.00 encode/decode/play, other gaps, builder 0.00, stick edge, mirror, three shortcuts, override, menu/recording/non-Tekken, stick slots cfg, slots 1-9, cancel)\n", n_chk19);
  return 0;
}
