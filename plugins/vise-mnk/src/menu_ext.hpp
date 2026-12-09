#pragma once

// vise-mnk's copy of vise-menu.asi's C11 extension table, vise_menu_ext_v1
// (plugins/vise-menu/src/plugin_menu_registry.hpp). Fields are only appended
// there, so this copy must keep the same order.

#include <vise.h>

#include <cstddef>
#include <cstdint>

namespace vise_mnk {

inline constexpr uint16_t kMenuExtAbiMajor = 1u;

using vise_menu_ext_handle_t = uint64_t;
using vise_menu_action_fn = void (VISE_CALL*)(void* user);
using vise_menu_toggle_fn = void (VISE_CALL*)(void* user, int32_t enabled);

struct vise_menu_ext_v1 {
    uint32_t size;
    uint16_t abi_major;
    uint16_t abi_minor;

    vise_status_t (VISE_CALL* register_submenu)(
        const char* page_id,
        const char* title,
        const char* description,
        vise_menu_ext_handle_t* out_handle);

    vise_status_t (VISE_CALL* unregister_submenu)(
        vise_menu_ext_handle_t handle);

    vise_status_t (VISE_CALL* register_action)(
        const char* page_id,
        const char* label,
        const char* description,
        vise_menu_action_fn fn,
        void* user,
        vise_menu_ext_handle_t* out_handle);

    vise_status_t (VISE_CALL* register_toggle)(
        const char* page_id,
        const char* label,
        const char* description,
        int32_t initial_value,
        vise_menu_toggle_fn fn,
        void* user,
        vise_menu_ext_handle_t* out_handle);

    vise_status_t (VISE_CALL* unregister_item)(
        vise_menu_ext_handle_t handle);

    vise_status_t (VISE_CALL* set_toggle_state)(
        vise_menu_ext_handle_t handle,
        int32_t enabled);

    // Appended in menu extension ABI 1.1.
    int32_t (VISE_CALL* is_menu_open)(void);
};

using vise_menu_get_ext_v1_fn = const vise_menu_ext_v1* (VISE_CALL*)(void);

// True when the table has every ABI 1.0 entry vise-mnk registers with. A
// vise-menu from before ABI 1.1 passes too; it just has no is_menu_open.
[[nodiscard]] inline bool menu_ext_compatible(const vise_menu_ext_v1* ext) noexcept {
    return ext != nullptr &&
           ext->size >= offsetof(vise_menu_ext_v1, is_menu_open) &&
           ext->abi_major == kMenuExtAbiMajor &&
           ext->register_submenu != nullptr &&
           ext->unregister_submenu != nullptr &&
           ext->register_action != nullptr &&
           ext->register_toggle != nullptr &&
           ext->unregister_item != nullptr;
}

// True while vise-menu says its overlay is open. False when the table is
// missing, predates ABI 1.1, or has no function behind the entry.
[[nodiscard]] inline bool menu_ext_reports_open(const vise_menu_ext_v1* ext) noexcept {
    if (!menu_ext_compatible(ext) ||
        ext->size < offsetof(vise_menu_ext_v1, is_menu_open) + sizeof(ext->is_menu_open) ||
        ext->is_menu_open == nullptr) {
        return false;
    }
    // The table's functions belong to another plugin; nothing they throw may
    // leave this noexcept function (that would end the process).
    try {
        return ext->is_menu_open() != 0;
    } catch (...) {
        return false;
    }
}

// One attempt to join vise-menu. Keeps any compatible table in `query` first,
// so the open-state query works even when vise-mnk's own submenu cannot be
// registered (vise-menu holds 64 submenus). Returns true once the submenu is
// registered; call it again later to retry the registration.
[[nodiscard]] inline bool attach_menu_ext(const vise_menu_ext_v1* ext,
                                          const vise_menu_ext_v1*& query,
                                          const char* page_id,
                                          const char* title,
                                          const char* description,
                                          vise_menu_ext_handle_t& submenu) noexcept {
    if (!menu_ext_compatible(ext)) {
        return false;
    }
    query = ext;
    // As above: a throw from vise-menu (std::bad_alloc, say) counts as a failed
    // attempt and is retried, instead of ending the process here.
    try {
        return ext->register_submenu(page_id, title, description, &submenu) == VISE_OK;
    } catch (...) {
        return false;
    }
}

} // namespace vise_mnk
