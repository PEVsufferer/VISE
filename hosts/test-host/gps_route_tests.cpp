// VISE::_START_GPS_ROUTE against fake PATH natives that read the params the way
// the game's handlers do: through a reference to a cell holding the struct.

#include <vise/gps_route.hpp>

#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

using namespace vise::core;

#define CHECK(...)                                                                \
    do {                                                                          \
        if (!(__VA_ARGS__)) {                                                     \
            std::fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #__VA_ARGS__); \
            return false;                                                         \
        }                                                                         \
    } while (false)

struct Seen {
    int inits = 0;
    int starts = 0;
    uint32_t slot = 0xFFFFFFFFu;
    uint32_t colour = 0u;
    uint32_t flags = 0u;
    uint64_t settings = 1u;
    uint64_t type_hash = 0u;
    bool point_aligned = false;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    uint64_t entity_lo = 0u, entity_hi = 0u;
};

Seen g_seen;

unsigned char* params_of(NativeCallContext& ctx)
{
    const auto* cell = static_cast<const uint64_t*>(ctx.arg_ptr(0));
    return reinterpret_cast<unsigned char*>(static_cast<std::uintptr_t>(*cell));
}

template <typename T>
T read_at(const unsigned char* base, std::size_t offset)
{
    T value{};
    std::memcpy(&value, base + offset, sizeof(value));
    return value;
}

vise_status_t fake_init(void*, NativeCallContext& ctx) noexcept
{
    ++g_seen.inits;
    unsigned char* p = params_of(ctx);
    const uint32_t zero = 0u, red = 0x333FC632u;
    std::memcpy(p + 0x08, &zero, 4);
    std::memcpy(p + 0x1C, &red, 4);
    p[0x20] |= 0x04u;
    return VISE_OK;
}

vise_status_t fake_start(void*, NativeCallContext& ctx) noexcept
{
    ++g_seen.starts;
    const unsigned char* p = params_of(ctx);
    g_seen.slot = read_at<uint32_t>(p, 0x08);
    g_seen.colour = read_at<uint32_t>(p, 0x1C);
    g_seen.flags = read_at<uint32_t>(p, 0x20);
    g_seen.settings = read_at<uint64_t>(p, 0x28);
    const auto* target =
        reinterpret_cast<const unsigned char*>(static_cast<std::uintptr_t>(read_at<uint64_t>(p, 0x30)));
    const auto* header =
        reinterpret_cast<const unsigned char*>(static_cast<std::uintptr_t>(read_at<uint64_t>(target, 0)));
    g_seen.type_hash = read_at<uint64_t>(header, 0x10);
    g_seen.point_aligned = (reinterpret_cast<std::uintptr_t>(target + 8) % 16u) == 0u;
    g_seen.x = read_at<float>(target, 0x08);
    g_seen.y = read_at<float>(target, 0x0C);
    g_seen.z = read_at<float>(target, 0x10);
    g_seen.entity_lo = read_at<uint64_t>(target, 0x18);
    g_seen.entity_hi = read_at<uint64_t>(target, 0x20);
    return VISE_OK;
}

NativeCallContext route_call(int32_t slot, uint32_t colour, uint32_t flags, float x, float y,
                             float z, uint64_t lo, uint64_t hi)
{
    NativeCallContext ctx{};
    ctx.push_i32(slot);
    ctx.push_u64(colour);
    ctx.push_u64(flags);
    ctx.push_u64(static_cast<uint64_t>(std::bit_cast<uint32_t>(x)) |
                 (static_cast<uint64_t>(std::bit_cast<uint32_t>(y)) << 32u));
    ctx.push_u64(std::bit_cast<uint32_t>(z));
    ctx.push_u64(lo);
    ctx.push_u64(hi);
    return ctx;
}

bool setup(NativeRegistry& registry, GpsRouteNative& native)
{
    g_seen = {};
    native.natives = &registry;
    return registry.register_native(gps_route_init_params_hash, &fake_init, nullptr, "init") ==
               VISE_OK &&
           registry.register_native(gps_route_start_hash, &fake_start, nullptr, "start") == VISE_OK;
}

bool test_fills_params_and_target()
{
    NativeRegistry registry{};
    GpsRouteNative native{};
    CHECK(setup(registry, native));
    NativeCallContext ctx = route_call(2, 0x0490DEB3u, 9u, 10.5f, -20.25f, 3.0f, 0x1111u, 0x2222u);
    CHECK(gps_route_native(&native, ctx) == VISE_OK);
    CHECK(ctx.return_i32() == 1);
    CHECK(g_seen.inits == 1 && g_seen.starts == 1);
    CHECK(g_seen.slot == 2u);
    CHECK(g_seen.colour == 0x0490DEB3u);
    CHECK(g_seen.flags == 9u);
    CHECK(g_seen.settings == 0u);
    CHECK(g_seen.type_hash == gps_route_target_point_or_entity_type);
    CHECK(g_seen.point_aligned);
    CHECK(g_seen.x == 10.5f && g_seen.y == -20.25f && g_seen.z == 3.0f);
    CHECK(g_seen.entity_lo == 0x1111u && g_seen.entity_hi == 0x2222u);
    return true;
}

bool test_zero_keeps_defaults()
{
    NativeRegistry registry{};
    GpsRouteNative native{};
    CHECK(setup(registry, native));
    NativeCallContext ctx = route_call(0, 0u, 0u, 1.0f, 2.0f, 3.0f, 0u, 0u);
    CHECK(gps_route_native(&native, ctx) == VISE_OK);
    CHECK(g_seen.colour == 0x333FC632u);
    CHECK(g_seen.flags == 4u);
    CHECK(g_seen.entity_lo == 0u && g_seen.entity_hi == 0u);
    return true;
}

bool test_bad_slot_touches_nothing()
{
    NativeRegistry registry{};
    GpsRouteNative native{};
    CHECK(setup(registry, native));
    NativeCallContext ctx = route_call(256, 0u, 0u, 0.0f, 0.0f, 0.0f, 0u, 0u);
    CHECK(gps_route_native(&native, ctx) == VISE_ERR_INVALID_ARG);
    NativeCallContext neg = route_call(-1, 0u, 0u, 0.0f, 0.0f, 0.0f, 0u, 0u);
    CHECK(gps_route_native(&native, neg) == VISE_ERR_INVALID_ARG);
    CHECK(g_seen.inits == 0 && g_seen.starts == 0);
    return true;
}

bool test_failed_start_reports_incomplete_dispatch()
{
    NativeRegistry registry{};
    GpsRouteNative native{&registry};
    g_seen = {};
    const auto fail_start = [](void*, NativeCallContext&) noexcept -> vise_status_t {
        ++g_seen.starts;
        return VISE_ERR_UNAVAILABLE;
    };
    CHECK(registry.register_native(gps_route_init_params_hash, &fake_init, nullptr, "init") ==
               VISE_OK);
    CHECK(registry.register_native(gps_route_start_hash, fail_start, nullptr, "start") == VISE_OK);
    NativeCallContext ctx = route_call(2, 0u, 0u, 1.0f, 2.0f, 3.0f, 0u, 0u);
    CHECK(gps_route_native(&native, ctx) == VISE_OK);
    CHECK(ctx.return_i32() == 0);
    CHECK(g_seen.inits == 1 && g_seen.starts == 1);
    return true;
}

bool test_missing_game_natives()
{
    NativeRegistry registry{};
    GpsRouteNative native{};
    native.natives = &registry;
    g_seen = {};
    NativeCallContext ctx = route_call(1, 0u, 0u, 0.0f, 0.0f, 0.0f, 0u, 0u);
    CHECK(gps_route_native(&native, ctx) == VISE_OK);
    CHECK(ctx.return_i32() == 0);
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
        {"fills_params_and_target", test_fills_params_and_target},
        {"zero_keeps_defaults", test_zero_keeps_defaults},
        {"bad_slot_touches_nothing", test_bad_slot_touches_nothing},
        {"missing_game_natives", test_missing_game_natives},
        {"failed_start_reports_incomplete_dispatch", test_failed_start_reports_incomplete_dispatch},
    };
    int failed = 0;
    for (const auto& test : tests) {
        const bool ok = test.fn();
        std::printf("%s: %s\n", test.name, ok ? "ok" : "FAILED");
        if (!ok)
            ++failed;
    }
    return failed == 0 ? 0 : 1;
}
