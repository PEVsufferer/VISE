# Pages

[Back to the UI docs index](README.md)

## Luau page lifetime

Only the script that opened a page with `vise.gameui.page` can poll, update or close
its handle. Polling a button leaves the page open. Call `vise.gameui.page_close` when
finished. VISE attempts to close outstanding pages when initialization fails, a script
unloads, or the host changes. Discard cached handles when `vise.gameui.generation()` changes.

## Pages and the text hook

Every title label is a hash resolved through the text tables, so pages need a text hook before they
can use our heading and button words.

**Text hook (implemented, byte-checked, not run):**

- Hook `0x037580D0` (entry `41 57 41 56 41 55 41 54 56 57 55 53 48 83 EC 78`, patch 16) with an
  `InlineHook`. The detour answers only hashes in our range and forwards every other lookup to the
  trampoline.
- Range: `0x4C415250 + 1 .. +256` ("LARP"), at most 256 strings, 1..255 bytes, no control characters,
  deduplicated by text. Each hash owns a stable synthetic text entry: vtable `+8` writes the string
  pointer to `record + 0x18` and returns true; the other slots return 0. The hook also writes the
  title's any-table id `0xFFFFFFFEA5B67FD4` into the table/`tableFound` words, which is what makes the
  text handle count as loaded. Title hashes outside the range are never answered by us.
- The hot lookup path reads an atomic hash table without a lock; insertion is serialized. A mapping is
  published (entry, then hash with release) before it can be returned.

**Alert page (implemented, byte-checked, not run):**

- Manager `0x053D54B0` (pointer `0x09E24DF8`), push `0x023598B0(mgr, headingHash, bodyLiteral,
  *ButtonConfig, priority, backgroundHash) -> u64`, remove `0x02358900(mgr, handle)`, update
  `0x02359A50(mgr, handle, headingHash, body)`.
- `ButtonConfig` is 0x18 bytes: five u32 label hashes at `+0`, hold flags byte at `+0x14`. We create
  the heading/button hashes through the text hook, so custom words draw in the title's alert screen.
- Body is a literal, up to 4 KiB, NUL-terminated, empty rejected; the title hashes it for the handle.
- Background presets 1..6 map to the handbook's hashes (6 = `0x750CBA04`, 2 = `0x9E2894F1`, ...); 0
  means no art.
- `page_poll` uses a detour on `WarningScreenMgr::OnButtonEvent` `0x02358620` (patch 16). It records the
  last action for our handles and always forwards the event to the title; it never swallows one.
  Actions map to slots 1=A (`0xBECD815A`), 2=B (`0x946F81F8`), 3=X (`0x2C7A6CD3`), 4=Y (`0x8980CFAB`),
  5=fifth (`0xB93B4F98`); 0 means no press. Poll clears the slot.
- Pages are off (`NOT_SUPPORTED`) unless all six page/text symbols byte-match and both detours install.
  A fault in push/remove/update disables pages until restart.
- Handles are the title's `(headingHash << 32) | bodyHash` value; two pages with the same heading and
  body share one handle. Up to 8 pages are tracked. `page_close` always asks the title to remove a
  non-zero handle, even when the tracking map no longer has it (a hot reload clears the map), so an
  orphaned page can still be closed; it returns `UNAVAILABLE` only when the alert manager is gone.
