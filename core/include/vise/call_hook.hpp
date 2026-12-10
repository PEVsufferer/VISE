#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace vise::core {

// Windows x64 hook for a single E8 rel32 call. Only its four displacement
// bytes change. A detour outside rel32 range gets a nearby jump stub.
//
// The four displacement bytes (at site + 1) must lie within one aligned 8-byte
// word; a split operand is refused without changing the bytes, page
// protections, or out_original. Install and uninstall write them in one atomic
// compare-exchange with the other threads in the process snapshot suspended,
// retrying up to 50 times if any is inside the five bytes, past the opcode.
// Threads started after the snapshot are outside the suspension guarantee.
// The caller must serialize hook changes and keep the code mapped.
class CallHook {
public:
    static constexpr std::size_t patch_len = 5u;

    CallHook() noexcept = default;
    ~CallHook() noexcept;

    CallHook(const CallHook&) = delete;
    CallHook& operator=(const CallHook&) = delete;

    // All five expected bytes must match. Publishes the original call target
    // before patching so the detour can call it. Failed installs leave the
    // output alone, unless the new displacement was already written and only
    // restoring page protection or flushing the instruction cache failed; in
    // that case install() returns false while keeping out_original published
    // and any jump stub mapped. Keep the output and detour alive for in-flight
    // calls.
    bool install(void* site, void* detour, std::span<const uint8_t, patch_len> expected_call,
                 std::atomic<void*>& out_original, std::string* out_error = nullptr);

    // Restores the operand only while the whole call still matches this hook.
    // Returns false if restoring page protection or flushing the instruction
    // cache fails. The original target stays published and any live stub stays
    // mapped.
    bool uninstall() noexcept;

    bool installed() const noexcept { return site_ != nullptr; }

private:
    uint8_t* site_ = nullptr;
    struct {
        std::array<uint8_t, patch_len> original{};
        std::array<uint8_t, patch_len> patched{};
    } bytes_;
};

} // namespace vise::core
