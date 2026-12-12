# Pause rows and Settings rows

[Back to the UI docs index](README.md)

## Pause rows

`pause.row_add(label)` adds up to four rows to the pause list. The list's layout source is edited
before the parser, and the attached widget tree is walked to map our copies.

- **Parser match.** The element is a `Children` with exactly six row children followed by the hidden
  `rage__fwuiStackPanel`. The source nodes do **not** carry a reliable child-count at a fixed offset,
  so the check counts children by walking `+0x48`/`+0x30` (and the parser's array form `+0x50`/`+0x58`
  when the `+0x1A` array flag is set). It requires six rows with at least one child each, then asks the
  title's own attribute lookup (`0x44FDF0`, `add rcx,8; jmp`) for the seventh child's `type` and
  requires `rage__fwuiStackPanel`. The row child counts vary (5,4,5,5,5,4,5 here), so homogeneity is
  not part of the match. The detour also matches nested parse calls. The array parser is called twice
  for the same source element (a sizing pass and a fill pass), so an element that already got its copy
  is remembered and skipped; without that the list grew by two rows per opening. When the parser sees
  a 6..9-child candidate it logs
  `game ui pause parser: element=... children=N [i class=... type=... n=...] stack=<0|1>`; a match logs
  `game ui pause parser: pause list matched ...`, and attach keeps logging
  `our rows went into <k> sources of the pause list since the last attach` (k should be 1).
- **Attach walk.** Only a panel is allowed to expose children at `+0x16C`/`+0x170`; a text/leaf
  widget has arbitrary data there. The walk calls the title's own `pause.is_panel` (`0x593240`,
  entry bytes `56 57 48 83 EC 28 48 8D 7C 24 24 48 89 CE 48 89 F9`) and returns for every node it
  rejects. If `pause.is_panel` cannot be byte-verified, the walk falls back to the known container
  vtables (screen `0x061A1AC0`, panel `0x0631AD00`, row `0x06310470`, grid `0x063100A0`,
  `0x061A0F90`, `0x061A7660`) and skips unknown nodes. `find_text_with_hash` and `set_text_hashes`
  use the same gate, so the Settings-label search never reads a leaf's `+0x16C`/`+0x170`.
- **Faults.** A walk fault logs `game ui pause rows: widget walk faulted; keeping the surface on
  and skipping this attach` and leaves `pause_ready` set. One bad node no longer turns the whole
  pause surface off; the next open retries.

## Settings rows

`settings.section_add(name)` adds one section at the end of the Display tab, and
`settings.row_add(section, label)` adds a row to it (up to eight). The native side detours the
section count (`0x239E0A0`) and the value-change path (`0x23A7A20`); a new row is lent from the tab's
own first bool row (`row_maker` `0x23A1050`), gets its label through the text hook, and the section
grows when it is full. `settings_row_poll(id)` reports the value and a changed flag for the C ABI's
switch rows.

Use `GameUI.settings.row` to register a toggle. The callback receives a Luau boolean
on the script tick when the switch changes.

```luau
local id, err = GameUI.settings.row({
    section = section_id,
    label = "Show timer",
    kind = "toggle",
    value = true,
    on_change = function(enabled: boolean)
        show_timer = enabled
    end,
})
```

The raw binding is `vise.gameui.settings.row_add(section_id, label, "bool", true, callback)`.
It also accepts kind `0` and initial values `0` or `1`. A callback may remove its own row,
other rows or its section. Newly registered callbacks start polling on the next tick.
An error disables only the failing callback.
