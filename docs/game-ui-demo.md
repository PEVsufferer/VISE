# GameUI demo

`scripts/examples/game_ui_demo.luau` is a capability-driven demo of the GameUI
framework. It tries every surface, logs `PASS`, `SKIP/FAIL` and the reason, and
never fakes a surface the build does not have.

Use it to show what works today and to prove each native bridge surface as it
lands.

## Install

Copy:

```
scripts\lib\game_ui.luau              -> <runner bin>\scripts\lib\
scripts\lib\game_ui_sprites.luau      -> <runner bin>\scripts\lib\   (sprite catalog, demo)
scripts\lib\game_ui_native.luau       -> <runner bin>\scripts\lib\   (optional native adapter)
scripts\lib\prompt_helpers.luau       -> <runner bin>\scripts\lib\   (VISE ships it)
scripts\lib\list_menu_helpers.luau    -> <runner bin>\scripts\lib\   (VISE ships it)
scripts\examples\game_ui_demo.luau    -> <runner bin>\scripts\
scripts\examples\game_ui_demo\        -> <runner bin>\scripts\examples\game_ui_demo\
```

The demo's image/sound actions use `examples/game_ui_demo/icon.png` and
`examples/game_ui_demo/click.wav` relative to the scripts folder. If you copy
the script somewhere else, copy that folder next to it and keep the paths.

## Open it

- With `menu_bridge` loaded, open the demo from the VISE menu:
  **F4 → Extensions & Custom Menus → GameUI Demo**. `F7` shows that hint.
- If the bridge is unavailable, `F7` opens the title's own list menu as a fallback.
- Loading the demo leaves the radio wheel, phone grid and pause menu unchanged.
  Use the individual actions to add a station, app or row.
- Every action writes `game_ui_demo: ...` lines to `vise.log`.
- The one-page demo registers under its own menu id, and the bridge now keeps
  pages registered by other scripts instead of replacing them.

## Actions

| Action | What it exercises | Works today |
| :--- | :--- | :--- |
| Log capabilities | `GameUI.capabilities` for every surface | yes |
| Run self-test | hint, prompt, blip, label, radio read, sound, image | Luau subset |
| Hint box | `VISE::_SHOW_HINT` | yes |
| List page / ask | the title's list menu + hint | yes |
| Prompt on player | interaction prompt + press callback | yes |
| Notice: tip / toast / banner / big / card / choice | HUD message types 4, 11, 0, 1, 12, 7 | native bridge |
| HUD message | HUD message manager toast | native bridge |
| Interaction group | two prompts at the player, Say hello and Leave | native bridge |
| Own page | the title's alert screen: heading, body, buttons, background | native bridge (pages) |
| Own movie | Scaleform movie page | not installed yet |
| Phone: app / reminder / message / post / wallpaper / picture | phone surfaces | native bridge |
| Pause row | a row in the pause menu | native bridge |
| Settings row | a section + toggle in Settings | native bridge |
| Radio: station | add a station and wheel tile | native bridge |
| Radio: read | current station hash / genre | yes |
| Minimap blip | `MAP::BLIP_ADD_FOR_COORDS` | yes |
| Map blips | one blip per sprite hash observed on live game blips (`game_ui_sprites.luau`, 101 entries) on the waypoint style in a 25 m grid, try `map.open()`, keep them 60 s | yes (open returns its reason) |
| Text label | `VISE::_SET_TEXT_LABEL` on `INTERACT_OPEN` | yes |
| Overlay image | `vise.ui.draw_image` for 5 s | with the image patch |
| Sound | `vise.audio.play` of the demo click | with the audio patch |
| Close everything | removes prompts, menu, blips, label and image | yes |

Native-only actions currently log `native ... not installed`. When the native
GameUI bridge is in the build, the same actions call it and log `PASS`; no demo
change is needed.

## Suggested demo sequence

1. Press **F7**, choose **Capabilities** — show the surface matrix in `vise.log`.
2. **Hint box** and **Prompt on player** — the title's own UI, no overlay.
3. **List page / ask** — pick rows, show the greyed row and cancel.
4. **Notice: tip / toast / banner / big / card / choice** — the HUD message
   family, once the native bridge is in.
5. **Interaction group**, **Pause row**, **Settings row**, **Phone: app**,
   **Radio: station** — the native integrations.
6. **Own page** — the alert screen with our heading, body, two buttons and a
   background; **Own movie** is not installed yet.
7. **Map blips** — adds one blip per sprite hash observed on live game blips
   (`scripts/lib/game_ui_sprites.luau`, 101 entries for 1.0.2.1) in a 25 m grid
   centered 3 km west of the player, on the waypoint style so the full map draws
   them, logs the count and the `map.open()` answer, and removes them after 60 s.
   The catalog comes from a runtime dump of the blip pool; the style alone often
   draws only the generic circle, while `SET_BLIP_SPRITE` supplies the icon.
   `map.open()` itself logs and returns its reason: there is no verified
   Map-screen native.
8. **Close everything**.

For a bug report, copy the `game_ui_demo:` lines from
`<runner bin>\vise.log`, plus the VISE build (`vise-bundle.json`) and whether
the native bridge is installed (`GameUI.capabilities`).

## Expected log

```
game_ui_demo: capability hint             luau
game_ui_demo: capability notice           false
game_ui_demo: capability phone            false
game_ui_demo: hint                PASS
game_ui_demo: prompt              PASS
game_ui_demo: notice tip          SKIP/FAIL - native notice types not installed
game_ui_demo: phone app           SKIP/FAIL - native phone not installed
```

After the native bridge lands, the `SKIP/FAIL` lines become `PASS` as each
surface is enabled. A surface that reports a fault is disabled until restart;
that is deliberate.

## Offline check

The demo loads on the offline Luau host with no errors; `F7` reports
`vise.native.available() == false` and the actions return their reasons. It does
not draw a custom window.

## See also

- [`docs/game-ui-framework.md`](game-ui-framework.md) — API and native provider contract.
- [`scripts/examples/game_ui_tour.luau`](../scripts/examples/game_ui_tour.luau) — the short tour.
