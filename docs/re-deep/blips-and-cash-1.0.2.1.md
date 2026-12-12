# GTA VI Xbox Series `1.0.2.1` - Coordinate Blips, Blip Styles That Draw, Robbery Cash Props & Item-Count Credit (In-Game Observations)

What was seen when map blips were created from a mod and when the game's own store and NPC robberies were recorded: build `1.0.2.1` (`game_scarlett_master.exe`, Xbox Series package), offline single player, observations from 2026-12-06 to 2026-12-11. The blip work is calls made in the running game and what was visible on the map; the cash work is a native-call recording of live robberies plus reads of the object pool before and after a pick-up. RVAs are title-image RVAs (image base `0x140000000`). This is a short report: the blip styles tested are few, and one result changed between two test rounds (section 2). It complements the static map/blip entries in [natives-verified-1.0.2.1.md](../natives-verified-1.0.2.1.md).

---

## Summary

| Finding | Verified |
| :--- | :--- |
| A **coordinate blip** (`BLIP_ADD_FOR_COORDS(style, pos)`) needs no entity, follows a moving target when moved with `SET_BLIP_COORDS`, and is removed with `REMOVE_BLIP(&handle)`. | made, moved, removed in game, 2026-12-06..08 and 2026-12-11 |
| **Style `1`** with a position drew on the map (seen on screen). An earlier test of other styles found only `blip_style_objective` (`0x1857A152`) drawing; six others returned a handle and drew nothing. | seen on screen, 2026-12-11; style test 2026-12-06..08 |
| In a **store robbery** the cash bundles on the counter are ordinary **object-pool props**, made by engine code; no pickup-creation native is called. | native-call recording, 2026-12-10 |
| Picking a bundle up comes with a `_SET_ITEM_COUNT_FOR_PED` call on the player and frees the prop's pool slot. That this call is what pays the money is not established (section 4). | same recording, pool read before/after |
| In an **NPC robbery** (the NPC throws cash with an animation) the recording shows the same `_SET_ITEM_COUNT_FOR_PED` call and no object-creating native. Whether an object exists was not checked. | recording, 2026-12-10 |

---

## 1. Blip natives

| Native | Hash | RVA | Signature (profile) | Finding |
| :--- | :--- | :--- | :--- | :--- |
| `MAP::BLIP_ADD_FOR_COORDS` | `0x09692FFDAAB262AC` | `0x044BBFE0` | `u32,v3->i32` | Cells: `+0x00 u32 style hash`, `+0x08` packed 16-byte vec3 (position in two cells); returns a 4-byte blip handle. Style `1` with a position drew on the map (2026-12-11). Needs no entity, so it keeps marking a position when whatever it marks is not streamed in (used so in game, 2026-12-06..08). |
| `MAP::SET_BLIP_COORDS` | `0x1DC2B631B0098B0A` | `0x044C28C0` | `i32,v3->b` | `(blip, pos)`. Used on a blip that tracked a moving target: it moved with it (seen on screen, 2026-12-11). Our calls were throttled to moves of 0.5 m or more, at most every 100 ms; that is a choice of ours, not a requirement, and no other rate was tested. |
| `MAP::REMOVE_BLIP` | `0xB8555AB50D3C3625` | `0x044C2080` | `u64->` (pointer) | Takes a **pointer to the handle cell**, not the handle; the handler dereferences a 32-bit value and writes 0 back on removal. Called with a handle cell in game (2026-12-06..08). Calling it with no current game script is expected to fault: the code reads the script context without a null check (static reading; the add native faulted the same way in such a setting). |
| `MAP::DOES_BLIP_EXIST` | `0xBF7F4C4E327D05E8` | `0x044BDB20` | `i` | Used as the existence check before re-creating a tracked blip. We did not log a case of the game dropping a blip, so the drop path is unexercised. |
| `MAP::SET_BLIP_SPRITE` | `0xF812ADA38B08B2CD` | `0x044C29C0` | `i32,u32,b->` | **Not called by us.** Static: takes a third boolean (update the label from the sprite). |
| `MAP::BLIP_ADD_FOR_ENTITY` | `0x2591839EDC08B3D0` | `0x044BC040` | `u32,h,u32,i32,v3,b->i32` | **Not called by us.** Static: 8 cells. Its behaviour on `1.0.2.1` is open (section 4). |

How the calls were made: from a native hook on the game thread with a script thread current (the same condition the async create natives need; see [ped-spawning-population-1.0.2.1.md](ped-spawning-population-1.0.2.1.md) for the create ABI). Blip handles come back in the low 32 bits of the return cell.

## 2. Styles: what drew and what did not

| Style (joaat) | Name | Result |
| :--- | :--- | :--- |
| `0x1857A152` | `blip_style_objective` | **Drew** (a pink dot) |
| `0xFAAB68A9` | friendly | handle returned, **nothing drew** |
| `0x19365607` | companion | handle returned, nothing drew |
| `0xC07FFF62` | player | handle returned, nothing drew |
| `0x318C617C` | enemy | handle returned, nothing drew |
| `0x9A7FB0BF` | debug pink | handle returned, nothing drew |
| `0x48C76438` | (unnamed) | handle returned, nothing drew |
| literal `1` | n/a | **Drew** on the map, no colour set, 2026-12-11 |

The first seven rows are from the early round (made, moved and removed in game, 2026-12-06..08). The last row is newer, seen by the person at the screen. **These two results are not reconciled**: a literal `1` may simply be another style value that works (a handle is returned for any style, so a returned handle proves nothing; judge by the map). A style-`1` blip drew with no colour set, so a specific style plus a colour is not required.

Practical rule from these rounds: after creating a blip, **look at the map**; do not assume a returned handle means it is drawn.

---

## 3. Robbery cash

Recorded with a native-call recording of the live game on 2026-12-10 (a store robbery with three bundles, an NPC robbery), then read back.

### 3.1 Store robbery

- You threaten the clerk; he lays bundles on the counter (**3 seen**); you take each with the on-screen prompt.
- The bundles are **ordinary object-pool props**, models `prop_am_com_cash_pile_used_02a`, `_03a`, `_04a` (stored as 64-bit hashes), made by engine code. **No `CREATE_PICKUP*`, `_CREATE_PICKUP_OBJECT_ASYNC` or `_SET_LOOT_CASH_AMOUNT` call appears anywhere in the recording.** So pickup natives will not find them.
- Picking one up: the story script calls `_SET_ITEM_COUNT_FOR_PED` on the player, and **the prop's object-pool slot is freed** (read before and after). The call is seen at the moment of payment; that it is what changes the cash was not measured (section 4). A pick-up can therefore be seen as a bundle prop leaving the pool near the player.
- The pool is the object pool (the one world doors point into): items `0x110` bytes, capacity 27,500, pointer at `image+0xABBE2E8`; an item's model is read through its archetype pointer (`*(*(slot+0x20)+0x60)` in the notes). The route was used for doors; walking it for props was written but **not run against a robbery in game** (section 5).

### 3.2 NPC robbery

The NPC "throws" cash with an animation. The recording shows the same `_SET_ITEM_COUNT_FOR_PED` call on the player and no pickup- or object-creating native. The recording holds native calls only and the object pool was not read during this robbery, so whether an object (made by engine code, as in the store) exists is **not confirmed** (section 5).

---

## 4. Item-count natives

| Native | Hash | RVA | Signature (profile) | Finding |
| :--- | :--- | :--- | :--- | :--- |
| `PED::_SET_ITEM_COUNT_FOR_PED` (kb aliases `_SET_INTERACTION_ITEM_FOR_PED`, `_SET_INTERACTION_ANIM_NODE`) | `0xB6F2FCB5C3519AD7` | `0x04BD7370` | `e,i,i->` (4 cells) | **Observed**, not called by us: the story script calls it on the player when a cash bundle is taken (and in the NPC robbery). The call coincides with the payment; that it changes the cash is an inference, not a measurement. Static look: stores an int pair on the ped's interaction task; the story script passes two fields of an inventory-change entry. **Which int is the item and which is the count is not confirmed**, and the name is disputed (low-confidence static evidence). |
| `_TRY_GET_INVENTORY_ITEM_COUNT` / `_INVENTORY_GET_ITEM_QUANTITY_WITH_ITEMID` / `_..._WITH_GUID` | `0xBC924BC5DB36A6E2` / `0x0368842118780FA2` / `0xFDC7DDEE3681F2DC` | `0x04BFA3D0` / `0x03E8A820` / `0x03E8A760` | | **Not called.** Names only, from static work. |

Use of this section: to detect "the player was paid", **hook or record `_SET_ITEM_COUNT_FOR_PED`** and compare the cash the script reads before and after; do not rely on the pick-up natives, which never run for these robberies. This before/after check has **not been run**: it is the way to confirm the credit, not a confirmed result.

---

## 5. Not confirmed

- Which style values draw; whether `1` is a documented style or an accident; whether colour or sprite natives change what draws. Only the seven styles above plus `1` were tried.
- `BLIP_ADD_FOR_ENTITY`: not called, so its behaviour on this build is not known.
- Waypoint natives (`IS_WAYPOINT_ACTIVE`, `GET_WAYPOINT_COORDS`, `SET_NEW_WAYPOINT_AT_COORD`, `SET_WAYPOINT_OFF`): not called.
- Detection of cash bundles by a pool walk (new prop = bundle; vanished prop while the player stands within 3.5 m = pick-up) was designed and unit-tested, but never run against a robbery. Whether decor cash piles outside robberies trigger false hits is unknown.
- Whether a prop made by `CREATE_OBJECT_NO_OFFSET` (the async object create) can stand in for a bundle: the call was never made, and its type hash was not checked.
- Whether `_SET_ITEM_COUNT_FOR_PED` is what changes the player's cash (seen only alongside payment; the cash before/after comparison was not run), its argument meaning (item id versus count), and whether a credit is absolute or a delta.
- Whether an NPC robbery creates any object: the recording holds native calls only, and no pool read was made during one.
