# GPS route

`VISE::_START_GPS_ROUTE` draws a route the way a story mission does: in one of the game's GPS slots, in its own colour, to a point or an entity, without touching the player's waypoint.

```lua
local COLOR_OBJECTIVE = 0x0490DEB3 -- a mission's pink
local NO_ENTITY = string.rep("\0", 16)
local SLOT = 2
local x, y, z = 120.0, -840.0, 31.0 -- the target point
local requested = false

vise.on_tick(function()
    if requested then
        return
    end
    requested = true
    local dispatched = vise.native.call("VISE::_START_GPS_ROUTE", "i32,u32,u32,v3,h->i32",
                                       SLOT, COLOR_OBJECTIVE, 0, x, y, z, NO_ENTITY)
    if dispatched == 0 then
        vise.log("The GPS route request did not complete")
    end
end)

-- later, also from a tick:
-- vise.native.call("PATH::_STOP_ROUTE_IN_GPS_SLOT", "i32->", SLOT)
```

- `slot`: the GPS slot, 0 to 255. Stop the route with `PATH::_STOP_ROUTE_IN_GPS_SLOT`. Slot 0 is the player's waypoint; a mod's own route keeps out of it.
- `colour`: a HUD colour hash (`COLOR_OBJECTIVE` `0x0490DEB3` is a mission's pink). 0 keeps the game's default.
- `flags`: the params' flag word (title scripts pass 1, 4, 9 or 11). 0 keeps the default.
- `x, y, z`: the target point, used when `entity` is 16 zero bytes or gone.
- `entity`: a 16-byte entity handle the route follows, or 16 zero bytes.
- Returns `1` when the game start call completes and `0` if VISE could not complete the initialization or start call. The game supplies no route status. A slot outside 0 to 255 or a build without `VISE::_START_GPS_ROUTE` raises a Luau error.

The native runs on the game script thread like every native.

## How it works (1.0.2.1)

`PATH::_START_SCRIPTED_GPS_ROUTE` takes a reference to a script struct whose target is a typed script object: the object's header points at a type descriptor with the type's hash at `+0x10`. Luau can build neither, so VISE fills the params through `PATH::_INIT_SCRIPTED_GPS_ROUTE_PARAMS`, then writes the slot (`+0x08`), colour (`+0x1C`), flags (`+0x20`) and a target object of the "point or entity" type (`0x97EAD593B2EF6F44`, the point read at `+0x08` with an aligned move, the entity at `+0x18`). The game copies the target while it starts the route, so nothing has to outlive the call.

Offered on `1.0.2.1` when both PATH natives are in the native map.
