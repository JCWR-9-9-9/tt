# AGENTS.md — General Engineering Playbook (PS4 Homebrew, GoldHEN Plugins & Android)

A practical, flexible field guide distilled from real builds on **PlayStation 4 (FW 12.00 + GoldHEN)** and **Android 14**.
Use this as working experience to build faster and cleaner across any new app, plugin, installer, or companion tool — not as rigid red tape. Adapt freely to whatever the current project needs.

---

## Target Hardware & General Approach
- **Console:** PS4 Pro (`CUH-7216B`), FW `12.00`, GoldHEN, 1080p HDMI TV.
- **Phone:** Android 14 (`arm64-v8a`).
- **Graphics stack:** Use whatever works best for the project. `libSceVideoOut` software framebuffers, standard OpenOrbis libraries, and open-source stacks (SDL, Skia, Mesa, FreeType) are the easiest starting points, but Sony system modules such as Piglet and Shacc `.sprx` are allowed when the project needs GPU rendering. They can be loaded from the console's own system files at runtime or bundled with the project if needed.
- **Clean & safe defaults:**
  - Network access is allowed when a project needs it (browser, downloads, updates, companion tools). Never write to PS4 firmware, registry, or `/system`.
  - Sony files (`sce_module/*.prx`, `right.sprx`, Piglet/Shacc, Sony SDK libs) may be committed to git repos and included in source archives when the build needs them (for example, so GitHub Actions can build without extra setup).
- **Practical communication:**
  - Be straightforward and concise. Always separate what compiled / passed host tests (`BUILD VERIFIED`) from what still needs a quick test on real PS4 hardware (`NOT TESTED ON PS4`).
  - Take hardware symptom descriptions literally ("stuck on launch image but moves behind it", "TV silent while wave animates") — they almost always name the exact mechanism.
  - For Arabic UI inside apps, use clean Modern Standard Arabic (فصحى) alongside English labels where helpful.

---

## 1. Environment & Container Build Habits

### Toolchain Discovery
Check what paths exist in the current workspace instead of hardcoding blindly (`echo "$OO_PS4_TOOLCHAIN"`, `/home/openhands/ps4/PS4TC`, `/tmp/ps4/OpenOrbis/PS4Toolchain`, etc.):
```sh
export OO_PS4_TOOLCHAIN=/path/to/OpenOrbis/PS4Toolchain
export GOLDHEN_SDK=/path/to/GoldHEN_Plugins_SDK
export PATH="$OO_PS4_TOOLCHAIN/bin/linux:$PATH"
export LD_LIBRARY_PATH=/home/openhands/libssl11/usr/lib/x86_64-linux-gnu   # if needed for .NET
export DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1
```
- `PkgTool.Core` is a .NET binary and fails without `DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1` (and `libssl1.1` on newer Linux distros).

### Keeping Container Builds Fast & Healthy
- When cross-compiling large C/C++ dependencies, compile with **`-O2 -g0`** (no giant debug info), strip installed `.a` archives (`llvm-strip --strip-debug`), and delete temporary build folders right after installing to your `sysroot/`.
- Cap parallel C++ compilation (e.g., `-j2`) on huge trees (browsers, FFmpeg, Mesa) so the container doesn't OOM.
- After Android Gradle builds, stop lingering daemons (`pkill -f GradleDaemon`) to reclaim RAM.
- **Static PS4 executables cannot `dlopen` dynamic `.so` plugins:** if a library relies on runtime plugin modules (such as TLS backends or media decoders), build those modules statically, link them into `eboot.bin`, register them explicitly at startup, and bundle needed runtime files (like `cacert.pem`) under `/app0/assets/`.
- **Sharing builds from cloud containers:** serve from `/tmp/dl` (`python3 -m http.server 12000 --bind 0.0.0.0`) on the routed `work-1-...` URL (`work-2` is not routed). Always confirm the downloaded file's `sha256sum` matches your local build.

---

## 2. Building PS4 Native Homebrew Apps (`.pkg`)

### Hardware Traps Already Solved

1. **Title ID & Content ID (`0x80990055` install failure)**
   - `TITLE_ID` must be strictly **4 uppercase letters + 5 digits** (e.g., `HOME00001`). A 5-letter + 4-digit ID builds and passes `pkg_validate`, then fails at PS4 install with `0x80990055`.
   - `CONTENT_ID` must be exactly 36 characters: `IV0000-<TITLE_ID>_00-<16 chars>` (avoid repeating the Title ID in the 16-char tail).
   - Adding a quick `Makefile` validation check catches typos at build time.

2. **Hide the Launch Splash Screen (Essential)**
   - Without hiding the splash screen, the launcher image stays frozen on top while your app runs alive underneath (pressing PS briefly reveals it).
   - Call right after VideoOut init and before drawing the first frame (`#include <orbis/Sysmodule.h>`, `-lSceSysmodule`):
     ```cpp
     sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SYSTEM_SERVICE);
     sceSystemServiceHideSplashScreen();
     ```

3. **HDMI / TV Audio (`libSceAudioOut`) — Verified on FW 12.00**
   - Open the **MAIN** port (`0`) with **`ORBIS_USER_SERVICE_USER_ID_SYSTEM` (`0xFF`)** — not the logged-in user ID from `sceUserServiceGetInitialUser()`:
     ```c
     sceUserServiceInitialize(NULL);
     sceAudioOutInit();
     int32_t handle = sceAudioOutOpen(
         ORBIS_USER_SERVICE_USER_ID_SYSTEM,      // 0xFF
         ORBIS_AUDIO_OUT_PORT_TYPE_MAIN,         // 0 = HDMI / TV
         0, 256, 48000,
         ORBIS_AUDIO_OUT_PARAM_FORMAT_S16_STEREO // 1
     );
     ```
   - Never silently fall back to port `2` (`VOICE` / headset) — it ticks at 48 kHz with completely silent TV output.
   - Use aligned double buffers and the proven drain-then-submit pattern:
     `sceAudioOutOutput(handle, NULL); sceAudioOutOutput(handle, buf);`.

4. **VideoOut, Memory, Fonts, Arabic & Input**
   - **VideoOut:** 1920x1080 double-buffered, `sceVideoOutSetBufferAttribute(&attr, 0x80000000, 1, 0, w, h, w)` (last argument is pitch in pixels). Render into `buffers[current]`, then submit `current`.
   - **Heap:** Declare global `size_t sceLibcHeapSize = ...;` (exact symbol name) whenever allocating large buffers or assets.
   - **FreeType (`CE-34878-0` on startup):** Call `sceSysmoduleLoadModule(ORBIS_SYSMODULE_FREETYPE_OL)` before `FT_Init_FreeType`, check its return code, and verify font files under `/app0/...` with `access()`.
   - **Arabic text:** PS4 homebrew has no built-in Arabic shaping. Either pre-render Arabic UI strings into white-alpha PNG sprites at build time (e.g., Pillow with `raqm` + `direction="rtl"`), or link FreeType + HarfBuzz + an Arabic TTF font.
   - **Controllers:** Use `scePadGetHandle` + `GetControllerInformation` with a multi-handle fallback; stick axes are `0..255` (`128` center); keep the render loop running even if no controller is connected; only update the lightbar when the color actually changes.
   - **Writable storage:** Never assume `/app0` is writable; probe `/data` (writable under GoldHEN) then `/temp0`.
   - **Fast hardware debugging:** When bringing up a new app or hunting a crash, log checkpoints with `fflush()` to `/data/<app>/<app>.log` before and after each init stage. If something fails early, compare headers/calls against a working OpenOrbis sample (`samples/hello_world`, `samples/audio-wav`) built with the same toolchain.

5. **Clean Rebuilds & Packaging**
   - `make` frequently misses `param.sfo` and `pkg.gp4` changes. Before a release build or after changing IDs/versions/`sce_sys/`:
     ```sh
     rm -f *.pkg pkg.gp4 eboot.bin sce_sys/param.sfo && rm -rf build
     ```
   - Note: `SYSTEM_VER = 0`, `CATEGORY = gd`, `APP_TYPE = 1`, and `ATTRIBUTE = 0` (or `2`) are standard OpenOrbis defaults, not defects.

---

## 3. Building GoldHEN Plugins (`.prx`) & Installer Apps

### Packaging & Exports (Verified on FW 12.00)
- **Fake-signed SELF required:** Every loadable `.prx` and `eboot.bin` must start with SELF magic **`4f153d1d`**. Feeding a raw ELF/oelf (`7f454c46`, type `0xfe18`) to the PS4 kernel fails with **`0x80020008` (`ENOEXEC`)**.
- **Exact `create-fself` recipe** (use a cwd-relative `-in` path so builds stay reproducible, and always ship `--lib`, never `-out`):
  ```sh
  create-fself -in=plugin.elf -out=plugin.oelf --lib=plugin.prx --paid 0x3800000000000011
  ```
- **Exports:** Include `module_start`, `module_stop`, `plugin_load`, `plugin_unload`, plus `g_pluginName`, `g_pluginDesc`, `g_pluginAuth`, `g_pluginVersion`.
- **Link flags (verified working):** `-lSceLibcInternal -lGoldHEN_Hook -lkernel -lSceSysmodule -lScePad -lSceSysUtil`.

### Reliable Plugin Patterns
- **Idempotent initialization:** Guard `plugin_load()` with a `static int g_loaded` flag so a reload never double-hooks or leaks memory.
- **Threads & timing:** If launching a background thread from `plugin_load()`, copy `argc`/`argv` into static storage first (caller pointers may expire right after return). Use `scePthreadAttrSetdetachstate` (lowercase `d`), thread signature `void *(*)(void *)`, and `sceKernelGetProcessTime()` for monotonic microsecond timing.
- **Check load calls & decode errors:** Always check return codes from `sys_dynlib_load_prx` / `sceKernelLoadStartModule`. For `0x8002xxxx` errors, the low byte is POSIX `errno` (`0x02` = `ENOENT`, `0x08` = `ENOEXEC` unwrapped SELF). When logging a module load failure, print file size, first 8 magic bytes, ELF header fields, and the decoded errno name.
- **Hooking controller input cleanly:**
  - Never call `scePadInit()` inside a game plugin — the game owns the pad. Hook `scePadRead` and `scePadReadState` via GoldHEN `HOOK32` (or poll with `scePadGetHandle` + `scePadReadState`).
  - Lock hooks to **Player 1** so additional controllers pass through completely untouched.
  - Strip custom trigger buttons from `d->buttons` before returning to the game so the game never reacts to mod triggers.
  - For macro/action playback: ignore repeated trigger presses/holds while playback is running and suppress release-retrigger until a fresh press after playback finishes, while allowing normal gameplay buttons to cancel playback cleanly.
  - Account for buffered multi-sample `scePadRead` calls when pacing frame-accurate input; allow `0.00` gap between different buttons and keep at least one blank frame (`~0.07 s`) between repeated presses of the same button.
- **Game memory & overlays:** Memory scanning, live probing, and offset searching are allowed (memory scanners and cheat tools are valid projects). Practical tips: a bad probe can freeze the PS4, so log each step with `fflush()` before running it and start with small read-only ranges. Tying game-specific offsets to a `build_id` is recommended so a different game version doesn't misbehave, but it is optional.
- **Embedded-PRX Installer App Pattern:**
  - A great way to ship any GoldHEN plugin is a lightweight PS4 `.pkg` installer whose `eboot.bin` embeds the compiled `.prx` as a C byte array (`prx_blob.h` generated by a small Python script).
  - On launch, the installer writes the `.prx` to `/data/GoldHEN/plugins/`, cleanly updates `/data/GoldHEN/plugins.ini` under the target `[CUSAxxxxx]` section without touching other sections, displays a PS4 system notification (`sceSysUtilSendSystemNotificationWithText`), and exits.
  - Always regenerate the embedded header right after rebuilding the `.prx`, and verify the extracted `eboot.bin` contains the exact `.prx` bytes once.
  - **A stale `prx_blob.h` ships a stale plugin and nothing in the build complains.** The header is gitignored (it is ~885 KB of hex, generated), so a checkout does not carry it; `make` only regenerates it if you run `gen_prx_blob.py` yourself. The v2.28 release PKG was built at 13:59 while its PRX was built at 14:40, so the PKG embedded v2.27 - it validated clean (28/28), installed fine, and would have shipped the previous plugin. Always regenerate, then prove it: extract the PKG and assert the new PRX is present byte-exact **and** the old one is absent (`eb.find(old) == -1`), not just that the file has the right size.

- **A version bump is two bumps, and the PKG is the thing people install.** v2.29 raised the plugin but left `installer/Makefile` `VERSION` at 02.09, so the only visible identifier on the console (the installer's APP_VER) would have read the same as the v2.28 PKG and the user could not tell whether the fix was installed. Bump both, then check the extracted header SFO (`pkg_extractentry <pkg> 9`) says the new APP_VER - `pkg_validate` passing says nothing about which build is inside.
  - The generator used to hardcode a version string in its comment, so a v2.28 blob still said "v2.26" in the header. Never write the version into generated output; it lies the moment someone regenerates.
- **A "remote changes nothing" report is usually a missing side effect, not a missing write.** v2.29 and v2.30 were both this: the phone's `rm_settings` wrote the field and the console's own handler wrote the field *plus* something else. Round one was the array index (fixed in v2.29); round two was two side effects the menu handler does and the remote handler did not - clearing `g_pacer.active` so the new period starts immediately, and bumping `g_view_gen` so the cached overlay row is redrawn. Neither is visible in `Menu`, so neither shows up when you read the struct back and it looks right. When a handler is a remote twin of a menu action, diff the two handlers side by side, not the field.
  - A cache key that is the list of drawn fields is a promise: any write to a field it draws that is *not* in the key must bump the generation counter. Speed is drawn on the overlay but was not in `g_ckey`, so only the generation counter could have made the row change - and the menu path bumped it while the phone path did not.
- **Recovering the PS4 toolchain in a fresh sandbox** (both were missing in the v2.30 session, and nothing in `env.sh` works):
  - `OpenOrbis/PS4Toolchain` release `toolchain-llvm-18.tar.gz` (158 MB) from the OpenOrbis GitHub releases; extract and export `OO_PS4_TOOLCHAIN` to `<extract>/OpenOrbis/PS4Toolchain`. It ships `create-fself`, `create-gp4`, `PkgTool.Core`, `readoelf`, `link.x`, `lib/`, `include/` but **not** clang/lld.
  - clang/lld come from the distro: `sudo apt-get update && sudo apt-get install -y clang-18 lld-18` (Debian trixie has 18; the SDK README says the same). Go in `PATH` as `/usr/lib/llvm-18/bin`.
  - `GOLDHEN_SDK` is needed for `-I$(GOLDHEN_SDK)/include` (`Common.h`) **and** for `-L$(GOLDHEN_SDK) -lGoldHEN_Hook` plus `$(GOLDHEN_SDK)/build/crtprx.o`. Clone `GoldHEN/GoldHEN_Plugins_SDK` and run `make` in it - a bare clone has headers but no `libGoldHEN_Hook.a` and no `build/crtprx.o`, and the link fails after compiling everything.
  - `PkgTool.Core` is a self-contained .NET binary that needs **libssl 1.1**, which modern Debian no longer has; without it the PKG build dies at "No usable version of libssl was found" after all the signing/encryption work. Install `libssl1.1` from a Debian snapshot .deb.
- **Fast host unit tests:** Keep platform-independent logic (state machines, INI/config parsers, macro engines, input logic) compilable on Linux (`#ifdef HOST_TEST`) and run with `-fsanitize=address,undefined` before cross-compiling for PS4.

### Menu Screens Built for a Pad (learned on the v2.23/v2.24 combo notation screen)

A PS4 game menu has no keyboard, so any "type it" screen needs three things: a way to reach every
character with four keys, a live preview so a typo is caught while it is cheap, and a refusal that
names its reason. These four mistakes cost real releases.

- **Keep the parser pure C and header-only** (`tk_notation.h`, no PS4 headers) so it compiles both in the plugin and in a plain Linux host test. Spell masks out locally (`0x7FFFFFFFu`) instead of reaching for constants that live in other project headers.
- **Include ordering inside a shared header matters.** If `menu_logic.h` needs the parser, the parser's dependencies (button masks, `MkPress`) must be declared *above* the `#include` in that same header. Symptom of getting it wrong: `unknown type name 'MkPress'` plus a cascade of "conflicting types" from implicit declarations.
- **Clamp a cursor when the lists it moves between differ in length.** Character groups of 7, 8 and 3 entries kept the old index across a group change, so the picker landed past the end of the shorter group: the panel printed nothing and Square appended a NUL byte into the combo string. Clamp to the new length on every change (including both direction keys at once) and walk longest-to-shortest in both directions in a test.
- **A row added to a menu must also be added to every text copy of that menu.** The on-screen list and the notification fallback are written twice, in different files, and only one gets edited. Symptom: the panel says "Type a combo" while the notification for the same row says "Right stick L/R". Assert each row's name against the notification text, not just the view struct.
- **Adding a row shifts every index below it.** Update host tests that navigate by counting Down presses, and prefer `TOOLS_ROWS - 1` or named row constants over magic numbers.
- **Watch mask completeness when round-tripping bits to text.** A `TKN_BTN_MASK` that stopped at `0x0FC00` silently dropped L2 (`0x0100`) and R2 (`0x0200`) — the formatter printed `7+?`. Assert `format -> parse -> same bits` for every expressible button, not just the common four.
- **Reuse the existing step builder.** Building steps from notation must call the same `ce_make_build()` as the manual screen, then compare outputs byte for byte. That one assertion proves the new path cannot drift from the old one or from the on-disk slot format.
- **A screen that draws rows has to move a cursor through them, or it is not a menu.** The v2.23 notation page drew five rows and a highlight, but every key was spent on editing text: Up/Down switched the character group and nothing ever assigned the row index. The highlight stayed on row 0, so Plays, Save and Back were drawn and unreachable, and X looked broken because its result was never visible. Before shipping a row-drawing page, assert in a test that Down reaches the last row and Up returns to the first — a drawn highlight that no key moves is a bug no screenshot reveals, because the first row looks selected.
- **Two things cannot share one key pair.** The group switch and the row cursor both wanted Up/Down. Spend the rarer action on the shoulder buttons (L1/R1) and keep Up/Down for the cursor, the way every other menu in the project already behaves; a control that differs from the rest of the menu is read as "broken", not as "different".
- **A provenance flag on a shared page is a smell, not a pattern.** v2.23 routed typing through the builder's save page with an `mk_from_note` flag that switched which action fired and where Back returned. It worked, but it meant one page had two modes' worth of branches, and the flag had to be reset on every entry and exit. v2.26 deleted it by making typing a *mode of the builder* that writes the same `mk[]` the pad writes: then Save is one path, Back is one place, and there is nothing to invalidate. Prefer one state that both routes produce over a flag that tells a shared page which route it is on.
- **Merge a mode, do not link two screens.** Two screens that each build half a combo (one taps steps, one types notation) drift apart and must both be tested. Parse the text into the same list the other route fills, on every edit, and the list below the box *is* the combo rather than a preview of it. The assertion that proves it is one line: build the same presses both ways, save both, compare the slot files byte for byte.
- **An all-or-nothing parser needs a "not finished" state that is not an error.** Half a press (`d/f+2,1+`) is the normal state while typing, so a text that does not parse must keep the last good list and paint the row, not clear the list and block the screen. Give the box its own `nt_err` flag so a parse failure is a colour, not a modal.
- **Prove a fix, do not assume it.** After fixing a bug, delete the fix, re-run the suite, and confirm the new check fails. A test that passes both ways tests nothing.
- **`char` is signed on the PS4 target.** `ce_step_glyphs` merged a glyph byte with `if (out[i] == GLYPH_DIAG)`, where `out` was `char` and the glyph was `0x8E`-style. On x86-64 Linux `char` is signed, so the comparison became `-114 == 142` and never matched: a diagonal step drew its two arrows *plus* the diagonal, three shapes for one press, and the bug only showed on the console. Store glyphs and compare them as `unsigned char`.
- **A `Makefile` with no header deps lies to you.** Nearly all of this plugin is `static inline` code in headers. Without `-MMD -MP` plus `-include $(OBJS:.o=.d)`, editing `menu_logic.h` leaves the previous `main.o` and `make` reports success while it ships the old build — which nearly produced a v2.26 PRX containing v2.25 behaviour. After any header-only change, `make clean` or check the `.d` files exist.
- **A pinned version assertion rots silently.** `test.c` asserted `(v2.22)` and `0x222`, so from v2.23 onward it aborted at its first check and covered nothing, while still sitting in the tree looking like a passing suite. Build the expected string from `g_pluginVersion` so a bump cannot silently disable the test.
- **A mode's cursor outlives its mode.** The Type box opened from input row 4 and closed without touching `g_menu.sub`, but typing had already grown the step list, so row 4 was no longer "Type a combo" — it was "Gap after it", an input row where Triangle is deliberately a no-op. The user reads that as "delete is dead". Mode entry and exit must both put the cursor somewhere valid *in the new row model*, not just the old one; a `clamp(sub)` after every add and delete (not only on close) covers the case where the list shrinks under the cursor too.
- **The tapping row and the notation must offer the same buttons.** L2 (`0x100`) and R2 (`0x200`) parsed and formatted correctly for two releases while `CE_BTN_OPTS` stopped at R1, so the pad route could not build a press the text route accepted. Assert the *bit* each picker entry produces against what the notation parses to the same press — comparing names only would have passed the whole time.
- **A multi-select in a one-value row needs an explicit set, not a mutation of the row's value.** Storing "2+5" by OR-ing into `mk_btn` makes re-pressing the same button idempotent instead of a toggle, so the button can never be removed. Keep the accumulated bits in their own `mk_btn_extra` field, toggle it, and let it win over `CE_BTN_BITS[mk_btn]` only while it is non-empty — then clear it when the step is committed.
- **A glyph is a drawing, not a label.** The shoulder glyphs were a bar plus one or two 2x2 pips and the diagonals a one-pixel hairline with an end stub; both table lookups were correct and both agreed with the overlay's own copy, so every ordering test passed while the shapes were unreadable on the console. Test the *pixels*: a minimum lit count per shape, that no two shapes are identical, and that each shoulder and diagonal differs from its neighbours. Render them as ASCII art and look at it before shipping.
- **Generate outputs at build time, or a fresh clone cannot build.** The release zips had always been made from a tree whose `repo/bin/`, `build/` and `prx_blob.h` already existed. Only when cloning the commit to verify it did the missing output folders fail the link. If a build writes to a directory, the build must create it.

---

## 4. Building Android Companion & Utility Apps (`.apk`)

- **Target:** Android 14 (`arm64-v8a`), modern AndroidX / Material UI, clean **Arabic (فصحى) + English** strings.
- **Scoped storage:** Use Android's Storage Access Framework (`ACTION_OPEN_DOCUMENT`, `ACTION_CREATE_DOCUMENT`, `DocumentFile`) rather than fragile legacy `/sdcard` paths so picking, creating, and exporting files works reliably on Android 14.
- **PS4 LAN integration:** Connect cleanly over local Wi-Fi to GoldHEN services (FTP on port `2121`, BinLoader on `9090`, or local HTTP/UDP for companion tools/controllers) with explicit timeouts and clear UI error messages.
- **Signing & packaging:** Build cleanly with Gradle, align & sign release APKs (`zipalign` + `apksigner`), verify with `apksigner verify`, and confirm zip integrity before sharing.

---

## 5. Fast Sanity Checks Before Sharing Deliverables

Quick checks that catch almost every packaging mistake in seconds (use `od` or Python if `xxd` is not installed):

```sh
# 1. Magic bytes: PKG = 7f 43 4e 54 | PRX & eboot.bin = 4f 15 3d 1d
od -An -tx1 -N4 <file>

# 2. Validate PKG digests & signatures (expect all [OK], zero failures)
PkgTool.Core pkg_validate <file>.pkg

# 3. Inspect PARAM_SFO (stored in the PKG header, not inside uroot/)
PkgTool.Core pkg_extractentry <file>.pkg 9 /tmp/param.sfo
PkgTool.Core sfo_listentries /tmp/param.sfo   # verify TITLE_ID, APP_VER, VERSION, CONTENT_ID

# 4. Extract eboot.bin (strings on a raw .pkg finds nothing due to compressed PFS)
PkgTool.Core pkg_extract <file>.pkg /tmp/pkg_out
# Verify version strings in /tmp/pkg_out/uroot/eboot.bin
# If installer embeds a .prx, confirm exact .prx bytes appear ONCE and match sha256sum

# 5. Integrity & clean source check
sha256sum <file>
# For .zip / .apk: verify zipfile.testzip() is clean
# For source zips: confirm no stray compiled binaries (Sony files are fine if the build needs them)
```
