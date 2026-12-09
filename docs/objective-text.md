# Objective line

`VISE::_SHOW_OBJECTIVE` and `VISE::_CLEAR_OBJECTIVE` put a mod's own words on the game's mission objective line, the same line `UILOG::UILOG_SET_CACHED_OBJECTIVE` and `UILOG::_UILOG_PRINT_CACHED_OBJECTIVE` fill for story missions.

```lua
local words = buffer.create(#text + 1)
buffer.writestring(words, 0, text)
local id = vise.native.call("VISE::_SHOW_OBJECTIVE", "buf,i32->u32", words, 8000)
vise.native.call("VISE::_CLEAR_OBJECTIVE", "u32->b", id)
```

- `words`: NUL-terminated UTF-8, 1 to 255 bytes, no control characters.
- `ms`: how long the line stays up, 0 to 60000. 0 keeps it up until it is cleared.
- `_SHOW_OBJECTIVE` returns an id, or 0 when the line holds the game's own objective or the UI is not up yet. Fall back to another surface on 0.
- `_CLEAR_OBJECTIVE` returns true when that id was still on the line and is now gone. A stale id, or a line the game has since taken, is left alone.

Showing again replaces VISE's own words and makes the earlier id stale, so two scripts never clear each other's text. Both natives run on the game script thread and refuse other threads with `VISE_ERR_UNAVAILABLE`.

## How it works (1.0.2.1)

The UI manager holds the objective as a 0x200-byte string at `+0x130`, a display timer in milliseconds at `+0x530` and a shown flag at `+0x535`.

| Step   |                                        Game function   | RVA |
| manager | getter of the pointer at `0x09E24DE8` | `0x05809FC0` |
| set_text | copies the words into `+0x130`, adds them to the objective log, reprints for 7.5 s when already shown | `0x01504870` |
| print | sets the timer and the shown flag when `+0x130` is not empty | `0x01503450` |
| clear | empties `+0x130` and hides the line | `0x01A309E0` |

VISE takes the same lock the three UILOG handlers hold (`0x0AAD44E0`), reads `+0x130`, and only writes when the line is empty or still holds its own last words. A timer at or below 0 is never counted down, which is why `ms = 0` keeps the line up.

`hooks.objective_text.locate` finds every address by pattern: the `UILOG_SET_CACHED_OBJECTIVE` handler by its embedded hash `0xBB8C275AF34A2E1E` and the `_CLEAR_CACHED_OBJECTIVE` handler by `0xD884BE07200F2BE8`, which must reference the same lock. The `expect` bytes pin the `0x130`, `0x200`, `0x530` and `0x535` offsets. A fault in any game call turns both natives off until the game restarts.

Tests: `vise.offline.core.objective_text` and the profile layout check in `vise.offline.core.code_locator`.
