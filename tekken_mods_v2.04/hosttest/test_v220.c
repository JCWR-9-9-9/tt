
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

// v2.20 host tests: the mod obeys the FIRST controller only. Pad handle 1 is the first controller (the pad API
// says so, host_pad1_api), handle 2 is the second. Checks: (1) the first controller opens the menu, runs the
// R3 / L3 combos and the right stick shortcuts; (2) the second controller does none of that, and what it sends
// reaches the game unchanged (L3, R3, sticks, buttons); (3) with the menu open by the first controller the second
// controller's presses pass through and do not close it; (4) the first controller disconnected and back, on the
// same handle and on a new one; (5) the fallback when the pad API never answers (first pad with input); (6) game
// speed pacing follows the first controller's reads only; (7) the second controller's reads are bit-exact.
static int n_chk20;
#define CHK(x) do { n_chk20++; if(!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while(0)
#define P1 1
#define P2 2
// one real sample from handle h; returns what the game would see (the sample after the mod ran)
static OrbisPadData s20(int32_t h, uint32_t btn, uint8_t rx, uint8_t ry){
  OrbisPadData d; memset(&d,0,sizeof d);
  d.buttons=btn; d.leftStick.x=d.leftStick.y=0x80; d.rightStick.x=rx; d.rightStick.y=ry;
  process_sample(h,&d,0);
  return d;
}
static OrbisPadData n20(int32_t h){ return s20(h,0,0x80,0x80); }
static void force_refresh(void){ g_p1_next_us = 0; }

// a 2-press combo in slot 1: Circle (gap 0.00), then X; loaded as the R3 / L3 combo
static void make_combo20(void){
  static MacroStep buf[MAX_STEPS];
  const MkPress m[2] = {{0x2000u,0},{0x4000u,20}};
  const uint32_t n = ce_make_build(m,2,buf);
  CHK(n>0);
  CHK(slot_write(0,buf,n,2,0)==0);
  macro_load();
  CHK(g_slot_count==n);
}
// the first controller plays a combo to its end (sticks and buttons of the play are its own)
static void play_out20(int32_t h, int max){
  int k=0;
  while (g_state==ST_PLAYING && k<max) { n20(h); k++; }
}

int main(void){ setvbuf(stdout,0,_IONBF,0);
  system("rm -rf /tmp/tkcm_test; mkdir -p /tmp/tkcm_test");
  fake_len=CAVE_OFF+0x1000; fake_mem=calloc(1,fake_len); memcpy(fake_mem+SITE_OFF,SITE_ORIG,7);
  CHK(plugin_load(0,0)==0); CHK(g_menu_enabled); CHK(g_pluginVersion==0x226);
  CHK(strstr(all_notify,"Tekken Combo + Mod Menu ON (v2.26)"));

  host_pad1_api = P1; force_refresh();
  make_combo20();

  printf("F1) first controller known from the pad API; the second one is not the first\n");
  n20(P2); CHK(g_p1==P1);
  host_pad1_api = P1; force_refresh(); n20(P2); CHK(g_p1==P1);
  CHK(!(g_p1==P2));

  printf("F2) second controller: L3+OPTIONS does not open the menu; its buttons reach the game unchanged\n");
  { OrbisPadData o = s20(P2, MB_L3, 0x80, 0x80); CHK(!g_menu.open); CHK(o.buttons==MB_L3); }
  { OrbisPadData o = s20(P2, MB_L3|MB_OPTIONS, 0x80, 0x80); CHK(!g_menu.open); CHK(o.buttons==(MB_L3|MB_OPTIONS)); }
  n20(P2);
  CHK(!g_menu.open && g_state==ST_IDLE);

  printf("F3) second controller: R3 does not play; R3 reaches the game (not stripped); L3+R3 does not record\n");
  { OrbisPadData o = s20(P2, BTN_R3, 0x80, 0x80); CHK(o.buttons==BTN_R3); CHK(g_state==ST_IDLE); }
  { OrbisPadData o = n20(P2); CHK(o.buttons==0); CHK(g_state==ST_IDLE); }
  { OrbisPadData o = s20(P2, BTN_L3|BTN_R3, 0x80, 0x80); CHK(o.buttons==(BTN_L3|BTN_R3)); CHK(g_state==ST_IDLE); }
  { OrbisPadData o = s20(P2, 0, 0x80, 0x80); CHK(o.buttons==0); CHK(g_state==ST_IDLE); }
  { OrbisPadData o = n20(P2); CHK(o.buttons==0); }

  printf("F4) second controller: right stick pushes play nothing and reach the game unchanged\n");
  { OrbisPadData o = s20(P2, 0, 0x00, 0x80); CHK(g_state==ST_IDLE); CHK(o.rightStick.x==0x00 && o.rightStick.y==0x80); }
  { OrbisPadData o = s20(P2, 0, 0x80, 0xFF); CHK(g_state==ST_IDLE); CHK(o.rightStick.y==0xFF); }
  n20(P2);
  { OrbisPadData o = s20(P2, 0, 0xFF, 0x80); CHK(g_state==ST_IDLE && o.rightStick.x==0xFF); }
  n20(P2);

  printf("F5) first controller: R3 plays the combo; a second controller press during playback does not cancel it\n");
  n20(P1);
  s20(P1, BTN_R3, 0x80, 0x80); n20(P1);
  CHK(g_state==ST_PLAYING && g_owner==P1);
  { OrbisPadData o = s20(P2, MB_SQUARE, 0x80, 0x80); CHK(o.buttons==MB_SQUARE); CHK(g_state==ST_PLAYING && g_owner==P1); }
  { OrbisPadData o = s20(P2, BTN_L3, 0x80, 0x80); CHK(o.buttons==BTN_L3); CHK(g_state==ST_PLAYING && g_owner==P1); }
  play_out20(P1, 100);
  CHK(g_state==ST_IDLE);
  n20(P2);

  printf("F6) first controller opens the menu; the second controller's presses pass through and do not close it\n");
  s20(P1, MB_L3, 0x80, 0x80); s20(P1, MB_L3|MB_OPTIONS, 0x80, 0x80); n20(P1);
  CHK(g_menu.open && g_menu.owner==P1);
  { OrbisPadData o = s20(P2, MB_SQUARE, 0x80, 0x80); CHK(o.buttons==MB_SQUARE); CHK(g_menu.open); }
  { OrbisPadData o = s20(P2, MB_CIRCLE, 0x80, 0x80); CHK(o.buttons==MB_CIRCLE); CHK(g_menu.open); }
  { OrbisPadData o = s20(P2, MB_DOWN, 0x80, 0x80); CHK(o.buttons==MB_DOWN); CHK(g_menu.selected==0); }
  n20(P2); CHK(g_menu.open);
  printf("F6b) the first controller navigates the menu; the same press from the second does not move it\n");
  s20(P1, MB_DOWN, 0x80, 0x80); n20(P1); CHK(g_menu.selected==1);
  s20(P2, MB_DOWN, 0x80, 0x80); n20(P2); CHK(g_menu.selected==1);
  s20(P1, MB_UP, 0x80, 0x80); n20(P1); CHK(g_menu.selected==0);
  s20(P2, MB_LEFT, 0x80, 0x80); n20(P2); CHK(g_menu.health[0]==0 && g_menu.health[1]==0);
  CHK(g_menu.open);
  printf("F6c) the first controller closes it with O; the second one cannot reopen it\n");
  s20(P1, MB_CIRCLE, 0x80, 0x80); n20(P1); CHK(!g_menu.open);
  s20(P2, MB_L3, 0x80, 0x80); s20(P2, MB_L3|MB_OPTIONS, 0x80, 0x80); n20(P2); CHK(!g_menu.open);
  n20(P1);

  printf("F7) first controller right stick: Left plays the stick combo (slot 10 seed), the second one plays nothing\n");
  { OrbisPadData o = s20(P1, 0, 0x00, 0x80); (void)o; CHK(g_state==ST_PLAYING && g_owner==P1); }
  play_out20(P1, 2000);
  CHK(g_state==ST_IDLE);
  n20(P1);
  s20(P2, 0, 0x00, 0x80); CHK(g_state==ST_IDLE); n20(P2);

  printf("F8) first controller disconnected: the second controller still does nothing; back on the same handle, the rule holds\n");
  host_pad1_api = -1; force_refresh();
  { OrbisPadData o = s20(P2, MB_L3, 0x80, 0x80); CHK(o.buttons==MB_L3); CHK(g_p1==P1); }
  { OrbisPadData o = s20(P2, MB_L3|MB_OPTIONS, 0x80, 0x80); CHK(o.buttons==(MB_L3|MB_OPTIONS)); CHK(!g_menu.open); }
  n20(P2);
  n20(P1); CHK(g_p1==P1);
  host_pad1_api = P1; force_refresh(); n20(P1);
  CHK(g_p1==P1);
  s20(P2, MB_L3, 0x80, 0x80); s20(P2, MB_L3|MB_OPTIONS, 0x80, 0x80); n20(P2); CHK(!g_menu.open);
  s20(P1, MB_L3, 0x80, 0x80); s20(P1, MB_L3|MB_OPTIONS, 0x80, 0x80); n20(P1); CHK(g_menu.open && g_menu.owner==P1);
  s20(P1, MB_CIRCLE, 0x80, 0x80); n20(P1); CHK(!g_menu.open);
  printf("F8b) first controller back on a NEW handle: the new one is the first, the old handle is the second\n");
  host_pad1_api = 5; force_refresh(); n20(5); CHK(g_p1==5);
  s20(P1, MB_L3, 0x80, 0x80); s20(P1, MB_L3|MB_OPTIONS, 0x80, 0x80); n20(P1); CHK(!g_menu.open);
  s20(P1, BTN_R3, 0x80, 0x80); n20(P1); CHK(g_state==ST_IDLE);
  s20(5, MB_L3, 0x80, 0x80); s20(5, MB_L3|MB_OPTIONS, 0x80, 0x80); n20(5); CHK(g_menu.open && g_menu.owner==5);
  s20(5, MB_CIRCLE, 0x80, 0x80); n20(5); CHK(!g_menu.open);
  s20(5, BTN_R3, 0x80, 0x80); n20(5); CHK(g_state==ST_PLAYING && g_owner==5); play_out20(5,100); CHK(g_state==ST_IDLE);
  n20(5);
  printf("F8c) the pad API answer is kept for 250 ms: a change inside that window is seen after it\n");
  host_pad1_api = P1; g_p1_next_us = g_host_now_us + 250000u; n20(P1);
  CHK(g_p1==5);
  g_host_now_us += 250000u; host_pad1_api = P1; n20(P1); CHK(g_p1==P1);
  host_pad1_api = 5; force_refresh(); n20(5); CHK(g_p1==5);
  host_pad1_api = P1; force_refresh(); n20(P1); CHK(g_p1==P1);

  printf("F9) API never answers: the first pad that gives input is the first controller; a neutral pad is not\n");
  g_p1 = -1; host_pad1_api = -1; force_refresh();
  n20(7); CHK(g_p1==-1);                 // neutral: not learned
  n20(8); CHK(g_p1==-1);
  s20(7, MB_L3, 0x80, 0x80); CHK(g_p1==7);  // first with input
  { OrbisPadData o = s20(8, MB_L3|MB_OPTIONS, 0x80, 0x80); CHK(!g_menu.open); CHK(o.buttons==(MB_L3|MB_OPTIONS)); }
  s20(7, MB_L3|MB_OPTIONS, 0x80, 0x80); n20(7); CHK(g_menu.open && g_menu.owner==7);
  s20(7, MB_CIRCLE, 0x80, 0x80); n20(7); CHK(!g_menu.open);
  // the API answers later: its answer wins, and the learned handle does not hold it back
  host_pad1_api = P1; force_refresh(); n20(P1); CHK(g_p1==P1);
  n20(7); CHK(g_p1==P1);

  printf("F10) game speed pacing: the first controller's reads are paced, the second controller's are not\n");
  host_pad1_api = P1; force_refresh(); n20(P1);
  g_menu.speed = SPEED_50; g_menu.open = 0;
  { uint32_t before = g_host_sleeps;
    for (int i=0;i<60;i++) { OrbisPadData o; real_btn=0; scePadReadState_hook(P2,&o); g_host_now_us+=16000; }
    CHK(g_host_sleeps == before); }
  { uint32_t before = g_host_sleeps;
    for (int i=0;i<60;i++) { OrbisPadData o; real_btn=0; scePadReadState_hook(P1,&o); g_host_now_us+=16000; }
    CHK(g_host_sleeps > before); }
  g_menu.speed = SPEED_100;

  printf("F11) the second controller's reads are bit-exact through the hooks (buttons, sticks, triggers)\n");
  {
    static const uint32_t btns[] = {0, BTN_L3, BTN_R3, BTN_L3|BTN_R3, MB_OPTIONS, MB_L3|MB_OPTIONS, MB_SQUARE, MB_CIRCLE,
                                    MB_UP|MB_LEFT, BTN_L3|MB_OPTIONS|MB_CIRCLE, 0x100000u, 0x80000000u|BTN_R3};
    for (size_t i=0;i<sizeof btns/sizeof btns[0];i++) {
      for (int k=0;k<4;k++) {
        real_btn = btns[i]; real_lx = (uint8_t)(k*60); 
        OrbisPadData o; memset(&o,0,sizeof o);
        scePadReadState_hook(P2,&o);
        CHK(o.buttons==btns[i]); CHK(o.leftStick.x==real_lx); CHK(o.leftStick.y==0x80);
        CHK(o.rightStick.x==0x80 && o.rightStick.y==0x80);
      }
    }
    real_btn=0; real_lx=0x80;
    CHK(!g_menu.open && g_state==ST_IDLE);
  }
  printf("F11b) the first controller's R3 is still stripped from the game (the mod's own input)\n");
  { real_btn=BTN_R3; OrbisPadData o; memset(&o,0,sizeof o); scePadReadState_hook(P1,&o); CHK(!(o.buttons&BTN_R3)); real_btn=0; scePadReadState_hook(P1,&o); }
  play_out20(P1,100); n20(P1);

  printf("ALL v2.20 TESTS PASSED (%d checks: first controller, second controller pass-through, menu, combos, stick, disconnect/reconnect, API fallback, pacing, bit-exact)\n", n_chk20);
  return 0;
}
