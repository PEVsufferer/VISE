#pragma once

// VISE::_ADD_CASH: adds to (or takes from) one of the local player's money
// buckets and returns the new balance.
//
// Lua:
//   local balance = vise.native.call("VISE::_ADD_CASH", "u32,i64->i64", pathset, delta)
//   pathset  the bucket: 0x96F2DE61 wallet (PATHSET_PLAYER_CURRENCY),
//            0x545AA73A bank (PATHSET_PLAYER_CURRENCY_BANK),
//            0xA1768710 stash (PATHSET_PLAYER_CURRENCY_STASH)
//   delta    the amount to add; negative takes money, 0 only reads
//   returns  the new balance (clamped to 0..999,999,999), or -1 when the
//            bucket or the player's inventory is not there
//
// 1.0.2.1 has no MONEY:: natives: money is the inventory item CURRENCY_CASH
// (0x7C407083) with an int64 quantity at +0x18, one per bucket. The item is
// found through the local player's inventory, the item definition of the
// bucket and the inventory's for-each with its find-first callback, and its
// quantity is written.
//
// The money display (HUD, map, wheel menu) shows the HUD script's own copy of
// the wallet and bank totals: two int32 fields of one script object (class
// type 0x8DEBFB98 at +0x18 of its class), bank right after wallet, which the
// script moves only by the game's own bookings. After a booking VISE finds
// that object in script memory by the totals from before the booking, writes
// the new totals and notifies the UI of each changed field, as the script
// does. When no object holds the old totals nothing is written.

#include <vise.h>
#include <vise/native_registry.hpp>

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace vise::core {

inline constexpr uint64_t cash_native_hash = 0x5649534543415331ull; // "VISECAS1"
inline constexpr const char* cash_native_name = "VISE::_ADD_CASH";
inline constexpr uint32_t cash_native_args = 2u; // pathset, delta
inline constexpr int64_t cash_max_balance = 999999999;

// The game code the native calls. `for_each` hands every item of a
// definition to the callback stored in `context` (`find_first`); the
// context's first field is where the first matching item is stored.
struct CashGame {
    void* (*local_inventory)() = nullptr;
    const void* (*item_definition)(uint32_t pathset) = nullptr;
    void (*for_each)(void* inventory, const void* definition, void* context) = nullptr;
    void* find_first = nullptr;
    int64_t (*quantity_sum)(void* inventory, uint32_t item, uint32_t pathset) = nullptr;
    // Where the game keeps its script memory's base, and the memory's size.
    const uintptr_t* script_memory = nullptr;
    std::size_t script_memory_size = 0u;
};

// Null when the game's code at the functions used is what 1.0.2.1 has
// there (and `out` is filled in); else why the native is not offered.
const char* resolve_cash(uintptr_t image_base, CashGame& out) noexcept;

using CashLog = void (*)(bool warn, const char* line);
using CashNotifyField = bool (*)(uint64_t field) noexcept;

struct CashNative {
    CashGame game{};
    CashNotifyField notify_field = nullptr;
    CashLog log = nullptr;
    std::atomic<uint64_t> money_field{0u}; // the display's bank field, once found
};

vise_status_t cash_native(void* user, NativeCallContext& ctx) noexcept;

} // namespace vise::core
