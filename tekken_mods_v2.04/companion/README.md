# Tekken Mods companion

The phone side of the plugin's v2.28 remote API, plus the wire contract it is written against.

| | |
|---|---|
| `PROTOCOL.md` | the contract: transport, PIN, every `cmd`, and the shape of every reply |

There is no Android app in this directory yet. `PROTOCOL.md` is written so one can be
built against it, and it is kept honest by dumping real replies out of the built plugin
rather than by reading the code that produces them - see `hosttest/test_v228_glue.c`,
which drives the actual plugin and asserts the same shapes the document shows.

To pair: load the plugin, read `Phone: port 9876, PIN NNNN` from the on-screen
notification, and point the phone at the console's address on port 9876.
