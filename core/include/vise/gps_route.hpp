#pragma once

// VISE::_START_GPS_ROUTE: a route in one of the game's GPS slots, drawn like a
// mission's (own colour, not the player's waypoint), to a point or an entity.
//
// Lua:
//   local ok = vise.native.call("VISE::_START_GPS_ROUTE", "i32,u32,u32,v3,h->i32",
//                               slot, colour, flags, x, y, z, entity)
//   slot     the GPS slot (0..255); stop it with PATH::_STOP_ROUTE_IN_GPS_SLOT
//   colour   a HUD colour hash (COLOR_OBJECTIVE 0x0490DEB3 is a mission's pink);
//            0 keeps the game's default
//   flags    the params' flag word (title scripts pass 1, 4, 9 or 11); 0 keeps
//            the default
//   x, y, z  the target point, used when `entity` is all zero or gone
//   entity   a 16-byte entity handle the route follows, or 16 zero bytes
//   returns  1 when the start native ran, 0 when the init or start call did
//            not complete (not offered, or it faulted, possibly after the
//            game had begun the route). The start native returns nothing, so 1 does
//            not confirm that the game made a route. A slot outside 0..255
//            raises an error.
//
// PATH::_START_SCRIPTED_GPS_ROUTE takes a reference to a script struct whose
// target is a typed script object (its header points at a type descriptor
// with the type's hash at +0x10). Luau cannot build either, so this native
// fills the params through PATH::_INIT_SCRIPTED_GPS_ROUTE_PARAMS and hands the
// game a target object of the "point or entity" type. The game copies the
// target while starting the route, so nothing here has to outlive the call.

#include <vise.h>
#include <vise/native_registry.hpp>

#include <cstdint>

namespace vise::core {

inline constexpr uint64_t gps_route_native_hash = 0x5649534547505331ull; // "VISEGPS1"
inline constexpr const char* gps_route_native_name = "VISE::_START_GPS_ROUTE";
inline constexpr uint32_t gps_route_native_args = 7u; // slot, colour, flags, v3, handle

inline constexpr uint64_t gps_route_init_params_hash = 0x899A7A8AEDA43CE7ull;
inline constexpr uint64_t gps_route_start_hash = 0x4099BB3CF947ADCEull;
// The target kind PATH::_START_SCRIPTED_GPS_ROUTE reads as a point at +0x08
// and an entity handle at +0x18 (1.0.2.1, body at RVA 0x03C22860).
inline constexpr uint64_t gps_route_target_point_or_entity_type = 0x97EAD593B2EF6F44ull;

struct GpsRouteNative {
    NativeRegistry* natives = nullptr;
};

vise_status_t gps_route_native(void* user, NativeCallContext& ctx) noexcept;

} // namespace vise::core
