# GTA VI `1.0.2.1` — World Clock, Time Scale, Pause, Population Density, Nearby Lists & Pools (In-Game Verified)

> **Build:** `1.0.2.1` (`game_scarlett_master.exe`, Xbox Series package), offline single player, sessions 2026-12-06 to 2026-12-11.
> **Scope:** behaviour seen when the time and population natives and globals were called, written or read in the running game: channel layout, preconditions, units, what failed. The ped side of population, from disassembly, is in [ped-spawning-population-1.0.2.1.md](./ped-spawning-population-1.0.2.1.md).
> **Addresses:** RVAs are title-image RVAs (image base `0x140000000`). `image+X` is the module base plus `X`; it is the same value as the RVA, written this way when it is a data address. Heap addresses change each run and are not given.
> **Tags:** `called` = native called and the result seen or read back; `read` = memory read live, nothing written; `written` = a global was written and the effect observed; `seen` = observed on screen. Each finding carries a date; "early sessions" = 2026-12-06 to 2026-12-08.

## 1. Slow motion: the time-scale channels

`SET_TIME_SCALE` does not write one global. It writes one of seven channels and the game folds the seven into the scale the frame timer uses. Below, channel *n* is the `f32` at `image+0x6DD88F0 + 4n` (n = 0..6).

| Item | Where | Finding |
| :--- | :--- | :--- |
| `MISC::SET_TIME_SCALE` | hash `0xAF7AB7A9697D509F`, RVA `0x03E91720` | Writes its float into channel 1 (`image+0x6DD88F4`; read from code, the native's own write was not watched live). 2026-12-10 |
| Channels | seven `f32` at `image+0x6DD88F0` to `image+0x6DD8908` (step 4) | 1.0 in normal play. `read`, 2026-12-10 |
| Applied scale | `f32` at `image+0x6DF5B80` | The fold of the seven channels: the **least** of them while the `u32` at `image+0xAB778B0` is 0, the **greatest** otherwise. The frame timer uses this value. `read`, 2026-12-10 |
| Weapon wheel | channel 2 (`image+0x6DD88F8`) | Opening the wheel sets channel 2 to 0.10: applied scale 0.10, and the world timer advanced about 97 ms per real second. The lock below blocks it too, so it goes through the same guarded writer as `SET_TIME_SCALE`, but into a different channel (see Not confirmed). `read`, 2026-12-10 |
| Time-scale lock | `u32` at `image+0x98F8278` | With the lock = 1, `SET_TIME_SCALE` **returns without writing**, and the frame-timer update treats a script scale below 1.0 as real time. Holding the weapon-wheel key left channels at 1.00, applied 1.000, clock at about real time. With the lock back at 0: 0.10 and 97 ms per second. `written`, 2026-12-10 |
| Direct channel writers | channel 5 at `image+0x6DD8904` | A cinematic scale (crash / kill camera) is computed elsewhere and writes channel 5 **directly**, so the lock does **not** cover it. Not exercised in game. |

Recipe, stop script slow motion for a session:

1. Read the lock (`u32`, `image+0x98F8278`) and keep the value found.
2. Write 1; read it back.
3. Call or hold whatever slows time (the wheel works as the test); read the applied scale at `image+0x6DF5B80`: it must stay at 1.000.
4. To restore, write the value you found in step 1 (0 in vanilla play).


## 2. Pause

| Finding | Detail |
| :--- | :--- |
| Esc menu freezes the update loop, not the scripts | During the Esc pause menu `GET_FRAME_COUNT` (`0x030EFF3E882056A7`, RVA `0x03E85700`) is **frozen** while script native calls continue to arrive. `seen` and `read`, 2026-12-10 |
| Which bytes carry it | The `SET_GAME_PAUSED`-style bytes all read 0 during the menu, so the menu goes through `user_pause` at `image+0xABBE2E0` and `menu_pause` at `image+0xABBE2E1` (bytes). `read`, 2026-12-10 |
| Holding the bytes at 0 to keep the world running during the menu | **Not proven.** The one run was flawed (the probe cleared the byte many times per frame before the engine read it, so nothing paused and nothing was learned). See Not confirmed. |

## 3. Clock

| Native | Hash | RVA | Finding |
| :--- | :--- | :--- | :--- |
| `CLOCK::GET_CLOCK_HOURS` | `0x3D4E6E6637D30DF7` | `0x03CD0E10` | `() -> int`. `called`, early sessions |
| `CLOCK::GET_CLOCK_MINUTES` | `0x47DC2440B1E9DDCE` | `0x03CD0E60` | `() -> int`. `called`, early sessions |
| `CLOCK::GET_CLOCK_SECONDS` | `0x9D4A0F7F49EFE541` | `0x03CD0F00` | `() -> int`. `called`, early sessions |
| `CLOCK::SET_CLOCK_TIME` | `0x04D21127C5AD3A60` | `0x03CD69A0` | `(h, m, s, false)`: sets the time at once. `called`, early sessions |
| `MISC::GET_GAME_TIMER` | `0x582C0998B0981713` | `0x03E85810` | Millisecond timer, `u32` at `image+0xABBEF40`, written once per frame by adding the frame time. Because it accumulates, one write shifts it for good. `read` and written (+6750), 2026-12-08. Signalled traffic lights follow it; see the vehicles page. |

Numbers:

- The clock advanced at roughly **8 game seconds per real second** (0.008 per ms) in the readings taken (see Not confirmed for the figure).
- Reading the clock only every 30 frames gave values up to about 75 game seconds old; read it **every frame** when you need it exact. `called`, early sessions
- A clock that was set from a reading and then left to run drifted by about 2 game minutes within 40 s on another game instance; a re-set tolerance of 120 s and one of 20 s were both too loose, 6 game seconds worked. `called`, early sessions


## 4. Population density

| Native | Hash | RVA | Effect |
| :--- | :--- | :--- | :--- |
| `PED::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME` | `0x20E10293D13ADD21` | `0x04BD8960` | `(float)`, this frame only |
| `PED::SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME` | `0x5E3FC76785AA9EBC` | `0x04BDB5E0` | same |
| `PED::_SET_WANDERING_PED_DENSITY_MULTIPLIER_THIS_FRAME` (alias `_SET_AMBIENT_...`) | `0x1DF591DA54F2AAC0` | `0x04BDBD40` | same |
| `VEHICLE::SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME` | `0x03D84ECC9F9C8B14` | `0x04A92990` | `(float)`; no visible effect on traffic when used alone |
| `VEHICLE::SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME` | `0x6F1E15F3E06E2BBB` | `0x04A90FD0` | as above |
| `VEHICLE::SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME` | `0xC729E2B501205689` | `0x04A908C0` | as above |

What was seen (`called` and `written`, early sessions):

- With all six natives called with 0 every frame, **only the three ped density globals** reached 0 (`f32` at `image+0x6DD5880`, `image+0x6DD5888`, `image+0x6DD588C`); none of the vehicle ones moved, and the crowd kept coming.
- Writing 0.0 directly to eight globals every frame, with the six natives, stopped ped spawning. Six of them were taken as density multipliers: ped `image+0x6DD5880`, `+0x6DD5888`, `+0x6DD588C`, `+0x6DD5894`, `+0x6DD58A0`; vehicle `image+0x6DC9B8C`. The other two, `image+0x6DD58B8` and `image+0x6DC9B98`, came from the same unverified address list and are **not** population controls: VISE's static reports give `image+0x6DD58B8` as the AI melee-damage modifier ([inventory-weapons-combat-1.0.2.1.md](./inventory-weapons-combat-1.0.2.1.md)) and `image+0x6DC9B98` an unrelated scaler. Leave them out; zeroing them changes those settings for as long as the writes go on.
- At rest they read 1.0, and the original values can be written back. After a clear, the only new traffic was cars driving in from beyond about 60 m.
- Cadence: the test wrote the zeros and called the six natives once on **every tick** of a script thread for as long as it wanted no crowd; VISE's population report has the game resetting the ped block `image+0x6DD5880..0x6DD589F` to 1.0 each frame, so a single write does not hold.
- Procedure: read the six first; write only if each reads as a plausible float (0..10); remember the values found; write 0.0 every frame; write the found values back when done. Only the ped globals `+0x6DD5880`, `+0x6DD5888` and `+0x6DD588C` were seen to move under the natives; the effect of the six without the other two was not tested (see Not confirmed).

Failure mode: relying on the six natives alone leaves the crowd coming and the vehicle globals untouched.

## 5. Population type and entity filters

| Native | Hash | RVA | Finding |
| :--- | :--- | :--- | :--- |
| `ENTITY::GET_ENTITY_POPULATION_TYPE` | `0x492847A4521D779D` | `0x03C0A5A0` | `(entity) -> int`; **6** = a street ped or car (ambient). Other values were not tabulated. `called`, early sessions |
| `PED::IS_PED_A_PLAYER` | `0x73934974EDACB3CB` | `0x04BCFB50` | Filters player peds out of a crowd walk. `called`, early sessions |
| `PED::IS_PED_USING_ANY_SCENARIO` | `0x7F07AEBCA854B5CF` | `0x0445FC30` | Shop clerks and kiosk staff are scenario peds. A robbery script takes the clerk over, after which the ped is no longer a scenario ped. Deleting "ambient" peds by this flag removed the staff shops need. Inferred from play on 2026-12-10, not from a dump. |

## 6. Nearby lists

| Native | Hash | RVA | Finding |
| :--- | :--- | :--- | :--- |
| `PED::GET_PED_NEARBY_PEDS` | `0x8173B594DC070A03` | `0x04BCB640` | `(ped, &out, -1)`. `called`, 2026-12-06/08 |
| `PED::GET_PED_NEARBY_VEHICLES` | `0x05DEF27D30079634` | `0x04BCB6A0` | `(ped, &out)` |

Layout and limits, same for both (`called`, 2026-12-06/08):

- `out[0]` receives a pointer to a new **script array**: `u32` count at `+0x08` (capacity `0x20` in the upper half), `u32` element size `0x10` at `+0x10`, 16-byte entity references from `+0x28`.
- Reach about 50-66 m, capacity 32. Only around a **real player**: nothing was listed around a ped 500 m away. On a street: 14 vehicles and 17 peds.
- The array is unrooted script-heap memory reclaimed at the next wait: **copy it in the same tick**. Cost about 2.3 us.

## 7. Pools

| Pool | Global | Seen |
| :--- | :--- | :--- |
| Vehicles | `image+0xABBE8C8` | capacity **700**; 602 used in one log, 224 or 256 in others. The global holds a **pointer to the header** (one extra hop), then `{storage, elem 0x100, max}`. |
| Peds | `image+0xABB6918` | capacity **600**; 274 used on a street. Same header and element size 0x100. |
| Objects | `image+0xABBE2E8` | capacity **27,500**, item size `0x110`. |

`read`, 2026-12-10 and 2026-12-11. The ped and vehicle global addresses behaved as above when read; the object pool was checked live.

Header: items pointer `+0`, item size `+8`, capacity `+12`, slot-flags pointer `+40`, mask `+48`.

Entity guid values in a walk are wide pointer-derived numbers, not 32-bit: a 32-bit bound rejected every entity. Validity of a handle `h`: `idx = h & 0x1FFFF` is below capacity, `flags[idx] & 0x7FE0000 == h & 0xFFFE0000` (generation), and `~flags[idx] & mask == 0`.

Slot layout for peds and vehicles: packed position at `+0x70` (local f32 x, y, z) with a `u32` sector at `+0x7C`; **world = local + 32 × sector** (sector x = low int16, y = high int16). Exact on 12 parked cars against the debug position. `read`, 2026-12-08.

Walking the pools sees entities that the nearby lists never show (the lists stop at 32 entries and about 50-66 m): in one session the vehicle pool held far more cars than the lists. Walk in 0x1000-byte reads; a 64 KB read fails as a whole on one unreadable page.

## 8. Cost numbers worth knowing

| Call | Cost |
| :--- | :--- |
| `GET_ENTITY_COORDS` / `GET_ENTITY_HEADING` / `DOES_ENTITY_EXIST` / `GET_ENTITY_MODEL` | 0.07 / 0.06 / 0.05 / 0.06 us (200 calls) |
| `GET_ENTITY_SPEED_VECTOR` / `SET_ENTITY_VELOCITY` | 0.10 / 0.23 us |
| nearby-list call | about 2.3 us |
| `DELETE_VEHICLE` on a mission entity | 40-440 us |
| one ped creation | 1.6 and 6.6 ms (once each) |

`GET_ENTITY_MODEL` returns the full 64-bit model key. `called`, 2026-12-06/08.

## 9. Not confirmed

- **Clock rate.** "About 8 game seconds per real second" is the rate our own readings gave. A static report puts the default at 5000 ms per game minute, which would be 12 game seconds per real second; the two have not been reconciled with a timed run.
- **Holding the pause bytes** at 0 to keep the world running in the Esc menu: untested; the first attempt was invalid.
- **The 97 ms per second figure** is the world timer's advance at scale 0.1 as logged; its exact quantity (frame timer vs game timer) was not pinned down.
- **Cinematic channel 5** being unaffected by the lock; the crash-camera pin was not run with that game setting on.
- **Channel numbering.** Our live notes called the wheel's channel (`image+0x6DD88F8`) channel 1 and said the wheel is a script-style `SET_TIME_SCALE(0.1)`, while the native's code writes `image+0x6DD88F4`. Which channel a script's `SET_TIME_SCALE` call lands in was not watched live.
- **Density globals.** That `image+0x6DD5894`, `+0x6DD58A0` and `+0x6DC9B8C` are density multipliers comes from an address list, not from our tests; the vehicle ones did not move under the vehicle natives. Zeroing the six without `image+0x6DD58B8` and `image+0x6DC9B98` was not run.
- **Population types** other than 6 were not listed.
- **Pool figures** (602 of 700) come from single logs.

## 10. See also

- [ped-spawning-population-1.0.2.1.md](./ped-spawning-population-1.0.2.1.md) — ped creation and population
- [vehicles-driving-traffic-1.0.2.1.md](./vehicles-driving-traffic-1.0.2.1.md) — traffic lights and the game timer
- [natives-verified-1.0.2.1.md](../natives-verified-1.0.2.1.md)
