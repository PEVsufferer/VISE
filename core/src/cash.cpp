#include <vise/cash.hpp>

#include <vise/fault_guard.hpp>

#include <algorithm>
#include <cstdio>
#include <cstring>

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#endif

namespace vise::core {
namespace {

constexpr uintptr_t local_inventory_rva = 0x02EDE700u;
constexpr uintptr_t item_definition_rva = 0x03338D40u;
constexpr uintptr_t for_each_rva = 0x02EB7360u;
constexpr uintptr_t find_first_rva = 0x02EB7310u;
// (inventory, item name, pathset) -> the summed quantity of the matching items
constexpr uintptr_t quantity_sum_rva = 0x00B1EF00u;
// The natives' pointer checks read the script memory's base from the
// displacement of `sub rcx, [rip + d]` here.
constexpr uintptr_t script_memory_check_rva = 0x03E89870u;
constexpr std::size_t script_memory_size = 0x1000000u;

constexpr uint32_t currency_cash = 0x7C407083u;
constexpr uint32_t pathset_wallet = 0x96F2DE61u;
constexpr uint32_t pathset_bank = 0x545AA73Au;
constexpr uint32_t money_class_type = 0x8DEBFB98u;
constexpr std::size_t class_type_offset = 0x18u;

struct CodeCheck {
    uintptr_t rva;
    std::size_t size;
    unsigned char bytes[8];
};

constexpr CodeCheck code_checks[] = {
    {local_inventory_rva, 8, {0x48, 0x8B, 0x05, 0x31, 0x87, 0xC7, 0x07, 0x48}},
    {item_definition_rva, 8, {0x56, 0x48, 0x8B, 0x05, 0x58, 0xE8, 0x87, 0x07}},
    {for_each_rva, 8, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC}},
    {find_first_rva, 8, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x8B, 0x41, 0x08}},
    {quantity_sum_rva, 7, {0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0xA0}},
    {script_memory_check_rva, 3, {0x48, 0x2B, 0x0D}},
};

struct InventoryItem {
    uint8_t pad[0x18];
    int64_t quantity;
};
static_assert(offsetof(InventoryItem, quantity) == 0x18);

// The context the for-each hands to its callback: the callback stores the
// first item whose name hash matches into *out_item.
struct alignas(16) FindContext {
    InventoryItem** out_item;
    uint32_t key_filter;
    uint32_t name_hash;
    uint8_t pad[0x40];
    void* callback;
    uint64_t pad_tail;
};
static_assert(offsetof(FindContext, name_hash) == 0x0C);
static_assert(offsetof(FindContext, callback) == 0x50);
static_assert(sizeof(FindContext) == 0x60);

struct ResolveCall {
    uintptr_t base = 0u;
    bool matches = false;
    int32_t script_memory_disp = 0;
};

void resolve_thunk(void* user)
{
    auto& call = *static_cast<ResolveCall*>(user);
    for (const auto& check : code_checks) {
        if (std::memcmp(reinterpret_cast<const void*>(call.base + check.rva), check.bytes,
                        check.size) != 0)
            return;
    }
    std::memcpy(&call.script_memory_disp,
                reinterpret_cast<const void*>(call.base + script_memory_check_rva + 3u),
                sizeof(call.script_memory_disp));
    call.matches = true;
}

struct FindCall {
    const CashGame* game = nullptr;
    uint32_t pathset = 0u;
    InventoryItem* item = nullptr;
};

void find_thunk(void* user)
{
    auto& call = *static_cast<FindCall*>(user);
    void* const inventory = call.game->local_inventory();
    if (!inventory)
        return;
    const void* const definition = call.game->item_definition(call.pathset);
    if (!definition)
        return;
    FindContext context{};
    context.out_item = &call.item;
    context.name_hash = currency_cash;
    context.callback = call.game->find_first;
    call.game->for_each(inventory, definition, &context);
}

struct AddCall {
    InventoryItem* item = nullptr;
    int64_t delta = 0;
    int64_t balance = -1;
};

void add_thunk(void* user)
{
    auto& call = *static_cast<AddCall*>(user);
    const int64_t current = std::clamp<int64_t>(call.item->quantity, 0, cash_max_balance);
    int64_t target = current;
    if (call.delta > 0)
        target = current > cash_max_balance - call.delta ? cash_max_balance : current + call.delta;
    else if (call.delta < 0)
        target = call.delta < -current ? 0 : current + call.delta;
    if (call.delta != 0)
        call.item->quantity = target;
    call.balance = call.item->quantity;
}

struct TotalsCall {
    const CashGame* game = nullptr;
    int64_t wallet = 0;
    int64_t bank = 0;
    bool ok = false;
};

void totals_thunk(void* user)
{
    auto& call = *static_cast<TotalsCall*>(user);
    void* const inventory = call.game->local_inventory();
    if (!inventory)
        return;
    call.wallet = call.game->quantity_sum(inventory, currency_cash, pathset_wallet);
    call.bank = call.game->quantity_sum(inventory, currency_cash, pathset_bank);
    call.ok = true;
}

bool money_totals(const CashGame& game, int64_t& wallet, int64_t& bank) noexcept
{
    TotalsCall call{&game};
    if (invoke_guarded(totals_thunk, &call).faulted || !call.ok)
        return false;
    wallet = call.wallet;
    bank = call.bank;
    return true;
}

#ifdef _WIN32
bool readable(const void* address, std::size_t size, uintptr_t* region_end) noexcept
{
    MEMORY_BASIC_INFORMATION info{};
    if (VirtualQuery(address, &info, sizeof(info)) == 0)
        return false;
    const uintptr_t end = reinterpret_cast<uintptr_t>(info.BaseAddress) + info.RegionSize;
    if (region_end)
        *region_end = end;
    constexpr DWORD readable_pages =
        PAGE_READONLY | PAGE_READWRITE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE;
    return info.State == MEM_COMMIT && (info.Protect & readable_pages) != 0 &&
           (info.Protect & PAGE_GUARD) == 0 && reinterpret_cast<uintptr_t>(address) + size <= end;
}
#else
// Off Windows (the test host) the script memory is one readable range.
bool readable(const void*, std::size_t, uintptr_t* region_end) noexcept
{
    if (region_end)
        *region_end = UINTPTR_MAX;
    return true;
}
#endif

// The wallet cell sits right after the object's class pointer.
bool money_object(const int32_t* wallet_cell) noexcept
{
    const uint8_t* klass = nullptr;
    std::memcpy(&klass, reinterpret_cast<const uint8_t*>(wallet_cell) - sizeof(klass), sizeof(klass));
    if (reinterpret_cast<uintptr_t>(klass) < 0x10000u ||
        !readable(klass + class_type_offset, sizeof(uint32_t), nullptr))
        return false;
    uint32_t type = 0u;
    std::memcpy(&type, klass + class_type_offset, sizeof(type));
    return type == money_class_type;
}

struct SearchCall {
    const CashGame* game = nullptr;
    int32_t wallet = 0;
    int32_t bank = 0;
    uint64_t field = 0u;
};

// Walks the script memory for the money object holding these totals.
void search_thunk(void* user)
{
    auto& call = *static_cast<SearchCall*>(user);
    const uintptr_t start = *call.game->script_memory;
    if (start == 0u)
        return;
    const uintptr_t stop = start + call.game->script_memory_size;
    uintptr_t at = start;
    while (at < stop) {
        uintptr_t region_end = 0u;
        const bool ok = readable(reinterpret_cast<const void*>(at), sizeof(int32_t), &region_end);
        if (region_end <= at)
            return;
        const uintptr_t end = std::min(region_end, stop);
        if (ok) {
            const auto* cells = reinterpret_cast<const int32_t*>(at);
            const std::size_t count = (end - at) / sizeof(int32_t);
            // The wallet is 8-byte aligned, after the 8-byte class pointer.
            for (std::size_t i = 2u; i + 1u < count; i += 2u) {
                if (cells[i] == call.wallet && cells[i + 1u] == call.bank && money_object(cells + i)) {
                    call.field = reinterpret_cast<uintptr_t>(cells + i + 1u);
                    return;
                }
            }
        }
        at = end;
    }
}

struct DisplayCall {
    const CashGame* game = nullptr;
    uint64_t field = 0u;
    int32_t wallet_before = 0;
    int32_t bank_before = 0;
    int32_t wallet_after = 0;
    int32_t bank_after = 0;
    bool matched = false;
};

bool matches_display(const DisplayCall& call) noexcept
{
    const uintptr_t start = *call.game->script_memory;
    constexpr auto header_size = sizeof(uintptr_t) + sizeof(int32_t);
    const auto size = call.game->script_memory_size;
    if (start == 0u || call.field < start || size < header_size + sizeof(int32_t) ||
        call.field - start < header_size || call.field - start > size - sizeof(int32_t))
        return false;
    const auto* const bank = reinterpret_cast<const int32_t*>(call.field);
    const auto* const wallet = bank - 1;
    return *wallet == call.wallet_before && *bank == call.bank_before && money_object(wallet);
}

void check_display_thunk(void* user)
{
    auto& call = *static_cast<DisplayCall*>(user);
    call.matched = matches_display(call);
}

void write_display_thunk(void* user)
{
    auto& call = *static_cast<DisplayCall*>(user);
    if (!matches_display(call))
        return;
    const int32_t totals[] = {call.wallet_after, call.bank_after};
    std::memcpy(reinterpret_cast<void*>(call.field - sizeof(int32_t)), totals, sizeof(totals));
    call.matched = true;
}

// The display's bank field while it holds both totals; 0 when none does.
uint64_t find_money_field(CashNative& native, int64_t wallet, int64_t bank) noexcept
{
    if (!native.game.script_memory || wallet < 0 || bank < 0 || wallet > cash_max_balance ||
        bank > cash_max_balance)
        return 0u;
    const uint64_t last = native.money_field.load(std::memory_order_acquire);
    if (last != 0u) {
        DisplayCall display{&native.game, last, static_cast<int32_t>(wallet),
                            static_cast<int32_t>(bank)};
        if (!invoke_guarded(check_display_thunk, &display).faulted && display.matched)
            return last;
        native.money_field.store(0u, std::memory_order_release);
    }
    SearchCall search{&native.game, static_cast<int32_t>(wallet), static_cast<int32_t>(bank)};
    if (invoke_guarded(search_thunk, &search).faulted)
        return 0u;
    native.money_field.store(search.field, std::memory_order_release);
    return search.field;
}

void log_line(const CashNative& native, bool warn, const char* format, long long a, long long b) noexcept
{
    if (!native.log)
        return;
    char line[160] = {};
    std::snprintf(line, sizeof(line), format, a, b);
    native.log(warn, line);
}

// After a booking: the new totals into the money display, when it held the old ones.
void refresh_money_display(CashNative& native, int64_t wallet_before, int64_t bank_before) noexcept
{
    int64_t wallet = 0;
    int64_t bank = 0;
    if (!money_totals(native.game, wallet, bank) || (wallet == wallet_before && bank == bank_before))
        return;
    const uint64_t field = find_money_field(native, wallet_before, bank_before);
    if (field == 0u) {
        log_line(native, false, "VISE::_ADD_CASH: money display not refreshed (none held %lld / %lld)",
                 wallet_before, bank_before);
        return;
    }
    DisplayCall display{&native.game,
                        field,
                        static_cast<int32_t>(wallet_before),
                        static_cast<int32_t>(bank_before),
                        static_cast<int32_t>(std::clamp<int64_t>(wallet, 0, cash_max_balance)),
                        static_cast<int32_t>(std::clamp<int64_t>(bank, 0, cash_max_balance))};
    const bool written = !invoke_guarded(write_display_thunk, &display).faulted && display.matched;
    if (!written)
        native.money_field.store(0u, std::memory_order_release);
    bool ok = written && native.notify_field;
    if (ok && wallet != wallet_before)
        ok = native.notify_field(field - 4u);
    if (ok && bank != bank_before)
        ok = native.notify_field(field);
    if (!ok)
        log_line(native, true, "VISE::_ADD_CASH: money display refresh failed (%lld / %lld)", wallet, bank);
}

} // namespace

const char* resolve_cash(uintptr_t image_base, CashGame& out) noexcept
{
    if (image_base == 0u)
        return "no image base";
    ResolveCall call{image_base};
    if (invoke_guarded(resolve_thunk, &call).faulted)
        return "the inventory code could not be read";
    if (!call.matches)
        return "the inventory code's bytes differ from 1.0.2.1";
    out.local_inventory = reinterpret_cast<void* (*)()>(image_base + local_inventory_rva);
    out.item_definition = reinterpret_cast<const void* (*)(uint32_t)>(image_base + item_definition_rva);
    out.for_each = reinterpret_cast<void (*)(void*, const void*, void*)>(image_base + for_each_rva);
    out.find_first = reinterpret_cast<void*>(image_base + find_first_rva);
    out.quantity_sum =
        reinterpret_cast<int64_t (*)(void*, uint32_t, uint32_t)>(image_base + quantity_sum_rva);
    out.script_memory = reinterpret_cast<const uintptr_t*>(
        image_base + script_memory_check_rva + 7u + static_cast<int64_t>(call.script_memory_disp));
    out.script_memory_size = script_memory_size;
    return nullptr;
}

vise_status_t cash_native(void* user, NativeCallContext& ctx) noexcept
{
    auto* const native = static_cast<CashNative*>(user);
    if (!native || !native->game.local_inventory || !native->game.item_definition ||
        !native->game.for_each || !native->game.quantity_sum)
        return VISE_ERR_UNAVAILABLE;
    if (ctx.arg_count != cash_native_args)
        return VISE_ERR_INVALID_ARG;
    const auto pathset = static_cast<uint32_t>(ctx.arg_u64(0));
    const int64_t delta = ctx.arg_i64(1);
    int64_t wallet_before = 0;
    int64_t bank_before = 0;
    const bool shown = delta != 0 && (pathset == pathset_wallet || pathset == pathset_bank) &&
                       money_totals(native->game, wallet_before, bank_before);
    FindCall find{&native->game, pathset};
    int64_t balance = -1;
    if (!invoke_guarded(find_thunk, &find).faulted && find.item) {
        AddCall add{find.item, delta};
        if (!invoke_guarded(add_thunk, &add).faulted) {
            balance = add.balance;
            if (shown)
                refresh_money_display(*native, wallet_before, bank_before);
        }
    }
    ctx.set_return_i64(balance);
    return VISE_OK;
}

} // namespace vise::core
