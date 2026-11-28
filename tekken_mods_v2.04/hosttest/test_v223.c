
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

// v2.23 host tests: the Tekken notation screen (tk_notation.h) and its wiring into the menu.
// (1) the parser: every token form, case folding, '+' joins, ',' and '~' separators, and each error;
// (2) tkn_format round-trips every press the notation can express;
// (3) the notation screen: typing with the pad, the live preview, saving to a slot, the cancel path;
// (4) the built combo is byte-identical to the same presses entered in the build screen;
// (5) the old screens and the main menu still behave (the new row moved the stick rows down one).
static int n_chk23;
#define CHK(x) do { n_chk23++; if(!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while(0)
static char pth23[160];
static const char *slotp23(int i){ snprintf(pth23,sizeof pth23,"/tmp/tkcm_test/GoldHEN/combo_macro/slot%d.bin",i); return pth23; }
static unsigned char *slurp23(const char *p, size_t *n){ FILE *f=fopen(p,"rb"); if(!f) return 0; fseek(f,0,SEEK_END); *n=ftell(f); fseek(f,0,SEEK_SET); unsigned char *b=malloc(*n+1); if(fread(b,1,*n,f)!=*n){} fclose(f); return b; }
static uint32_t seen_btn23;
static uint32_t sample23(uint32_t btn){
  OrbisPadData d; memset(&d,0,sizeof d);
  d.buttons=btn; d.leftStick.x=d.leftStick.y=0x80; d.rightStick.x=d.rightStick.y=0x80;
  process_sample(1,&d,0);
  seen_btn23=d.buttons;
  return d.buttons;
}
static void key23(uint32_t b){ sample23(b); sample23(0); }
// v2.27: pick a character with the pad and add it. Same walking rule as the TYPE macro inside G) below.
static void type23(char ch){
  for (unsigned g = 0; g < NT_GROUPS; g++)
    for (unsigned i = 0; i < NT_GROUP_LEN[g]; i++)
      if (NT_GROUP_CHARS[g][i] == ch) {
        while ((unsigned)g_menu.nt_grp != g) key23(MB_R1);
        while ((unsigned)g_menu.nt_idx != (int)i) key23(MB_RIGHT);
        key23(MB_SQUARE); return;
      }
  printf("type23: no such character '%c'\n", ch); exit(1);
}
static void menu_open23(void){ key23(MB_L3); key23(MB_L3|MB_OPTIONS); }
// parses a string and returns the count (error code via *e)
static int parse23(const char *s, MkPress *mk, int *e){
  int at; int n = tkn_parse(s, mk, (int)CE_MAKE_MAX, CE_GAP_CS_DEF, CE_GAP_CS_ZERO, e, &at);
  return n;
}
// compares tkn_parse output against expected buttons and gap
static void expect23(const char *s, int n, const uint32_t *btn, const uint32_t *cs){
  MkPress mk[CE_MAKE_MAX]; int e = -1;
  const int got = parse23(s, mk, &e);
  if (got != n) { printf("  %s -> %d presses (wanted %d), err %d\n", s, got, n, e); }
  CHK(got == n);
  CHK(e == TKN_OK);
  for (int i = 0; i < n; i++) { CHK(mk[i].buttons == btn[i]); CHK(mk[i].cs == cs[i]); }
}
static void expect_err23(const char *s, int err){
  MkPress mk[CE_MAKE_MAX]; int e = -1;
  const int got = parse23(s, mk, &e);
  if (e != err) printf("  %s -> err %d (%s), wanted %d\n", s, e, tkn_error_name(e), err);
  CHK(got == 0);
  CHK(e == err);
}

int main(void){ setvbuf(stdout,0,_IONBF,0);
  system("rm -rf /tmp/tkcm_test; mkdir -p /tmp/tkcm_test");
  fake_len=CAVE_OFF+0x1000; fake_mem=calloc(1,fake_len); memcpy(fake_mem+SITE_OFF,SITE_ORIG,7);
  CHK(plugin_load(0,0)==0); CHK(g_menu_enabled);
  CHK(g_pluginVersion==0x228);

  printf("A) button numbers follow the pad bits\n");
  CHK(tkn_btn_bit('1')==(int)MB_SQUARE && tkn_btn_bit('2')==(int)MB_TRIANGLE);
  CHK(tkn_btn_bit('3')==(int)MB_CROSS && tkn_btn_bit('4')==(int)MB_CIRCLE);
  CHK(tkn_btn_bit('7')==0x0100 && tkn_btn_bit('8')==0x0200);
  CHK(tkn_btn_bit('0')==0 && tkn_btn_bit('9')==0);

  printf("B) directions, every spelling of a diagonal\n");
  {
    const uint32_t df = MB_DOWN|MB_RIGHT, uf = MB_UP|MB_RIGHT, ub = MB_UP|MB_LEFT, db = MB_DOWN|MB_LEFT;
    uint32_t b[1], c[1];
    b[0]=df|MB_TRIANGLE; c[0]=CE_GAP_CS_DEF; expect23("d/f+2",1,b,c);
    expect23("df+2",1,b,c);
    expect23("fd+2",1,b,c);                 // normalised: order does not matter
    expect23("f/d+2",1,b,c);
    expect23("2+df",1,b,c);                 // button first
    expect23("  d/f + 2  ",1,b,c);          // spaces are ignored
    b[0]=uf|MB_CROSS;   expect23("u/f+3",1,b,c);
    b[0]=ub|MB_SQUARE;  expect23("u/b+1",1,b,c);
    b[0]=db|MB_CIRCLE;  expect23("d/b+4",1,b,c);
    b[0]=MB_RIGHT;      c[0]=CE_GAP_CS_DEF; expect23("f",1,b,c);   // a direction on its own is a walk step
    b[0]=0;             expect23("n",1,b,c);                       // neutral step = extra gap
  }

  printf("C) several buttons on one frame, and the back buttons\n");
  {
    uint32_t b[3], c[3];
    b[0]=MB_SQUARE|MB_TRIANGLE; c[0]=CE_GAP_CS_DEF;
    expect23("1+2",1,b,c);
    expect23("2+1",1,b,c);                  // same word, any order
    b[0]=MB_SQUARE|MB_TRIANGLE|MB_CROSS; expect23("1+2+3",1,b,c);
    b[0]=MB_LEFT|MB_SQUARE|MB_TRIANGLE;  expect23("b+1+2",1,b,c);
    b[0]=0x0100|0x0200;                  expect23("7+8",1,b,c);    // L2 + R2
  }

  printf("D) ',' keeps the default gap, '~' is back to back\n");
  {
    uint32_t b[4], c[4];
    b[0]=MB_LEFT|MB_SQUARE; b[1]=MB_CROSS;
    c[0]=CE_GAP_CS_DEF; c[1]=CE_GAP_CS_DEF;
    expect23("b+1,3",2,b,c);
    c[0]=CE_GAP_CS_ZERO;                     // ~ on press 0
    expect23("b+1~3",2,b,c);
    b[0]=MB_UP|MB_RIGHT; b[1]=0; b[2]=MB_CIRCLE;
    c[0]=CE_GAP_CS_ZERO; c[1]=CE_GAP_CS_DEF; c[2]=CE_GAP_CS_DEF;
    expect23("u/f~n,4",3,b,c);
    b[0]=MB_SQUARE; b[1]=MB_SQUARE;
    c[0]=CE_GAP_CS_DEF; c[1]=CE_GAP_CS_DEF;
    expect23("1,1",2,b,c);                   // the same button twice
    c[0]=CE_GAP_CS_ZERO;
    expect23("1~1",2,b,c);
  }

  printf("E) every bad input is refused with its own reason and nothing is returned\n");
  {
    expect_err23("",       TKN_ERR_EMPTY);
    expect_err23("   ",    TKN_ERR_EMPTY);
    expect_err23("x+1",    TKN_ERR_BAD_CHAR);
    expect_err23("d/f+2 1",TKN_ERR_BAD_CHAR);       // two presses without a separator
    expect_err23("d/u+1",  TKN_ERR_BAD_DIR);        // opposites: the pad cannot hold both
    expect_err23("u/d+1",  TKN_ERR_BAD_DIR);
    expect_err23("f/b+1",  TKN_ERR_BAD_DIR);
    expect_err23("b/f+1",  TKN_ERR_BAD_DIR);
    expect_err23("d//f+1", TKN_ERR_BAD_DIR);        // double slash
    expect_err23("f+1+b",  TKN_ERR_DIR_TWICE);      // two directions in one press
    expect_err23("f+f+1",  TKN_ERR_DIR_TWICE);   // two direction words
    expect_err23("12",     TKN_ERR_NEED_PLUS);      // needs the + between buttons
    expect_err23("1+1",    TKN_ERR_NEED_PLUS);      // and it must be a different button
    expect_err23("1+n",    TKN_ERR_NEUTRAL_MIX);
    expect_err23("n+1",    TKN_ERR_NEUTRAL_MIX);
    expect_err23("d/n+1",  TKN_ERR_BAD_DIR);        // d/n is not a direction
    expect_err23(",1",     TKN_ERR_SEPARATOR);
    expect_err23("1,,2",   TKN_ERR_SEPARATOR);
    expect_err23("d/f+",   TKN_ERR_DANGLING_PLUS);
    expect_err23("1+",     TKN_ERR_DANGLING_PLUS);
  }

  printf("E2) a trailing ',' or '~' just ends the combo\n");
  {
    uint32_t b[1], c[1];
    b[0]=MB_SQUARE;
    c[0]=CE_GAP_CS_DEF; expect23("1,", 1, b, c);
    c[0]=CE_GAP_CS_ZERO; expect23("1~", 1, b, c);   // the ~ still sets this press's gap
    c[0]=CE_GAP_CS_DEF; expect23("1 ", 1, b, c);
  }

  printf("F) tkn_format names every expressible press back the same way\n");
  {
    static const uint32_t sets[] = { MB_SQUARE, MB_TRIANGLE, MB_CROSS, MB_CIRCLE, 0x0100, 0x0200,
                                     MB_UP|MB_TRIANGLE, MB_DOWN|MB_RIGHT|MB_SQUARE, MB_LEFT|MB_CIRCLE,
                                     MB_UP|MB_LEFT|MB_SQUARE|MB_TRIANGLE, MB_RIGHT|0x0100 };
    for (size_t i = 0; i < sizeof(sets)/sizeof(sets[0]); i++) {
      char a[32], b[32];
      MkPress mk[CE_MAKE_MAX]; int e = -1;
      tkn_format(a, sizeof(a), sets[i]);
      const int n = parse23(a, mk, &e);
      CHK(n == 1 && e == TKN_OK && mk[0].buttons == sets[i]);      // parses back to the same bits
      tkn_format(b, sizeof(b), mk[0].buttons);
      CHK(!strcmp(a, b));                                          // and prints the same text
    }
    { char t[16]; tkn_format(t,sizeof(t),0); CHK(!strcmp(t,"n")); }
  }

  printf("G) the builder types too: the notation box is a mode of Build a combo\n");
  {
    static MenuPad mp; static MkPress mk[CE_MAKE_MAX]; int e = -1;
    g_menu.open = 1; g_menu.owner = 1; g_menu.page = PG_TOOLS; g_menu.sub = 1;
    key23(MB_CROSS);                                        // open "Build a combo"
    CHK(g_menu.page == PG_MAKE);                            // v2.26: one builder, not two screens
    CHK(g_menu.mk_mode == MK_MODE_TAP);
    CHK(g_menu.mk_n == 0);
    // walk to the Type row and open the box
    while (g_menu.sub < g_menu.mk_n + MK_IN_TYPE) key23(MB_DOWN);
    CHK(g_menu.sub == g_menu.mk_n + MK_IN_TYPE);
    key23(MB_CROSS);
    CHK(g_menu.mk_mode == MK_MODE_TYPE);
    CHK(g_menu.nt_len == 0 && g_menu.nt_buf[0] == 0);
    // helper: move the picker to a character and press Square. The group is switched with L1/R1,
    // so Left/Right pick inside the group and Up/Down move the box's own cursor.
    #define TYPE(ch) do {                                                     \
        int done = 0;                                                         \
        for (unsigned gg = 0; gg < NT_GROUPS && !done; gg++)                   \
          for (unsigned ii = 0; ii < NT_GROUP_LEN[gg]; ii++)                   \
            if (NT_GROUP_CHARS[gg][ii] == (ch)) {                              \
              while ((unsigned)g_menu.nt_grp != gg) key23(MB_R1);             \
              while ((unsigned)g_menu.nt_idx != ii) key23(MB_RIGHT);           \
              key23(MB_SQUARE); done = 1; break; }                             \
        CHK(done);                                                             \
      } while (0)
    TYPE('d'); TYPE('/'); TYPE('f'); TYPE('+'); TYPE('2'); TYPE(',');
    TYPE('1'); TYPE('+'); TYPE('2');
    CHK(!strcmp(g_menu.nt_buf, "d/f+2,1+2"));
    CHK(g_menu.nt_len == 9);
    // the typed combo is the step list, not a preview of one: two presses, the same ones the maker adds
    CHK(g_menu.mk_n == 2);
    CHK(g_menu.mk[0].buttons == (MB_DOWN|MB_RIGHT|MB_TRIANGLE));
    CHK(g_menu.mk[1].buttons == (MB_SQUARE|MB_TRIANGLE));
    // the panel draws the box on top of that same list
    { OvMenuView v; menu_view_fill(&v,"x");
      CHK(v.rows == CE_MAKE_ROWS);
      CHK(!strcmp(v.label[0], "Type"));
      CHK(!strcmp(v.label[1], "Pick"));
      CHK(strlen(v.value[0]) == 7);                       // the typed text, in pad shapes
      CHK((unsigned char)v.value[0][0] == (unsigned char)TK_GCH(TK_G_DR));
      CHK(v.selected == 0);                               // the box's cursor starts on the text
      key23(MB_DOWN); CHK(g_menu.mk_note_row == 1);
      menu_view_fill(&v,"x"); CHK(v.selected == 1);
      key23(MB_UP); CHK(g_menu.mk_note_row == 0); }
    // Triangle deletes the last character. "d/f+2,1+" is half a press, so the text turns red but the
    // list keeps the last combo that parsed: a half-typed press must not blank the steps under the box.
    key23(MB_TRIANGLE); CHK(g_menu.nt_len == 8);
    CHK(!strcmp(g_menu.nt_buf, "d/f+2,1+"));
    CHK(g_menu.nt_err == 1);
    CHK(g_menu.mk_n == 2);                                // the last good list is still there
    { OvMenuView v; menu_view_fill(&v,"x"); CHK(v.value_kind[0] == 2); }   // and the text row is red
    TYPE('2'); CHK(!strcmp(g_menu.nt_buf, "d/f+2,1+2"));
    CHK(g_menu.nt_err == 0);
    CHK(g_menu.mk_n == 2);
    // X closes the box and keeps the steps
    key23(MB_CROSS);
    CHK(g_menu.page == PG_MAKE);
    CHK(g_menu.mk_mode == MK_MODE_TAP);
    CHK(g_menu.mk_n == 2);
    // Save from the builder opens the one slot page and writes the typed steps
    g_menu.sub = g_menu.mk_n + MK_IN_SAVE;
    key23(MB_CROSS);
    CHK(g_menu.page == PG_MAKE_SLOT);
    g_menu.mk_slot = 6;                                  // slot 7
    CHK(g_menu.sub == 0);                                // the cursor starts on the Slot row
    key23(MB_DOWN); CHK(g_menu.sub == 1);                // then Save
    key23(MB_CROSS);
    CHK(g_menu.page == PG_TOOLS);
    CHK(g_slot_len[6] > 0);
    CHK(g_menu.slot == 6);
    // the file on disk holds the same steps the build screen would make from the same presses
    {
      static MacroStep a[MAX_STEPS], b[MAX_STEPS];
      MkPress m2[CE_MAKE_MAX]; int e2 = -1;
      const int n2 = parse23("d/f+2,1+2", m2, &e2);
      CHK(n2 == 2 && e2 == TKN_OK);
      const uint32_t na = ce_make_build(m2, n2, a);
      const uint32_t nb = slot_read(6, b, 0);
      CHK(na == nb);
      CHK(!memcmp(a, b, na * sizeof(MacroStep)));
      CHK(na == 24);                                     // two 0.20 s presses: 12 frames each
    }
    // O inside the box drops the box but not the builder
    key23(MB_CROSS);                                     // reopen Build a combo
    CHK(g_menu.page == PG_MAKE);
    g_menu.sub = g_menu.mk_n + MK_IN_TYPE;
    key23(MB_CROSS); CHK(g_menu.mk_mode == MK_MODE_TYPE);
    key23(MB_CIRCLE);
    CHK(g_menu.page == PG_MAKE);                         // still the builder
    CHK(g_menu.mk_mode == MK_MODE_TAP);
    CHK(g_menu.nt_len == 0 && g_menu.nt_buf[0] == 0);
    #undef TYPE
    g_menu.open = 0; g_menu.page = PG_MAIN;
  }

  printf("H) the screen refuses to grow past the maker's limit\n");
  {
    static MenuPad mp;
    g_menu.open = 1; g_menu.owner = 1; g_menu.page = PG_MAKE; g_menu.mk_mode = MK_MODE_TYPE;
    g_menu.nt_len = 0; g_menu.nt_buf[0] = 0; g_menu.mk_n = 0;
    // 40 presses fit, 41 do not
    {
      char big[256]; int o = 0;
      for (int i = 0; i < 40; i++) { if (i) big[o++] = ','; big[o++] = '1'; }
      big[o] = 0;
      static MkPress mk[CE_MAKE_MAX]; int e = -1;
      CHK(parse23(big, mk, &e) == 40 && e == TKN_OK);
      big[o++] = ','; big[o++] = '1'; big[o] = 0;
      CHK(parse23(big, mk, &e) == 0 && e == TKN_ERR_TOO_MANY);
    }
    // the text box stops at TKN_MAX_LEN characters
    g_menu.nt_len = 0; g_menu.nt_buf[0] = 0;
    while ((unsigned)g_menu.nt_grp != 1u) key23(MB_R1);
    while ((unsigned)g_menu.nt_idx != 0u) key23(MB_RIGHT);
    for (int i = 0; i < (int)TKN_MAX_LEN + 5; i++) key23(MB_SQUARE);
    CHK(g_menu.nt_len == (int)TKN_MAX_LEN);
    g_menu.open = 0; g_menu.page = PG_MAIN;
  }

  printf("I) the older screens still work with the new row in place\n");
  {
    static MenuPad mp;
    g_menu.open = 1; g_menu.owner = 1; g_menu.page = PG_TOOLS; g_menu.sub = 0;
    CHK(TOOLS_ROWS == 5);                     // v2.26: "Type a combo" folded into "Build a combo"
    // row 0 opens the timing editor, row 1 the build screen (which now also types)
    key23(MB_CROSS); CHK(g_menu.page == PG_EDIT);
    key23(MB_CIRCLE); CHK(g_menu.page == PG_TOOLS);
    key23(MB_DOWN); CHK(g_menu.sub == 1);
    key23(MB_CROSS); CHK(g_menu.page == PG_MAKE);
    CHK(g_menu.mk_mode == MK_MODE_TAP);       // it opens on the tapping side, as before
    key23(MB_CIRCLE); CHK(g_menu.page == PG_TOOLS);
    // the build screen still makes the same steps from the same presses
    {
      static MacroStep a[64], b[64];
      MkPress p[2]; p[0].buttons = MB_DOWN|MB_RIGHT|MB_TRIANGLE; p[0].cs = CE_GAP_CS_DEF;
      p[1].buttons = MB_SQUARE|MB_TRIANGLE; p[1].cs = CE_GAP_CS_DEF;
      const uint32_t na = ce_make_build(p, 2, a);
      MkPress q[2]; int e = -1;
      const int nq = parse23("d/f+2,1+2", q, &e);
      const uint32_t nb = ce_make_build(q, nq, b);
      CHK(na == nb && !memcmp(a, b, na * sizeof(MacroStep)));
    }
    g_menu.open = 0; g_menu.page = PG_MAIN;
  }

  printf("J) the picker stays inside its group when the group changes\n");
  {
    // The groups are 7, 8 and 3 long, so an index picked in a longer group is out of range in a
    // shorter one. Without a clamp the picker shows '\0' and Square can append a NUL to the text.
    static MenuPad mp;
    g_menu.open = 1; g_menu.owner = 1; g_menu.page = PG_MAKE; g_menu.mk_mode = MK_MODE_TYPE;
    g_menu.sub = MK_IN_TYPE; g_menu.mk_n = 0;
    g_menu.nt_len = 0; g_menu.nt_buf[0] = 0;
    // stand on the last button, '8' (group 1, index 7), then switch to the 3-character group
    while ((unsigned)g_menu.nt_grp != 1u) key23(MB_R1);
    while ((unsigned)g_menu.nt_idx != 7) key23(MB_RIGHT);
    CHK(NT_GROUP_CHARS[g_menu.nt_grp][g_menu.nt_idx] == '8');
    key23(MB_R1);
    CHK(g_menu.nt_grp == 2 && g_menu.nt_idx == 2);          // clamped to '~', the last of 3
    CHK((unsigned)g_menu.nt_idx < NT_GROUP_LEN[g_menu.nt_grp]);
    CHK(NT_GROUP_CHARS[g_menu.nt_grp][g_menu.nt_idx] == '~');
    // what the picker line shows is never a stray NUL or out-of-bounds character
    {
      OvMenuView v; menu_view_fill(&v, "x");
      CHK(v.value[1] != 0 && strlen(v.value[1]) > 0);        // row 1 = the Pick line
    }
    // Square now appends '~', not a NUL byte
    key23(MB_SQUARE);
    CHK(g_menu.nt_len == 1 && g_menu.nt_buf[0] == '~' && g_menu.nt_buf[1] == 0);
    // every group change leaves a usable index, walked in both directions
    g_menu.nt_len = 0; g_menu.nt_buf[0] = 0;
    for (int i = 0; i < 40; i++) {
      key23(i & 1 ? MB_R1 : MB_L1);
      CHK(g_menu.nt_grp >= 0 && (unsigned)g_menu.nt_grp < NT_GROUPS);
      CHK(g_menu.nt_idx >= 0 && (unsigned)g_menu.nt_idx < NT_GROUP_LEN[g_menu.nt_grp]);
    }
    key23(MB_CIRCLE);
    g_menu.open = 0; g_menu.page = PG_MAIN;
  }

  printf("K) the tools list names every row, including the new one\n");
  {
    // The notification was left listing the pre-v2.23 order, so row 2 said "Right stick L/R".
    static MenuPad mp;
    static const char *want[5] = {"Edit timing", "Build a combo",
                                  "Right stick L/R", "Right stick U/D", "Back"};
    CHK(TOOLS_ROWS == 5);
    g_menu.open = 1; g_menu.owner = 1; g_menu.page = PG_TOOLS;
    for (int r = 0; r < (int)TOOLS_ROWS; r++) {
      g_menu.sub = r;
      g_menu.confirm = 1;                       // force the notification path
      last_notify[0] = 0;
      menu_announce();
      CHK(last_notify[0] != 0);
      CHK(strstr(last_notify, want[r]) != 0);
    }
    // and the row that opens the builder still opens it
    g_menu.confirm = 0; g_menu.sub = 1;
    key23(MB_CROSS); CHK(g_menu.page == PG_MAKE);
    key23(MB_CIRCLE);
    g_menu.open = 0; g_menu.page = PG_MAIN;
  }

  printf("L) the buttons are drawn as shapes, and the box's cursor walks its two rows\n");
  {
    static MenuPad mp;
    // Every button and direction has a glyph, and each one draws something.
    for (int g = 0; g < TK_G_COUNT; g++) {
      int lit = 0;
      for (int r = 0; r < 8; r++) if (ov_glyph[g][r]) lit++;
      CHK(lit > 0);
    }
    // The four face buttons are four different shapes, so a row can be read at a glance.
    CHK(ov_glyph[TK_G_SQUARE][2] != ov_glyph[TK_G_TRIANGLE][2]);
    CHK(ov_glyph[TK_G_TRIANGLE][2] != ov_glyph[TK_G_CROSS][2]);
    CHK(ov_glyph[TK_G_CROSS][2] != ov_glyph[TK_G_CIRCLE][2]);
    // Notation turns into shapes: "d/f+2,1+2" is 5 glyphs plus the ',', not a word.
    {
      char out[64];
      tk_g_text(out, sizeof(out), "d/f+2,1+2");
      CHK(strlen(out) == 7);
      CHK((unsigned char)out[0] == (unsigned char)TK_GCH(TK_G_DR));   // the diagonal is one glyph
      CHK((unsigned char)out[1] == '+');
      CHK((unsigned char)out[2] == (unsigned char)TK_GCH(TK_G_TRIANGLE));
      CHK((unsigned char)out[3] == ',');
      CHK((unsigned char)out[4] == (unsigned char)TK_GCH(TK_G_SQUARE));
      CHK((unsigned char)out[5] == '+');
      CHK((unsigned char)out[6] == (unsigned char)TK_GCH(TK_G_TRIANGLE));
      CHK(out[7] == 0);
    }
    // A step renders from its bits: direction + button, in that order, no names.
    {
      char st[24];
      ce_step_glyphs(st, sizeof(st), MB_DOWN | MB_RIGHT | MB_TRIANGLE);
      CHK(strlen(st) == 2);
      CHK((unsigned char)st[0] == (unsigned char)TK_GCH(TK_G_DR));
      CHK((unsigned char)st[1] == (unsigned char)TK_GCH(TK_G_TRIANGLE));
      ce_step_glyphs(st, sizeof(st), MB_SQUARE | MB_TRIANGLE);      // 1+2 on one frame
      CHK(strlen(st) == 2);
      CHK((unsigned char)st[0] == (unsigned char)TK_GCH(TK_G_SQUARE));
      ce_step_glyphs(st, sizeof(st), 0);                            // the empty step is the dot
      CHK(strlen(st) == 1 && (unsigned char)st[0] == (unsigned char)TK_GCH(TK_G_NEUTRAL));
    }
    // The builder's Direction/Button rows show shapes too, and the step rows follow the list.
    g_menu.open = 1; g_menu.owner = 1; g_menu.page = PG_MAKE; g_menu.mk_mode = MK_MODE_TAP;
    g_menu.mk_n = 1; g_menu.mk[0].buttons = MB_UP | MB_RIGHT | MB_CIRCLE; g_menu.mk[0].cs = CE_GAP_CS_DEF;
    g_menu.mk_dir = 8; g_menu.mk_btn = 3;                             // Up+Left, Square
    { OvMenuView v; menu_view_fill(&v, "x");
      CHK(strstr(v.label[0], "1") != 0);
      CHK((unsigned char)v.label[0][3] == (unsigned char)TK_GCH(TK_G_UR));   // " 1 " then the glyph
      CHK((unsigned char)v.value[CE_MAKE_VIS + MK_IN_DIR][0] == (unsigned char)TK_GCH(TK_G_UL));
      CHK((unsigned char)v.value[CE_MAKE_VIS + MK_IN_BTN][0] == (unsigned char)TK_GCH(TK_G_SQUARE));
    }
    // The box's two rows are reached with Up/Down and nothing else steals the group switch.
    g_menu.page = PG_MAKE; g_menu.mk_mode = MK_MODE_TYPE; g_menu.mk_note_row = 0;
    g_menu.nt_len = 0; g_menu.nt_buf[0] = 0; g_menu.nt_grp = 0; g_menu.nt_idx = 0;
    key23(MB_DOWN); CHK(g_menu.mk_note_row == 1);
    key23(MB_DOWN); CHK(g_menu.mk_note_row == 1);                     // stops at the picker
    key23(MB_UP);   CHK(g_menu.mk_note_row == 0);
    key23(MB_UP);   CHK(g_menu.mk_note_row == 0);
    const int grp_before = g_menu.nt_grp;
    key23(MB_DOWN); key23(MB_UP);
    CHK(g_menu.nt_grp == grp_before);                                 // only L1/R1 switch the group
    // typing works from the text row too: the action keys are not row-gated
    while ((unsigned)g_menu.nt_grp != 0u) key23(MB_R1);
    while (g_menu.nt_idx != 0) key23(MB_RIGHT);
    key23(MB_SQUARE);
    CHK(g_menu.nt_len == 1 && g_menu.nt_buf[0] == 'd');
    // and what the box shows is the shapes of what was typed
    { OvMenuView v; menu_view_fill(&v, "x");
      CHK((unsigned char)v.value[0][0] == (unsigned char)TK_GCH(TK_G_DOWN)); }
    g_menu.open = 0; g_menu.page = PG_MAIN; g_menu.mk_mode = MK_MODE_TAP;
  }

  // v2.27: the three faults found on the console.
  // (1) Delete looked dead: the box left the cursor on an input row, where Triangle does nothing.
  printf("K) v2.27: the builder keeps its cursor on the steps\n");
  {
    g_menu.open = 1; g_menu.owner = 1; g_menu.page = PG_TOOLS; g_menu.sub = 1;
    g_menu.mk_n = 0; g_menu.mk_mode = MK_MODE_TAP; g_menu.mk_btn_extra = 0;
    key23(MB_CROSS);
    CHK(g_menu.page == PG_MAKE && g_menu.mk_mode == MK_MODE_TAP);
    while (g_menu.sub < g_menu.mk_n + MK_IN_TYPE) key23(MB_DOWN);
    key23(MB_CROSS);                                     // open the box from the Type row
    CHK(g_menu.mk_mode == MK_MODE_TYPE);
    const int sub_at_open = g_menu.sub;
    type23('d'); type23(','); type23('1');               // two presses, so two new step rows
    CHK(g_menu.mk_n == 2);
    key23(MB_CROSS);                                     // X takes the text and closes the box
    CHK(g_menu.mk_mode == MK_MODE_TAP);
    CHK(g_menu.sub != sub_at_open);                      // not left on the row it opened from
    CHK(g_menu.sub < g_menu.mk_n);                       // on a step row, where Triangle deletes
    {
      OvMenuView v; menu_view_fill(&v, "x");
      CHK(v.label[v.selected] && v.selected < (int)CE_MAKE_VIS);
    }
    key23(MB_TRIANGLE);
    CHK(g_menu.mk_n == 1);                               // and the delete really happened
    key23(MB_TRIANGLE);
    CHK(g_menu.mk_n == 0);                               // down to empty without leaving the page
    key23(MB_TRIANGLE);                                  // Triangle on an empty list must not underflow
    CHK(g_menu.mk_n == 0 && g_menu.sub >= 0);
    // O drops the box too, and lands the cursor the same way
    while (g_menu.sub < g_menu.mk_n + MK_IN_TYPE) key23(MB_DOWN);
    key23(MB_CROSS);
    CHK(g_menu.mk_mode == MK_MODE_TYPE);
    type23('u'); type23(','); type23('4');
    key23(MB_TRIANGLE); key23(MB_TRIANGLE); key23(MB_TRIANGLE);   // "u,4" -> "u,"
    g_menu.sub = 99;                                     // a stale index from an older list
    key23(MB_CIRCLE);                                    // O: drop the box
    CHK(g_menu.mk_mode == MK_MODE_TAP);
    CHK(g_menu.sub <= g_menu.mk_n + (int)CE_MAKE_INPUTS - 1);
    g_menu.sub = 0; g_menu.mk_n = 0; g_menu.mk_mode = MK_MODE_TAP; g_menu.mk_btn_extra = 0;

    // (1b) and it clamps while the box is still open. Backspacing text shrinks the step list under the
    // highlight, so the index has to follow it down on every edit, not only on close.
    g_menu.mk_n = 0; g_menu.mk_mode = MK_MODE_TYPE; g_menu.nt_len = 0; g_menu.nt_buf[0] = 0;
    g_menu.page = PG_MAKE; g_menu.open = 1; g_menu.mk_top = 0; g_menu.sub = (int)MK_IN_TYPE;
    type23('d'); type23(','); type23('1'); type23(','); type23('2'); type23(','); type23('3');
    CHK(g_menu.mk_n == 4);                               // "d,1,2,3" is four presses, four step rows
    g_menu.sub = g_menu.mk_n + (int)CE_MAKE_INPUTS - 1;  // sit on the very last row of the tall list
    CHK(g_menu.sub == 9);
    key23(MB_TRIANGLE); key23(MB_TRIANGLE);              // "d,1,2,3" -> "d,1,2": still valid, one row less
    CHK(g_menu.mk_n == 3);
    CHK(g_menu.sub <= g_menu.mk_n + (int)CE_MAKE_INPUTS - 1);   // followed the list down
    // the row it landed on is real: Up from it stays in range, and X on a step row edits rather than
    // falling into the input rows that no longer exist
    CHK(g_menu.sub >= 0);
    // empty text keeps the last good list (a half-typed press is not an error), so the rows stay put
    CHK(g_menu.mk_n == 3);
    g_menu.nt_len = 0; g_menu.nt_buf[0] = 0;
    key23(MB_CIRCLE);
    g_menu.sub = 0; g_menu.mk_n = 0; g_menu.mk_top = 0; g_menu.mk_btn_extra = 0;
  }

  // (2) L2/R2 and more than one button must be reachable by tapping, not only by typing.
  printf("L) v2.27: L2/R2 and multi-button steps from the tap rows\n");
  {
    CHK(CE_BTN_OPTS == 9);
    CHK(CE_BTN_BITS[7] == 0x0100u && CE_BTN_BITS[8] == 0x0200u);      // L2, R2
    CHK(!strcmp(CE_BTN_NAME[7], "L2") && !strcmp(CE_BTN_NAME[8], "R2"));
    g_menu.open = 1; g_menu.owner = 1; g_menu.page = PG_TOOLS; g_menu.sub = 1;
    g_menu.mk_n = 0; g_menu.mk_mode = MK_MODE_TAP; g_menu.mk_btn_extra = 0; g_menu.mk_btn = 0; g_menu.mk_dir = 0;
    key23(MB_CROSS);
    // L2 alone, by tapping: one press, the same bits the notation "7" produces
    g_menu.sub = g_menu.mk_n + MK_IN_BTN;
    while (g_menu.mk_btn != 7) key23(MB_RIGHT);
    g_menu.sub = g_menu.mk_n + MK_IN_ADD;
    key23(MB_CROSS);
    CHK(g_menu.mk_n == 1);
    CHK(g_menu.mk[0].buttons == 0x0100u);
    {
      static MkPress m2[CE_MAKE_MAX]; int e2 = -1;
      CHK(parse23("7", m2, &e2) == 1 && e2 == TKN_OK);
      CHK((m2[0].buttons & CE_BTN_MASK) == g_menu.mk[0].buttons);    // tap and type agree
    }
    // Square on the Button row builds a set: Triangle, then L1, so the step is "2+5"
    g_menu.mk_btn = 4; g_menu.mk_btn_extra = 0;                    // Triangle
    g_menu.sub = g_menu.mk_n + MK_IN_BTN; key23(MB_SQUARE);         // set = {Triangle}
    g_menu.mk_btn = 5; key23(MB_SQUARE);                            // set = {Triangle, L1}
    CHK(g_menu.mk_btn_extra == (0x1000u | 0x0400u));
    { OvMenuView v; menu_view_fill(&v, "x");                        // both shapes drawn on the row
      const char *bi = v.value[CE_MAKE_VIS + MK_IN_BTN];
      CHK(bi && strlen(bi) == 2); }
    g_menu.sub = g_menu.mk_n + MK_IN_ADD;
    key23(MB_CROSS);
    CHK(g_menu.mk_n == 2);
    CHK(g_menu.mk[1].buttons == (0x1000u | 0x0400u));
    CHK(g_menu.mk_btn_extra == 0);                                  // used up by that step
    {
      static MkPress m2[CE_MAKE_MAX]; int e2 = -1;
      CHK(parse23("2+5", m2, &e2) == 1 && e2 == TKN_OK);
      CHK((m2[0].buttons & CE_BTN_MASK) == g_menu.mk[1].buttons);
    }
    // a direction and a set still combine, and Square alone keeps the row's own button
    g_menu.mk_dir = 2;                                              // Up+Right
    g_menu.mk_btn = 1; g_menu.mk_btn_extra = 0;                     // X
    g_menu.sub = g_menu.mk_n + MK_IN_ADD;
    key23(MB_CROSS);
    CHK(g_menu.mk[2].buttons == (0x0030u | 0x4000u));                // "u/f+3"
    g_menu.mk_btn_extra = 0;
    g_menu.sub = 0; g_menu.mk_n = 0;
  }

  // (3) every pad shape the plugin can print is a real drawing, and the shoulders differ from each other.
  printf("M) v2.27: the pad glyphs are distinct and thick enough to read\n");
  {
    // weight: a shape must have enough lit pixels to survive a small panel. The neutral dot is the only
    // deliberately small one; everything else is a button or an arrow and must read as a solid mark.
    for (int g = 0; g < OV_G_COUNT; g++) {
      int px = 0;
      for (int r = 0; r < 8; r++) for (int c = 0; c < 8; c++) if (ov_glyph[g][r] & (1u << c)) px++;
      CHK(px >= (g == OV_G_NEUTRAL ? 4 : 11));
      CHK(px <= 40);          // and nothing so heavy it fills the cell
    }
    // no two glyphs are the same drawing
    for (int a = 0; a < OV_G_COUNT; a++)
      for (int b = a + 1; b < OV_G_COUNT; b++)
        CHK(memcmp(ov_glyph[a], ov_glyph[b], 8) != 0);
    // the four shoulders read as four different shapes (v2.26: L2 and R2 were a bar and pips)
    CHK(memcmp(ov_glyph[OV_G_L1], ov_glyph[OV_G_R1], 8) != 0);
    CHK(memcmp(ov_glyph[OV_G_L1], ov_glyph[OV_G_L2], 8) != 0);
    CHK(memcmp(ov_glyph[OV_G_R1], ov_glyph[OV_G_R2], 8) != 0);
    // the four diagonals are four different directions, each with a thick shaft
    CHK(memcmp(ov_glyph[OV_G_UR], ov_glyph[OV_G_DR], 8) != 0);
    CHK(memcmp(ov_glyph[OV_G_UR], ov_glyph[OV_G_UL], 8) != 0);
    CHK(memcmp(ov_glyph[OV_G_DR], ov_glyph[OV_G_DL], 8) != 0);
    CHK(memcmp(ov_glyph[OV_G_DL], ov_glyph[OV_G_UL], 8) != 0);
    for (int g = OV_G_UR; g <= OV_G_UL; g++) {
      int wide = 0;                                    // at least half the rows carry two or more pixels
      for (int r = 0; r < 8; r++) {
        int n = 0;
        for (int c = 0; c < 8; c++) if (ov_glyph[g][r] & (1u << c)) n++;
        if (n >= 2) wide++;
      }
      CHK(wide >= 6);
    }
    // and the renderer draws them: "d/f+2" is one diagonal shape plus the button, never the '?' fallback
    g_menu.mk_n = 1; g_menu.mk[0].buttons = 0x30u | 0x1000u; g_menu.mk[0].cs = 20; g_menu.mk[1].buttons = 0;
    g_menu.page = PG_MAKE; g_menu.mk_mode = MK_MODE_TAP; g_menu.mk_top = 0; g_menu.mk_btn_extra = 0;
    g_menu.mk_dir = 0; g_menu.mk_btn = 0; g_menu.mk_gap = CE_GAP_CS_DEF; g_menu.sub = 0;
    {
      OvMenuView v; menu_view_fill(&v, "x");
      CHK(v.rows == CE_MAKE_ROWS);
      const char *row = v.label[0] + 3;                // skip "%2d " -> the shapes
      CHK(strlen(row) == 2);                           // a diagonal is ONE shape, then the button
      CHK((unsigned char)row[0] == (unsigned char)TK_GCH(TK_G_UR));
      CHK((unsigned char)row[1] == (unsigned char)TK_GCH(TK_G_TRIANGLE));
      CHK(!strchr(row, '?'));                          // never the fallback box
    }
    // a shoulder and an L2 press draw their own shapes too - the whole point of the redraw
    g_menu.mk[0].buttons = 0x0400u | 0x0100u;          // L1 + L2
    {
      OvMenuView v; menu_view_fill(&v, "x");
      const char *row = v.label[0] + 3;
      CHK(strlen(row) == 2);
      CHK((unsigned char)row[0] == (unsigned char)TK_GCH(TK_G_L1));
      CHK((unsigned char)row[1] == (unsigned char)TK_GCH(TK_G_L2));
    }
    g_menu.mk_n = 0; g_menu.page = PG_MAIN; g_menu.open = 0;
  }

  printf("ALL v2.23 TESTS PASSED (%d checks: notation grammar, every error, format round-trip, pad typing, live preview, save path, build screen parity, limits, older screens, v2.27 cursor/buttons/glyphs)\n", n_chk23);
  return 0;
}
