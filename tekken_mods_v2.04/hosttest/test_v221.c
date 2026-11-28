#define TK_HOST_TEST 1
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <assert.h>
#include "plugin_common.h"
#include "Common.h"
#include "orbis/Pad.h"

char last_notify[512]; int notify_count; char all_notify[16384];
void NotifyStatic(const char* i, const char *t){
    (void)i;
    snprintf(last_notify,512,"%s",t);
    notify_count++;
    if(strlen(all_notify)+strlen(t)+2>=sizeof(all_notify)) all_notify[0]=0;
    strcat(all_notify,t); strcat(all_notify,"|");
    printf("  [NOTIFY] %s\n", t);
}
void Notify(const char* i, const char *f, ...){
    char b[512]; va_list a; va_start(a,f); vsnprintf(b,512,f,a); va_end(a);
    NotifyStatic(i,b);
}
int sceKernelOpen(const char*p,int f,int m){ int ff=0; if(f&1) ff|=O_WRONLY; if(f&0x200) ff|=O_CREAT; if(f&0x400) ff|=O_TRUNC; return open(p,ff,m); }
ssize_t sceKernelWrite(int fd,const void*b,size_t n){ return write(fd,b,n); }
ssize_t sceKernelRead(int fd,void*b,size_t n){ return read(fd,b,n); }
int sceKernelClose(int fd){ return close(fd); }
int sceKernelMkdir(const char*p,int m){ return mkdir(p,m); }
int sceKernelRename(const char*a,const char*b){ return rename(a,b); }
int sceKernelUnlink(const char*p){ return unlink(p); }
const char* sceKernelGetFsSandboxRandomWord(void){ return "abc"; }
int sys_dynlib_load_prx(const char*p, int*h){ (void)p; (void)h; return 0; }
int scePadRead(int h, OrbisPadData* d, int n){ (void)h; (void)d; (void)n; return 0; }
int scePadReadState(int h, OrbisPadData* d){ (void)h; (void)d; return 0; }

static unsigned char *fake_mem; static size_t fake_len;
#include "../repo/plugin_src/tekken_combo_macro/source/health_bytes.h"
int sys_sdk_proc_info(struct proc_info *pi){
    memset(pi,0,sizeof(*pi));
    strcpy(pi->titleid,"CUSA06014");
    strcpy(pi->version,"05.10");
    pi->base_address=(uint64_t)fake_mem;
    return 0;
}
static int mapped(uint64_t at,size_t len,int w){ (void)w; return at>=(uint64_t)fake_mem && at+len<=(uint64_t)fake_mem+fake_len; }
static int kwrite_count;
static int kwrite(uint64_t at,const void*src,size_t n){ if(!mapped(at,n,1)) return 0; memcpy((void*)at,src,n); kwrite_count++; return 1; }

static uint32_t real_btn; static uint8_t real_lx=0x80; static uint64_t ts;
int scePadReadStateExt(int h, OrbisPadData* d){
    (void)h;
    memset(d,0,sizeof(*d));
    d->buttons=real_btn; d->leftStick.x=real_lx; d->leftStick.y=0x80;
    d->rightStick.x=d->rightStick.y=0x80;
    d->timestamp=(ts+=16667);
    d->touch.fingers=(real_btn&0x100000)?1:0;
    return 0;
}
int scePadReadExt(int h, OrbisPadData* d, int n){ (void)n; scePadReadStateExt(h,d); return 1; }

#include "../repo/plugin_src/tekken_combo_macro/source/main.c"

// v2.21 host tests: prevent repeated presses of combo trigger buttons (R3, L3, L3+R3, right stick)
// from canceling, restarting, or queuing a combo while a combo is already playing.
static int n_chk21;
#define CHK(x) do { n_chk21++; if(!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while(0)
#define P1 1

static OrbisPadData s21(uint32_t btn, uint8_t rx, uint8_t ry){
    OrbisPadData d; memset(&d,0,sizeof d);
    d.buttons=btn; d.leftStick.x=d.leftStick.y=0x80; d.rightStick.x=rx; d.rightStick.y=ry;
    g_call_first = g_call_last = 1;
    process_sample(P1,&d,2);
    return d;
}
static OrbisPadData n21(void){ return s21(0,0x80,0x80); }

// Build a known 3-press combo in slot 0: Right+Square (gap 0.10s), Triangle (gap 0.10s), Cross (gap 0.10s)
static uint32_t expected_steps[256];
static uint32_t expected_len;

static void make_combo21(void){
    static MacroStep buf[MAX_STEPS];
    const MkPress m[3] = {
        { BTN_RIGHT | MB_SQUARE, 10 },
        { MB_TRIANGLE,           10 },
        { MB_CROSS,              10 },
    };
    const uint32_t n = ce_make_build(m, 3, buf);
    CHK(n > 10 && n < 256);
    CHK(slot_write(0, buf, n, 3, 0) == 0);
    // Also put a distinct combo in slot 9 (slot 10, default right-stick X/Y slot)
    const MkPress ms[2] = {
        { MB_CIRCLE, 10 },
        { BTN_LEFT | MB_TRIANGLE, 10 },
    };
    const uint32_t ns = ce_make_build(ms, 2, buf);
    CHK(ns > 6 && ns < 256);
    CHK(slot_write(9, buf, ns, 2, 0) == 0);

    // Reload slot 0
    g_menu.slot = 0;
    macro_load();
    CHK(g_slot_count == n);
    expected_len = n;
    for (uint32_t i = 0; i < n; i++) expected_steps[i] = g_slot[i].buttons;
}

static uint32_t mirror_h_btn(uint32_t b){
    uint32_t m = b & ~(BTN_LEFT | BTN_RIGHT);
    if (b & BTN_LEFT)  m |= BTN_RIGHT;
    if (b & BTN_RIGHT) m |= BTN_LEFT;
    return m;
}

int main(void){
    setvbuf(stdout, 0, _IONBF, 0);
    system("rm -rf /tmp/tkcm_test; mkdir -p /tmp/tkcm_test");
    fake_len = CAVE_OFF + 0x1000;
    fake_mem = calloc(1, fake_len);
    memcpy(fake_mem + SITE_OFF, SITE_ORIG, 7);

    CHK(plugin_load(0, 0) == 0);
    CHK(g_menu_enabled);
    CHK(g_pluginVersion == 0x227);
    CHK(strstr(all_notify, "Tekken Combo + Mod Menu ON (v2.27)"));

    host_pad1_api = P1;
    g_p1_next_us = 0;
    n21();
    CHK(g_p1 == P1);

    make_combo21();

    // -------------------------------------------------------------------------
    printf("T1) Repeated R3 taps during active R3 combo do NOT cancel or restart; all steps complete\n");
    {
        s21(BTN_R3, 0x80, 0x80);
        s21(0, 0x80, 0x80);
        CHK(g_state == ST_PLAYING && g_play_idx == 0 && g_play_mirror == CE_MIRROR_NONE);

        for (uint32_t i = 0; i < expected_len; i++) {
            // Spam R3 down on even steps, up on odd steps throughout playback
            uint32_t inject = (i % 2 == 0) ? BTN_R3 : 0;
            OrbisPadData o = s21(inject, 0x80, 0x80);
            CHK(o.buttons == expected_steps[i]);
            if (i + 1 < expected_len) {
                CHK(g_state == ST_PLAYING);
                CHK(g_play_idx == i + 1);
            } else {
                CHK(g_state == ST_IDLE);
            }
        }
        // Release any leftover R3 and verify idle stays idle (no queued combo)
        for (int k = 0; k < 5; k++) {
            OrbisPadData o = n21();
            CHK(g_state == ST_IDLE && o.buttons == 0);
        }
    }

    // -------------------------------------------------------------------------
    printf("T2) Repeated L3 taps during active L3 combo and active R3 combo do NOT cancel or restart\n");
    {
        // Active L3 (mirrored) combo + L3 spam
        s21(BTN_L3, 0x80, 0x80);
        s21(0, 0x80, 0x80);
        CHK(g_state == ST_PLAYING && g_play_mirror == CE_MIRROR_H);
        for (uint32_t i = 0; i < expected_len; i++) {
            uint32_t inject = (i % 3 == 0) ? BTN_L3 : ((i % 3 == 1) ? BTN_R3 : 0);
            OrbisPadData o = s21(inject, 0x80, 0x80);
            CHK(o.buttons == mirror_h_btn(expected_steps[i]));
            if (i + 1 < expected_len) CHK(g_state == ST_PLAYING && g_play_idx == i + 1);
            else CHK(g_state == ST_IDLE);
        }
        for (int k = 0; k < 4; k++) { CHK(n21().buttons == 0 && g_state == ST_IDLE); }

        // Active R3 combo + L3 spam + L3+R3 chord spam (must NOT cancel or start recording!)
        s21(BTN_R3, 0x80, 0x80);
        s21(0, 0x80, 0x80);
        CHK(g_state == ST_PLAYING && g_play_mirror == CE_MIRROR_NONE);
        for (uint32_t i = 0; i < expected_len; i++) {
            uint32_t inject = (i == 2 || i == 3) ? (BTN_L3 | BTN_R3) : ((i % 2 == 1) ? BTN_L3 : 0);
            OrbisPadData o = s21(inject, 0x80, 0x80);
            CHK(o.buttons == expected_steps[i]);
            if (i + 1 < expected_len) CHK(g_state == ST_PLAYING && g_play_idx == i + 1);
            else CHK(g_state == ST_IDLE);
        }
        for (int k = 0; k < 4; k++) { CHK(n21().buttons == 0 && g_state == ST_IDLE); }
    }

    // -------------------------------------------------------------------------
    printf("T3) Holding R3 or L3 across combo end and releasing afterward does NOT fire a second combo\n");
    {
        // Case 3a: Hold R3 during last half of combo, keep holding 3 frames after end, then release
        s21(BTN_R3, 0x80, 0x80);
        s21(0, 0x80, 0x80);
        CHK(g_state == ST_PLAYING);
        for (uint32_t i = 0; i < expected_len; i++) {
            uint32_t inject = (i >= expected_len / 2) ? BTN_R3 : 0;
            OrbisPadData o = s21(inject, 0x80, 0x80);
            CHK(o.buttons == expected_steps[i]);
        }
        CHK(g_state == ST_IDLE);
        // Still holding R3 for 3 frames while idle -> must not start anything, R3 still stripped
        for (int k = 0; k < 3; k++) {
            OrbisPadData o = s21(BTN_R3, 0x80, 0x80);
            CHK(g_state == ST_IDLE && o.buttons == 0);
        }
        // Release R3 -> must NOT fire a second combo!
        OrbisPadData o = n21();
        CHK(g_state == ST_IDLE && o.buttons == 0);
        for (int k = 0; k < 3; k++) { CHK(n21().buttons == 0 && g_state == ST_IDLE); }

        // Case 3b: Hold L3 starting on the VERY LAST step, release on the frame after end -> no fire
        s21(BTN_R3, 0x80, 0x80);
        s21(0, 0x80, 0x80);
        for (uint32_t i = 0; i < expected_len; i++) {
            uint32_t inject = (i == expected_len - 1) ? BTN_L3 : 0;
            OrbisPadData o2 = s21(inject, 0x80, 0x80);
            CHK(o2.buttons == expected_steps[i]);
        }
        CHK(g_state == ST_IDLE);
        // Release L3 immediately on next frame -> must NOT fire!
        CHK(n21().buttons == 0 && g_state == ST_IDLE);
        CHK(n21().buttons == 0 && g_state == ST_IDLE);

        // Case 3c: Hold L3+R3 across end, release R3 first then L3 -> no fire, no record
        s21(BTN_L3, 0x80, 0x80);
        s21(0, 0x80, 0x80);
        for (uint32_t i = 0; i < expected_len; i++) {
            uint32_t inject = (i >= expected_len - 2) ? (BTN_L3 | BTN_R3) : 0;
            OrbisPadData o3 = s21(inject, 0x80, 0x80);
            CHK(o3.buttons == mirror_h_btn(expected_steps[i]));
        }
        CHK(g_state == ST_IDLE);
        CHK(s21(BTN_L3, 0x80, 0x80).buttons == 0 && g_state == ST_IDLE);
        CHK(n21().buttons == 0 && g_state == ST_IDLE);
    }

    // -------------------------------------------------------------------------
    printf("T4) After combo finishes and trigger is released, a fresh R3 or L3 tap fires the next combo cleanly\n");
    {
        // Fresh R3 tap
        s21(BTN_R3, 0x80, 0x80);
        s21(0, 0x80, 0x80);
        CHK(g_state == ST_PLAYING && g_play_mirror == CE_MIRROR_NONE && g_play_idx == 0);
        for (uint32_t i = 0; i < expected_len; i++) {
            CHK(n21().buttons == expected_steps[i]);
        }
        CHK(g_state == ST_IDLE);

        // Fresh L3 tap immediately after
        s21(BTN_L3, 0x80, 0x80);
        s21(0, 0x80, 0x80);
        CHK(g_state == ST_PLAYING && g_play_mirror == CE_MIRROR_H && g_play_idx == 0);
        for (uint32_t i = 0; i < expected_len; i++) {
            CHK(n21().buttons == mirror_h_btn(expected_steps[i]));
        }
        CHK(g_state == ST_IDLE);
    }

    // -------------------------------------------------------------------------
    printf("T5) Right-stick flick during active combo does NOT cancel/restart; holding past end does NOT auto-fire\n");
    {
        // Start R3 combo, flick right stick left/right/up/down during playback, and hold left across end
        s21(BTN_R3, 0x80, 0x80);
        s21(0, 0x80, 0x80);
        CHK(g_state == ST_PLAYING);
        for (uint32_t i = 0; i < expected_len; i++) {
            uint8_t rx = 0x80, ry = 0x80;
            if (i == 1) rx = 0x00;            // flick left
            else if (i == 2) rx = 0x80;       // center
            else if (i == 3) rx = 0xFF;       // flick right
            else if (i == 4) rx = 0x80;       // center
            else if (i == 5) ry = 0xFF;       // flick down
            else if (i == 6) ry = 0x80;       // center
            else if (i >= expected_len - 3) rx = 0x00; // hold left across end
            OrbisPadData o = s21(0, rx, ry);
            CHK(o.buttons == expected_steps[i]);
            CHK(o.rightStick.x == 0x80 && o.rightStick.y == 0x80); // combo overrides stick
            if (i + 1 < expected_len) CHK(g_state == ST_PLAYING && g_play_idx == i + 1);
            else CHK(g_state == ST_IDLE);
        }
        // Still holding right stick left after combo end -> must NOT auto-fire!
        for (int k = 0; k < 4; k++) {
            s21(0, 0x00, 0x80);
            CHK(g_state == ST_IDLE);
        }
        // Return right stick to center -> still idle
        n21();
        CHK(g_state == ST_IDLE);

        // Fresh right-stick push NOW fires slot 10 cleanly
        OrbisPadData trigger = s21(0, 0x00, 0x80);
        CHK(trigger.rightStick.x == 0x80 && trigger.rightStick.y == 0x80);
        CHK(g_state == ST_PLAYING && g_play_src == g_stk);
        // Spam R3, L3, and right stick during stick-combo playback -> finishes cleanly
        uint32_t slen = g_play_len;
        CHK(slen > 6);
        for (uint32_t i = 0; i < slen; i++) {
            uint32_t inject = (i % 2 == 0) ? BTN_R3 : BTN_L3;
            uint8_t rx = (i % 3 == 0) ? 0xFF : 0x80;
            s21(inject, rx, 0x80);
            if (i + 1 < slen) CHK(g_state == ST_PLAYING && g_play_idx == i + 1);
            else CHK(g_state == ST_IDLE);
        }
        n21();
        CHK(g_state == ST_IDLE);
    }

    // -------------------------------------------------------------------------
    printf("T6) Normal gameplay button during playback STILL cancels playback; L3+OPTIONS STILL opens menu\n");
    {
        // Cancel with Square
        s21(BTN_R3, 0x80, 0x80);
        s21(0, 0x80, 0x80);
        CHK(g_state == ST_PLAYING);
        s21(BTN_R3, 0x80, 0x80); // R3 ignored
        CHK(g_state == ST_PLAYING && g_play_idx == 1);
        OrbisPadData c1 = s21(MB_SQUARE, 0x80, 0x80);
        CHK(g_state == ST_IDLE && c1.buttons == MB_SQUARE);
        n21(); CHK(g_state == ST_IDLE);

        // Cancel with D-pad Up while holding R3 AND pushing right stick simultaneously:
        // must cancel cleanly, reach game with D-pad Up (R3 stripped), and NOT launch stick combo or R3 combo on release!
        s21(BTN_R3, 0x80, 0x80);
        s21(0, 0x80, 0x80);
        CHK(g_state == ST_PLAYING);
        s21(0, 0x80, 0x80);
        CHK(g_state == ST_PLAYING);
        OrbisPadData c2 = s21(BTN_UP | BTN_R3, 0x00, 0x80);
        CHK(g_state == ST_IDLE);
        CHK(c2.buttons == BTN_UP);
        // Release everything -> must stay IDLE
        n21(); CHK(g_state == ST_IDLE);
        n21(); CHK(g_state == ST_IDLE);

        // L3 + OPTIONS during playback: L3 alone keeps playing, adding OPTIONS opens menu & stops playback
        s21(BTN_R3, 0x80, 0x80);
        s21(0, 0x80, 0x80);
        CHK(g_state == ST_PLAYING);
        s21(BTN_L3, 0x80, 0x80);
        CHK(g_state == ST_PLAYING && !g_menu.open);
        OrbisPadData mopen = s21(BTN_L3 | MB_OPTIONS, 0x80, 0x80);
        CHK(g_menu.open && g_state == ST_IDLE && mopen.buttons == 0);
        // Close menu with O and verify idle
        s21(0, 0x80, 0x80);
        s21(MB_CIRCLE, 0x80, 0x80);
        s21(0, 0x80, 0x80);
        CHK(!g_menu.open && g_state == ST_IDLE);
    }

    free(fake_mem);
    printf("ALL v2.21 TESTS PASSED (%d checks: R3 spam, L3 spam, L3+R3 chord spam, hold-across-end no-retrigger, fresh re-trigger, right-stick spam/hold, gameplay button cancel, L3+OPTIONS menu)\n", n_chk21);
    return 0;
}
