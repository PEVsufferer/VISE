# VISE 5-Minute Modder Quickstart

Go from zero to a validated, IDE-assisted GTA VI (`1.0.2.1`) mod mounted inside `vise-menu` in five minutes.

For the full C++20 / C11 / Luau API reference and `1.0.2.1` ABI gotchas, see [docs/modding-guide.md](modding-guide.md).

---

## 1. Scaffold a Mod with the VS Code Modder Kit

Use `vise-manage.py new-mod` with `--with-vscode` to generate a ready-to-run mod project and drop the VISE VS Code Modder Kit (`tasks.json`, `vise.ini.schema.json`, `settings.json`, and Luau/C++ snippets) into `.vscode/`:

```bash
# Luau script mod
python scripts/vise-manage.py new-mod MyFirstMod --template luau --out ./my-first-mod --with-vscode

# Native C++20 (.asi / .so) mod
python scripts/vise-manage.py new-mod MyNativeMod --template cpp --out ./my-native-mod --with-vscode
```

What `--with-vscode` sets up automatically in `.vscode/`:
- `settings.json` — wires `luau-lsp` to `sdk/luau/vise.d.luau` (all **6,829** `1.0.2.1` natives across 58 namespaces).
- `tasks.json` — adds **VISE: Validate Luau Scripts** (default test task), **VISE: Run Offline Luau Demo**, and **VISE: Doctor Check**.
- `vise.ini.schema.json` — JSON Schema for `vise.ini` keys and bounds.
- `vise-luau.code-snippets` & `vise-cpp.code-snippets` — one-keystroke boilerplates.

---

## 2. Reuse Shared Modules via `require()`

VISE's Luau runtime includes a sandboxed `require()` loader that resolves modules strictly inside `<scripts_dir>/lib/<module>.luau` (blocking `..`, absolute paths, reserved device names, and symlinks; max module nesting depth 4, max require depth 16).

Six shared modules ship under `scripts/lib/`:
- `scripts/lib/math_helpers.luau` — pure-Luau math and 3D vector helpers (`clamp`, `lerp`, `inv_lerp`, `remap`, `smoothstep`, `deg_to_rad`, `rad_to_deg`, `round`, `vec3_dist`, `vec3_dist_sq`, `vec3_lerp`, `vec3_dot`, `vec3_len`, `vec3_normalize`), safe in init, tick, and UI callbacks.
- `scripts/lib/vise_helpers.luau` — shared GTA VI `1.0.2.1` gameplay helpers.
- `scripts/lib/vehicle_helpers.luau` — vehicle telemetry & control helpers (`current_vehicle`, `get_speed_kmh`/`mph`, `set_forward_speed`, `apply_boost`, `get_health`, `repair`, `clean`, `flip_upright`, plus render-thread-safe `format_speed`, `heading_cardinal`, and `format_telemetry`).
- `scripts/lib/menu_bridge.luau` — high-level builder & command dispatcher over `vise.menu.sync` / `vise.menu.poll_cmd` (`MenuBridge.new()`, `add_menu`, `add_toggle`, `add_action`, `sync`, `poll`, and `bind_key`).
- `scripts/lib/prompt_helpers.luau` — the game's own interaction prompts with custom words, at a world position (`Prompt.at`) or on an entity with an optional offset (`Prompt.on`), plus `pressed`, `set_text`, `exists`, `remove`, `remove_all` (see the [cookbook](luau-cookbook.md#5-custom-interaction-prompts)).
- `scripts/lib/list_menu_helpers.luau` — the game's own vertical list menu with your own rows (`ListMenu.open`), and the row the player picked (`ListMenu.update`, called every tick), greyed rows (`set_enabled`, `is_enabled`), plus `close`, `is_open`, `highlighted` (see the [cookbook](luau-cookbook.md#7-the-games-list-menu)).

```luau
-- scripts/my_speed_check.luau
local Math    = require("math_helpers")
local Vehicle = require("vehicle_helpers")

local anchor_x, anchor_y, anchor_z = 0.0, 0.0, 10.0

vise.on_tick(function(_dt)
    local veh = Vehicle.current_vehicle()
    if veh then
        local ok, mps = Vehicle.get_speed_mps(veh)
        local _, rad  = Vehicle.get_heading_rad(veh)
        if ok then
            local hud = Vehicle.format_telemetry(mps, rad, false)
            local dist = Math.vec3_dist(anchor_x, anchor_y, anchor_z, 12.5, -4.0, 10.0)
            local pct  = Math.clamp(Math.inv_lerp(0.0, 100.0, dist), 0.0, 1.0)
            -- Use hud / pct in your overlay or logic
        end
    end
end)
```

See [`scripts/examples/speed_trap.luau`](../scripts/examples/speed_trap.luau), [`scripts/examples/quick_bookmarks.luau`](../scripts/examples/quick_bookmarks.luau), [`scripts/examples/vehicle_cruise_control.luau`](../scripts/examples/vehicle_cruise_control.luau), and [`scripts/examples/auto_pitstop_hud.luau`](../scripts/examples/auto_pitstop_hud.luau) for complete showcase scripts.

---

## 3. Configure `vise.ini` Luau Limits

By default, `vise-luau` caps watched scripts to keep memory bounded. You can raise or tighten these limits in `vise.ini` (under `[vise]` or `[luau]`, located at `<scripts_dir>/../vise.ini` or `<scripts_dir>/vise.ini`):

```ini
[vise]
tick_hz = 60
log_level = info
enable_luau_watch = true

# Configurable Luau runtime limits (clamped safely on load)
max_scripts = 16
max_source_bytes = 524288
max_storage_bytes = 131072
```

| Key | Default | Allowed Range (Clamped) | Purpose |
| :--- | :--- | :--- | :--- |
| `max_scripts` | `8` | `1 .. 64` | Maximum watched `.luau` scripts loaded concurrently |
| `max_source_bytes` | `262144` (256 KiB) | `4096 .. 1048576` (4 KiB .. 1 MiB) | Max UTF-8 source size per `.luau` script or `require()` module |
| `max_storage_bytes` | `65536` (64 KiB) | `4096 .. 1048576` (4 KiB .. 1 MiB) | Max JSON size per script's `vise.storage` KV store |

Out-of-range values are automatically clamped into their safe bounds, and `vise-manage.py doctor --target <dir>` validates your `vise.ini` against the same rules.

---

## 4. Mount Custom Controls in `vise-menu` ("Extensions & Custom Menus")

You can add your own submenus, buttons, and toggles directly inside `vise-menu`'s **Extensions & Custom Menus** page without building a custom D3D11 overlay.

### Option A: Native C++ / C11 Plugins (`vise_menu_ext_v1`)

`vise-menu.asi` exports an append-only C11 vtable via `vise_menu_get_ext_v1()` (defined in `plugins/vise-menu/src/plugin_menu_registry.hpp`). Resolve it at runtime and check `vise_menu_ext_compatible(ext)` — see the complete copy-paste-ready C++20 sample plugin in [`sdk/examples/custom_menu_plugin.cpp`](../sdk/examples/custom_menu_plugin.cpp) (pure C11 ABI 1.1 `<vise.h>`, thread-safe atomics, and graceful headless degradation when `vise-menu.asi` is not loaded):

```cpp
#include <windows.h>
#include <vise.h>
// Copy the C11 vise_menu_ext_v1 struct from sdk/examples/custom_menu_plugin.cpp

using get_ext_v1_fn = const vise_menu_ext_v1* (VISE_CALL*)(void);

static vise_menu_ext_handle_t g_submenu = 0;
static vise_menu_ext_handle_t g_toggle  = 0;
static vise_menu_ext_handle_t g_action  = 0;

static void VISE_CALL on_turbo_toggle(void* /*user*/, int32_t enabled) {
    // Runs on the overlay thread: update atomics only, never call game natives here.
    (void)enabled;
}

static void VISE_CALL on_reset_action(void* /*user*/) {
    // Signal your script tick thread to run the one-shot action.
}

void register_my_menu() {
    HMODULE menu_mod = GetModuleHandleW(L"vise-menu.asi");
    if (!menu_mod) return;

    auto get_ext = reinterpret_cast<get_ext_v1_fn>(
        GetProcAddress(menu_mod, "vise_menu_get_ext_v1"));
    const vise_menu_ext_v1* ext = get_ext ? get_ext() : nullptr;
    if (!vise_menu_ext_compatible(ext)) return;

    ext->register_submenu("my_mod", "My Mod", "Custom controls for My Mod", &g_submenu);
    ext->register_toggle("my_mod", "Turbo Boost", "Enable turbo boost", 0,
                         on_turbo_toggle, nullptr, &g_toggle);
    ext->register_action("my_mod", "Reset State", "Restore defaults",
                         on_reset_action, nullptr, &g_action);
}
```

Clean up in `vise_plugin_shutdown()` with `ext->unregister_item(...)` and `ext->unregister_submenu(g_submenu)`. Up to **64** extension submenus and **512** items are supported.

To know whether the menu is open (so your plugin can leave the keyboard and pad alone while it is), call `ext->is_menu_open()`. It returns `1` while the vise-menu overlay is open and `0` otherwise, and is safe from any thread. It was appended in menu extension ABI **1.1**: before calling it on a vise-menu that may be older, check `vise_menu_ext_has_is_menu_open(ext)` (in the sample), which tests that `ext->size` covers the entry.

### Option B: Luau Scripts (`require("menu_bridge")` / `vise.menu.sync` & `poll_cmd`)

The Luau runtime exposes `vise.menu.sync(json)` and `vise.menu.poll_cmd()`, which read and write `%LOCALAPPDATA%\VISE\custom_menu.json` and `custom_menu_cmd.json` atomically. Use `require("menu_bridge")` for a zero-boilerplate builder with automatic `seq` deduplication:

```luau
local MenuBridge = require("menu_bridge")

local bridge = MenuBridge.new()
local page = bridge:add_menu("speed_tools", "Speed Tools", "Custom Luau controls")

local radar_on = false
page:add_toggle("radar_enabled", "Speed Trap Radar", "Toggle live speed trap HUD", false, function(enabled)
    radar_on = enabled
end)
page:add_action("clear_records", "Clear Top Speeds", "Reset saved speed trap records", function()
    vise.log.info("Top speed records cleared")
end)

bridge:sync(true) -- calls vise.menu.sync(...)

vise.on_tick(function(_dt)
    bridge:poll() -- calls vise.menu.poll_cmd() and dispatches new seq commands
end)
```

Open **VISE Menu -> Extensions & Custom Menus** (or select **Refresh Script Menus (`custom_menu.json`)**). Under the hood, `vise.menu.sync()` combines script pages into up to 32 KiB of UTF-8 JSON and writes it to `%LOCALAPPDATA%\VISE\custom_menu.json`, and `vise-menu` writes activations to `%LOCALAPPDATA%\VISE\custom_menu_cmd.json` (`{ "session", "seq", "menu_id", "item_id", "type", "value" }`), which `vise.menu.poll_cmd()` returns to your script. See [`scripts/examples/vehicle_cruise_control.luau`](../scripts/examples/vehicle_cruise_control.luau) for a full end-to-end example.

---

## 5. Validate Scripts Before Launching

Run the strict static validator to catch bad 64-bit native hashes, ABI crash hazards, radian-vs-degree traps, UI-thread native calls, invalid key names, and scripts exceeding the 256 KiB default source cap:

```bash
python scripts/validate-luau-scripts.py scripts/ --strict --check
```

If your `vise.ini` sets `max_source_bytes`, pass the same number so the size check matches the game: `--max-source-bytes 524288`. `vise-manage validate` takes the same option. The VS Code task runs with the default limit; add the option to its `args` in `tasks.json` if you raised yours.

You can also invoke it through `vise-manage` or VS Code's default test task (`Ctrl+Shift+B` / `Terminal -> Run Test Task -> VISE: Validate Luau Scripts`):

```bash
python scripts/vise-manage.py validate scripts/ --strict
```

---

## 6. Diff Future Game Builds with `vise-manage diff` / `profile-diff.py`

When a new GTA VI build drops, compare your existing `1.0.2.1` profile or native map against the new build to spot RVA shifts, rehashed/renamed natives, and breaking ABI changes before updating your mods:

```bash
# Via vise-manage CLI (delegates to scripts/profile-diff.py)
python scripts/vise-manage.py diff \
    profiles/natives.1.0.2.1.json \
    profiles/natives.1.0.3.0.json \
    --markdown-out build-diff.md \
    --json-out build-diff.json

# Diff two build profiles (vise.profile.v1) and fail CI on breaking ABI/signature changes
python scripts/vise-manage.py diff \
    profiles/1.0.2.1.json \
    profiles/1.0.3.0.json \
    --fail-on-breaking
```

You can also invoke `python scripts/profile-diff.py` directly with the same flags. Both report:
- Added, removed, renamed, rehashed, and RVA-shifted natives grouped by namespace.
- RVA delta statistics (`min`, `max`, `median`, `common_deltas`) to accelerate pattern/offset migration.
- Added, removed, RVA-shifted, and prologue-changed hooks/patterns.
- Breaking warnings (`RETURN_TYPE_CHANGED`, `SIGNATURE_CHANGED`, `PARAMS_ABI_CHANGED`, `CELL_COUNT_CHANGED`, etc.) with a non-zero exit code when `--fail-on-breaking` is set.
