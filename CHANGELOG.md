# Changelog

All notable changes to **VISE** (Vice Script Engine) are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

---

## [Unreleased]

### Added
- **`VISE::_LOAD_OUTFIT_COLLECTION` (Dressing a Ped From an Outfit Collection):** Loads the look of an outfit collection (`"i32->b"`), so `MISC::_GET_APPEARANCE_OF_OUTFIT_COLLECTION`, `MISC::_HAS_OUTFIT_REQUEST_LOADED` and `INVENTORY::_APPLY_INVENTORY_ITEM_TO_PED` can put a collection's clothes on any ped from Luau: for example a copy of another ped's outfit made with `MISC::_COPY_PED_OUTFIT_TO_COLLECTION`. It calls the game function the game's own outfit loads end in, under the fault guard, and turns itself off after a fault until the game restarts (a core restart inside the same game keeps it off). The function is found by its code pattern in the profile's new `hooks.outfit_collections.locate` (`profiles/1.0.2.1.json`). Docs in `docs/luau-cookbook.md`; the `vise.offline.core.outfit_collections` CTest suite; the Luau validator knows the native.

### Fixed
- **Engine-Native Fast Run (`vise-menu.asi`, Issue #18 — credits `@ApolloVulpez` / `QuicksilverVI`):** Replaced coordinate micro-stepping with lazy, byte-verified GTA VI `1.0.2.1` physics integrator (`0x0023777B`), angular rotation undo (`0x04447440`), contact solver (`0x00399287`), collider speed-cap (`0x051EE9B0`), and anim-context timestep (`0x04EDEBB3`) hooks targeting only the local player ped's collider while grounded on foot, delivering smooth true `mult`x running speed with full native collision and clean byte/unwind restoration on shutdown.
- **Native Catalog `IS_THIS_MODEL_A_HELI` / `IS_THIS_MODEL_A_CAR` / `_IS_THIS_MODEL_A_JETSKI` Swap (Issue #80):** Fixed upstream shifted names verified against `CVehicleModelInfo + 0x1DC` disassembly (`0x53852E42645E00E9` -> `VEHICLE::IS_THIS_MODEL_A_CAR` `[+0x1DC]==0`, `0x6241EB3F464A92E9` -> `VEHICLE::IS_THIS_MODEL_A_HELI` `[+0x1DC]==5`, `0xB9874E62FB539C94` -> `VEHICLE::_IS_THIS_MODEL_A_JETSKI` `[+0x1DC] in 9..11 && ([+0x408]>>7)`) across `profiles/natives.1.0.2.1.json`, `sdk/include/vise_natives.hpp`, `sdk/luau/vise.d.luau`, `scripts/sync-vi-natives.py`, and `site/data/`.
- **Clean Runner Bundles Without Active Demo Spam (Issue #77):** Moved `hello.asi`/`hello.so` to `plugins/.disabled/` and `reminder.luau` to `scripts/examples/reminder.luau`, removed duplicate live `scripts/vise_trainer.luau`, and omitted `profiles/natives.example.json` from live runner bundles so fresh player installs no longer spam `vise.log` or load example entries.
- **Core Diagnostics for Low Tick Rate & Skipped Natives (`core_dll.cpp`, Issue #81):** Added `VISE_LOG_WARN` reporting with actual vs configured `tick_hz` when the 10-second script tick rate drops below half of `tick_hz`, and logged skipped native handler names/hashes/reasons during live native verification.

---

## [0.3.2] - 2026-12-09

### Added
- **Native GameUI Bridge & Luau `GameUI` Framework (`vise.gameui`, PR #69 — `@5TXdYWK`):**
  - Added versioned C ABI (`core/include/vise/game_ui.hpp`, `vise_gameui_api_v1`) and Luau `vise.gameui` bridge letting mods invoke GTA VI `1.0.2.1`'s own native UI surfaces directly: HUD notices (`tip`, `toast`, `banner`, `big`, `card`, `choice` / types `0, 1, 3, 4, 6, 7, 8, 11, 12`), prompts, interaction groups, alert pages, pause-menu rows, Settings section/rows, and radio stations (picture asset override remains safely gated off until run-verified).
  - Added the unified [`scripts/lib/game_ui.luau`](scripts/lib/game_ui.luau) + [`scripts/lib/game_ui_native.luau`](scripts/lib/game_ui_native.luau) facade (including `GameUI.map` categories, persistent POIs, and blips), F7 capability demo (`scripts/examples/game_ui_demo.luau`), F7 tour (`scripts/examples/game_ui_tour.luau`), documentation (`docs/game-ui-framework.md`, `docs/game-ui-native-bridge.md`, `docs/game-ui-demo.md`), and the `vise.offline.core.game_ui` CTest suite.
- **2,757 English Leonida POIs & 742 Verified NPC Scenarios (`vise-menu.asi`):**
  - Added **Teleport -> World POIs & Shops** featuring **2,757** deduplicated, bounds-verified English Leonida locations across 16 `/` searchable categories (extracted from live `1.0.2.1` `en-US` text labels alongside [`shyncf-source/gta6-runtime-hashes`](https://github.com/shyncf-source/gta6-runtime-hashes)).
  - Added **Self -> Scenarios & Emotes** featuring **742** live-registry-verified, JOAAT32-checked NPC scenarios across 10 `/` searchable categories, executed via C++-safe `TASK::TASK_START_SCENARIO_IN_PLACE_HASH` (`0xEDD6EAB0ADB4ABC9`).
- **Any-NPC Bodyguard Spawner (`vise-menu.asi`):** Added **Spawn Any NPC as Bodyguard** (`Quick Picks`, all 9 ped/wildlife categories, `/` search across **2,319** NPCs & animals, and custom `0xHash` input) powered by crash-free TLS `scarlett::submit_ped_create_task`.
- **`VISE::_ADD_TEXT_MESSAGE` — Phone Text Messages & New Conversations (PR #71 — `@keiranross`):** Delivers game phone text messages — both appending to existing threads and starting brand-new conversations shown immediately at the top of the Messages app and persisted in saves. Uses the script runtime's own heap-locked object/array creation with GC-safe rooting, atomic saved-slot + list commits, strict invariant checks (refusing shared phone lists, unsound bucket chains, or full tables with zero visible side effects), `hooks.text_messages.locate` patterns in `profiles/1.0.2.1.json`, `scripts/examples/text_message.luau`, `docs/luau-cookbook.md`, and the `vise.offline.core.text_messages` CTest suite.
- **`vise.ui.draw_image`, `vise.audio.play` & Custom `.ttf`/`.otf` Fonts (PR #59 — `@5TXdYWK`, plus font support):**
  - Added `vise.ui.draw_image(path, x, y, w, h, r, g, b, a)` for full-quality PNG/JPEG/BMP/GIF overlay rendering (WIC decode, D3D12 upload with in-flight lifetime safety, 128-slot SRV descriptor heap, scripts-folder sandboxed, WARP `vise.offline.dx12_imgui_overlay` & `vise.offline.luau_ui` tests).
  - Added `vise.audio.play(path)` for async `.wav` playback from the scripts folder via dynamically loaded `PlaySoundW` (UTF-8 path support, stops cleanly on script unload).
  - Added `vise.ui.load_font(path, size_px)`, `push_font`/`pop_font` (auto-popped on callback return or error), `measure_text`, and optional font handle in `draw_text` with GPU-idle DX12 atlas rebuild.
- **Luau Runtime & Scripting APIs (PR #54, PR #55, PR #56, PR #57, PR #58 — `@keiranross`):**
  - Added `vise.memory` checked game memory reads (`vise.memory.read`, guarded across Windows and Linux including `process_vm_readv` and raw `SYS_write`/`SYS_read` pipe probe fallback for ASan/sandboxes, PR #58).
  - Added `str` / `string` native call argument slots in `vise.native.call` so Luau scripts pass strings directly without manual buffers (PR #57).
  - Added `vise.input.pad_*` gamepad input polling for Luau scripts (PR #56).
  - Added `vise.on_unload` script cleanup handlers with post-unload event suppression (PR #54).
  - Improved oversized-script handling to report scripts exceeding the source limit while keeping the previously running version active (PR #55).
- **Linux Preload Milestone 8 (PR #43 — `@iWebbIO`):** Added `invoke_guarded` memory fallback, per-page `mprotect` restore, and live x86_64 hook tests for `adapters/linux_preload`.
- **Wave 10 & Wave 11 C++20 SDK Helpers, Flagship Showcase & VS Code Parity (PR #38, PR #40, PR #63, PR #64 — `@iWebbIO`):**
  - Added binary-verified `1.0.2.1` `<vise_game.hpp>` wrappers for `Script`, `PersChar`, `PropSet` (Wave 10, PR #40) and `AnimScene`, `Hud`, `PostFx` (Wave 11, PR #64).
  - Audited C++20 examples and added a flagship `v0.3.2` C++20 + Luau reference showcase (PR #63).
  - Achieved full `1.0.2.1` parity across the VS Code Modder Kit (`sdk/vscode/`), `sdk/luau/vise.d.luau`, and scaffolders (PR #38).
- **CI Quality Gates & Adversarial Fuzzing (PR #61, PR #62 — `@iWebbIO`):** Added the Linux GCC **ASan+UBSan** and **Clang `-Werror`** CI workflow (`.github/workflows/linux-sanitizers-clang.yml`) and a C++20 adversarial parser fuzz & property-testing suite (`tests/fuzz/`).
- **Developer Portal Redesign (PR #37 — `@keiranross`, PR #52 — `@iWebbIO`):** Quieter chrome, restored Vice Dusk palette, real hero record, playable Leonida map silhouette, and restored WCAG contrast & keyboard focus-visible states.

### Fixed
- **`vise.ini` `[luau]` Section Parsing (`core_config.cpp`, PR #69 — `@5TXdYWK`):** `parse_core_config` now accepts `[luau]` sections and skips Luau plugin limit keys (`max_scripts`, `max_source_bytes`, `max_storage_bytes`) instead of rejecting the file and falling back to defaults.
- **Bodyguard Spawn Crash & SWAT/Cop Loyalty / Anti-Flee (`vise-menu.asi`):** Replaced legacy `PED::_CREATE_PED_OUTFIT` (`scriptResourceId = 0` null deref at `larp-image+0x558f29b`) with TLS `scarlett::submit_ped_create_task`; fixed SWAT/cop bodyguards turning hostile on player crimes and ambient NPC bodyguards fleeing during carjackings via relationship-group reassignment (`SET_PED_RELATIONSHIP_GROUP_DEFAULT`), combat/flee attributes, and per-tick loyalty recovery.
- **Fast Run Real Speed Fix (`vise-menu.asi`):** Fixed the inverted boolean on `PLAYER::_SET_SCRIPTED_PLAYER_MOVE_SPEED_MULTIPLIER(mult, false)` and replaced mid-run velocity overwrites with a zero-feedback-loop per-tick root-motion step boost guarded by a chest-height `START_EXPENSIVE_SYNC_LOS_PROBE` wall raycast and uphill `GET_GROUND_Z_AND_NORMAL` clamp.
- **Protagonist Switch Pre-Swap Bring (`vise-menu.asi`):** Switching to a distant Jason/Lucia parked inside a safehouse now unlocks and brings them to your location *before* calling `CHANGE_PLAYER_TO_PED`, eliminating Starlet Motel flashes and safehouse lockups.
- **Live Wardrobe Cross-Category Equip (`vise-menu.asi`):** Switched live dressing to `1.0.2.1` MetaPed look-inventory dressing (`LookFillItem` `0x02772770`) with 2-phase conflicting-category cleanup so stale inventory pieces never overwrite newly equipped clothing and there is no brief naked flash frame.
- **Noclip & Freecam Ped Lockup (`vise-menu.asi`):** Unlocked `CPed` script collision (`kind=2`) and freeze (`kind=0`) tokens directly via `0x051CCAF0` + `LockTable::Remove` (`0x019D0A70`), preventing permanent movement lockups across script thread switches.
- **`vise-mnk.asi` Native-MnK Auto-Standby & On-Demand Raw Input:** Runners with native 1:1 PC mouse & keyboard (LarpCity, CNF-Larp, LARPSLOP) now start `vise-mnk.asi` in zero-overhead standby unless explicitly enabled in `vise-mnk.ini`, registering `WM_INPUT` Raw Input only while active.
- **Trainer, VFS, Core & Luau Hardening (PR #25, #39, #41, #44, #45, #46, #47, #48, #49, #51, #53, #60 — `@iWebbIO`):**
  - Fixed `CLOCK::PAUSE_CLOCK` null script handler crash (`#36` / PR #47), first-person native controller UAF/corruption & shutdown restore (PR #45), wardrobe PersChar despawn deadlock & orphan cleanup (PR #44), Carry drop race / NaN `dt` physics / model-pin leaks (PR #49), replaced morph ped deletion & story protagonist AI parking, and JSON float/int UB & control-character sanitization (PR #48, PR #60).
  - Hardened `vise-vfs.asi` `LooseFileDevice` bindings with snapshot `SlotGuard`, drain safety, atomic log callback, and deterministic tests (PR #25).
  - Fixed `core` `program_cache` staleness/fault poisoning and `rich_pin` teardown race (PR #46), hardened `ScriptTickScheduler` (PR #39), offline hosts & Luau config (PR #41), `text_labels`/`code_locator`/`near_hook`/`core_config` (PR #51), and Luau helpers + validator (PR #53).

---

## [0.3.1] - 2026-12-08

### Added
- **Profile Code Patterns (`locate`, PR #17 — `@keiranross`):** `hooks.script_context` and `hooks.hud_hint` can give a `locate` list of code patterns (`vise::core::locate_code`, new `core/include/vise/code_locator.hpp`) in place of fixed addresses, so the profile for the next game build can reuse the last build's patterns instead of re-deriving every address. Steps `scan` the game's executable code (hex + `??`, which must match exactly one place, optionally narrowed by `refs` to an earlier step), or start `from` an earlier step and follow a `rel32` displacement or an `offset`; any step can `expect` bytes there. Only executable sections are read, under the fault guard, before any hook is installed; a step that fails, or a function that lands outside executable game code, turns that feature off with a warning naming it. `profiles/1.0.2.1.json` now finds the script-context function and the hint box's code this way. New `vise.offline.core.code_locator` CTest, which lays the shipped patterns out in a fake image with decoys.
- **`VISE::_SHOW_HINT` (the Game's Own Hint Box, PR #16 — `@keiranross`):** A new VISE native that shows the game's HUD hint box (message type 7, title + body) with a mod's own UTF-8 text, built the way the game's `_PLAY_HUD_MESSAGE_07` handler builds it and posted under the same lock. Luau: `vise.native.call("VISE::_SHOW_HINT", "buf,buf,f32,u32,u32,u32,u32->i32", title, body, seconds, 0, 0, 0, 0)`; `seconds` is 0–60, where 0 keeps the box up until it is cleared. Returns the game's message id (for `HUD::_CLEAR_MESSAGE_REQUEST(7, id)`) or 0. Each text buffer must end with a NUL byte (the call gets no length); text with a control character, DEL included, is refused. The native is offered only when the profile's new `hooks.hud_hint` entry finds the game's code (a `locate` list of code patterns, see Profile Code Patterns above, or 11 addresses + 1–16 `code_checks` of 8–256 bytes that must match byte for byte) and its eight game functions lie in executable game code; `profiles/1.0.2.1.json` has it as patterns. A fault in the game's code turns the native off until restart. `scripts/validate-luau-scripts.py` now knows VISE's own natives, starting with this one: a call by name passes `--strict`, and a wrong signature or an unknown `VISE::` name is an error. New `vise.offline.core.hud_hint` CTest.
- **`VISE::_SET_INTERACTION_PROMPT_TEXT` (Interaction Prompts with Custom Text, PR #19 — `@keiranross`):** A new VISE native that gives one of the game's world interaction prompts (from `PLAYER::_REGISTER_STANDALONE_INTERACTION`, or a group option) a mod's own UTF-8 text, the way the game's `_SET_PLAYER_ACTION_PROMPT_LABEL_TEXT` does with localized text, under the same lock. Luau: `vise.native.call("VISE::_SET_INTERACTION_PROMPT_TEXT", "i32,buf->", id, text)`; the text buffer must end with a NUL byte (the call gets no length); text is at most 255 bytes with no control characters, DEL included. The game ignores an id that is not a live interaction. Offered only when the profile's new `hooks.interaction_text.locate` code patterns (native lock, lock, unlock, set-text function) are all found; `profiles/1.0.2.1.json` has them. A fault in the game's code turns the native off until restart. New `vise.offline.core.interaction_text` CTest. New shared module `scripts/lib/prompt_helpers.luau` (`Prompt.at(x, y, z, text)`, `Prompt.on(entity, text, ox, oy, oz)` for objects, vehicles and peds, `pressed`, `set_text`, `exists`, `remove`, `remove_all`; a prompt the game could not show or remove is reported), example `scripts/examples/interaction_prompt.luau`, and a Custom Interaction Prompts section in `docs/luau-cookbook.md`. `scripts/validate-luau-scripts.py` knows this native and its signature too.
- **`VISE::_SET_TEXT_LABEL` / `VISE::_CLEAR_TEXT_LABEL` (Game Text Labels with Custom Words, PR #34 — `@keiranross`):** Two new VISE natives that give any game text label (the joaat hash of its name) a mod's own UTF-8 words, everywhere the game shows it, and give it the game's words back. VISE looks the label up with the game's own lookup under the game's text lock and points the label's text entry at its own copy of the words; copies are never freed, so the game can never read freed memory, and the same words reuse one copy (64 KiB of words in all, 64 labels at once). About once a second, on the script thread, labels are pointed at their words again if the game reloaded its tables, and labels that are gone are dropped; every change looks the label up again first, so a table the game dropped is never written to. Clear gives the game's words back only if the label still shows the mod's. Luau: `vise.native.call("VISE::_SET_TEXT_LABEL", "u32,buf->b", label, words)` (true when the label exists and now shows the words) and `vise.native.call("VISE::_CLEAR_TEXT_LABEL", "u32->b", label)`; words are 1–255 bytes with no control characters, in a NUL-terminated buffer. Words stay until cleared or the game exits. Offered only when the profile's new `hooks.text_labels.locate` code patterns (text lock, lock, unlock, entry lookup, plain entry's get-words method) are all found; `profiles/1.0.2.1.json` has them. A fault in the game's code turns both natives off until restart. New `vise.offline.core.text_labels` CTest, example `scripts/examples/text_label.luau`, and a Game Text Labels section in `docs/luau-cookbook.md`.
- **The Game's List Menu (`scripts/lib/list_menu_helpers.luau`, PR #35 — `@keiranross`):** A new shared Luau module that shows the game's own vertical list menu (the kind a fridge or a cupboard opens: (A) on the highlighted row, dots on the others, BACK (B) at the bottom right) with a mod's own rows, and reports which row the player picked. `ListMenu.open(rows, options)` takes 1–12 rows, each a mod's own words or a game text label (its joaat hash) shown with the game's words, or `{ text = ..., enabled = false }` for a greyed row; options `highlight`, `stay_open` (a pick leaves the list open) and `x, y, z` (pin the list to a world position; the default is a plain list in mid-screen). `ListMenu.update()`, called every tick, returns `"picked"` or `"back"` and the row; the module closes the list on a pick (unless `stay_open`) and on B, since the game never does. `ListMenu.set_enabled(row, enabled)` greys a row of the open list or makes it white again (`HUD::_UPDATE_LIST_MENU_ITEM_STATE`); the game still moves the highlight onto a greyed row and lets A through, so A on one returns `"blocked"` and the row and leaves the list open. Plus `is_enabled`, `close`, `is_open` and `highlighted`. Rows of a mod's own words borrow one label each from `ListMenu.LABEL_POOL` (labels the game rarely shows) with `VISE::_SET_TEXT_LABEL` while the list is open and give them back when it closes, and words a script reload left there go back on the first update. No native reads the list's highlight, so the module follows the d-pad presses (the game wraps at both ends) and sets the highlight only when the buttons are quiet, never on the tick of a press (that moves it twice). Built on existing natives (`TASK::_TASK_CLEAR_LIST_MENU_ITEMS`, `HUD::_CREATE_LOCALIZED_TEXT`, `HUD::_INSERT_LIST_MENU_ITEM`, `HUD::_SET_ENTITY_LIST_MENU_HIGHLIGHT`, `HUD::_OPEN_LIST_MENU_AT_COORDS`, `HUD::_UPDATE_LIST_MENU_ITEM_STATE`, `HUD::_CLOSE_LIST_MENU`, `PAD::IS_CONTROL_JUST_PRESSED`). New `vise.offline.luau_ecosystem_list_menu_helpers` CTest (the module against mock natives: rows, lent labels, presses and wrapping, highlight timing, picks, B, greyed rows, refusals), example `scripts/examples/list_menu.luau`, and a The Game's List Menu section in `docs/luau-cookbook.md`.
- **Native Watch & `NearHook` (Reverse-Engineering Aid, PR #15 — `@keiranross`):** Added the optional `hooks.native_watch` profile list (`name`, `rva`, 8–64 `prologue` bytes, `move_len` 5–16; up to 64 natives). VISE checks each handler's prologue, hooks it with the new `vise::core::NearHook` (a relocated-prologue detour whose stub lies within ±2 GB of the target), and writes each call's argument slots, plus up to three levels of memory behind pointer arguments (with readable text), to `vise.log`: up to 24 calls per native, later ones only counted. A call whose argument slots and first 0x60 bytes behind the first argument repeat the call logged last is only counted, so a dump is not every call. The patch goes in with the process's other threads suspended (or not at all, if one can't be), and once a watch is live `vise_core` stays loaded until the game exits. Reads go through guarded copies of committed, readable pages; the call itself is unchanged. Off unless a profile lists natives; `profiles/1.0.2.1.json` lists none. New `vise.offline.core.near_hook` CTest.
- **Core Runtime & Linux Parity (PR #11, PR #23 — `@iWebbIO`):**
  - Exported `vise_core_bootstrap_utf8` in `core/include/vise/core_runtime.h` with Windows parity, Linux `VISE_ROOT_DIR` precedence docs, and the `vise.adapter.linux_core_boot` Linux `dlopen` CTest (PR #11).
  - Implemented the Linux cooperative `FiberScheduler` backend (`core/src/fiber_scheduler.cpp`) and enabled the full CTest suite on Linux (PR #23).
  - Added `ScriptTickScheduler` (`core/include/vise/script_tick_scheduler.hpp`) and `vise.core.reliability` CTest suite.
  - Added `VISE_XINPUT_NO_BOOTSTRAP` opt-out and the `vise.adapter.xinput_proxy` CTest suite for `adapters/xinput1_4/proxy.cpp`.
- **Trainer (`vise-menu.asi`) Major Feature Expansion:**
  - **Engine-Native `1.0.2.1` First-Person View** (with Scripted Eye Cam fallback, vehicle toggle, FOV 50–110°, head offsets, and Freecam mutual exclusion).
  - **Carry / Telekinesis Throw** (pick up nearest NPC or vehicle, float ahead of camera, safe `GET_GROUND_Z_AND_NORMAL` drop, directional launch `15–80 m/s`, strict player/vehicle/protagonist guards).
  - **Pool-Backed Clear Area** (`25m–200m` Clear Vehicles / NPCs / Everything + Keep Area Clear loop with mission-entity protection).
  - **Weapon Loadout Presets** (`Street Starter`, `Tactical SWAT`, `Heavy Firepower`, `Stealth Ops` + Save/Apply custom loadout).
  - **Minimap Blips** (Saved Bookmarks & Spawned Vehicles with zero-leak cleanup), **Nearby NPC Inspector & Quick Actions**, **22 Verified Quick-Pick Peds**, **Opt-In Quick Hotkeys (Default Off)**, and `PgUp/PgDn: Fast` footer hint on catalogs `> 24` rows.
  - **SDL3 Gamepad Fallback (PR #21 — `@hajrs`):** Added SDL3 gamepad input fallback in `vise-menu.asi` for DualSense, DualShock 4, and HID controllers when no XInput pad is connected — hardened to borrow already-open runner pads (`SDL_GetGamepadFromID`) under RAII `SDL_LockJoysticks` while skipping virtual joysticks (including `vise-mnk.asi`).
- **PC Mouse & Keyboard (`vise-mnk.asi`) & Runtime VFS (`vise-vfs.asi`):**
  - Added RMB `aim_sens_mult`, 2D radial `deadzone_comp`, low-FPS EMA smoothing, opt-in scroll-wheel D-Pad pulse, live backend status row, and auto-saving `plugins/vise-mnk.ini`.
  - Added live Layer 1 + Layer 2 VFS status rows inside VISE Menu and stream-exclusion / `RSC8` safety tests.
- **C++20 SDK, Launcher Contract, CLI & Docs:**
  - Added binary-verified `1.0.2.1` `Map`, `Entity`, `World`, and Wave 9 `LAW` / `PATH` / `INTERIOR` (PR #24 — `@iWebbIO`) helpers in `sdk/include/vise_game.hpp` + expanded `vise.offline.sdk_game_helpers` CTests.
  - Indexed Wave 7 `zones-pathfind-scripts-1.0.2.1.json` in `scripts/build-docs-site.py` & the Developer Portal (PR #29 — `@iWebbIO`), added WCAG keyboard tablist/modal accessibility (PR #27 — `@iWebbIO`), and enforced `build-docs-site.py --check` in PR CI (PR #26 — `@iWebbIO`).
  - Added machine-readable `vise-bundle.json` (`vise.bundle_manifest.v1`) to Windows and Linux release bundles (asserted in CI and tracked/cleaned by `Install-VISE.cmd`).
  - Added/upgraded `vise-manage.py` `doctor` (including `plugins/vise-mnk.ini` & `plugins/vise-menu-settings.json` health validation, legacy starter demo checks, `hooks.script_context` profile freshness, and `vise.log` tail health), `mods`, `toggle`, and `mnk` subcommands (`--json` + automatic `bin/` redirect, 28 unit tests).
  - Added `scripts/examples/photo_mode_director.luau`, `docs/sdk-quickstart.md`, `docs/luau-cookbook.md` (including a Luau `buf`/`buffer` native-argument recipe), `docs/launcher-integration.md`, `docs/mnk-controls.md`, `docs/vfs-modding-guide.md`, `docs/releases/v0.3.1.md`, and `readme-doc-links` integrity check (`6/6`).
- **Luau `buf` Native Arguments (PR #14 — `@keiranross`):** `vise.native.call` and `interface_call` signatures accept `buf`/`buffer` arguments (one slot: the address of a non-empty Luau `buffer`'s bytes, valid for the call) for natives that read game strings, structs, or out-arrays through a pointer; `buf` returns, empty buffers, and non-buffer values are rejected before the native runs. The Luau sandbox now opens the `buffer` library, and `validate-luau-scripts.py` + `sdk/luau/vise.d.luau` support the new token.

### Fixed
- **Title-Thread TLS Check No Longer Faults (PR #20 — `@keiranross`):** `has_valid_title_thread_tls()` previously read `tls[0] + 0x1454` and relied on the fault guard on unmapped threads, triggering thousands of first-chance exceptions on some loads. `read_title_tls_thunk` now checks the address with `VirtualQuery` (`is_readable_addr()`) first and caches validated per-thread slot-0 blocks.
- **Plugin Hardening & Portable Tests (PR #28, PR #30, PR #31, PR #32 — `@iWebbIO`):**
  - Hardened `vise-menu.asi` idle shutdown restores + added Linux-runnable `vise_menu_portable_tests` CTest (PR #28), and hardened atomic favorites persistence, string-safe JSON parsing, serialized profile I/O, and live longarm carry limit sync (PR #32).
  - Hardened `vise-mnk.asi` INI parsing, numeric bounds, bridge re-attach, and path handling (PR #30).
  - Hardened `vise-vfs.asi` path traversal, canonical root containment, UTF-8/BOM config parsing, and hook/stream teardown (PR #31).
- **Noclip Lockup & Roof-Collision Exit Crash:** Eliminated per-script-thread Swiss-table freeze lockups (on-foot Noclip no longer spams `FREEZE_ENTITY_POSITION(ped, true)`; `SET_ENTITY_COLLISION` locks once and unlocks on the owning `SCRIPT::GET_ID_OF_THIS_THREAD` thread ID), replaced `SET_ENTITY_COMPLETELY_DISABLE_COL` with `SET_ENTITY_COLLISION`, added pre-exit `GET_GROUND_Z_AND_NORMAL` roof lift, 4-second landing invincibility grace, Noclip <-> Freecam mutual exclusion, and death-safety cleanup.
- **Zero-Stutter Core Script Probe, Pinned Rich-Thread Fast-Path & VFS Standby (Issue #22 — `@hajrs`):** Eliminated per-call `VirtualQuery` storms in `core_dll.cpp` (`probe_script_thread_thunk`) with an 8-slot readable-region cache, cached `(vtbl, GetProgram)` verification, and one-shot `script_hash` read; added `RichThreadPin` in `core/include/vise/script_tick_scheduler.hpp` + `core_dll.cpp` so once a full `ped+obj+veh` thread is pinned, non-pinned script threads bypass probing via a single O(1) pointer compare with automatic unpin/fallback on thread exit or context block (4 new `rich_pin_*` tests in `vise.core.reliability`); added a lock-free `has_active_overrides()` fast-path in `vise-vfs.asi` and kept `fiDevice::GetDevice` / `RegisterStreamingFile` unpatched in standby when `0` mods are present (zero cross-thread I/O overhead).
- **Low-FPS Rich-Script Deferral & `veh_task` Token Selection:** Anchored `script_tick_detour` deferral at `first_deferred_at`, expanded `program_cache` (`64 -> 256`) and fallback deferral (`256` calls / `80 ms`), and included `veh_task` (`kVehicleTaskTypeHash`) in `ScriptTickScheduler` so 5–20 FPS sessions catch full `ped+obj+veh` gameplay scripts for async entity & item tasks.
- **Visible Morphed Peds & Predator Handover Safety:** Fixed invisible morphed peds by clearing `vis_comp+0x28` hidden bit `0x02` via `set_entity_visibility_safe`, immobilized spawned predator peds during handover, and deleted orphaned peds on timeout.
- **Lucia Wardrobe, Strip-Slot & `no_task_token` Retry:** Fixed Lucia wardrobe container selection (`PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX` -> `_GET_PERSCHAR_INFO_HASH`) and stale cache across protagonist switches, cleared conflicting full-body outfits & story preset overrides, wired Strip-Slot (including **Full Outfit / Jumpsuit**) to 1.0.2.1 MetaPed category live-collection stripping with cached catalog lookup, direct `0x027993D0` outfit-request commit (`HAS_OUTFIT_REQUEST_LOADED` -> `APPLY_OUTFIT_REQUEST_TO_PED` -> `RELEASE_OUTFIT_COLLECTION`), prop knock-off, and NPC morph guards without false-positive toasts, and added 90-tick transient `no_task_token` retries for wardrobe item grants.
- **Vehicle Cannon Crash Guard & Movement Work-in-Progress (Issue #18):** Fixed Vehicle Cannon crashing `DOES_ENTITY_EXIST` on unsettled pool GUIDs (`0x03C07510`) and improved spawn positioning ahead of the ped, and wired `PLAYER::_SET_SCRIPTED_PLAYER_MOVE_SPEED_MULTIPLIER` + `CPed` move-component rate writes for Faster Run Speed (note: Vehicle Cannon physics, Faster Run Speed, and Super Jump remain under active tuning for `v0.3.2`).
- **Object Spawner Hang/Crash Fix:** Hardened `is_readable_region()` with read-protection and canonical user-mode bounds, added a per-call region cache, `CBaseModelInfo*` dedup, bulk chunk reads, and a shared 4 ms QPC cap across Pass 1 + Pass 2 in `enumerate_human_scale_props()`, added an in-flight scan guard, and removed auto-scanning on Main Menu -> Object Spawner open.
- **Startup Profile Schema Warnings:** Skipped `schema.json` / `*.schema.json` / `$schema` documents cleanly on both Windows and Linux.
- **Instant Protagonist Restore:** Fixed story protagonist catalog re-select timeout by restoring the preserved protagonist immediately, and completed a full `shutdown_restore()` cleanup audit.
- **Developer Portal & Tooling:** Repaired all 6 Wave-4..6 World & Systems explorer tabs in `site/app.js`, fixed PowerShell 5.1 compatibility in `scripts/smoke-offline-luau-starter.ps1`, and fixed `Install-VISE.cmd` under `pwsh` 7 (`PSModulePath` isolation + pure `.NET` SHA256 + CRLF).
- **Script-Context Guard for Live Ticks (PR #13, PR #17 — `@keiranross`):** Added the optional `hooks.script_context` profile entry (`rva` + 8–64 prologue bytes, checked before first use, or a `locate` list of code patterns). With it, a due tick waits for a game script that has a resource container, so natives that dereference it (e.g. `ITEMSETS::CREATE_ITEMSET`) no longer fault on null and freeze the game. `profiles/1.0.2.1.json` finds it with a code pattern (at `0x00A54D90` in 1.0.2.1).
- **Luau Per-Script Memory Quota (PR #33 — `@keiranross`):** Raised the Luau per-script VM memory quota from 1 MiB to 8 MiB of allocator pages so scripts using multiple Luau size classes (~1.4 MiB page footprint) do not hit false "Luau VM memory budget exceeded" errors while still bounding runaway scripts. New `vise.offline.luau_memory` CTest.

---

## [0.3.0] - 2026-12-06

### Added
- **Loose-File VFS & Streaming Override Loader (`plugins/vise-vfs.asi`):**
  - **Layer 1 (`mods/<mount>/<path>`):** Runtime loose-file Virtual Filesystem redirection for GTA VI `1.0.2.1` (`rage::fiDevice::GetDevice` RVA `0x00968480` + 81-slot `fiDeviceLocal` vtable wrapper) allowing modders to drop loose overrides into `mods/<mount>/<path>` (e.g., `mods/common/data/handling.meta`, `mods/platform/...`, `mods/g/...`) with zero static `.rpf` patching.
  - **Layer 2 (`mods/stream/`):** Single-file RAGE9 streaming overrides and brand-new add-on asset registration (`.zft`, `.zdr`, `.ztd`, `.zcd`, `.zdd`, `.zbn`, `.zmap`, `.ztyp`, `.zmt`, etc., recursive subfolders) via `RawStreamer::sm_Instance` (`0x07BC7FC0`, collection `0`) and `strPackfileManager::RegisterStreamingFile` (`0x0258E220`) — zero `.rpf` copying, with safe `IsLoaded` (`0x04E51F40`) checks on late replacements to prevent `0x0258E3B2` crashes.
  - Thread-safe `O(1)` mount & stream indexes with traversal/symlink protection, optional `vise-vfs.ini` config (`enable_stream_overrides`, `stream_dir`), hot-rescan, live `vise-menu` **Extensions & Custom Menus** toggles & stats, runner bundle `mods/stream/README.txt`, binary RE reference (`docs/re-deep/rage9-fidevice-vfs-1.0.2.1.md`), cross-platform unit tests (`vise.offline.vfs_unit`), and offline smoke test (`vise.offline.vfs_plugin_smoke`).
- **Trainer (`vise-menu.asi`) Object Spawner, Model Changer, Wardrobe, Fun Guns & Persistence:**
  - **Object Spawner:** Top-level submenu with interactive custom Name/`0xHash` text input (`RowKind::TextInput`), searchable Verified Props Catalog, live `CModelInfo` world prop discovery (`(info+0x52 & 2) != 0`), Spawn Options (Place On Ground, Spawn Frozen, Dynamic Physics), and full **Object Inspector** (Bring To Me, Teleport To Object, Place On Ground, Freeze, Collision, Visible, Nudge X/Y/Z `+/-0.5m`, Rotate Yaw/Pitch `+/-15 deg`, radian Attach/Detach, Delete, and Delete All) for up to 64 tracked props.
  - **Manual Ped Model Changer (Become ANY NPC):** Become Nearest NPC (1-click), Nearby NPCs scanner (`g_RawPedPool`) with distance & Become/Copy Outfit actions, Verified Ped & Wildlife models (`Jason`, `Lucia`, protagonist archetypes, `Alligator`, `Tiger Shark`), live `CModelInfo` ped discovery (`MI_TYPE_PED == 6`), custom Name/`0xHash` morph input, and 1-click Jason/Lucia recovery via verified `_CREATE_PED_OUTFIT` + `_CHANGE_PLAYER_TO_PED` (avoiding dead `SET_PLAYER_MODEL`).
  - **Character Customizer & Wardrobe:** Copy Outfit from Nearest/Nearby NPC, live `COutfitManager` Outfit Presets & Clothing Items/Kits catalog (searchable, equip/remove, custom hash inputs), Strip/Remove by Slot Tag (9 verified JOAAT32 tags), Outfit Snapshots & Default Protagonist Reset, and full Grooming controls (Dirt, Wetness, Hair Wetness, Sweat sliders `0..100%`, Clean All, Facial Mood cycler, Knock Off Hat/Props, Reset Props Visibility).
  - **Fun Guns & Core Toggle Persistence:** Added **Delete Gun**, **Vehicle Cannon** (with 6-vehicle ammo selector), and **Launch / Gravity Gun** alongside Teleport/Explosion/Airstrike Guns in Weapons; added backward-compatible persistence for core gameplay toggles (`godmode`, `never_wanted`, `infinite_ammo`, `vehicle_godmode`, `seatbelt`) in `vise-menu-settings.json`.
  - **1-Click Windows Installer (`scripts/Install-VISE.cmd`):** Hybrid batch/PowerShell installer & uninstaller packaged at the root of the Windows Runner Bundle ZIP with runner auto-detection, game-folder protection, `vise.ini` preservation, and Fluxer community links.
  - **Deep RE Reference (`docs/re-deep/wardrobe-ped-models-1.0.2.1.md`):** Binary-verified 36-native ABI reference covering `OBJECT::`, `PED::`, `MISC::` outfit collections, `COutfitManager` catalogs, `g_RawPedPool`, and `CModelInfo` object/ped flags.
- **Trainer (`vise-menu.asi`) Gameplay, Photo Mode & Extensibility:**
  - `PluginMenuRegistry` and append-only C11 extension vtable (`vise_menu_ext_v1`, exported via `vise_menu_get_ext_v1()`) plus Luau JSON bridge (`%LOCALAPPDATA%\VISE\custom_menu.json` -> `custom_menu_cmd.json`) powering the **"Extensions & Custom Menus"** submenu.
  - Curated Weapon Loadout Kits, One-Click Atmosphere Presets, 8-point Telemetry HUD Compass, and Menu Opacity presets.
  - UI scale presets and overlay DPI / Wine hardening.
  - Freecam / Photo Mode, Vehicle Recent Spawns & Favorites, Player Quick-Reset, and Slow-Mo time-scale presets.
  - Catalog Search, GTA VI `1.0.2.1` vehicle paints & cosmetics, weapon loadouts, and pre-swap teleport safety.
  - Zones & Pathfind utilities, Vehicle Quick-Actions (Pit Stop), Bodyguards & Companions, and In-Game Luau Script Manager polish.
- **Sandboxed Luau Runtime, Module Loader & Showcase Mods:**
  - Sandboxed `require()` loader resolving modules strictly inside `<scripts_dir>/lib/<module>.luau` (rejecting path traversal, reserved names, and symlinks), shipped with `scripts/lib/math_helpers.luau`, `scripts/lib/vise_helpers.luau`, `scripts/lib/menu_bridge.luau`, and `scripts/lib/vehicle_helpers.luau`.
  - Native Luau menu bridge API (`vise.menu.sync` / `vise.menu.poll_cmd`) for zero-boilerplate custom submenus in `vise-menu`.
  - Configurable `vise.ini` Luau limits (`max_scripts`, `max_source_bytes`, `max_storage_bytes`) with safe clamping.
  - Zero-X11 Linux `evdev` input backend for `vise.input`.
  - Full-catalog **6,829-native** `sdk/luau/vise.d.luau` definitions across all 58 namespaces, stub auditor (`scripts/sync-luau-stubs.py` + `scripts/test-luau-stubs.py`), and expanded VS Code Modder Kit (`sdk/vscode/tasks.json`, `sdk/vscode/vise.ini.schema.json`, `vise-manage.py new-mod --with-vscode`, plus 3 new VS Code snippets bringing the kit to 16 total).
  - New showcase Luau scripts: `scripts/examples/vehicle_telemetry.luau`, `scripts/examples/speed_trap.luau`, `scripts/examples/quick_bookmarks.luau`, `scripts/examples/vehicle_cruise_control.luau`, and `scripts/examples/auto_pitstop_hud.luau`.
- **C++20 SDK, CLI & Multi-Build Profile Diff Pipeline:**
  - Standalone C++20 `vise_menu_ext_v1` sample plugin (`sdk/examples/custom_menu_plugin.cpp`) demonstrating pure C11 ABI 1.1 runtime attachment into `vise-menu` with headless graceful degradation.
  - Multi-build profile diff CLI (`scripts/profile-diff.py`, `scripts/test-profile-diff.py`, and `vise-manage.py diff`) comparing `vise.profile.v1` and `vise.native_map.v1` profiles for added/removed/renamed/rehashed/RVA-shifted natives, hook/pattern shifts, and ABI breakage warnings (`--markdown-out`, `--json-out`, `--fail-on-breaking`).
  - Enhanced `vise-manage.py doctor` with `scripts/lib/` verification and `vise.ini` limit clamping checks.
  - New C++20 `<vise_game.hpp>` helpers for `Pathfind`, `Zones`, and `Freecam`.
- **Binary Reverse Engineering (Passes 2 & 3), Developer Portal & Upstream PR Packager:**
  - Pass 2 binary-proven unnamed native discovery across 36 secondary namespaces (`scripts/discover-unnamed-natives-pass2.py`).
  - Pass 3 unnamed native discovery adding 189 newly discovered natives, plus a 648-native `v0.3` promotion triage bundle (`scripts/discover-unnamed-natives-pass3.py`, `scripts/promote-discovered-natives.py`).
  - Phased `ragetools/vi-natives` PR packager (`scripts/generate-ragetools-prs.py` + `scripts/test-generate-ragetools-prs.py`).
  - Developer Portal (`site/`) integration for Pass 2 & Pass 3 discoveries with a Pass 3 filter pill (648 total binary-proven unnamed natives), 1-click Copy Luau/C++/Hash snippets, `/` keyboard search navigation, severity/hazard filters, ECS cross-references, and UI polish.
- **Runtime Hardening, ABI Regression Tests, CI Integrity & Roadmap:**
  - Expanded `native_abi_regression_tests.cpp` (+784 lines covering 16B–80B AVX2 returns, 16B handles, packed Vec2, u64 hashes, and 32-arg boundaries).
  - Windows/Linux runtime hardening (W^X protection and runtime edge cases) with a dedicated runtime stress CTest suite.
  - Repository integrity checker (`scripts/check-repo-integrity.py` + `scripts/test-repo-integrity.py`) wired into CI (`offline-smoke.yml`) verifying native maps, `docs/re-deep/*.json`, `ragetools-pr-patches.json`, Luau input key parity, and the 64 KiB watcher source cap.
  - Added `ROADMAP.md` and GitHub native RE triage issue template.
- **Release Packaging & Modder Documentation:**
  - Updated Windows (`scripts/package-runner-bundle.ps1`) and Linux (`scripts/package-linux-bundle.sh`) runner bundle packagers to include all `scripts/lib/*.luau` (including `math_helpers.luau`), all `scripts/examples/*.luau`, `sdk/vscode/*`, and `sdk/luau/vise.d.luau`.
  - Added 5-minute Modder Quickstart Guide (`docs/modder-quickstart.md`) and this `CHANGELOG.md`.

### Fixed
- **Trainer (`vise-menu.asi`) Input Suppression (Issue #10):** Suppressed game keyboard (`WM_KEYDOWN`/`WM_CHAR` + Raw Input) and XInput D-Pad/A/B/X inputs while `vise-menu` is open so menu navigation no longer leaks into gameplay.
- Removed unsafe same-tick post-swap teleport in `vise-menu` that caused protagonist switch crashes.
- Prevented D3D11 overlay fallback self-quit, restored full ped flags on reset/unload, and hardened Luau float and storage edge cases.

---

## [0.2.1] - 2026-12-06

### Added
- Plain-English 30-second install, controls, and mod guide at the top of `README.md`.
- Static Luau validator enforcement for runtime ABI tokens, call arity, UI-thread safety, and key/size limits (`scripts/validate-luau-scripts.py`).

### Fixed
- **Trainer (`vise-menu.asi`):**
  - Fixed Story Mode police/everyone ignore, full `1.0.2.1` Seatbelt flags, and dual-path Explosive/Fire Ammo (credit: `joeplenty/menyoo-dx12`).
  - Switched Super Jump to `CPlayerInfo+0x14`, invisibility to `SET_ENTITY_ALPHA`, and Fast Run to sprint-assisted movement (credit: `joeplenty/menyoo-dx12`).
  - Kept protagonist at current world coordinates on `Jason <-> Lucia` swap instead of warping into a locked safehouse.
  - Fixed cross-thread mouse click-through, added lazy-init D3D11 overlay startup, and added HWND fallback for Wine/DXVK.
- **Core & Linux Runtime (`core/`, `adapters/linux_preload/`):**
  - Published inline-hook trampoline atomically before patching the target function and hardened the Linux script bridge.
- **Luau Runtime & Example Scripts (`plugins/luau/`, `scripts/examples/`):**
  - Rejected `NaN`/`Inf` native float arguments, isolated UI window color pops, and hardened `DirectoryWatch`.
  - Fixed `1.0.2.1` `eExplosionTag` defaults, strobe/hazard conflicts, `SET_WEATHER_TYPE` flags, and `restore_all` hooks across example scripts.
- **CLI, Examples & Portal (`scripts/vise-manage.py`, `examples/`, `site/`):**
  - Closed case-insensitive `vise.ini` install bypass, exposed all `lookup` kinds, and unified `--json` error handling in `vise-manage.py`.
  - Fixed `examples/cpp-telemetry-hud` GCC build, 3-cell `GET_ENTITY_VELOCITY` ABI, plugin init races, and godmode shutdown restore.
  - Repaired `#native=0x...` permalinks, hex-substring search ranking, and hash/sort state leaks in the Developer Portal.

---

## [0.2.0] - 2026-12-05

Full release notes: [`docs/releases/v0.2.0.md`](docs/releases/v0.2.0.md).

### Added
- **Live First-Party Trainer (`vise-menu.asi`):**
  - Clean-room MIT trainer built against VISE C ABI 1.1 with click-through `ImDrawList` D3D11 overlay, 5 themes, toast notifications, and 60-second crash-guard persistence.
  - 6-star wanted (`0..6`), 6-zone body armour, verified `1.0.2.1` `ePedScriptConfigFlags`, Wallet/Bank/Stash cash, and safe Path A `Jason <-> Lucia` protagonist switcher.
  - 329 binary-verified vehicles across 25 classes, normalized `[0..1]` engine/body/petrol health and dirt, Infinite Nitrous/Fuel, `1.0.2.1` Mod Shop, 106 weapons, Longarm Carry Limit (`2..50`), outgoing One-Hit Kill, and 59 dual-hash-verified `eExplosionTag` entries.
  - 27 verified Leonida landmarks, Beaufort Ocean Waves (`-1..12`), Flood Leonida global water height offset, radio/AnimPostFX controls, live engine RPM, hazard/light-group controls, `CPlateData` presets, Xbox XInput gamepad navigation, Live Telemetry HUD, and In-Game Luau Script Manager.
- **100.0% Native Audit, Deep Binary RE & ECS Reference (`1.0.2.1`):**
  - Synchronized `profiles/natives.1.0.2.1.json` (6,829 / 6,829 natives across 58 namespaces) with `ragetools/vi-natives`.
  - 1,051 deduplicated ABI discrepancy patches (`docs/ragetools-diff-report.md`, `docs/ragetools-pr-patches.json`), 349 newly discovered unnamed natives (Pass 1), and full Scarlett ECS reference (494 fixed-domain + 357 polymorphic accessors).
  - Deep binary-verified references in `docs/re-deep/` covering assets, player swap/mods, explosions/radio/weapons, interiors/props/timecycles, law/peds/world, cam/hud/streaming, vehicle physics/controls, inventory/weapons/combat, weather/time/water, ped flags/anims/tasks, zones/pathfinding/scrThread, and paints/plates/population.
- **Expanded Luau `0.748` Runtime & Modder Tooling:**
  - `vise.events`, `vise.storage`, `vise.input`, `vise.stats()`, `vise.version()`, `vise.platform()`, 18 strict-validated `.luau` scripts, static Luau validator (`scripts/validate-luau-scripts.py`), and initial VS Code Modder Kit.
  - Header-only C++20 SDK (`sdk/include/vise_game.hpp`) covering 17+ game subsystems, `<vise_natives.hpp>` (6,829 constants), standalone examples (`cpp-native-mod`, `cpp-telemetry-hud`), and 1-command mod scaffolders (`create-vise-mod.ps1`/`.sh`).
- **Cross-Platform Runtime, CLI & Developer Portal:**
  - Windows SEH and Linux POSIX (`SIGSEGV`/`SIGBUS`/`SIGILL`/`SIGFPE`) plugin fault isolation (`core/src/fault_guard.cpp`).
  - Native Linux `LD_PRELOAD` core (`libvise_core.so`) and Luau plugin (`libvise-luau.so`) with `package-linux-bundle.sh`.
  - Zero-dependency `vise-manage` CLI (`install`, `doctor`, `plugins`, `scripts`, `new-mod`, `lookup`, `validate`) and searchable GitHub Pages Developer Portal (`site/`).

---

## [0.1.0] - 2026-12-04

### Added
- Initial VISE scaffold: public C11/C++20 SDK ABI (`sdk/include/vise.h`, `sdk/include/vise.hpp`), build profile schema (`profiles/`), and architecture documentation.
- Standalone offline core, pattern scanner, profile PE matcher, multi-plugin directory loader, and offline plugin ABI smoke hosts (`vise-offline-demo.exe`, `vise-sdk-host.exe`) with C11 and C++20 plugin fixtures.
- First-party bounded offline Luau plugin (`vise-luau.asi`, static `KERNEL32.dll`-only Windows runtime) featuring a `WAIT(ms)` scheduler, debounced directory hot reload, last-good VM/timer preservation, and editable starter scripts.
- Relocatable CMake SDK package (`VISEConfig.cmake`), external SDK consumer examples, Windows CPack offline Luau ZIP packaging (`verify-offline-luau-package.ps1`, `smoke-offline-*.ps1`), and Windows CI workflows.
