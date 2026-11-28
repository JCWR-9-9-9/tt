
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
  CHK(g_pluginVersion==0x225);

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

  printf("G) the notation screen: type with the pad and save to a slot\n");
  {
    static MenuPad mp; static MkPress mk[CE_MAKE_MAX]; int e = -1;
    g_menu.open = 1; g_menu.owner = 1; g_menu.page = PG_TOOLS; g_menu.sub = 2;
    key23(MB_CROSS);                                        // open "Type a combo"
    CHK(g_menu.page == PG_NOTATE);
    CHK(g_menu.nt_len == 0 && g_menu.nt_buf[0] == 0);
    // helper: move the picker to a character and press Square. v2.25: the group is switched with L1/R1,
    // so Up/Down are free to move the cursor and no longer change the group.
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
    // Triangle deletes the last character
    key23(MB_TRIANGLE); CHK(g_menu.nt_len == 8); CHK(!strcmp(g_menu.nt_buf, "d/f+2,1+"));
    TYPE('2'); CHK(!strcmp(g_menu.nt_buf, "d/f+2,1+2"));
    // the panel shows the result while typing
    { OvMenuView v; menu_view_fill(&v,"x");
      CHK(v.rows == NT_ROWS);
      CHK(!strcmp(v.label[NT_ROW_TEXT], "d/f+2,1+2"));
      CHK(!strcmp(v.label[NT_ROW_PLAYS], "Plays"));
      CHK(strstr(v.value[NT_ROW_PLAYS], "d/f+2") != 0);
      CHK(v.value_kind[NT_ROW_PLAYS] == 1); }
    // a broken text shows the reason and offers no save
    g_menu.nt_len = 0; strcpy(g_menu.nt_buf, "d/u+1");
    { OvMenuView v; menu_view_fill(&v,"x");
      CHK(v.value_kind[NT_ROW_PLAYS] == 2);
      CHK(strcmp(v.value[NT_ROW_PLAYS], "-") != 0); }
    // X on a broken text stays on the page and says why
    const int old_notify = notify_count;
    key23(MB_CROSS);
    CHK(g_menu.page == PG_NOTATE);
    CHK(notify_count > old_notify);
    // fix it, then X opens the slot page and saves through the notation path
    g_menu.nt_len = 0; strcpy(g_menu.nt_buf, "d/f+2,1+2,~");   // still broken: trailing ~
    g_menu.nt_len = (int)strlen(g_menu.nt_buf);
    key23(MB_CROSS); CHK(g_menu.page == PG_NOTATE);
    g_menu.nt_len = 0; strcpy(g_menu.nt_buf, "d/f+2,1+2"); g_menu.nt_len = 9;
    key23(MB_CROSS);
    CHK(g_menu.page == PG_MAKE_SLOT);
    CHK(g_menu.mk_from_note == 1);
    g_menu.mk_slot = 6;                                  // slot 7
    CHK(g_menu.sub == 1);                                // the cursor lands on the Save row
    key23(MB_CROSS);                                     // save
    CHK(g_menu.page == PG_TOOLS);
    CHK(g_slot_len[6] > 0);
    CHK(g_menu.slot == 6);
    // the file on disk holds the same steps the build screen would make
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
    // O leaves without writing
    key23(MB_CROSS);                                     // opens the page again (empty? it keeps the text)
    if (g_menu.page == PG_NOTATE) {
      const uint32_t before = g_slot_len[6];
      key23(MB_CIRCLE);
      CHK(g_menu.page == PG_TOOLS);
      CHK(g_slot_len[6] == before);
      CHK(g_menu.nt_len == 0);
    }
    #undef TYPE
    g_menu.open = 0; g_menu.page = PG_MAIN;
  }

  printf("H) the screen refuses to grow past the maker's limit\n");
  {
    static MenuPad mp;
    g_menu.open = 1; g_menu.owner = 1; g_menu.page = PG_NOTATE; g_menu.nt_len = 0; g_menu.nt_buf[0] = 0;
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
    CHK(TOOLS_ROWS == 6);
    // row 0 opens the timing editor, row 1 the build screen, row 2 the notation screen
    key23(MB_CROSS); CHK(g_menu.page == PG_EDIT);
    key23(MB_CIRCLE); CHK(g_menu.page == PG_TOOLS);
    key23(MB_DOWN); CHK(g_menu.sub == 1);
    key23(MB_CROSS); CHK(g_menu.page == PG_MAKE);
    key23(MB_CIRCLE); CHK(g_menu.page == PG_TOOLS);
    key23(MB_DOWN); CHK(g_menu.sub == 2);
    key23(MB_CROSS); CHK(g_menu.page == PG_NOTATE);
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
    g_menu.open = 1; g_menu.owner = 1; g_menu.page = PG_TOOLS; g_menu.sub = 2;
    key23(MB_CROSS); CHK(g_menu.page == PG_NOTATE);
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
      CHK(v.value[NT_ROW_PICK] != 0 && strlen(v.value[NT_ROW_PICK]) > 0);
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
    static const char *want[6] = {"Edit timing", "Build a combo", "Type a combo",
                                  "Right stick L/R", "Right stick U/D", "Back"};
    CHK(TOOLS_ROWS == 6);
    g_menu.open = 1; g_menu.owner = 1; g_menu.page = PG_TOOLS;
    for (int r = 0; r < (int)TOOLS_ROWS; r++) {
      g_menu.sub = r;
      g_menu.confirm = 1;                       // force the notification path
      last_notify[0] = 0;
      menu_announce();
      CHK(last_notify[0] != 0);
      CHK(strstr(last_notify, want[r]) != 0);
    }
    // and the row that opens the notation screen still opens it
    g_menu.confirm = 0; g_menu.sub = 2;
    key23(MB_CROSS); CHK(g_menu.page == PG_NOTATE);
    key23(MB_CIRCLE);
    g_menu.open = 0; g_menu.page = PG_MAIN;
  }

  printf("L) the cursor on the notation screen walks every row, and X works from any of them\n");
  {
    // v2.25: before this the highlight was pinned to row 0 (nothing set m->sub on PG_NOTATE), so the
    // lower rows could not be reached and the screen looked like a menu that ignored Up/Down.
    static MenuPad mp;
    g_menu.open = 1; g_menu.owner = 1; g_menu.page = PG_TOOLS; g_menu.sub = 2;
    key23(MB_CROSS); CHK(g_menu.page == PG_NOTATE);
    CHK(g_menu.sub == 0);
    // Down walks to the last row and stops there
    for (int r = 1; r < NT_ROWS; r++) { key23(MB_DOWN); CHK(g_menu.sub == r); }
    key23(MB_DOWN); CHK(g_menu.sub == NT_ROWS - 1);
    // Up walks back to the first row and stops there
    for (int r = NT_ROWS - 2; r >= 0; r--) { key23(MB_UP); CHK(g_menu.sub == r); }
    key23(MB_UP); CHK(g_menu.sub == 0);
    // the view follows the cursor, so the highlight is on the row the pad is on
    key23(MB_DOWN); key23(MB_DOWN);
    { OvMenuView v; menu_view_fill(&v, "x");
      CHK(v.rows == NT_ROWS);
      CHK(v.selected == g_menu.sub);
      CHK(g_menu.sub == NT_ROW_PLAYS); }
    // typing still works from a row that is not the Pick row: the action keys are not row-gated
    g_menu.nt_len = 0; g_menu.nt_buf[0] = 0;
    g_menu.sub = NT_ROW_TEXT;
    while ((unsigned)g_menu.nt_grp != 0u) key23(MB_R1);
    while (g_menu.nt_idx != 0) key23(MB_RIGHT);
    key23(MB_SQUARE);
    CHK(g_menu.nt_len == 1 && g_menu.nt_buf[0] == 'd');
    // and Up/Down no longer steal the group switch: the group only moves on L1/R1
    const int grp_before = g_menu.nt_grp;
    key23(MB_DOWN); key23(MB_UP);
    CHK(g_menu.nt_grp == grp_before);
    // the Back row leaves without writing, exactly like Circle
    g_menu.sub = NT_ROW_BACK;
    key23(MB_CROSS);
    CHK(g_menu.page == PG_TOOLS);
    CHK(g_menu.nt_len == 0);
    g_menu.open = 0; g_menu.page = PG_MAIN;
  }

  printf("ALL v2.23 TESTS PASSED (%d checks: notation grammar, every error, format round-trip, pad typing, live preview, save path, build screen parity, limits, older screens)\n", n_chk23);
  return 0;
}
