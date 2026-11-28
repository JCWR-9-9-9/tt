# Tekken Mods companion

The phone side of the v2.28 remote API, and the wire contract it is built against.

| | |
|---|---|
| `PROTOCOL.md` | the contract: transport, PIN, every `cmd`, and the shape of every reply |
| `android/` | the Android app, and `android/README.md` for how to install and use it |

The APK is `android/tekken-mods-companion.apk`.

`PROTOCOL.md` is kept honest by dumping real replies out of the built plugin rather than by reading the
code that produces them - see `hosttest/test_v228_glue.c`, which drives the actual plugin and asserts the
same shapes this document shows.

To pair: load the plugin, read `Phone: port 9876, PIN NNNN` from the on-screen notification, and point the
phone at the console's address on port 9876.
