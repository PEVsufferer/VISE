# GTA VI Xbox Series `1.0.2.1` - World Doors: Registry, Record Layout, Open Ratio, Flag Requests & Unlocking From a Script (In-Game Verified)

How building, garage and gate doors (the `OBJECT::` door system, not vehicle doors) behave when read and driven in the running game: build `1.0.2.1` (`game_scarlett_master.exe`, Xbox Series package), offline single player, results from 2026-12-09 and 2026-12-10. The door registry was found by reading the lookup function; the layouts below were then checked on live records with plain memory reads, write watches and native calls from a debug port. Addresses written `image+X` are offsets from the module base; RVAs are title-image RVAs (image base `0x140000000`). Each finding says how it was verified.

---

## Summary

| Finding | Verified |
| :--- | :--- |
| All world doors live in **one registry**: a hash map from a 64-bit door id to a door record (1,250 doors in the test area). It can be walked with memory reads alone. | read live, 2026-12-10 |
| `_SET_DOOR_OPEN_RATIO(id, ratio, false, 2)` moves a door within about 3 s when the door is near enough to have physics (35 m yes, 335 m only the target changes). | called, state read back, 2026-12-10 |
| A **locked** door (record flags bit 0) refuses the setter. The unlock is `_REQUEST_DOOR_FLAGS(id, true, 1, 0, 0)`, the scripts' own helper; **poking the flag by hand does not work**. | write watch + calls, user saw the garage open, 2026-12-10 |
| Doors with flags `0x01000001` are fully locked for everyone and stay shut. | live, 2026-12-10 |
| **Bulk scans** with `_GET_DOOR_FROM_HASH` / `_GET_OBJECT_FROM_DOOR_HASH` over about 1,950 hashes **faulted inside the registry's lock and stopped all game scripts**. | two scans, 2026-12-09/10 |

---

## 1. Natives

| Native | Hash | RVA | Signature (profile) | Finding |
| :--- | :--- | :--- | :--- | :--- |
| `OBJECT::_SET_DOOR_OPEN_RATIO` | `0xD86113579EC79365` | `0x03CD6E50` | `u64,f32,b,i32->` | `(door id, ratio, bool, int)`. Called as the scripts call it: `(id, 1.0, false, 2)` (the heist scripts use `(id, 0 or 1.0, 0 or 1, 2)`). A permission check on the record flags and current ratio runs first. If it passes the ratio is clamped to [-1, 1] and written to the target fields `+0xEE`/`+0xF0`, mode byte `+0x100` becomes 2, `+0x101` takes the last argument, and bit 2 of `+0x22` is set; then the door's physics part is driven, or, with no physics part, the current ratio `+0xEA` is set directly (this last branch is from reading code: the far door in section 4 kept its current ratio at 0, see Not confirmed). Tests in the table in section 4. |
| `OBJECT::_REQUEST_DOOR_FLAGS` (VISE alias `_REQUEST_SET_DOOR_FLAGS`) | `0x395269F19E3F424E` | `0x03CD5FF0` | `u64,b,i32,i32,i32->` | `(door, true, mask, value, 0)`: the scripts' lock/unlock. Unlock = `(id, true, 1, 0, 0)`; lock = mask 1, value 1. On a locked garage door (`0x010010C3`) it cleared bit 0 at once (`0x010010C2`). Called from a debug port, 2026-12-10. |
| `OBJECT::_GET_DOOR_OPEN_RATIO` | `0x568293CB26F4DBBC` | `0x03CD1BB0` | `u64->f32` | Reads record `+0xE4`. Open doors read 0.999 to 1.0, shut doors 0. Read live, 2026-12-10. |
| `OBJECT::_GET_DOOR_FROM_HASH` | `0xB8F41C8FCC445A9F` | `0x03CD1B00` | `u32->u64` | Hash to id (one cell in, the 64-bit id out). Works one at a time; **bulk use faults** (see section 6). |
| `OBJECT::_GET_OBJECT_FROM_DOOR_HASH` | | | | Faulted in a bulk scan; treat as unsafe. |
| `OBJECT::_GET_DOOR_FROM_ENTITY` | `0x00D31BCE46639701` | `0x03CD1AA0` | `h->u64` | **Not called in game.** From code: it resolves the entity, builds a 16-byte key from object fields `+0xA8`, `+0xB4`, `+0xD0`, `+0x9C`, hashes it, and **registers the door** if record bit `+0x22` bit 2 is clear, so it is not a pure lookup. With a non-door object the key is null and the record read would fault. |
| `_IS_BROKEN_DOOR`, `IS_DOOR_CLOSED` (`0xEEBA5EB63ACE1175`, RVA `0x03CD3FE0`), `_IS_DOOR_OPEN` | | | | Read the flag / ratio fields of section 3 (read from code; `IS_DOOR_CLOSED` is `abs(+0xEA) < 0.005`). Not called in game. |
| `_SET_DOOR_TARGET_OPEN_RATIO` / `_SET_DOOR_TARGET_RATIO`, `_START_DOOR_SWING_*`, `_RESET_DOOR_STATE`, `_REGISTER_ON_DOOR_RATIO_CHANGED` | | | | Sibling setters use drive modes 3, 4 and 6 (code). `_START_DOOR_SWING_AWAY_FROM_POSITION` was tried once on a locked door and did not move it. `_RESET_DOOR_STATE` recomputes `+0x105` and does not release mode 2. The rest were not called. |

---

## 2. The registry

Found from the id lookup function (every door native goes through it); layout confirmed on a live game (2026-12-10).

| Where | What |
| :--- | :--- |
| `image+0x7C22880` | u32 **group count**, a power of two (128 live); the next u32 is the **door count** (1,250 live) |
| `image+0x7C22888` | pointer to the groups |
| `image+0x7C22980` | the map's lock word (our reads did not take it) |
| group | `0x110` bytes: 16 control bytes, then 16 slots of `(id u64, record pointer u64)` |
| control byte | `id & 0x7F` when the slot is full; high bit set when empty or deleted |

It is a Swiss table (16-wide groups, control-byte match). Walking it means reading 128 groups and then each record: about 1,400 reads, **0.65 to 1.03 ms per walk**. Use reads that return an error rather than faulting on a bad address, and never call door natives in a loop (section 6). The id also sits in the record at `+0x10`.

**Door ids.** By reading code, the id is a 64-bit hash of a key built from the door object's map data (not from anything of the current run), so one map door should keep one id between runs. Not reproduced by us across separate runs: see Not confirmed.

---

## 3. Door record

Checked on several live records (2026-12-10); the "(code)" marks are from reading the setter/getter functions.

| Offset | Type | Meaning |
| :--- | :--- | :--- |
| `+0x00` | ptr | vtable |
| `+0x10` | u64 | door id |
| `+0x22` | u8 | bit 2 set once the door is "registered" (also set by `_SET_DOOR_OPEN_RATIO`) |
| `+0x2C` | u32 | **object handle**; `0x1FFFF` = no object streamed in (25 of 1,250 had one) |
| `+0x30` | u32 | id-like value shared by doors of one kind; meaning unknown |
| `+0x34` | u32 | **flags**. Bit 0 = locked. `flags & 0x280000 == 0x80000` = broken (`_IS_BROKEN_DOOR`, code) |
| `+0x36` | u8 | bit 4: a player is near or using the door (code) |
| `+0x98` / `+0x9C` | u32 / u32 | **pending flag request**: mask / value written by `_REQUEST_DOOR_FLAGS` |
| `+0xE0`, `+0xE2` | half | 3.0 on a sample record; unknown |
| `+0xE4`, `+0xE6`, `+0xEA` | half | **current open ratio**, -1..1; all three equal at rest and after a scripted swing. `_GET_DOOR_OPEN_RATIO` reads `+0xE4`; the getters and setters use `+0xEA` |
| `+0xEE`, `+0xF0` | half | **target ratio** |
| `+0x100` | u8 | drive mode: **2** after `_SET_DOOR_OPEN_RATIO`; sibling setters use 3, 4, 6 |
| `+0x101` | u8 | the setter's last argument (scripts pass 2) |
| `+0x105` | u8 | recomputed by `_RESET_DOOR_STATE`, which pushes it to physics |

Ratios are **half floats** (IEEE binary16): decode them yourself; tested on 0, +-1, 0.5, 0.1 and NaN.

**From a door to a world position.** The `+0x2C` handle resolves through the **object pool**: pointer at `image+0xABBE2E8` (same pool as the table slot at `image+0xABBE7C0`; items `0x110` bytes, capacity 27,500). Header and validity test are the same as for the ped and vehicle pools (items `+0`, size `+8`, capacity `+12`, slot flags pointer `+40`, mask `+48`; valid when `idx = h & 0x1FFFF < capacity`, `flags[idx] & 0x7FE0000 == h & 0xFFFE0000`, `~flags[idx] & mask == 0`). Object = `items + idx * size`. Turning the object into an entity reference with the engine's guid function (RVA `0x01FBBAC0`, called raw with the object pointer, zero, 2) and then reading its coordinates gave positions for all 25 loaded doors (nearest 34.6 m). The object also stores a packed sector-local position at `+0x70` (z matched the world z); not used.

---

## 4. Live results of `_SET_DOOR_OPEN_RATIO` (debug-port calls, 2026-12-10)

| Door (id) | Distance | Flags | Result |
| :--- | :--- | :--- | :--- |
| `01A24DFED7FA000B` | 35 m | `0x01036000` | **Opened**: current 0 -> 1.0 within 3 s; ratio 0.0 shut it again. |
| `D2CCAFD3C1152109` | 335 m | `0x00000000` | Target set to 1.0, current stayed 0 (no physics that far). Restored to 0. |
| `934714967D234248` | 210 m | `0x01000001` | **Nothing changed**: the permission check refused it. |

---

## 5. Locked doors

Seen when a door that had been kicked open was opened by the setter on a game where it was still locked (the setter was accepted, the door stayed shut). 2026-12-10.

- **The lock is bit 0 of `+0x34`.** A kick changed `0x01001FC3` to `0x01001FC2`. The setter's permission check refuses a door whose bit 0 is set; that is also why `0x01000001` doors ignored the setter.
- **Clearing the bit by hand is not enough.** After poking bit 0 of `+0x34`, the setter accepted the target (1.0) but the door did not move. The lock also lives on the door object. Do not poke this bit.
- **Where the unlock comes from**, found with a write watch on `+0x34` and `+0x100` of a garage door while a player opened it: `+0x34` was rewritten by a rebuild function (RVA `0x05504C00`) from the **flag request** stored at `+0x98` (mask) and `+0x9C` (value); `+0x100` (mode 2) was written by the same physics route the setter uses. After the opening, the record held mask `0x1`, value `0x00200000`.
- **The scripts' helper** (seen in a heist script): unlock = mask 1, value 0; lock = mask `1 | 0x200000`, value 1 (the second bit when asked). Other mask bits used by scripts: `0x40, 0x80, 0x100, 0x200, 0x400, 0x1000, 0x2000, 0x4000, 0x8000`; their meanings are unknown.
- **Confirmed by hand:** `_REQUEST_DOOR_FLAGS(0x2E8CBCD62682752B, true, 1, 0, 0)` cleared bit 0 at once (`0x010010C3` -> `0x010010C2`); then `_SET_DOOR_OPEN_RATIO(..., 1.0, false, 2)` opened the garage (0.225 after 3 s and climbing). The user saw it open.

**Flag kinds seen on live records** (2026-12-10):

| Flags | Meaning |
| :--- | :--- |
| `0x01000001` | fully locked; the player gets no prompt and cannot open it (never opens, either side) |
| `0x01001FC3` / `0x010010C3` | locked but kickable or openable (houses, garages); the `0x1FC0` bits fell to `0x10C0` when a player came near |
| `0x00074000` | automatic doors resting open |
| `0x01036000`, `0x01070000` | unlocked |

---

## 6. Recipe: open a door from a script

1. Get the door id: walk the registry (section 2) and pick the record by id or by position (section 3); or take the id from a stored value in a script. Do not loop `_GET_DOOR_FROM_HASH` over many hashes.
2. Read flags at `+0x34`. If bit 0 is set and the flags are not `0x01000001`, call `_REQUEST_DOOR_FLAGS(id, true, 1, 0, 0)` and wait a frame or read `+0x34` back until bit 0 clears.
3. Call `_SET_DOOR_OPEN_RATIO(id, 1.0, false, 2)` (use `0.0` to shut).
4. Poll `+0xEA` (half float) for the result. Expect nothing for doors with no physics part streamed in (far away, `+0x2C` = `0x1FFFF`): only the target `+0xEE` changes. Expect nothing for `0x01000001` doors.
5. Do not treat the ratio as final after 3 s: a door was still settling then (a garage door was at 0.225 after 3 s and climbing).

## 7. What crashed or hung

| Action | Result | Date |
| :--- | :--- | :--- |
| `_GET_DOOR_FROM_HASH` / `_GET_OBJECT_FROM_DOOR_HASH` over about 1,950 hashes in two bulk scans | **Faulted inside the registry's lock and stopped all game scripts.** Walk the registry with memory reads instead. | 2026-12-09/10 |
| Poking `+0x34` bit 0 | No crash, no effect on the door (the lock is also on the object). | 2026-12-10 |

## 8. Not confirmed

- Whether door ids are equal across separate game runs and machines: the code says they should; one of our notes says they matched in a live test, another says "not verified". Treat as likely, not proven.
- Whether mode 2 (`+0x100`) holds a door against a push from a player, and what releases it. A test door was left in mode 2 after the setter test.
- Re-locking: shutting a door through the setter does not re-lock it; `(id, true, 1, 1, 0)` for locking was not called in game.
- Automatic sliding doors (`0x00074000`) and broken doors: no native to break a door was found; behaviour of the setter on them not tested.
- Meanings of the other request mask bits, of `+0x30`, and of `+0xE0`/`+0xE2`.
- Whether the setter works for doors streamed in but farther than 35 m and nearer than 335 m: only those two distances were tried.
- The setter's no-physics branch: the code reads as writing the current ratio `+0xEA` directly when the door has no physics part, but the 335 m door kept its current ratio at 0 and only the target changed. The two were not reconciled; that door's `+0x2C` was not recorded in the test.
