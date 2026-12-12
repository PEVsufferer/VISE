# Prompts and groups

[Back to the UI docs index](README.md)

The raw Luau prompt and pause-row APIs keep IDs local to the script that created
them. A press leaves a single prompt active. Hide it with `vise.gameui.prompt_hide`
when done. VISE attempts to hide remaining prompts and remove pause rows on
failed initialization, unload and host replacement.

## Prompt implementation

On a thread that is inside a title script (TLS script machine with a non-null record handler and state
not 7):

1. `_UI_PROMPT_REGISTER_BEGIN() -> handle`.
2. `_UI_PROMPT_SET_TYPE(handle, 7)` and `(handle, 17)`; `_UI_PROMPT_SET_CONTROL_ACTION(handle,
   INPUT_CONTEXT_A)`; `_UI_PROMPT_SET_STANDARD_MODE(handle, 0)`.
3. Under the scripts' lock: resolve the prompt with the pool lookup, then set the literal label with
   the builder's plain-string setter (`prompt, 0, text`).
4. `_UI_PROMPT_END_REGISTRATION(handle)` hands it to the prompt manager.

`prompt_pressed` asks `_UI_PROMPT_IS_JUST_PRESSED(handle)`, which is true for one manager update; poll
it once per tick. `prompt_hide` deletes a prompt this table made. A prompt belongs to the script VISE
was ticking in and goes away when that script ends; make it again if that happens.

## Groups and choice answers

A Luau group belongs to the script that called `vise.gameui.group`. Only that script
can poll or close it. A selection consumes the group. VISE also attempts to close
outstanding groups when initialization fails, a script unloads, or the host changes.
Discard cached IDs when `vise.gameui.generation()` changes.

The handbook's group path never made the title draw a menu: the three choices drew as three plain
prompts with no heading. This bridge implements that observed behavior:

- `group_show(heading, choices, count)` creates one prompt per choice, labelled `heading choice`.
- `group_poll(id)` polls each prompt; on a press it hides the group and returns the 1-based choice,
  otherwise 0. The group stays open until a press or `group_close(id)`.
- `group_close(id)` hides every prompt of the group.

Type 7 `choice` uses the same prompt-per-answer path for its `answers`; the band itself draws title
and line. The four rows at `+0x78` are not filled, because the handbook saw none of them draw even
with valid actions. `hud_poll(id)` reports the chosen answer.

If the prompt manager cannot be used (no verified commands, not on a script thread, or a fault), a
group or a type 7 notice with answers answers `NOT_SUPPORTED`/`UNAVAILABLE` instead of pretending.
