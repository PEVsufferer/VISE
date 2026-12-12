#pragma once

#include "vfs_device_wrapper.hpp"
#include "vfs_index.hpp"

#include <cstdint>
#include <string>

namespace vise_vfs {

enum class HookInstallResult : uint8_t {
    Installed = 0,
    AlreadyInstalled = 1,
    GameImageNotFound = 2,
    LocalDeviceNotReady = 3,
    PrologueMismatch = 4,
    ProtectFailed = 5,
    UnsupportedPlatform = 6,
};

[[nodiscard]] const char* hook_result_name(HookInstallResult r) noexcept;

// Runtime inline hook on GTA VI 1.0.2.1 `rage::fiDevice::GetDevice` thunk
// (RVA 0x00968480, 16-byte jump thunk to real body 0x00968490).
//
// Zero static executable patching: installs purely in memory, verifies the
// exact 1.0.2.1 PE64 image fingerprint, thunk bytes, and fiDeviceLocal vtable,
// and cleanly restores the original 16 bytes on uninstall().
class FiDeviceHook {
public:
    FiDeviceHook() = default;
    ~FiDeviceHook() noexcept;

    FiDeviceHook(const FiDeviceHook&) = delete;
    FiDeviceHook& operator=(const FiDeviceHook&) = delete;

    [[nodiscard]] HookInstallResult install(VfsIndex* index,
                                            RedirectLogFn log_fn,
                                            void* log_user,
                                            std::string* out_detail = nullptr) noexcept;

    // Returns false if a detour or wrapper call was still in flight after the bounded
    // drain; the caller must then keep alive whatever it passed to install().
    [[nodiscard]] bool uninstall() noexcept;

    [[nodiscard]] bool installed() const noexcept;
    [[nodiscard]] uintptr_t game_image_base() const noexcept;
};

} // namespace vise_vfs
