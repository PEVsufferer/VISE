# VISE C++20 Native Mod Template (`cpp_native_mod.asi`)

A standalone, zero-dependency **C++20 `.asi` plugin template** using VISE's header-only high-level modding SDK (`<vise_game.hpp>`, built over `<vise.hpp>` and `<vise_natives.hpp>`).

## What It Demonstrates

- **ABI 1.1 handshake & clean lifecycle** via `vise::Host`, `vise::fill_info`, `VISE_PLUGIN_ENTRY` (`vise_plugin_init`), and `VISE_PLUGIN_SHUTDOWN` (`vise_plugin_shutdown`).
- **Idiomatic high-level wrappers** from `<vise_game.hpp>` (no manual `NativeCall` cell packing):
  - `vise::game::Player::local(host)` — ped handle, godmode (`SET_ENTITY_INVINCIBLE` + `SET_PLAYER_INVINCIBLE`), current vehicle lookup
  - `vise::game::Entity` / `vise::game::Vehicle` — coordinates, radian/degree heading (`heading_rad()` / `heading_deg()`), `repair()`, `wash()`
  - `vise::game::World` — `clock_time()`, `set_clock_time()`, `set_weather("extrasunny")`
  - `vise::game::Camera` — `cam_rot_rad()` / `cam_forward()` (GTA VI `1.0.2.1` returns radians)
  - Compile-time (`constexpr`) `vise::game::model_hash64("tempesta")` & `vise::game::joaat32("extrasunny")`
- **Graceful offline mode**: runs cleanly inside `vise-sdk-host.exe` when the `"natives"` capability is inactive.
- **Strict warning hygiene**: compiles cleanly with `/W4 /WX /permissive-` (MSVC) and `-Wall -Wextra -Wpedantic -Werror` (Clang/GCC), with no static `user32.dll` dependency.

### Hotkeys (Live Runtime)

| Key | Action |
| :--- | :--- |
| `F4` | Log live game clock, player position, heading (deg), and camera forward vector |
| `F8` | Snap game clock to `18:30` (Golden Hour) and apply `"extrasunny"` weather |
| `F9` | Toggle player godmode and repair/wash the current vehicle (if seated) |

---

## Build Instructions (Windows x64)

### Option A: Build directly against this repository's `sdk/include`

```powershell
cmake -S examples/cpp-native-mod -B build/cpp-native-mod -A x64
cmake --build build/cpp-native-mod --config Release
```

The built plugin is emitted to:
`build/cpp-native-mod/modules/Release/cpp_native_mod.asi`

### Option B: Build against an installed VISE SDK or release kit

Copy `examples/cpp-native-mod/` anywhere on disk and point `CMAKE_PREFIX_PATH` at your installed SDK prefix (or pass `-DVISE_SDK_INCLUDE_DIR=C:/path/to/sdk/include`):

```powershell
cmake -S . -B build -A x64 "-DCMAKE_PREFIX_PATH=C:\path\to\VISE-SDK"
cmake --build build --config Release
```

---

## Offline Verification

### 1. Test lifecycle & tick registration with `vise-sdk-host.exe`

```powershell
$asi = (Resolve-Path .\build\cpp-native-mod\modules\Release\cpp_native_mod.asi).Path
.\build\luau-x64\hosts\offline-demo\Release\vise-sdk-host.exe $asi
```

Expected output confirms `vise_plugin_init`, offline tick dispatch, and `vise_plugin_shutdown` with clean exit code `0`.

### 2. Verify exported ABI symbols (`dumpbin /exports`)

```powershell
dumpbin /exports .\build\cpp-native-mod\modules\Release\cpp_native_mod.asi
```

Confirm both `vise_plugin_init` and `vise_plugin_shutdown` appear as unmangled C exports.

---

## Calling Additional Natives & Aligned Out-Pointers

All 6,829 binary-verified `1.0.2.1` native hashes live in `sdk/include/vise_natives.hpp` under `vise::natives::<NAMESPACE>::<NAME>`, and `vise::game::NativeInvoker` handles variadic argument/return marshaling (including `vise::game::AlignedVec3` 16-byte stack buffers for `vmovaps` out-pointers):

```cpp
vise::game::NativeInvoker inv(g_state.host);
vise::game::AlignedVec3 impact{};
if (inv.call<bool>(vise::natives::WEAPON::GET_PED_LAST_WEAPON_IMPACT_COORD, ped.handle(), &impact)) {
    const vise::Vec3 hit = impact.to_vec3();
    // hit.x, hit.y, hit.z now hold the last bullet impact world coordinates.
}
```
