#pragma once

#include "stream_index.hpp"

#include <cstdint>
#include <string>

namespace vise_vfs {

enum class StreamHookInstallResult : uint8_t {
    Installed = 0,
    AlreadyInstalled = 1,
    GameImageNotFound = 2,
    RawStreamerNotReady = 3,
    PrologueMismatch = 4,
    TrampolineAllocFailed = 5,
    ProtectFailed = 6,
    UnsupportedPlatform = 7,
};

[[nodiscard]] const char* stream_hook_result_name(StreamHookInstallResult r) noexcept;

// Runtime inline hook on GTA VI 1.0.2.1 `strPackfileManager::RegisterStreamingFile`
// (RVA 0x0258E220, exact 16-byte position-independent prologue) paired with
// `RawStreamer::sm_Instance` (RVA 0x07BC7FC0, collection 0).
//
// Enables FiveM `stream/`-style single-file overrides and brand-new add-on
// streaming asset registration from `mods/stream/` without copying `.rpf` archives.
class StreamHook {
public:
    StreamHook() = default;
    ~StreamHook() noexcept;

    StreamHook(const StreamHook&) = delete;
    StreamHook& operator=(const StreamHook&) = delete;

    // Validates the 1.0.2.1 PE64 image, verifies RawStreamer::sm_Instance vtable
    // and the 16-byte RegisterStreamingFile prologue, pre-binds scanned entries
    // from `index` into RawStreamer, and installs the trampoline hook.
    [[nodiscard]] StreamHookInstallResult install(StreamIndex* index,
                                                  StreamLogFn log_fn = nullptr,
                                                  void* log_user = nullptr,
                                                  std::string* out_detail = nullptr) noexcept;

    // Must be called on the game main/title thread (e.g. from VISE tick).
    // Binds any newly scanned Pending entries to RawStreamer, registers brand-new
    // add-on assets, safely rebinds unloaded existing slots, and skips already-loaded
    // assets without risking the 0x0258E3B2 int3 assertion.
    StreamSyncSummary sync_pending_on_main_thread(StreamIndex* index,
                                                  StreamLogFn log_fn = nullptr,
                                                  void* log_user = nullptr) noexcept;

    // Returns false if a detour call was still in flight after the bounded drain;
    // the caller must then keep alive whatever it passed to install().
    [[nodiscard]] bool uninstall() noexcept;

    [[nodiscard]] bool installed() const noexcept;
    [[nodiscard]] uintptr_t game_image_base() const noexcept;
};

} // namespace vise_vfs
