# C ABI

The public interface is `sdk/include/vise.h`. `vise.hpp` is a header-only C++20 wrapper over the same types. Nothing in the wrapper crosses a DLL boundary as a C++ object: no STL containers, no exceptions, no vtables of our own.

Current version: **1.4** (`VISE_ABI_MAJOR = 1`, `VISE_ABI_MINOR = 4`). ABI 1.4 is strictly append-only and remains backward compatible with compiled ABI 1.0–1.3 plugins. The CMake SDK package version follows the project release. See the [offline release checklist](offline-release-checklist.md) for the package and export checks, and [Natives & Interface Invocation (ABI 1.1)](natives-abi-1.1.md) for the full native dispatch contract.

## Game UI bridge

The native Game UI bridge is a separate versioned table (`vise_gameui_api_v1`) in `core/include/vise/game_ui.hpp`; it does not change `sdk/include/vise.h` or the host/plugin ABI above. Its surfaces, result codes and per-surface entry points are documented in [docs/ui/c-abi.md](ui/c-abi.md).

## Versioning

- `abi_major` must match on both sides. A mismatch is `VISE_ERR_ABI_MISMATCH`.
- Fields are only appended. A host is compatible with a plugin if `host.abi_minor >= plugin.abi_minor` and `host.size >= sizeof(vise_host_api_v1)` as the plugin was compiled.
- A newer plugin on an older host is rejected. The other way around is fine.

Both `vise_host_api_v1` and `vise_plugin_info_v1` start with `size`, then the two ABI integers. Always set `size` to `sizeof` the struct you are filling. `vise_host_compatible()` in the header is the check plugins should run before calling anything else.

## Entry point

Every `.asi` exports:

```c
vise_status_t vise_plugin_init(const vise_host_api_v1 *host,
                               vise_plugin_info_v1 *info);
```

The `name`, `version`, and `author` views written into `info` must stay valid for as long as the module is loaded — string literals are the easy way. The host may copy them, but plugins should not assume it does.
The offline host rejects a metadata view with a null pointer and nonzero length
and runs the optional shutdown after a successful init.

A plugin may export `vise_plugin_shutdown` with the
`VISE_PLUGIN_SHUTDOWN` macro. A cooperating host calls it exactly once when
an init that returned `VISE_OK` is retired, including when its metadata is
rejected. The host passes the original table and keeps the module loaded
through shutdown. Dispatch is paused. The callback can log and unregister
but cannot register new ticks. A failed init must release any resources it
owns before returning.

On Windows the calling convention is `__cdecl`. On x64 that is the platform default, so MSVC and Clang agree. Use `VISE_PLUGIN_EXPORT` (or the `VISE_PLUGIN_ENTRY` macro) so the function actually shows up in the export table.

## Strings and handles

`vise_str_view_t` is a borrowed `{data, len}` pair. It is not null-terminated by contract, though passing a C string with `len = strlen(s)` is fine. Unless a function says otherwise, the buffer only needs to live for the duration of the call.

`vise_handle_t` is `{id, generation}`. `id == 0` is never a valid object. Unregistering a stale handle (freed, or reused with a new generation) returns `VISE_ERR_NOT_FOUND`. Do not invent handles on the plugin side.

## Host API

`log`, `register_tick` / `unregister_tick`, `query_capability`, and `register_ui` / `unregister_ui` form the ABI 1.0 surface. Tick callbacks run on the script thread once that hook exists; until then the offline host drives them itself. `query_capability` is how a plugin asks whether `"overlay"`, `"overlay_draw"`, `"script_tick"`, `"natives"`, `"target_image"`, `"events"`, `"fibers"`, or `"keyboard"` is actually live — unknown names come back as `VISE_OK` with `0`, not as an error.

ABI 1.1 appends three native dispatch functions directly after `unregister_ui` on `vise_host_api_v1`, preserving exact offsets and strict backward compatibility for ABI 1.0 plugins:

- `invoke_native(ctx, native_hash, call_ctx)` — invokes a non-zero 64-bit hash-addressed native on the active script thread.
- `invoke_interface(ctx, type_id, method_slot, call_ctx)` — invokes a typed interface virtual-slot method (`type_id != 0`, 0-based `method_slot`) on the active script thread.
- `resolve_native_name(ctx, name, out_hash)` — resolves a canonical native name from the loaded build native map; read-only and valid during both `vise_plugin_init` and tick callbacks.

ABI 1.2 appends two read-only host query functions directly after `resolve_native_name` on `vise_host_api_v1`:

- `is_menu_open(ctx, out_open)` — sets `*out_open` to `1` while a VISE menu or UI capturing input is open, `0` otherwise.
- `target_image(ctx, out_info)` — fills a size-tagged `vise_target_image_info_v1` struct with the matched game image's `base_address`, `image_size`, `coff_timestamp`, and `build` string (returns `VISE_ERR_UNAVAILABLE` when no game image is matched).

ABI 1.3 appends a bidirectional host event bus directly after `target_image` on `vise_host_api_v1` (`query_capability("events")`), bridging native plugins with each other and with Luau scripts (`vise.events`):

- `subscribe_event(ctx, name, fn, user, out_handle)` — subscribes to an exact event name (`1..VISE_EVENT_MAX_NAME_BYTES` UTF-8 bytes without NUL) or `"*"` to receive all host events. Callbacks always run on the script tick thread inside the platform fault guard; subscriptions are removed automatically on plugin shutdown or quarantine.
- `unsubscribe_event(ctx, handle)` — removes a subscription owned by the calling plugin (`VISE_ERR_NOT_FOUND` for stale, foreign, or non-event handles).
- `emit_event(ctx, name, payload_json, flags)` — broadcasts a named event (`"*"` rejected) with an optional UTF-8 JSON payload (`0..VISE_EVENT_MAX_PAYLOAD_BYTES` bytes, empty for `nil`/no payload). Safe from any thread, init, or overlay UI: delivers synchronously when called on the active script tick thread without `VISE_EVENT_EMIT_DEFERRED` (capped at recursion depth 8), and otherwise queues into a bounded thread-safe queue drained on the next script tick. `VISE_EVENT_EMIT_EXCLUDE_SELF` skips subscriptions owned by the emitting plugin. `vise-luau` subscribes with `"*"` and bridges incoming JSON payloads directly to `vise.events.on(...)` listeners (and forwards `vise.events.emit(...)` back to native plugins).

ABI 1.4 appends cooperative script fibers, a public 2D overlay draw surface, and game-window keyboard events directly after `emit_event` on `vise_host_api_v1`:

- `register_script(ctx, fn, user, out_handle)` / `unregister_script(ctx, handle)` / `script_wait(ctx, ms)` (`"fibers"` capability) — spawns and cancels cooperative script fibers on the script tick thread (backed by Win32 fibers on Windows and `ucontext` on Linux), with full native call access and fault isolation. `script_wait(0)` yields until the next tick; `script_wait(ms)` yields for `0..60000` ms.
- `register_hud(ctx, fn, user, out_handle)` / `unregister_hud(ctx, handle)` (`"overlay_draw"` capability) — registers per-frame 2D HUD / custom overlay draw callbacks invoked on the overlay render thread even while the VISE overlay window is closed. Callbacks receive a borrowed `vise_draw_api_v1` table (`viewport_width`, `viewport_height`, `draw_rect`, `draw_rect_outline`, `draw_line`, `draw_text` with scale & alignment, and `measure_text`) backed by the DX12 ImGui overlay with zero ImGui dependency in plugins.
- `register_key(ctx, fn, user, out_handle)` / `unregister_key(ctx, handle)` (`"keyboard"` capability) — registers game-window key press/release callbacks (`vk_code`, `down`, `VISE_KEY_MOD_SHIFT|CTRL|ALT|REPEAT`). Callbacks may run on the game window thread, so plugins should record state or emit a deferred host event rather than calling natives directly. All three surfaces isolate callback faults and automatically clean up registrations on plugin shutdown or quarantine.

Arguments and return values cross `invoke_native` and `invoke_interface` through the fixed-capacity, allocation-free `vise_native_ctx_v1` struct (`size`, `arg_count` up to `VISE_NATIVE_MAX_ARGS = 16`, `return_count` up to `VISE_NATIVE_MAX_RETURNS = 4`, `flags = 0`, `args[16]`, `returns[4]`). Each 64-bit slot matches an 8-byte RAGE script stack cell (16-byte entity handles and 3D vectors span 2 consecutive slots). Plugins must check `query_capability("natives")` before calling native APIs and may call `invoke_native` / `invoke_interface` only on the active script thread (`VISE_ERR_UNAVAILABLE` during init, overlay UI dispatch, and shutdown). See [docs/natives-abi-1.1.md](natives-abi-1.1.md) for slot encoding rules and error codes.

`ctx` is an opaque host pointer. Pass it back as the first argument of every function in the vtable. The C++ `vise::Host` wrapper (along with `vise::NativeCall`) does this for you. The host table and its context stay valid through plugin shutdown and until all registered callbacks have been cleared.

## What does not belong here

Raw pointers into the game image, engine `scrNativeCallContext` layouts, and internal engine types stay behind the host. Native and interface calls cross the boundary strictly through the explicit ABI 1.1 vtable functions and `vise_native_ctx_v1`, never as raw pointers into the game binary.
