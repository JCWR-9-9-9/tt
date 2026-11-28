# Tekken Mods companion protocol — v1

The plugin listens on a TCP port inside the PS4. An Android phone on the same Wi-Fi
talks to it with one JSON object per line. There is no session; the only authentication
is a 4-digit PIN drawn fresh on every load and printed in the plugin's load
notification (`Phone: port 9876, PIN 1320`). The owner reads it off the screen once and
the phone stores it.

The PIN is redrawn each load, so it does not survive the console being restarted. That
is deliberate: a PIN that never changed would be a password every user of the plugin
shares.

```
phone  ──TCP :9876──▶  plugin (GoldHEN)  ──▶  /data/GoldHEN/combo_macro/slot<N>.bin
```

## Transport

| | |
|---|---|
| Port | **9876** (fixed; the plugin reports it, so a later version can move it) |
| Framing | **one JSON object per line**, `\n` terminated. A line may be at most 4096 bytes. |
| Encoding | UTF-8, ASCII in practice |
| Direction | request → exactly one response line. The server never sends unsolicited lines. |
| Ordering | one request at a time per connection; answers come back in order |
| Lifetime | the server closes a connection after 60 s with no request |

Every request carries the PIN. A request with a missing, short, or wrong PIN is answered
with `{"ok":false,"err":"pin"}`. The PIN is compared, not counted, so the right length on
its own does not pass.

```json
{"pin":"1234","cmd":"state"}
```

## Discovery

Not implemented in v2.28: the plugin listens on TCP only, so the phone must be given the
console's address once by hand. The console's own network screen shows it, and the port
is always 9876. A future version may add a UDP beacon on the same number; the phone should
keep the manual address field as the fallback either way.

## Responses

Every response is one object with `ok`. A failure adds `err` (a short code, never a
sentence) and may add `msg` (English, for a developer reading a log).

```json
{"ok":true, ...payload}
{"ok":false,"err":"pin"}
```

| `err` | meaning |
|---|---|
| `pin` | missing or wrong PIN; the connection is closed |
| `cmd` | unknown `cmd` |
| `args` | a required field is missing or out of range |
| `slot` | slot index not 1..10 |
| `empty` | the slot has no combo |
| `full` | the combo would exceed 18000 steps |
| `notation` | `notation` does not parse (adds `at`, the character offset) |
| `io` | the file could not be read or written |
| `busy` | a recording is running and the request would disturb it |

## Requests

### `hello`
No fields. Says what this build is, so the phone can gate features.

```json
{"ok":true,"svc":"tkcm","plugin":"2.28","installer":"02.09","proto":1,"tid":"CUSA06014","game":true}
```

### `state`
The whole menu state in one object. This is what the phone polls while it is open;
once a second is plenty and the payload is small.

```json
{"ok":true,
 "slot":3,                  // selected slot, 1..10
 "slots_full":["1","3"],    // slots that hold a combo
 "speed":2,                 // SPEED_* index; the label comes from /cap
 "ovl":0,                   // overlay layout choice
 "stk":[3,7],               // right-stick slot per direction (x,y), 1..10
 "recording":false,
 "playing":false,
 "menu_open":false,
 "health":{"ok":false,"mode":0,"name":"Normal"},
 "cfg_dirty":false}
```

### `slots`
Every slot at once, for the list screen. Each entry carries its combo as notation, so
the phone can draw it without understanding the binary file format.

```json
{"ok":true,"slots":[
  {"n":1,"full":true,"steps":12,"presses":5,"notation":"d/f+2,1,2~3,1+2","src":"pad"},
  {"n":2,"full":false,"steps":0,"presses":0,"notation":""}
 ]}
```

`notation` is the presses joined with `,` and `+` inside a press — exactly what the
builder's Type box accepts. `src` is `pad` (recorded) or `maker` (built by hand), and it is **absent on an empty
slot** - read it as optional, not as always-present.

### `slot`
`{"cmd":"slot","n":3}` returns the same entry, plus the timing, for an editor that
wants it.

```json
{"ok":true,"n":3,"full":true,"steps":51,"notation":"d/f+2,1,2",
 "presses":[{"b":"d/f+2","cs":20,"hold":3},{"b":"1","cs":20,"hold":3},{"b":"2","cs":20,"hold":3}]}
```

`steps` is the frame count and is not the same as the number of presses.

`cs` is the gap that follows this press, in hundredths of a second; `0` means the next
press starts on the frame after this one. `hold` is the frames the press is held.

### `save`
Writes a combo to a slot. Either form is accepted; `n` is 1..10, or omitted to mean the
selected slot.

`notation` is the short form: presses joined by `,` (0.20 s gap) or `~` (back to back),
with `+` inside a press. It is validated by the same parser the builder uses, so
anything the phone sends that the console would accept round-trips — but it can carry
only those two gaps.

```json
{"cmd":"save","n":3,"notation":"d/f+2,1,2~3,1+2"}
```

`presses` is the exact form, and it is what a phone that fetched a slot should send back
when it has not touched the timing: without it, re-saving an unmodified slot would
quietly retime every gap to 0.20 s. `cs` is 0..600; `hold` is 1..30 and defaults to 3,
the length of a tapped press.

```json
{"cmd":"save","n":3,"presses":[{"b":"d/f+2","cs":20,"hold":3},{"b":"1","cs":50,"hold":3}]}
```

Both answer with two counts, which are different numbers:

```json
{"ok":true,"n":3,"steps":51,"presses":5}
```

`steps` is the frames the combo occupies on disk (a press is a tap plus its release, so
there are more frames than presses); `presses` is how many presses the notation parsed
to or the list carried.

`{"cmd":"delete","n":3}` clears the slot's file. Both refuse while `recording` is true.

### `settings`
Changes one setting per call; any subset of the fields is allowed. These are the same
values the console menu writes to `combo_slot.cfg`, `stick_slots.cfg` and
`overlay.cfg`, so a change here shows in the menu and is saved by the normal flush.

```json
{"cmd":"settings","slot":4}
{"cmd":"settings","speed":3}
{"cmd":"settings","ovl":1}
{"cmd":"settings","stk":[2,9]}
{"ok":true,"changed":["slot"]}
```

`speed` is deliberately never persisted — the console starts every game at 100 % — and
the response reports it in `changed` rather than pretending it was saved.

### `record`, `play`, `stop`
Drive the same actions the pads do.

```json
{"cmd":"record"}                  // what L3+R3 does when idle
{"cmd":"play","n":3}              // play slot 3 once (omit n for the selected slot)
{"cmd":"stop"}
```
```json
{"ok":true,"recording":true}
```

`record` returns `err:"busy"` if a recording or a playback is already running. `play`
returns `err:"empty"` on an empty slot.

### `health`
The Damage % setting. `on:false` returns the game's own value.

```json
{"cmd":"health","on":true,"dmg":30,"p":1}
```
```json
{"ok":true,"health":{"ok":true,"mode":4,"name":"Damage 60%",
                     "p2":{"mode":0,"name":"Normal"}}}
```

`p` names the player: `1` or `2`. Send it. The phone has no menu cursor, so without `p` the
plugin has nothing to tell it which player you mean and falls back to the row the console's
menu happens to be on - which may be the slot, speed or overlay row, and is rarely the player
you are looking at. Omitting `p` is supported only so a request from the console's own menu
still does something sensible.

Both players are reported, in `mode`/`name` for player 1 and `p2` for player 2, so a screen
pointed at P2 can show P2's mode instead of P1's.

`on:false` means the game's own value (`"Normal"`), never 1-Hit.

The number you send lands on the nearest mode the damage cave can write - 80, 60, 50
below 100 %, and 105, 110, 120, 150, 200 above it. A number halfway between two modes
resolves to the smaller, so 70 gives Damage 60 %. **The reply names the mode it actually
applied**, so the phone shows what happened rather than assuming the number was taken as
sent.

`health.ok` says whether a percentage can be applied here at all; it is false when the
GoldHEN "Health" cheat owns the cave, or the title is not CUSA06014 v05.10. Read `ok`
before showing a slider: when it is false the request still answers `ok:true` but the
mode stays where it was, and a slider that is shown anyway just bounces back.

### `cap`
Static tables the phone needs to label things; fetched once after `hello`.

```json
{"ok":true,
 "speeds":["100%","75%","50%","33%","25%"],
 "ovls":["Auto","PS4","Pro A","Pro B","Linear","Off"],
 "gaps":{"def":20,"zero":0,"frames_per_cs":1,"max":500},
 "limits":{"steps":18000,"slots":10,"notation":96},
 "buttons":["1","2","3","4","5","6","7","8"]}
```

### `ping`
`{"ok":true,"t":<ms since plugin load>}`. Measures round-trip time and keeps a
connection alive.

## Compatibility

`proto` is bumped only when an existing field changes meaning. New optional fields and
new `cmd` values do not bump it. A client must ignore fields it does not know and must
treat an unknown `err` as a generic failure, showing `msg` when present.
