# Tekken Mods companion app

An Android app that drives the v2.28 plugin over the protocol in `../PROTOCOL.md`. It is the phone side
only: the console runs the plugin, the phone talks to it on TCP 9876.

## Install

`tekken-mods-companion.apk` in this directory. It is signed with a local debug key, so Android will warn
that the app is from an unknown source - that is expected for a sideloaded app.

```
adb install -r tekken-mods-companion.apk
```

Minimum Android 5.0 (API 21). Target 34. No Play Store, no Play Services, no account.

## Pairing

1. Start Tekken with the plugin loaded. The console shows `Phone: port 9876, PIN 1320`.
2. Make sure the phone is on the same Wi-Fi as the console.
3. Type the console's address and the four digits into the app, press **Connect**.

The PIN is drawn fresh every time the plugin loads. After a console restart the old PIN is dead and the
app will say so; read the new one off the screen.

## What the screens do

| | |
|---|---|
| **State** | the console's own view, polled once a second: selected slot, speed, overlay, stick slots, whether it is recording or playing, the health mode in force |
| **Controls** | Record / Play / Stop, the same actions as the pad shortcuts |
| **Slots** | all ten, with each combo's notation; tap one to load it into the editor |
| **Settings** | speed and overlay, set on the console and saved by its normal flush |
| **Damage %** | a slider; the reply names the mode actually applied, because 70% is not a mode the console can write |
| **Combo editor** | type a combo in the builder's own notation and save it, or load a slot, change it, and save it back |

The combo editor uses the short notation form (`,` is a 0.20 s gap, `~` is back to back, `+` joins a
press). That form cannot carry a gap other than 0.20 s - so editing a recorded combo and saving it will
retime its gaps. The protocol has an exact form (`presses` with per-press `cs` and `hold`) for clients
that need to preserve timing; this app does not expose it yet.

## Layout

```
app/src/main/java/com/tkcm/remote/
  Proto.java        the socket: one JSON object per line, PIN on every request, reconnects
  Caps.java         the static tables from `cap` (speed labels, overlay names, limits)
  Prefs.java        the console address and PIN, remembered between launches
  MainActivity.java the screen
app/src/main/AndroidManifest.xml
test/               the fake console and the two test harnesses
build.sh            aapt2 -> javac -> d8 -> zipalign -> apksigner, no Gradle
```

No AndroidX and no Gradle on purpose: the app is four files and one layout built in code, and a Gradle
build would need a network round trip for a plugin that does nothing this does not.

## Build

```
./build.sh
```

Needs `ANDROID_SDK_ROOT` pointing at an SDK with build-tools 34 and platform 34, plus a JDK 17. A debug
keystore is generated on first run; delete `debug.keystore` to get a new signing identity.

## Test

```
test/run.sh
```

This compiles `Proto.java` - the file that goes into the APK - against a stand-in for the console written
from `PROTOCOL.md` alone, then drives it through the protocol and through the failures a real Wi-Fi
produces (nothing listening, a router answering on the port, a reply that never ends, a drop mid-reply,
the idle close). 55 checks.

The fake console is not the real plugin. It encodes what the document says the plugin does, and the
document was corrected against the plugin's source, so a failure here means one of the three disagrees -
which is worth knowing before a phone is pointed at a TV.

## Limits worth knowing

- **Discovery is manual.** No UDP beacon exists in v2.28, so the address is typed once.
- **No TLS.** The protocol is plain TCP with a 4-digit PIN on a home network. Anyone on that Wi-Fi who
  can read the traffic can see the PIN. That is the design the plugin chose, not an oversight here.
- **One client at a time.** The plugin answers one request at a time; the app polls, so a second client
  will interleave and see slower replies rather than fail.
- **The app does not draw the combo overlay.** It reads and writes combos; the overlay is the console's.
