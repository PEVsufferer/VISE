# GTA VI Xbox Series `1.0.2.1` - Outfit Collections, Ped Tasks, Ragdoll, Shooting and Weapons (In-Game Findings)

Scope: build `1.0.2.1` (`game_scarlett_master.exe`, Xbox Series package), offline single player, calls made between 2026-12-06 and 2026-12-11 (the outfit natives were exercised before 2026-12-10; "early" below means 2026-12-06 to 2026-12-08). Every row says how it was checked. Static signatures are in [natives-verified-1.0.2.1.md](../natives-verified-1.0.2.1.md); flag and animation ABI in [ped-flags-anims-tasks-1.0.2.1.md](ped-flags-anims-tasks-1.0.2.1.md); clothing and models in [wardrobe-ped-models-1.0.2.1.md](wardrobe-ped-models-1.0.2.1.md); weapon background in [inventory-weapons-combat-1.0.2.1.md](inventory-weapons-combat-1.0.2.1.md). Addresses are title-image RVAs.

Tags: **[called]** called in the running game and the result read back; **[seen]** seen on screen; **[crash]** the game crashed; **[code]** disassembly only (the cause of a crash, or an untested layout).

Cell convention used throughout: one 8-byte cell per int, float, bool (non-zero) and hash; an **entity is two cells** (a 16-byte reference, all zero = none); a **vec3 is two cells** (x in bits 0-31 and y in bits 32-63 of the first, z in the low half of the second); an out pointer is one cell and must stay valid across the call; a struct by value is packed into consecutive cells.

---

## 1. Outfit collections

A collection is a script-side set of `(kit, state)` items. Handle layout: **generation in the high 16 bits, slot in the low 16 bits** (`0x780042`, then `0x790042` after a release and re-request), so a stale handle never points at a new collection. The pool is small and shared with the game's scripts: release every handle you take.

| Native | Hash | RVA | Finding |
| :--- | :--- | :--- | :--- |
| `_REQUEST_OUTFIT_COLLECTION` | `0xF3C87E2F9F2FF6B1` | - | Returns a handle. **[called]** |
| `_RELEASE_OUTFIT_COLLECTION` | `0x8D7FC24751107432` | - | Releasing twice, or releasing `-1`, is safe. **[called]** |
| `_INSERT_OUTFIT_COLLECTION_ITEM` | `0x702229C7017811F7` | `0x03E82810` | `(collection, item)`. The item is a **value**, not a pointer: kit hash in the low 32 bits, state hash in the high 32 bits (state `base` is `0x44E21C90`). An unknown state is refused; inserting the same item twice leaves one. **[called]** |
| `_GET_ELEMENTS_OF_OUTFIT` | `0x279EBA5C6B88DD2F` | `0x03E85370` | `(collection, out, flags) -> bool`. **The out argument receives a three-cell (24-byte) value. A smaller buffer is overrun and the game crashes a few seconds later; 32 bytes was safe for 30 reads in a row [crash, called].** The first 8 bytes hold a pointer to a script array: count at `+0x08`, element size 8 at `+0x10`, elements from `+0x28`, each `{kit u32, state u32}`, which is exactly what the insert takes back. The array is reclaimed at the next wait: copy it in the same tick. Flag bit 0 = 1 includes the managed kits (body, head, hands, hair, body shape); 0 leaves them out. For one protagonist's full outfit: flag 0 returned false, flag 1 returned 36 kits. An empty or fully filtered list returns false and writes nothing. Handle `-1` returns false. |
| `_COPY_PED_OUTFIT_TO_COLLECTION` | `0xB50C7619AE6B8700` | - | Listed with `_GET_ELEMENTS_OF_OUTFIT` flag 0, the player's copy showed only the three worn clothing items (shoes, tank top, shorts). Listed with flag 1, a copy also holds the managed kits (body, head and the rest): that list dressed a ped in full, body and head included (recipe below). **[called]** Use one collection per copy: copying a second mode into the same collection is expected to clear the first **[code]**. |
| `_FETCH_OUTFIT_COLLECTION_KITS_ASYNC` | `0x7CB2C44217AD78A0` | `0x03E840E0` | `(collection, cancelToken, taskType)`; an async task (section 2). |
| `_ADD_INVENTORY_ITEM_TO_PED` | `0xCB938A84ADA7AA53` | `0x03E829C0` | `(ped, collection, cancelToken, taskType)`; the call the scripts use to dress a ped. |
| `_DOES_OUTFIT_EXIST` | `0x28E82D6395957260` | `0x03E83D50` | **`(hash, 0)` crashed the game [crash, called].** The first argument is an unchecked table index (`u8`), so a hash indexes far out of range. The correct order is **`(0, hash)`**. Same for `_DOES_KIT_EXIST` (`0x03E83CF0`, from code). |
| `_FORCE_APPLY_OUTFIT_COLLECTION_TO_PED` | `0x445E49C55E96BD9E` | - | Returned true for the player but did not change what the ped wore in most tests; one run changed head and hair. **Inconsistent, not usable to dress a ped.** **[called]** |

### Recipe: dress a ped from a collection

1. `_REQUEST_OUTFIT_COLLECTION`; keep the handle.
2. Fill it with every kit, the managed ones included. The way that worked: copy the dressed source ped into a **separate** collection with `_COPY_PED_OUTFIT_TO_COLLECTION`, list that with `_GET_ELEMENTS_OF_OUTFIT(source, out, 1)` (flag 1 keeps body, head, hands, hair and body shape), copy the list out in the same tick, release the source collection, then `_INSERT_OUTFIT_COLLECTION_ITEM` each listed item into the collection from step 1.
3. `_FETCH_OUTFIT_COLLECTION_KITS_ASYNC`; hold the task until it reports done. **Without the fetch, the add task ends at once with `0xFFFF` in the low 16 bits of its result at `+0x28`** (the collection it worked on; `0xFFFF` = none). The `u8` status byte at `+0x12` is not where that value shows.
4. `_ADD_INVENTORY_ITEM_TO_PED(ped, collection, 0, taskType)`; hold the task.
5. `_RELEASE_OUTFIT_COLLECTION`.

Result **[called] early sessions:** a ped was dressed in a 40-item outfit, body and head included, about 1.1 s after it appeared, with the items listed as in step 2. **Sending only clothes (a flag-0 list) replaced the whole outfit** (a shirt and shorts with no body): list with flag 1 so the managed kits go in too.

## 2. Async tasks and type tokens

The create and outfit natives return a pointer to a script-heap **task object** and take a **type token** as their last argument: the index of the result type in the calling script program's type table (43,802 of 46,527 for the ped task). Layout of the task: `u8` status at `+0x12` (5 = done), error cell at `+0x20` (non-zero = refused), result entity reference (2 cells) at `+0x28`. Type hashes: ped `0x50C400F33D4A0D55`, vehicle `0xB160382E3F59FF92`, outfit `0xAF22FD63D109E336`.

**Hazard [crash] early sessions:** there is no type check. Passing the ped token to an outfit native crashed the game, because the result is written into whatever type the token names. A ped made by the async create arrives hidden: `SET_ENTITY_VISIBLE(e, true)` and `SET_ENTITY_ALPHA(e, 255, false)` make it appear **[seen]**. Creation details: [ped-spawning-population-1.0.2.1.md](ped-spawning-population-1.0.2.1.md).

## 3. Ped tasks

| Native | Hash | RVA | Finding |
| :--- | :--- | :--- | :--- |
| `TASK_GO_STRAIGHT_TO_COORD` | `0xB0E190742894A84B` | `0x044C5BE0` | Takes a **0x50-byte struct block (10 cells)**: `+0x00` position (16 bytes), `+0x10` `f32` speed (move blend ratio), `+0x14` `i32` timeout in ms (`-1` = none; 0 and other negatives are rejected), `+0x20` `f32` heading (`40000.0` = don't care), `+0x24` entity reference. Measured: walks about 1.4 m/s, runs about 5 m/s with the game's own animation. A standing ped given `TASK_STAND_STILL(-1)` once then idles. **[called]** early sessions |
| `TASK_STAND_STILL` | `0x126CE6A66E641EC1` | `0x044C84E0` | `(ped, -1)` stands until cleared. **[called]** |
| `TASK_ACHIEVE_HEADING` | `0x6780E0C26C46C5C8` | `0x044C42E0` | Heading is in **radians**, not degrees. **[called]** |
| `CLEAR_PED_TASKS_IMMEDIATELY` | `0x834CDF67555CB075` | `0x044BD5C0` | `(ped, false, false)` takes a ped out of a car. **[called]** |
| `SET_PED_INTO_VEHICLE` | `0x61E3F9C208A4F29D` | `0x04BF8EA0` | Works. Seating cost about 2 ms once. **[called]** |
| `GET_VEHICLE_PED_IS_USING` / `GET_PED_IN_VEHICLE_SEAT` | `0xE5D157829F6B52FE` / `0x8F49AC9944BF22DD` | `0x04BF5050` / `0x04A85110` | Work. **[called]** |
| `TASK_ENTER_VEHICLE` | `0xB92F63573DF1AF55` | `0x04BFA020` | `(ped, veh, 5000, seat, 1.0, 0)` walks the ped into the vehicle. **[seen]** early sessions. `TASK_LEAVE_ANY_VEHICLE` (`0xC090DDB8AFB2AB20`) layout: code only. |
| `TASK_EVASIVE_ANIM` | `0xE43164F7A0DD6D91` | `0x044C7B40` | `(ped, threatPed, 0x2081)` makes the ped flinch in place; no combat roll or dive. **[called]** before 2026-12-10 |
| `TASK_SET_BLOCKING_OF_NON_TEMPORARY_EVENTS`, `SET_PED_KEEP_TASK` | `0x677CE2966F2DEA9E`, `0xF043FD1068E2C789` | `-`, `0x04BD95E0` | Work as expected (ped ignores events, keeps its task). **[called]** |
| `IS_PED_USING_ANY_SCENARIO` | `0x7F07AEBCA854B5CF` | `0x0445FC30` | Shop clerks and kiosk staff are scenario peds. A robbery script takes the clerk over as a mission actor, after which the ped is no longer a scenario ped. Removing "ambient" peds that were scenario peds deleted the staff the shops need. Inferred from behaviour on 2026-12-10, not from a dump. |

Do not call the older nine-cell `TASK_START_SCENARIO_IN_PLACE` (`0xD3102DEA56E81C60`); see the ABI page for the crash reason.

## 4. Ragdoll

| Native | Hash | RVA | Finding |
| :--- | :--- | :--- | :--- |
| `REQUEST_RAGDOLL_FOR_PED` | `0x54B629567F80CD9A` | `0x04BD49E0` | Takes a 16-cell block: cell 0 = kind hash in the low half (`relax` `0x4349E22B`) and the minimum time in ms in the high half, cell 1 = maximum time in ms. Works. **[called]** early sessions |
| `IS_PED_RAGDOLL` | `0xA7E3A4AAB81B1688` | - | A reliable read. **[called]** |
| `SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT` | `0x16F545DA2066C11A` | `0x04BD8330` | Sets or clears one flag bit (`0x4` of a flags field, set when the argument is **false**): 0 by default, 4 after `false`, 0 again after `true`. Only the stored bit was read; the ped being shoved was not tested. **[called]** |

## 5. Shooting and weapons

| Native | Hash | RVA | Finding |
| :--- | :--- | :--- | :--- |
| `SHOOT_SINGLE_BULLET_BETWEEN_COORDS` | `0x389F90D37989AB34` | `0x03E844A0` | A bullet **owned by a ped copy is never fired** (no hit, no impact). Owned by nobody (a null two-cell reference) it **is** fired: a test bullet with damage took 16 health. With damage 0, fired from about 0.8 m outside the body, it shows a shot without hurting the target. **[seen]** early sessions |
| `GIVE_WEAPON_COLLECTION_TO_PED` | `0x338DA2FB7665FB50` | `0x04A87EA0` | `(ped, loadout hash, reason hash)`. With `lo_police_officer` (`0xADBC0C67`) and `LoadOut` (`0x066532DD`) the ped was armed and `GET_BEST_PED_WEAPON` (`0x7477751D7B7C1671`) then returned `0x5875B5DC`. The set arrives a frame or more later: re-check what the ped holds on each use. **[called]** early sessions |
| `GET_CURRENT_PED_WEAPON`, `IS_PED_SHOOTING`, `GET_PED_LAST_WEAPON_IMPACT_COORD` | `0x465FE2ABC5781BB4`, `0x32F80E5ECB9E97D7`, `0x6C87037D8038A882` | - | Read a ped's weapon, a per-shot flag and the impact point. **[called]** |

## 6. Not confirmed

- Flag semantics of `_FORCE_APPLY_OUTFIT_COLLECTION_TO_PED` (several bits tested in code, meanings unknown) and which boolean of `_CLONE_PED_ASYNC` copies clothes.
- Melee: `TASK_PUT_PED_DIRECTLY_INTO_MELEE` reads one argument cell and ignores it per the decompile; no run.
- Scenario playback (`TASK_START_SCENARIO_IN_PLACE_HASH`) and task forwarding: not run in game.
- Steering-angle units, control-input override, no-collision pairs: contested between our notes, not stated here (see [vehicle-physics-controls-1.0.2.1.md](vehicle-physics-controls-1.0.2.1.md) for the vehicle side).
