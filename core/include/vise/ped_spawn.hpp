#pragma once

// VISE::_CREATE_PED: asks the game to create one ped at a position, through
// the same PED::_CREATE_PED_OUTFIT path vise-menu uses. The game queues the
// spawn; this call only submits it and does not block. It cannot return or
// identify the ped: polling GET_CLOSEST_PED and comparing GET_ENTITY_MODEL can
// select an existing ped of the same model, so that poll is not proof of the
// ped this call created.
//
// Why this exists: the spawn is only useful while the player is close enough
// to see it. A world can keep a hundred people in its books, spawn the two or
// three near the player, and let the rest live in the simulation alone.
//
// Lua:
//   local ok = vise.native.call("VISE::_CREATE_PED", "u64,v3,f32->i32",
//                               model_hash, x, y, z, heading_radians)
//   model_hash   the model's 64-bit hash as a hex string ("0x...") or number
//   x, y         must satisfy |x| < 32768 and |y| < 32768 (the game's bound)
//   returns      1 when the game queued the request, 0 when it did not
//
// The ped arrives as a normal ambient ped. This call supplies no handle, so a
// caller can only make it a mission entity or delete it when it already has
// that handle from another source. The model is requested from streaming
// first; a model that is still loading simply arrives later, so callers may
// retry.

#include <vise.h>
#include <vise/fault_guard.hpp>
#include <vise/native_registry.hpp>

#include <array>
#include <atomic>
#include <cstdint>

namespace vise::core {

inline constexpr uint64_t ped_spawn_native_hash = 0x5649534550454431ull; // "VISEPED1"
inline constexpr const char* ped_spawn_native_name = "VISE::_CREATE_PED";
inline constexpr uint32_t ped_spawn_native_args = 4u; // model + v3 + heading

// GTA VI native handlers take a context of two qword arrays. The same shape is
// in core_dll.cpp; the offline fixtures use this layout as well.
struct PedSpawnCall {
    uint64_t* args;
    uint64_t* result;
    int32_t arg_count;
    int32_t reserved;
};

// The game functions the native calls, at their addresses in the running game
// (or fakes, in tests). Both are GTA VI native handlers: void(ctx*) where ctx
// points at 32-byte-aligned arg/result qword arrays.
struct PedSpawnGame {
    void* request_model = nullptr; // STREAMING::REQUEST_MODEL (model)
    void* create_ped = nullptr;    // PED::_CREATE_PED_OUTFIT (13 cells)
};

// What the native needs at run time; `user` of ped_spawn_native.
struct PedSpawnNative {
    PedSpawnGame game{};
    // Production path: the core's game-native dispatcher. The spawn must go
    // through it with PED::_CREATE_PED_OUTFIT_VARIANT and the current script's
    // ped task token; calling the handler directly returns a small task handle
    // (not a pinned pointer) and the next heap scan crashes.
    NativeRegistry* natives = nullptr;
    // Returns the current script program's ped task token, or 0. A spawn with
    // no token is refused rather than submitted.
    uint32_t (*find_ped_task_token)() noexcept = nullptr;
    // True on a thread where the game's functions may be called (the game
    // script thread). Required.
    bool (*thread_ready)() noexcept = nullptr;
    // Pins the async task object returned by the create call into `holder`, so
    // the collector keeps it alive until the spawn finishes. The title's own
    // menu does the same; an unpinned task is collected while the async spawn
    // still uses it and the next heap scan crashes. Optional: tests leave it
    // null and skip pinning.
    void (*pin_task)(void* holder, void* task) = nullptr;
    // Owned and serviced on the script thread. A collector can move a task,
    // so only its handle and owning table survive across ticks.
    struct Holder {
        std::array<uint32_t, 4> words{};
        uintptr_t collector = 0u;
    };
    std::array<Holder, 32> holders{};
    uintptr_t (*collector)() noexcept = nullptr;
    bool (*finished)(uintptr_t collector, uint32_t handle) noexcept = nullptr;
    void (*unpin_task)(void*, void*) = nullptr;
    std::atomic<bool> stopping{false};
    std::atomic<std::size_t> pending{0u};
    // Told about a fault in one call ("request_model", "create_ped", "pin_task").
    // Optional.
    void (*on_fault)(const char* step, const void* target,
                     const FaultReport& report) noexcept = nullptr;
    // Set after any fault: the native then refuses every call.
    std::atomic<bool> disabled{false};
};

void collect_ped_tasks(PedSpawnNative& native) noexcept;

vise_status_t ped_spawn_native(void* user, NativeCallContext& ctx) noexcept;

} // namespace vise::core
