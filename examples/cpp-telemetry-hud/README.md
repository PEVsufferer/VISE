# VISE C++20 Telemetry HUD (`cpp_telemetry_hud.asi` / `cpp_telemetry_hud.so`)

A standalone, zero-ImGui, header-only-SDK **C++20 native mod example** for **GTA VI `1.0.2.1` (Scarlett)** targeting VISE's public C++20 SDK (`VISE::sdk` / `vise::sdk_cpp`).

## What It Demonstrates

- **High-level `<vise_game.hpp>` + `<vise_natives.hpp>` wrappers** (`vise::game::NativeInvoker`, `vise::game::Player`, `vise::game::Entity`, `vise::game::Vehicle`, `vise::game::World`).
- **Verified GTA VI `1.0.2.1` ABI & world conventions**:
  - `ENTITY::GET_ENTITY_HEADING` (`0x91D0AAF83DCF226A`) returns **radians** (counter-clockwise around `+Z` from North `+Y`), converted cleanly to normalized `[0, 360)` degrees, 8-way compass labels (`N`, `NE`, `E`, `SE`, `S`, `SW`, `W`, `NW`), and clockwise navigational bearings.
  - `PLAYER::_GET_PLAYER_CHARACTER_HASH` (`0x6BB683FC651CCE47`) identifies **Jason** (`0x072B3FF4`) and **Lucia** (`0xD058819F`).
  - Binary-verified playable **Leonida** XY bounds (`X in [-10156, +4712]`, `Y in [-8574, +10742]`) classify live coordinates into **Vice City**, **Vice Beach / Keys**, **South Coast**, **Port Gellhorn**, **Leonida Highlands**, or **Out of Bounds**.
- **ImGui-free SDK overlay hook**: checks `api.has_capability("overlay")`, registers a `vise_ui_fn` callback via `api.register_ui("Telemetry HUD", ...)`, and shares the latest `TelemetrySnapshot` across the script thread (`on_tick`) and overlay thread (`on_ui`) with a mutex — never invoking natives on the overlay thread.
- **Standalone pure C++20 unit tests** (`telemetry_math_tests`) with strict `/W4 /WX /permissive-` (MSVC) and `-Wall -Wextra -Wpedantic -Werror` (GCC/Clang) hygiene.

## Project Layout

```text
examples/cpp-telemetry-hud/
  CMakeLists.txt                Standalone CMake build (VISE::sdk + CTest)
  LICENSE                       MIT License
  include/telemetry_math.hpp    Pure C++20 compass, speed, Leonida region & HUD formatting
  src/telemetry_hud.cpp         VISE ABI 1.1 .asi/.so plugin (tick + overlay callback)
  tests/telemetry_math_tests.cpp Standalone unit tests for telemetry_math.hpp
```

---

## Building on Windows (MSVC x64)

### Option A: Against the in-tree SDK (`-DVISE_SDK_ROOT`)

```powershell
cmake -S examples/cpp-telemetry-hud -B build/telemetry-hud `
    -A x64 `
    -DVISE_SDK_ROOT=sdk
cmake --build build/telemetry-hud --config Release
ctest --test-dir build/telemetry-hud -C Release --output-on-failure
```

### Option B: Against an installed VISE SDK package (`-DCMAKE_PREFIX_PATH`)

Install the VISE SDK once from the repository root (or unpack a VISE SDK release kit):

```powershell
cmake --install build/vise --prefix C:\VISE-SDK
```

Then build `examples/cpp-telemetry-hud` from anywhere on disk:

```powershell
cmake -S examples/cpp-telemetry-hud -B build/telemetry-hud `
    -A x64 `
    -DCMAKE_PREFIX_PATH=C:\VISE-SDK
cmake --build build/telemetry-hud --config Release
ctest --test-dir build/telemetry-hud -C Release --output-on-failure
```

Outputs on Windows:
- Plugin: `build/telemetry-hud/modules/Release/cpp_telemetry_hud.asi`
- Unit tests: `build/telemetry-hud/Release/telemetry_math_tests.exe`

Verify the exported ABI entry points with `dumpbin`:

```powershell
dumpbin /exports build\telemetry-hud\modules\Release\cpp_telemetry_hud.asi
```

Confirm unmangled C exports for `vise_plugin_init` (via `VISE_PLUGIN_ENTRY`) and `vise_plugin_shutdown` (via `VISE_PLUGIN_SHUTDOWN`).

---

## Building on Linux (GCC / Clang)

### Option A: Against the in-tree SDK (`-DVISE_SDK_ROOT`)

```bash
cmake -S examples/cpp-telemetry-hud -B build/telemetry-hud \
    -DCMAKE_BUILD_TYPE=Release \
    -DVISE_SDK_ROOT=sdk
cmake --build build/telemetry-hud -j
ctest --test-dir build/telemetry-hud --output-on-failure
```

### Option B: Against an installed VISE SDK package (`-DCMAKE_PREFIX_PATH`)

```bash
cmake -S examples/cpp-telemetry-hud -B build/telemetry-hud \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH=/opt/vise-sdk
cmake --build build/telemetry-hud -j
ctest --test-dir build/telemetry-hud --output-on-failure
```

Outputs on Linux:
- Plugin: `build/telemetry-hud/modules/cpp_telemetry_hud.so`
- Unit tests: `build/telemetry-hud/telemetry_math_tests`

Verify exports on Linux:

```bash
nm -D --defined-only build/telemetry-hud/modules/cpp_telemetry_hud.so | grep vise_plugin
```
