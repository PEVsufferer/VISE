# GTA VI Xbox Series `1.0.2.1` - Entity Lifecycle in Practice: Async Create, Task Objects, Type Tokens, Deleting, Reuse Hazard, Pools & Costs (In-Game Verified)

Behaviour of the create and delete natives as seen in the running game: build `1.0.2.1` (`game_scarlett_master.exe`, Xbox Series package), offline single player, sessions 2026-12-06 to 2026-12-11. This report complements the static ABI work in [ped-spawning-population-1.0.2.1.md](ped-spawning-population-1.0.2.1.md) and [vehicle-physics-controls-1.0.2.1.md](vehicle-physics-controls-1.0.2.1.md) with what happens when the natives are really called: argument layouts that worked, how the returned task object is polled, what crashed, what it cost. Calls were made from a native hook on the game thread and from a debug port; "RVA" is a title-image RVA (image base `0x140000000`, `image+X` = module base plus X). Every row says how it was verified.

---

## Hazards at a glance

| Action | Result | Verified |
| :--- | :--- | :--- |
| Async create native given the wrong **type token** (outfit native with the ped token) | **Crash.** No type check; the result is written into whatever type the token names. | Crash seen, early sessions (2026-12-06..08) |
| `DELETE_VEHICLE` on an ambient (world) vehicle | **Crash** `0xC0000005`. | Crash seen and fix confirmed, 2026-12-06..08 |
| Parking a created entity (frozen, hidden, moved 60 m down) to reuse it | **Crash** inside the game's own code in 1-5 min, 3 runs of 3. | Three crashing and two clean runs, 2026-12-08..10 |
| `_GET_VEHICLE_STEERING_ANGLE` on an ambient car with no driver | **Crash** (null control-input block, read at +0x1C). | Crash seen, early sessions |
| `_GET_ELEMENTS_OF_OUTFIT` out buffer under 24 bytes | Overrun; crash a few seconds later. | Tested in game |

---

## 1. Native calling convention seen in game

Verified by calling the natives below from a hook and from a debug port (2026-12-06..08).

| Type | Cells (8 bytes each) |
| :--- | :--- |
| int / float / bool | low 32 bits of one cell (bool = non-zero int) |
| model key / 64-bit hash | one full cell |
| entity (ped, vehicle, object) | **two cells**, a 16-byte reference; all zero = none |
| vec3 | **two cells**: x in bits 0-31 and y in bits 32-63 of the first, z in the low half of the second |
| out pointer | one cell holding a pointer that must stay valid across the call |
| struct by value | packed into consecutive cells (the 0x50-byte block of `TASK_GO_STRAIGHT_TO_COORD` is 10 cells) |

Example: `entity(0x1111,0x2222), vec3(1,2,3), true, -1, -1.0` is the cells `0x1111, 0x2222, 0x40000000_3F800000, 0x40400000, 1, 0xFFFFFFFF, 0xBF800000`.

- **Natives may be called from inside another native's hook.** Each handler enters a recursive per-thread guard (enter at RVA `0x4B40` with the lock global at `image+0xAAD44E0`, leave by tail-jump to `0x4D9DAB0`), read from code and then proven by doing it (2026-12-06..08).
- **`PLAYER_PED_ID`** (`0x6471F11FF69D8A77`, RVA `0x4504480`) is called by nearly every script every frame, so an entry hook there runs on the game's update path with a **script thread current**. That is what the async create natives need (section 2). A frame-gated tick elected to run on one script thread ran on about 80% of frames (2026-12-06..08).
- Each handler holds its own 64-bit id in a cold block behind a `cmp dword [rcx+10h], 0` test (argc < 0 asks for the id). Every native in the table was found at its RVA on `1.0.2.1`.

---

## 2. Creating entities (async)

### 2.1 Natives

| Native | Hash | RVA | Finding |
| :--- | :--- | :--- | :--- |
| `PED::_CREATE_PED_OUTFIT_VARIANT` (alias `_CREATE_PED_ADVANCED`) | `0x84FAC91ED5FE7B56` | `0x04BC8CF0` | 14 cells (table 2.2). Returns a **task object pointer, not a ped**. Player models and NPC models both work. A ped arrived 4 to 270 frames later. Called from a native hook, 2026-12-06..08. |
| `VEHICLE::_CREATE_VEHICLE_FROM_SETUP_ASYNC` | `0xE964952958DEF7B3` | `0x04A80260` | 14 cells: a 96-byte setup block (cells 0-11), a cell that was 0 in every working call (12), then the type token (13) (table 2.3). Works. Same sessions. |
| outfit fetch / add natives (`_FETCH_OUTFIT_COLLECTION_KITS_ASYNC` `0x7CB2C44217AD78A0`, `_ADD_INVENTORY_ITEM_TO_PED` `0xCB938A84ADA7AA53`) | | | Same task-object and token scheme with the outfit type hash. Without the fetch task first, the add task ends at once with `0xFFFF` in the low 16 bits of its result at `+0x28` (the collection it worked on; `0xFFFF` = none). The status byte at `+0x12` is a `u8` and is not where `0xFFFF` shows. |

### 2.2 Ped create: 14 cells (as the game's own calls fill them)

| Cell | Value |
| :--- | :--- |
| 0 | model key (u64) |
| 1-2 | position (vec3 packing) |
| 3 | heading, float, **radians** |
| 4, 5, 6 | `true, false, true` |
| 7 | unread (0) |
| 8 | per-call value (0 works) |
| 9 | int `-15793149` |
| 10 | `true` |
| 11, 12 | 0, 0 (cancel-token cells) |
| 13 | type token for ped type hash `0x50C400F33D4A0D55` |

This agrees with the static finding that cell 7 of this native is never read. Verified in game, 2026-12-06..08.

### 2.3 Vehicle create: 14 cells, a 96-byte block, a zero cell, then the type token

| Cell (byte offset) | Value |
| :--- | :--- |
| 0 (+0x00) | model key (u64) |
| 1, 2 (+0x08, +0x10) | 0 |
| 3 (+0x18) | `0xFFFFFFFF_00000000` (-1 at +0x1C) |
| 4-5 (+0x20) | position (vec3 packing) |
| 6 (+0x30) | heading, float, radians |
| 7 (+0x38) | flags `0x10100` |
| 8, 9 (+0x40, +0x48) | 0 |
| 10 (+0x50) | `0xBF800000_00000000` (-1.0f at +0x54) |
| 11 (+0x58) | 0 (last cell of the 96-byte block) |
| 12 | 0 in every working call (meaning not confirmed) |
| 13 | type token for vehicle type hash `0xB160382E3F59FF92` |

### 2.4 The type token

The async natives take, as the **last argument**, the index of the result type in the type table of the **calling script's program**. Read from the game's own task builder (RVA `0x192D3C0`) and confirmed by reproducing its calls (2026-12-06..08):

- Current program: title TLS block (`gs:[0x58]` -> TLS array -> the title's static TLS slot) `+0x1478` = script context; its vtable `+0x20` (fifth virtual) returns the program. With no script thread current there is no program: this is why the hook point in section 1 matters.
- Program type table: u32 count at program `+0x144`, pointer at `+0x148` to 24-byte range entries `{module u64, ?, first token u32, end u32}`. A module's type records are `0x88` bytes at `[module+0x30]`, with the 64-bit type hash at record `+0x10`. **Token = the range's first token plus the index of the matching record in that module's records** (record `k` of a range has token `first + k`). For the ped task it was 43802 of 46,527 types (the value is per program; search it, do not hard-code it).
- Type hashes: ped `0x50C400F33D4A0D55`, vehicle `0xB160382E3F59FF92`, outfit `0xAF22FD63D109E336` (the last found by logging the game's own outfit calls at load).
- **There is no type check.** An outfit native given the ped token crashed the game.

### 2.5 The task object and how to poll it

| Field | Meaning |
| :--- | :--- |
| u8 at +0x12 | status; **5 = done** |
| cell at +0x20 | error; non-zero = refused |
| 2 cells at +0x28 | result entity reference (the new ped / vehicle) |

The object lives on the script heap, which moves objects, so it has to be held and found again:

- Hold: `pin_object(holder*, object)` at RVA `0x381A110` and `unpin_object(holder*)` at RVA `0x205D410`. A 4-cell holder gets a handle in its low 32 bits. Unpin only when the task is done.
- Find again: script-heap pointer at TLS block `+0x1470`; slot array at heap `+0x1610`, slot stride u32 at heap `+0x161C`; slot index `(handle >> 4) & 0xFFFFFF`; task pointer = slot value `& 0x00FFFFFFFFFFFFFF`.

Verified in game, 2026-12-06..08 (390 peds and vehicles made in 6 minutes, none failed).

### 2.6 Recipe: spawn a ped and make it visible

1. From a hook on a frequently called native (section 1), find the type table of the current program and the token for `0x50C400F33D4A0D55`. Cache it per program.
2. Make sure the model is loaded; build the 14 cells of 2.2 with the token last; call the native. Keep the returned task pointer; pin it.
3. Each frame: resolve the task from its handle (2.5). Status 5 -> copy the task's first `0x40` bytes, then unpin, whatever the error says. Then error 0 -> the reference at +0x28 of the copy is the entity; error non-zero -> refused, retry later. A task that is not done is never unpinned.
4. Practical limits that worked: give up after 600 frames, retry after 10 s, stop after 3 failures in a row (arrival was 4 to 270 frames).
5. **A created ped arrives hidden** (`IS_ENTITY_VISIBLE` false, alpha 0). Call `SET_ENTITY_VISIBLE` (`0x37B27ED0E86B4B03`, RVA `0x03C14F80`)`(e, true)` and `SET_ENTITY_ALPHA` (`0xE2618458F20896D4`, RVA `0x03C12E30`)`(e, 255, false)`; both are needed. Observed 2026-12-06..08.
6. Claim it: `SET_ENTITY_AS_MISSION_ENTITY` (`0xF7D1A79123E63D77`, RVA `0x03C12F00`)`(e, true, true)` so the game does not remove it, and so it can be deleted (section 3).
7. Vehicles: the same loop with the 2.3 layout. A driver can be made the same way and seated with `SET_PED_INTO_VEHICLE` (`0x61E3F9C208A4F29D`, about 2 ms once).

---

## 3. Deleting

| Native | Hash | RVA | Finding |
| :--- | :--- | :--- | :--- |
| `VEHICLE::DELETE_VEHICLE` | `0x73B58F071DF56F62` | `0x04A80530` | **Crashes (0xC0000005) on world/ambient vehicles**, fine on vehicles a script created. What worked on world vehicles: `SET_ENTITY_AS_MISSION_ENTITY(e, true, true)` first, **and delete the occupants first**. Afterwards the vehicle is gone from the nearby lists at once while `DOES_ENTITY_EXIST` still returns true for that frame. Cost 40-440 us per removal. |
| `PED::DELETE_PED` | `0x066C9A3A33F10EBF` | `0x04BC9280` | On a world ped it also needs `SET_ENTITY_AS_MISSION_ENTITY(e, true, true)` first. |
| `DELETE_PED`, `DELETE_VEHICLE`, `REMOVE_BLIP` | | | Take a **pointer to** the 16-byte entity reference (or the 4-byte blip handle cell), not the reference itself. Back the pointer with 16 aligned bytes: the static analysis shows a 16-byte store through it. |
| `MISC::CLEAR_AREA_OF_PEDS` | `0x13EF4B1E67AE2185` | `0x04BC77D0` | Called as (point, radius, false, ...) it removed nothing on a street. |

Checklist for removing an entity you did not create: (1) is it a mission entity of someone else (`IS_ENTITY_A_MISSION_ENTITY`)? then leave it; (2) `SET_ENTITY_AS_MISSION_ENTITY(e, true, true)`; (3) vehicles: delete occupants first; (4) call the delete with a pointer; (5) do not trust `DOES_ENTITY_EXIST` in the same frame. Verified 2026-12-06..08.

**Do not delete scenario peds as "ambient".** Shop clerks and kiosk staff are scenario peds (`IS_PED_USING_ANY_SCENARIO`, `0x7F07AEBCA854B5CF`); a robbery script takes the clerk over as a mission actor. Removing scenario peds removed staff that shops need. Seen as a playtest side effect, 2026-12-10; the link to the scenario flag is an inference, not a dump.

---

## 4. Entity reuse hazard

A scheme that **parked** a spare created entity (frozen, hidden, moved 60 m underground) and gave it to the next request for the same model (a vehicle together with its driver; at most 32 parked, kept 45 s) **crashed the game inside its own code within 1 to 5 minutes in 3 runs out of 3**. With the scheme off, two 6-minute runs were clean. The cause was not found. The motive for reuse is real (an entity cannot change its model after creation), but on `1.0.2.1` the safe pattern is create fresh and delete (section 3). Observed 2026-12-08..10.

---

## 5. Pools and capacities

| Pool | Capacity | Seen in use | Notes |
| :--- | :--- | :--- | :--- |
| Vehicles | **700** | 224 to 256 (a street), 602 (one log) | pool walk, 2026-12-10/11 |
| Peds | **600** | 274 on a street | pool walk, 2026-12-10 |
| Objects | **27,500** | n/a | item size `0x110`; pointer at `image+0xABBE2E8` (the same pool as the table slot at `image+0xABBE7C0`); read live 2026-12-10 |

Pool header (object pool checked live; the ped and vehicle pools were walked with the same layout): items pointer `+0`, item size `+8`, capacity `+12`, slot-flags pointer `+40`, mask `+48`. A handle `h` is valid when `idx = h & 0x1FFFF` is below capacity, `flags[idx] & 0x7FE0000 == h & 0xFFFE0000` (generation) and `~flags[idx] & mask == 0`. Object = `items + idx * size`. Entity guid values of live entities are **wide, pointer-derived numbers, not 32-bit**: a 32-bit bound in a pool walk rejected every entity.

Walking the pools sees entities the nearby lists never list. `GET_PED_NEARBY_PEDS` (`0x8173B594DC070A03`, RVA `0x04BCB640`, `(ped, &out, -1)`) and `GET_PED_NEARBY_VEHICLES` (`0x05DEF27D30079634`, RVA `0x04BCB6A0`, `(ped, &out)`) write a pointer to a new **script array** into `out[0]`: u32 count at +0x08 (capacity `0x20` in the upper half), u32 element size `0x10` at +0x10, 16-byte references from +0x28. Reach about 50-66 m, capacity 32, only around a real player (none around a ped 500 m away). The array is unrooted script-heap memory reclaimed at the next wait: **copy it in the same tick**. Seen on one street: 14 vehicles, 17 peds. `GET_ENTITY_POPULATION_TYPE` (`0x492847A4521D779D`) read 6 for street peds and cars (2026-12-06..08).

---

## 6. Costs (measured in game)

| Operation | Cost |
| :--- | :--- |
| `GET_ENTITY_COORDS` / `GET_ENTITY_SPEED_VECTOR` / `GET_ENTITY_HEADING` | 0.07 / 0.10 / 0.06 us per call (200 calls) |
| `SET_ENTITY_VELOCITY` / `DOES_ENTITY_EXIST` / `GET_ENTITY_MODEL` | 0.23 / 0.05 / 0.06 us (the model is the full 64-bit key) |
| `GET_PED_NEARBY_VEHICLES` | about 2.3 us |
| `TASK_VEHICLE_DRIVE_STRAIGHT_TO_POINT` | about 3.75 us |
| one ped creation | 1.6 ms and 6.6 ms (once each) |
| seating a ped in a vehicle | about 2 ms once |
| `DELETE_VEHICLE` | 40-440 us |
| a set of 390 created peds and vehicles, moved every tick | about 0.3 ms per tick |
| bulk creation | 390 made in 6 minutes, none failed; another run made 1,246 with 88 alive at once (2026-12-10) |

---

## 7. Related VISE documents

- [ped-spawning-population-1.0.2.1.md](ped-spawning-population-1.0.2.1.md): static ABI of the ped create natives (unread cells, radians, hash widths) that the layouts above match.
- [vehicle-physics-controls-1.0.2.1.md](vehicle-physics-controls-1.0.2.1.md): vehicle natives used after creation.
- [natives-verified-1.0.2.1.md](../natives-verified-1.0.2.1.md): the verified-native tier.

## 8. Not confirmed

- Why entity reuse crashes (section 4), and whether reuse of a ped alone (no vehicle) would survive. Not tested separately.
- Whether the type-token search is stable between script programs; only the calling program's own table was used.
- Ped and vehicle pool base addresses: not given here, because we did not verify them.
- A fix or per-frame budget for the heavy-creation cost: our notes record the load (hundreds of entities, mass deletes) but no tested limit.
