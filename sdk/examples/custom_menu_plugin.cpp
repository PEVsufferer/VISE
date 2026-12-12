/*
 * VISE SDK Example — Custom Menu Extension Plugin (`custom_menu_plugin.cpp`)
 *
 * Demonstrates a standalone C++20 `.asi` plugin built strictly against the
 * public C11 ABI (`sdk/include/vise.h`) that optionally resolves
 * `vise-menu.asi`'s `vise_menu_get_ext_v1()` export at runtime to mount a
 * custom submenu, toggle, action and (with menu extension ABI 1.2) a number
 * and a list inside "Extensions & Custom Menus" —
 * without building its own D3D11 overlay or linking against `vise-menu`.
 *
 * Key properties:
 *   - Pure C11 ABI 1.1 host boundary (`<vise.h>` only; no C++ ABI crossings).
 *   - Graceful degradation: if `vise-menu.asi` is not loaded (or on non-Win32
 *     hosts), the plugin still initializes and runs its tick loop cleanly.
 *   - Thread-safe design: menu callbacks execute on the overlay/UI thread, so
 *     they only mutate atomics; game logic / native calls happen on the script
 *     tick thread (`on_script_tick`).
 *
 * Quick MSVC build example (from repo root):
 *   cl /std:c++20 /O2 /LD /I sdk/include sdk/examples/custom_menu_plugin.cpp ^
 *      /Fe:custom_menu_plugin.asi
 */

#include <vise.h>

#include <atomic>
#include <cstdint>
#include <cstring>

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#endif

/* ---------------------------------------------------------------------------
 * Optional `vise-menu.asi` C11 Extension ABI v1.2
 *
 * Mirrors `plugins/vise-menu/src/plugin_menu_registry.hpp` so third-party
 * plugins never need to include internal trainer headers.
 * ------------------------------------------------------------------------- */
#ifdef __cplusplus
extern "C" {
#endif

#define VISE_MENU_EXT_ABI_MAJOR 1
#define VISE_MENU_EXT_ABI_MINOR 2

typedef uint64_t vise_menu_ext_handle_t;

typedef void (VISE_CALL *vise_menu_action_fn)(void* user);
typedef void (VISE_CALL *vise_menu_toggle_fn)(void* user, int32_t enabled);
typedef void (VISE_CALL *vise_menu_int_fn)(void* user, int32_t value);
typedef void (VISE_CALL *vise_menu_float_fn)(void* user, float value);

typedef struct vise_menu_ext_v1 {
    uint32_t size;
    uint16_t abi_major;
    uint16_t abi_minor;

    vise_status_t (VISE_CALL *register_submenu)(
        const char* page_id,
        const char* title,
        const char* description,
        vise_menu_ext_handle_t* out_handle);

    vise_status_t (VISE_CALL *unregister_submenu)(
        vise_menu_ext_handle_t handle);

    vise_status_t (VISE_CALL *register_action)(
        const char* page_id,
        const char* label,
        const char* description,
        vise_menu_action_fn fn,
        void* user,
        vise_menu_ext_handle_t* out_handle);

    vise_status_t (VISE_CALL *register_toggle)(
        const char* page_id,
        const char* label,
        const char* description,
        int32_t initial_value,
        vise_menu_toggle_fn fn,
        void* user,
        vise_menu_ext_handle_t* out_handle);

    vise_status_t (VISE_CALL *unregister_item)(
        vise_menu_ext_handle_t handle);

    vise_status_t (VISE_CALL *set_toggle_state)(
        vise_menu_ext_handle_t handle,
        int32_t enabled);

    /* Appended in ABI 1.1: 1 while the vise-menu overlay is open, 0 otherwise.
     * Safe from any thread. Check vise_menu_ext_has_is_menu_open() first. */
    int32_t (VISE_CALL *is_menu_open)(void);

    /* Appended in ABI 1.2: number, list and heading rows. */
    vise_status_t (VISE_CALL *register_int)(
        const char* page_id, const char* label, const char* description,
        int32_t initial_value, int32_t min_value, int32_t max_value, int32_t step,
        vise_menu_int_fn fn, void* user, vise_menu_ext_handle_t* out_handle);
    vise_status_t (VISE_CALL *register_float)(
        const char* page_id, const char* label, const char* description,
        float initial_value, float min_value, float max_value, float step,
        vise_menu_float_fn fn, void* user, vise_menu_ext_handle_t* out_handle);
    vise_status_t (VISE_CALL *register_list)(
        const char* page_id, const char* label, const char* description,
        const char* const* options, uint32_t option_count, int32_t initial_index,
        vise_menu_int_fn fn, void* user, vise_menu_ext_handle_t* out_handle);
    vise_status_t (VISE_CALL *register_header)(
        const char* page_id, const char* label, vise_menu_ext_handle_t* out_handle);
    vise_status_t (VISE_CALL *set_int)(vise_menu_ext_handle_t handle, int32_t value);
    vise_status_t (VISE_CALL *set_float)(vise_menu_ext_handle_t handle, float value);
    vise_status_t (VISE_CALL *set_list_index)(vise_menu_ext_handle_t handle, int32_t index);

    /* Appended after set_list_index, same ABI 1.2. */
    vise_status_t (VISE_CALL *register_info)(
        const char* page_id, const char* label, const char* text, vise_menu_ext_handle_t* out_handle);
    vise_status_t (VISE_CALL *set_info_text)(vise_menu_ext_handle_t handle, const char* text);
    vise_status_t (VISE_CALL *set_label)(vise_menu_ext_handle_t handle, const char* label);
    vise_status_t (VISE_CALL *set_description)(vise_menu_ext_handle_t handle, const char* description);
    vise_status_t (VISE_CALL *set_visible)(vise_menu_ext_handle_t handle, int32_t visible);
} vise_menu_ext_v1;

typedef const vise_menu_ext_v1* (VISE_CALL *vise_menu_get_ext_v1_fn)(void);

static inline int vise_menu_ext_compatible(const vise_menu_ext_v1* ext)
{
    /* A 1.0 table (no is_menu_open) is still usable for everything else. */
    if (!ext || ext->size < offsetof(vise_menu_ext_v1, is_menu_open))
        return 0;
    if (ext->abi_major != VISE_MENU_EXT_ABI_MAJOR)
        return 0;
    return 1;
}

/* True when the table has is_menu_open (vise-menu with menu extension ABI 1.1 or later). */
static inline int vise_menu_ext_has_is_menu_open(const vise_menu_ext_v1* ext)
{
    return ext &&
           ext->size >= offsetof(vise_menu_ext_v1, is_menu_open) + sizeof(ext->is_menu_open) &&
           ext->is_menu_open != NULL;
}

/* True when the table has the number and list rows (menu extension ABI 1.2 or later). */
static inline int vise_menu_ext_has_value_items(const vise_menu_ext_v1* ext)
{
    return ext &&
           ext->size >= offsetof(vise_menu_ext_v1, set_list_index) + sizeof(ext->set_list_index);
}

/* True when the table has info rows and the label, description and visibility setters. */
static inline int vise_menu_ext_has_item_updates(const vise_menu_ext_v1* ext)
{
    return ext &&
           ext->size >= offsetof(vise_menu_ext_v1, set_visible) + sizeof(ext->set_visible);
}

#ifdef __cplusplus
}
#endif

namespace {

constexpr const char* kPluginName    = "custom-menu-sample";
constexpr const char* kPluginVersion = "1.0.0";
constexpr const char* kPluginAuthor  = "VISE";
constexpr const char* kSubmenuId     = "sdk_sample_mod";

struct PluginState {
    const vise_host_api_v1* host = nullptr;
    vise_handle_t tick_handle{};

    // Resolved optional vise-menu extension vtable and registration handles.
    const vise_menu_ext_v1* menu_ext = nullptr;
    vise_menu_ext_handle_t submenu_handle = 0;
    vise_menu_ext_handle_t toggle_handle  = 0;
    vise_menu_ext_handle_t action_handle  = 0;
    bool menu_attached = false;
    bool warned_no_menu = false;
    double menu_retry_elapsed = 0.0;

    // Cross-thread state shared between menu callbacks (overlay thread) and
    // on_script_tick (script thread).
    std::atomic<bool> turbo_enabled{false};
    std::atomic<uint32_t> pending_resets{0};
    std::atomic<int32_t> power{5};
    std::atomic<int32_t> mode{0};
    // Rows the callbacks change later; 0 until registered.
    std::atomic<vise_menu_ext_handle_t> status_row{0};
    std::atomic<vise_menu_ext_handle_t> power_row{0};
    double active_seconds = 0.0;
};

PluginState g_state{};

vise_str_view_t make_view(const char* text) noexcept
{
    return vise_str_view_t{text, text ? std::strlen(text) : 0u};
}

void log_msg(const vise_host_api_v1* host, vise_log_level_t level, const char* msg) noexcept
{
    if (host && host->log) {
        host->log(host->ctx, level, make_view(msg));
    }
}

// Runtime lookup of `vise-menu.asi` -> `vise_menu_get_ext_v1`.
// Returns nullptr cleanly if `vise-menu.asi` is not loaded or ABI mismatches.
const vise_menu_ext_v1* resolve_menu_ext() noexcept
{
#ifdef _WIN32
    HMODULE menu_mod = GetModuleHandleW(L"vise-menu.asi");
    if (!menu_mod) {
        return nullptr;
    }
    auto get_ext = reinterpret_cast<vise_menu_get_ext_v1_fn>(
        GetProcAddress(menu_mod, "vise_menu_get_ext_v1"));
    if (!get_ext) {
        return nullptr;
    }
    const vise_menu_ext_v1* ext = get_ext();
    if (!vise_menu_ext_compatible(ext)) {
        return nullptr;
    }
    if (!ext->register_submenu || !ext->unregister_submenu ||
        !ext->register_action || !ext->register_toggle ||
        !ext->unregister_item || !ext->set_toggle_state) {
        return nullptr;
    }
    return ext;
#else
    return nullptr;
#endif
}

// Overlay-thread callback: never invoke game natives directly here.
void VISE_CALL on_turbo_toggle(void* user, int32_t enabled)
{
    auto* st = static_cast<PluginState*>(user);
    if (!st) {
        return;
    }
    const bool is_on = (enabled != 0);
    st->turbo_enabled.store(is_on, std::memory_order_relaxed);
    // Power only matters while Turbo is on, so hide its row otherwise.
    const vise_menu_ext_v1* ext = resolve_menu_ext();
    const vise_menu_ext_handle_t power = st->power_row.load(std::memory_order_relaxed);
    if (ext && power != 0 && vise_menu_ext_has_item_updates(ext)) {
        ext->set_visible(power, is_on ? 1 : 0);
    }
    log_msg(st->host, VISE_LOG_INFO,
            is_on ? "[custom-menu-sample] Turbo Mode toggled ON"
                  : "[custom-menu-sample] Turbo Mode toggled OFF");
}

// Overlay-thread callback: signal the script thread to perform the reset.
void VISE_CALL on_reset_action(void* user)
{
    auto* st = static_cast<PluginState*>(user);
    if (!st) {
        return;
    }
    st->pending_resets.fetch_add(1u, std::memory_order_acq_rel);
    log_msg(st->host, VISE_LOG_INFO, "[custom-menu-sample] Reset requested from menu");
}

void VISE_CALL on_power_changed(void* user, int32_t value)
{
    if (auto* st = static_cast<PluginState*>(user)) {
        st->power.store(value, std::memory_order_relaxed);
    }
}

void VISE_CALL on_mode_changed(void* user, int32_t index)
{
    if (auto* st = static_cast<PluginState*>(user)) {
        st->mode.store(index, std::memory_order_relaxed);
        static const char* const kNames[] = {"Calm", "Normal", "Wild"};
        const vise_menu_ext_v1* ext = resolve_menu_ext();
        const vise_menu_ext_handle_t status = st->status_row.load(std::memory_order_relaxed);
        if (ext && status != 0 && index >= 0 && index < 3 && vise_menu_ext_has_item_updates(ext)) {
            ext->set_info_text(status, kNames[index]);
        }
    }
}

bool try_attach_menu(PluginState& st) noexcept
{
    if (st.menu_attached) {
        return true;
    }

    const vise_menu_ext_v1* ext = resolve_menu_ext();
    if (!ext) {
        return false;
    }

    vise_menu_ext_handle_t sub_h = 0;
    if (ext->register_submenu(
            kSubmenuId,
            "SDK Sample Mod",
            "Mounted via C11 vise_menu_ext_v1 without a custom D3D11 overlay.",
            &sub_h) != VISE_OK) {
        return false;
    }

    vise_menu_ext_handle_t tog_h = 0;
    const int32_t initial_turbo = st.turbo_enabled.load(std::memory_order_relaxed) ? 1 : 0;
    if (ext->register_toggle(
            kSubmenuId,
            "Turbo Mode",
            "Example toggle synced between overlay callbacks and script tick.",
            initial_turbo,
            &on_turbo_toggle,
            &st,
            &tog_h) != VISE_OK) {
        ext->unregister_submenu(sub_h);
        return false;
    }

    vise_menu_ext_handle_t act_h = 0;
    if (ext->register_action(
            kSubmenuId,
            "Reset Mod State",
            "Resets counters and turns Turbo Mode OFF on the next script tick.",
            &on_reset_action,
            &st,
            &act_h) != VISE_OK) {
        ext->unregister_item(tog_h);
        ext->unregister_submenu(sub_h);
        return false;
    }

    // Optional rows for a newer vise-menu. unregister_submenu removes them too.
    if (vise_menu_ext_has_value_items(ext)) {
        static const char* const kModes[] = {"Calm", "Normal", "Wild"};
        vise_menu_ext_handle_t row = 0;
        ext->register_header(kSubmenuId, "Tuning", &row);
        ext->register_int(kSubmenuId, "Power", "A whole number from 0 to 10.",
                          st.power.load(std::memory_order_relaxed), 0, 10, 1,
                          &on_power_changed, &st, &row);
        if (vise_menu_ext_has_item_updates(ext)) {
            st.power_row.store(row, std::memory_order_relaxed);
            ext->set_visible(row, st.turbo_enabled.load(std::memory_order_relaxed) ? 1 : 0);
        }
        ext->register_list(kSubmenuId, "Mode", "One of a few choices.", kModes, 3u,
                           st.mode.load(std::memory_order_relaxed), &on_mode_changed, &st, &row);
        if (vise_menu_ext_has_item_updates(ext)) {
            vise_menu_ext_handle_t info = 0;
            if (ext->register_info(kSubmenuId, "Current mode",
                                   kModes[st.mode.load(std::memory_order_relaxed)], &info) == VISE_OK) {
                st.status_row.store(info, std::memory_order_relaxed);
            }
        }
    }

    st.menu_ext = ext;
    st.submenu_handle = sub_h;
    st.toggle_handle = tog_h;
    st.action_handle = act_h;
    st.menu_attached = true;

    log_msg(st.host, VISE_LOG_INFO,
            "[custom-menu-sample] Mounted under vise-menu -> Extensions & Custom Menus");
    return true;
}

void detach_menu(PluginState& st) noexcept
{
    if (!st.menu_attached) {
        return;
    }

    // Re-check that vise-menu.asi is still resident before calling through ext.
    const vise_menu_ext_v1* ext = resolve_menu_ext();
    if (ext && ext == st.menu_ext) {
        if (st.action_handle != 0) {
            ext->unregister_item(st.action_handle);
        }
        if (st.toggle_handle != 0) {
            ext->unregister_item(st.toggle_handle);
        }
        if (st.submenu_handle != 0) {
            ext->unregister_submenu(st.submenu_handle);
        }
    }

    st.menu_ext = nullptr;
    st.status_row.store(0, std::memory_order_relaxed);
    st.power_row.store(0, std::memory_order_relaxed);
    st.submenu_handle = 0;
    st.toggle_handle = 0;
    st.action_handle = 0;
    st.menu_attached = false;
}

void VISE_CALL on_script_tick(void* user, double dt_seconds)
{
    auto* st = static_cast<PluginState*>(user);
    if (!st || !st->host) {
        return;
    }

    // Handle plugin load-order differences: retry attaching for up to 5 seconds
    // in case vise-menu.asi was loaded right after this plugin.
    if (!st->menu_attached && !st->warned_no_menu) {
        st->menu_retry_elapsed += (dt_seconds > 0.0 ? dt_seconds : 0.0);
        if (try_attach_menu(*st)) {
            // Attached cleanly on deferred tick.
        } else if (st->menu_retry_elapsed >= 5.0) {
            st->warned_no_menu = true;
            log_msg(st->host, VISE_LOG_INFO,
                    "[custom-menu-sample] vise-menu.asi not detected; running headless");
        }
    }

    // Drain any one-shot reset requests triggered from the menu.
    if (st->pending_resets.exchange(0u, std::memory_order_acq_rel) > 0u) {
        st->active_seconds = 0.0;
        st->turbo_enabled.store(false, std::memory_order_relaxed);

        // Keep the vise-menu toggle indicator synchronized with our internal state.
        if (st->menu_attached && st->toggle_handle != 0) {
            if (const vise_menu_ext_v1* ext = resolve_menu_ext(); ext && ext == st->menu_ext) {
                ext->set_toggle_state(st->toggle_handle, 0);
                // Turbo is off again, so Power is hidden again.
                const vise_menu_ext_handle_t power = st->power_row.load(std::memory_order_relaxed);
                if (power != 0 && vise_menu_ext_has_item_updates(ext)) {
                    ext->set_visible(power, 0);
                }
            }
        }
        log_msg(st->host, VISE_LOG_INFO, "[custom-menu-sample] State reset complete");
    }

    // Run normal script-thread mod logic (safe to call host->invoke_native here).
    if (st->turbo_enabled.load(std::memory_order_relaxed) && dt_seconds > 0.0) {
        st->active_seconds += dt_seconds;
    }
}

} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    if (!vise_host_compatible(host)) {
        return VISE_ERR_ABI_MISMATCH;
    }
    // The host passes a zeroed info; info->size is an output, set below.
    if (!info || !host->register_tick || !host->unregister_tick) {
        return VISE_ERR_INVALID_ARG;
    }
    if (g_state.host != nullptr) {
        return VISE_ERR_ALREADY_REGISTERED;
    }

    info->size      = sizeof(vise_plugin_info_v1);
    info->abi_major = VISE_ABI_MAJOR;
    info->abi_minor = VISE_ABI_MINOR;
    info->name      = make_view(kPluginName);
    info->version   = make_view(kPluginVersion);
    info->author    = make_view(kPluginAuthor);

    g_state.host = host;

    int32_t has_tick = 0;
    if (host->query_capability &&
        host->query_capability(host->ctx, make_view("script_tick"), &has_tick) == VISE_OK &&
        has_tick != 0) {
        const vise_status_t st = host->register_tick(
            host->ctx, &on_script_tick, &g_state, &g_state.tick_handle);
        if (st != VISE_OK) {
            g_state.host = nullptr;
            return st;
        }
    }

    // Attempt immediate menu attachment; if vise-menu.asi is absent or loads
    // later, on_script_tick retries briefly and otherwise runs headless.
    if (!try_attach_menu(g_state)) {
        log_msg(host, VISE_LOG_INFO,
                "[custom-menu-sample] Initialized (vise-menu.asi not yet loaded; headless fallback active)");
    }

    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)
{
    if (!g_state.host || (host != nullptr && host != g_state.host)) {
        return;
    }

    const vise_host_api_v1* active_host = host ? host : g_state.host;

    detach_menu(g_state);

    if (active_host && active_host->unregister_tick && vise_handle_valid(g_state.tick_handle)) {
        active_host->unregister_tick(active_host->ctx, g_state.tick_handle);
        g_state.tick_handle = vise_handle_t{0u, 0u};
    }

    log_msg(active_host, VISE_LOG_INFO, "[custom-menu-sample] Unloaded cleanly");

    g_state.host = nullptr;
    g_state.warned_no_menu = false;
    g_state.menu_retry_elapsed = 0.0;
    g_state.active_seconds = 0.0;
    g_state.turbo_enabled.store(false, std::memory_order_relaxed);
    g_state.pending_resets.store(0u, std::memory_order_relaxed);
}
