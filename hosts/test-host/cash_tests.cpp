#include <vise/cash.hpp>

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

using namespace vise::core;

namespace {

#define CHECK(expr)                                                                   \
    do {                                                                              \
        if (!(expr)) {                                                                \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #expr); \
            return false;                                                             \
        }                                                                             \
    } while (0)

constexpr uint32_t wallet = 0x96F2DE61u;
constexpr uint32_t bank = 0x545AA73Au;
constexpr uint32_t stash = 0xA1768710u;
constexpr uint32_t currency_cash = 0x7C407083u;

struct Item {
    uint8_t pad[0x18]{};
    int64_t quantity = 0;
};

struct Fake {
    int inventory = 0;
    bool has_inventory = true;
    Item wallet_item{};
    Item bank_item{};
    int wallet_def = 0;
    int bank_def = 0;
    std::vector<uint64_t> notified;
    std::vector<std::string> lines;
    // Script memory: a money object (class pointer, wallet, bank) among other cells.
    alignas(8) std::array<int32_t, 64> memory{};
    alignas(8) std::array<uint8_t, 0x20> money_class{};
    uintptr_t memory_base = 0u;
};

Fake g;

void* fake_inventory()
{
    return g.has_inventory ? &g.inventory : nullptr;
}

const void* fake_definition(uint32_t pathset)
{
    if (pathset == wallet)
        return &g.wallet_def;
    if (pathset == bank)
        return &g.bank_def;
    return nullptr;
}

// The context's first field is where the first matching item goes.
void fake_for_each(void* inventory, const void* definition, void* context)
{
    if (inventory != &g.inventory)
        return;
    Item** out = nullptr;
    std::memcpy(&out, context, sizeof(out));
    uint32_t name = 0u;
    std::memcpy(&name, static_cast<const uint8_t*>(context) + 0x0Cu, sizeof(name));
    if (name != currency_cash)
        return;
    if (definition == &g.wallet_def)
        *out = &g.wallet_item;
    else if (definition == &g.bank_def)
        *out = &g.bank_item;
}

int64_t fake_quantity_sum(void* inventory, uint32_t item, uint32_t pathset)
{
    if (inventory != &g.inventory || item != currency_cash)
        return 0;
    return pathset == wallet ? g.wallet_item.quantity : pathset == bank ? g.bank_item.quantity : 0;
}

bool fake_notify(uint64_t field) noexcept
{
    g.notified.push_back(field);
    return true;
}

void fake_log(bool, const char* line)
{
    g.lines.emplace_back(line);
}

// The money object at cells 10 (class pointer), 12 (wallet) and 13 (bank).
void put_money_object(int32_t shown_wallet, int32_t shown_bank)
{
    const uint32_t type = 0x8DEBFB98u;
    std::memcpy(g.money_class.data() + 0x18u, &type, sizeof(type));
    const uint8_t* klass = g.money_class.data();
    std::memcpy(&g.memory[10], &klass, sizeof(klass));
    g.memory[12] = shown_wallet;
    g.memory[13] = shown_bank;
}

void reset(CashNative& native, int64_t wallet_quantity, int64_t bank_quantity)
{
    g.has_inventory = true;
    g.wallet_item.quantity = wallet_quantity;
    g.bank_item.quantity = bank_quantity;
    g.notified.clear();
    g.lines.clear();
    g.memory.fill(0);
    // Another object with the same totals but no money class comes first.
    g.memory[4] = static_cast<int32_t>(wallet_quantity);
    g.memory[5] = static_cast<int32_t>(bank_quantity);
    put_money_object(static_cast<int32_t>(wallet_quantity), static_cast<int32_t>(bank_quantity));
    g.memory_base = reinterpret_cast<uintptr_t>(g.memory.data());
    native.game.local_inventory = &fake_inventory;
    native.game.item_definition = &fake_definition;
    native.game.for_each = &fake_for_each;
    native.game.find_first = nullptr;
    native.game.quantity_sum = &fake_quantity_sum;
    native.game.script_memory = &g.memory_base;
    native.game.script_memory_size = sizeof(g.memory);
    native.notify_field = &fake_notify;
    native.log = &fake_log;
    native.money_field.store(0u);
}

int64_t add_cash(CashNative& native, uint32_t pathset, int64_t delta, vise_status_t* status = nullptr)
{
    NativeCallContext ctx;
    ctx.push_u64(pathset);
    ctx.push_i64(delta);
    const vise_status_t result = cash_native(&native, ctx);
    if (status)
        *status = result;
    return result == VISE_OK ? ctx.return_i64() : -2;
}

uint64_t cell_address(std::size_t index)
{
    return reinterpret_cast<uintptr_t>(&g.memory[index]);
}

bool test_wallet_booking_refreshes_display()
{
    CashNative native;
    reset(native, 100, 500);
    CHECK(add_cash(native, wallet, 50) == 150);
    CHECK(g.wallet_item.quantity == 150);
    CHECK(g.memory[12] == 150 && g.memory[13] == 500);
    CHECK(g.memory[4] == 100); // the look-alike without the money class is left alone
    CHECK(g.notified.size() == 1u && g.notified[0] == cell_address(12));
    CHECK(native.money_field.load() == cell_address(13));
    return true;
}

bool test_bank_takes_and_clamps()
{
    CashNative native;
    reset(native, 100, 500);
    CHECK(add_cash(native, bank, -1000) == 0);
    CHECK(g.bank_item.quantity == 0);
    CHECK(g.memory[12] == 100 && g.memory[13] == 0);
    CHECK(g.notified.size() == 1u && g.notified[0] == cell_address(13));
    CHECK(add_cash(native, bank, cash_max_balance) == cash_max_balance);
    CHECK(add_cash(native, bank, 5) == cash_max_balance);
    CHECK(g.memory[13] == cash_max_balance);
    CHECK(add_cash(native, bank, std::numeric_limits<int64_t>::min()) == 0);
    CHECK(g.bank_item.quantity == 0);
    return true;
}

bool test_zero_delta_only_reads()
{
    CashNative native;
    reset(native, 100, 500);
    CHECK(add_cash(native, bank, 0) == 500);
    CHECK(g.bank_item.quantity == 500);
    CHECK(g.notified.empty());
    return true;
}

bool test_missing_bucket_or_inventory()
{
    CashNative native;
    reset(native, 100, 500);
    CHECK(add_cash(native, stash, 10) == -1);
    g.has_inventory = false;
    CHECK(add_cash(native, wallet, 10) == -1);
    CHECK(g.wallet_item.quantity == 100);
    CHECK(g.notified.empty());
    return true;
}

bool test_display_not_holding_totals_is_left_alone()
{
    CashNative native;
    reset(native, 100, 500);
    put_money_object(90, 500); // the display shows something else
    g.memory[4] = 0;
    CHECK(add_cash(native, wallet, 50) == 150);
    CHECK(g.memory[12] == 90);
    CHECK(g.notified.empty());
    CHECK(g.lines.size() == 1u && g.lines[0].find("not refreshed") != std::string::npos);
    return true;
}

bool test_reused_display_field_is_left_alone()
{
    CashNative native;
    reset(native, 100, 500);
    CHECK(add_cash(native, wallet, 50) == 150);
    CHECK(native.money_field.load() == cell_address(13));
    g.memory[10] = 0;
    g.memory[11] = 0;

    CHECK(add_cash(native, wallet, 50) == 200);
    CHECK(g.memory[12] == 150 && g.memory[13] == 500);
    CHECK(g.notified.size() == 1u);
    CHECK(native.money_field.load() == 0u);
    return true;
}

bool test_args_and_unresolved()
{
    CashNative native;
    vise_status_t status = VISE_OK;
    CHECK(add_cash(native, wallet, 1, &status) == -2 && status == VISE_ERR_UNAVAILABLE);
    reset(native, 100, 500);
    NativeCallContext ctx;
    ctx.push_u64(wallet);
    CHECK(cash_native(&native, ctx) == VISE_ERR_INVALID_ARG);
    alignas(16) std::array<uint8_t, 64> image{};
    CashGame game{};
    CHECK(resolve_cash(0u, game) != nullptr);
    CHECK(resolve_cash(reinterpret_cast<uintptr_t>(image.data()) - 0x2EDE700u, game) != nullptr);
    CHECK(game.local_inventory == nullptr);
    return true;
}

} // namespace

int main()
{
    struct Test {
        const char* name;
        bool (*fn)();
    };
    const Test tests[] = {
        {"wallet_booking_refreshes_display", test_wallet_booking_refreshes_display},
        {"bank_takes_and_clamps", test_bank_takes_and_clamps},
        {"zero_delta_only_reads", test_zero_delta_only_reads},
        {"missing_bucket_or_inventory", test_missing_bucket_or_inventory},
        {"display_not_holding_totals_is_left_alone", test_display_not_holding_totals_is_left_alone},
        {"reused_display_field_is_left_alone", test_reused_display_field_is_left_alone},
        {"args_and_unresolved", test_args_and_unresolved},
    };
    int failed = 0;
    for (const auto& test : tests) {
        const bool ok = test.fn();
        std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", test.name);
        if (!ok)
            ++failed;
    }
    return failed == 0 ? 0 : 1;
}
