#include "fidevice_hook.hpp"

#if defined(_WIN32) && (defined(_M_X64) || defined(__x86_64__))
#  define VISE_VFS_WIN64 1
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <Windows.h>
#else
#  define VISE_VFS_WIN64 0
#endif

#include <array>
#include <atomic>
#include <chrono>
#include <cstring>
#include <limits>
#include <thread>

namespace vise_vfs {

const char* hook_result_name(HookInstallResult r) noexcept {
    switch (r) {
        case HookInstallResult::Installed:           return "installed";
        case HookInstallResult::AlreadyInstalled:    return "already_installed";
        case HookInstallResult::GameImageNotFound:   return "game_image_not_found";
        case HookInstallResult::LocalDeviceNotReady: return "local_device_not_ready";
        case HookInstallResult::PrologueMismatch:    return "prologue_mismatch";
        case HookInstallResult::ProtectFailed:       return "protect_failed";
        case HookInstallResult::UnsupportedPlatform: return "unsupported_platform";
        default:                                     return "unknown";
    }
}

namespace {

#if VISE_VFS_WIN64

// Verified GTA VI Xbox Series 1.0.2.1 (game_scarlett_master.exe) fingerprint & RVAs.
constexpr DWORD kScarlettImageSize = 0x0B06D000u;
constexpr DWORD kScarlettTimestamp = 0x6AF783D4u;

constexpr uintptr_t kRvaGetDeviceThunk    = 0x00968480u; // 16-byte jmp thunk + int3 pad
constexpr uintptr_t kRvaGetDeviceBody     = 0x00968490u; // real GetDevice body
constexpr uintptr_t kRvaLocalDeviceInst   = 0x078F5EB0u; // rage::fiDeviceLocal::sm_Instance
constexpr uintptr_t kRvaLocalDeviceVtable = 0x062FDAE0u; // rage::fiDeviceLocal vtable (81 slots)

// Exact 16 bytes at 0x00968480: `jmp +0x0B` (to 0x00968490) followed by 11 x `int3`.
constexpr std::array<uint8_t, 16u> kExpectedGetDeviceThunk = {
    0xE9u, 0x0Bu, 0x00u, 0x00u, 0x00u,
    0xCCu, 0xCCu, 0xCCu, 0xCCu, 0xCCu, 0xCCu, 0xCCu, 0xCCu, 0xCCu, 0xCCu, 0xCCu
};

using GetDeviceFn = FiDeviceObject* (*)(const char* filename, uint8_t read_only);

struct HookState {
    std::atomic<bool> installed{false};
    std::atomic<uint32_t> in_flight{0u};
    uintptr_t game_base = 0u;
    void* patch_addr = nullptr;
    GetDeviceFn original_body = nullptr;
    std::array<uint8_t, 16u> saved_bytes{};
    VfsIndex* index = nullptr;
    LooseFileDevice loose_device{};
};

HookState g_hook{};

bool is_readable_region(uintptr_t addr, size_t bytes) noexcept {
    if (addr == 0u || bytes == 0u || addr > std::numeric_limits<uintptr_t>::max() - bytes) {
        return false;
    }
    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQuery(reinterpret_cast<const void*>(addr), &mbi, sizeof(mbi))) {
        return false;
    }
    if (mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0u) {
        return false;
    }
    const uintptr_t region_end = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
    return (addr + bytes) <= region_end;
}

bool safe_read_bytes(uintptr_t addr, void* dst, size_t len) noexcept {
    if (!is_readable_region(addr, len)) {
        return false;
    }
#if defined(_MSC_VER)
    __try {
        std::memcpy(dst, reinterpret_cast<const void*>(addr), len);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
#else
    std::memcpy(dst, reinterpret_cast<const void*>(addr), len);
    return true;
#endif
}

bool match_scarlett_image_at(uintptr_t base) noexcept {
    IMAGE_DOS_HEADER dos{};
    if (!safe_read_bytes(base, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE) {
        return false;
    }
    if (dos.e_lfanew <= 0 || dos.e_lfanew > 0x4000) {
        return false;
    }
    IMAGE_NT_HEADERS64 nt{};
    if (!safe_read_bytes(base + static_cast<uintptr_t>(dos.e_lfanew), &nt, sizeof(nt))) {
        return false;
    }
    if (nt.Signature != IMAGE_NT_SIGNATURE ||
        nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        return false;
    }
    return nt.OptionalHeader.SizeOfImage == kScarlettImageSize &&
           nt.FileHeader.TimeDateStamp == kScarlettTimestamp;
}

uintptr_t find_scarlett_game_base() noexcept {
    // Fast path: check canonical Xbox/Scarlett load address first
    constexpr uintptr_t kDefaultBase = 0x140000000ULL;
    if (match_scarlett_image_at(kDefaultBase)) {
        return kDefaultBase;
    }

    // Fallback: scan committed allocation bases via VirtualQuery
    uintptr_t cursor = 0x10000u;
    constexpr uintptr_t kMaxUserAddr = 0x00007FFFFFFF0000ULL;
    while (cursor < kMaxUserAddr) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (!VirtualQuery(reinterpret_cast<const void*>(cursor), &mbi, sizeof(mbi))) {
            break;
        }
        const uintptr_t region_base = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
        const uintptr_t next = region_base + mbi.RegionSize;
        if (next <= cursor) {
            break;
        }
        if (mbi.State == MEM_COMMIT &&
            reinterpret_cast<uintptr_t>(mbi.AllocationBase) == region_base &&
            (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) == 0u) {
            if (match_scarlett_image_at(region_base)) {
                return region_base;
            }
        }
        cursor = next;
    }
    return 0u;
}

FiDeviceObject* get_device_detour(const char* filename, uint8_t read_only) {
    struct InFlightGuard {
        std::atomic<uint32_t>& counter;
        explicit InFlightGuard(std::atomic<uint32_t>& c) noexcept : counter(c) {
            counter.fetch_add(1u, std::memory_order_acquire);
        }
        ~InFlightGuard() noexcept {
            counter.fetch_sub(1u, std::memory_order_release);
        }
    };

    InFlightGuard guard(g_hook.in_flight);

    if (filename != nullptr && g_hook.index != nullptr &&
        g_hook.installed.load(std::memory_order_acquire) &&
        g_hook.index->has_active_overrides()) {
        try {
            if (g_hook.index->has_override(filename, true)) {
                return g_hook.loose_device.as_device();
            }
        } catch (...) {
            // Fall through cleanly to the native RAGE device resolver
        }
    }

    return g_hook.original_body(filename, read_only);
}

void write_abs_jmp16(uint8_t* dst, uintptr_t target) noexcept {
    // FF 25 00 00 00 00 <u64> 90 90  (16 bytes exact)
    dst[0] = 0xFFu;
    dst[1] = 0x25u;
    dst[2] = 0x00u;
    dst[3] = 0x00u;
    dst[4] = 0x00u;
    dst[5] = 0x00u;
    const uint64_t addr64 = static_cast<uint64_t>(target);
    std::memcpy(dst + 6u, &addr64, sizeof(addr64));
    dst[14] = 0x90u;
    dst[15] = 0x90u;
}

#endif // VISE_VFS_WIN64

} // namespace

FiDeviceHook::~FiDeviceHook() noexcept {
    (void)uninstall();
}

HookInstallResult FiDeviceHook::install(VfsIndex* index,
                                        RedirectLogFn log_fn,
                                        void* log_user,
                                        std::string* out_detail) noexcept {
#if !VISE_VFS_WIN64
    (void)index;
    (void)log_fn;
    (void)log_user;
    if (out_detail != nullptr) {
        *out_detail = "Win64 host required for live RAGE9 fiDevice hook";
    }
    return HookInstallResult::UnsupportedPlatform;
#else
    if (g_hook.installed.load(std::memory_order_acquire)) {
        return HookInstallResult::AlreadyInstalled;
    }
    if (index == nullptr) {
        return HookInstallResult::LocalDeviceNotReady;
    }

    const uintptr_t base = find_scarlett_game_base();
    if (base == 0u) {
        if (out_detail != nullptr) {
            *out_detail = "GTA VI 1.0.2.1 (game_scarlett_master.exe) image not mapped yet";
        }
        return HookInstallResult::GameImageNotFound;
    }

    // Verify fiDeviceLocal::sm_Instance has completed static initialization
    const uintptr_t local_inst_addr = base + kRvaLocalDeviceInst;
    const uintptr_t expected_vt = base + kRvaLocalDeviceVtable;
    uintptr_t observed_vt = 0u;
    if (!safe_read_bytes(local_inst_addr, &observed_vt, sizeof(observed_vt)) ||
        observed_vt != expected_vt) {
        if (out_detail != nullptr) {
            *out_detail = "fiDeviceLocal::sm_Instance vtable not initialized yet";
        }
        return HookInstallResult::LocalDeviceNotReady;
    }

    // Verify all 81 vtable slots of fiDeviceLocal are readable
    std::array<void*, kFiDeviceVtableSlotCount> vt_probe{};
    if (!safe_read_bytes(expected_vt, vt_probe.data(), sizeof(vt_probe))) {
        if (out_detail != nullptr) {
            *out_detail = "fiDeviceLocal vtable unreadable";
        }
        return HookInstallResult::LocalDeviceNotReady;
    }

    // Verify exact 16-byte GetDevice thunk prologue before patching
    const uintptr_t thunk_addr = base + kRvaGetDeviceThunk;
    std::array<uint8_t, 16u> observed_thunk{};
    if (!safe_read_bytes(thunk_addr, observed_thunk.data(), observed_thunk.size()) ||
        observed_thunk != kExpectedGetDeviceThunk) {
        if (out_detail != nullptr) {
            *out_detail = "fiDevice::GetDevice thunk prologue mismatch at RVA 0x00968480";
        }
        return HookInstallResult::PrologueMismatch;
    }

    // Bind our 81-slot LooseFileDevice wrapper to fiDeviceLocal::sm_Instance
    auto* local_dev = reinterpret_cast<FiDeviceObject*>(local_inst_addr);
    if (!g_hook.loose_device.bind(local_dev, index, log_fn, log_user)) {
        if (out_detail != nullptr) {
            *out_detail = "failed to bind LooseFileDevice to fiDeviceLocal";
        }
        return HookInstallResult::LocalDeviceNotReady;
    }

    g_hook.game_base = base;
    g_hook.patch_addr = reinterpret_cast<void*>(thunk_addr);
    g_hook.original_body = reinterpret_cast<GetDeviceFn>(base + kRvaGetDeviceBody);
    g_hook.saved_bytes = observed_thunk;
    g_hook.index = index;

    DWORD old_protect = 0u;
    if (!VirtualProtect(g_hook.patch_addr, g_hook.saved_bytes.size(),
                        PAGE_EXECUTE_READWRITE, &old_protect)) {
        g_hook.loose_device.unbind();
        if (out_detail != nullptr) {
            *out_detail = "VirtualProtect(RWX) failed on fiDevice::GetDevice thunk";
        }
        return HookInstallResult::ProtectFailed;
    }

    g_hook.installed.store(true, std::memory_order_release);
    write_abs_jmp16(static_cast<uint8_t*>(g_hook.patch_addr),
                    reinterpret_cast<uintptr_t>(&get_device_detour));
    (void)FlushInstructionCache(GetCurrentProcess(),
                                g_hook.patch_addr,
                                g_hook.saved_bytes.size());

    DWORD restore_unused = 0u;
    (void)VirtualProtect(g_hook.patch_addr, g_hook.saved_bytes.size(),
                         old_protect, &restore_unused);

    if (out_detail != nullptr) {
        *out_detail = "hooked rage::fiDevice::GetDevice (RVA 0x00968480 -> body 0x00968490)";
    }
    return HookInstallResult::Installed;
#endif
}

bool FiDeviceHook::uninstall() noexcept {
#if VISE_VFS_WIN64
    if (!g_hook.installed.exchange(false, std::memory_order_acq_rel)) {
        return true;
    }
    if (g_hook.patch_addr != nullptr) {
        DWORD old_protect = 0u;
        if (VirtualProtect(g_hook.patch_addr, g_hook.saved_bytes.size(),
                           PAGE_EXECUTE_READWRITE, &old_protect)) {
            std::memcpy(g_hook.patch_addr, g_hook.saved_bytes.data(), g_hook.saved_bytes.size());
            (void)FlushInstructionCache(GetCurrentProcess(),
                                        g_hook.patch_addr,
                                        g_hook.saved_bytes.size());
            DWORD restore_unused = 0u;
            (void)VirtualProtect(g_hook.patch_addr, g_hook.saved_bytes.size(),
                                 old_protect, &restore_unused);
        }
    }

    // Drain any in-flight GetDevice detour calls (bounded wait)
    for (int i = 0; i < 100 && g_hook.in_flight.load(std::memory_order_acquire) > 0u; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    const bool wrapper_drained = g_hook.loose_device.unbind();
    g_hook.patch_addr = nullptr;
    const bool detour_drained = g_hook.in_flight.load(std::memory_order_acquire) == 0u;
    if (detour_drained) {
        g_hook.original_body = nullptr;
        g_hook.index = nullptr;
    }
    g_hook.game_base = 0u;
    return detour_drained && wrapper_drained;
#else
    return true;
#endif
}

bool FiDeviceHook::installed() const noexcept {
#if VISE_VFS_WIN64
    return g_hook.installed.load(std::memory_order_acquire);
#else
    return false;
#endif
}

uintptr_t FiDeviceHook::game_image_base() const noexcept {
#if VISE_VFS_WIN64
    return g_hook.game_base;
#else
    return 0u;
#endif
}

} // namespace vise_vfs
