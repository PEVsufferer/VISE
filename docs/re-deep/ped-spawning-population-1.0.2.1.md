<!-- SPDX-License-Identifier: MIT -->
# GTA VI Xbox Series `1.0.2.1` — Ped Spawning (`CREATE_PED`), Bodyguards / Companion Groups, Relationship Groups & World Population Density

Direct static reverse-engineering reference verified against `game_scarlett_master.exe` (Xbox Series / Scarlett `1.0.2.1`, PE64 `ImageBase=0x140000000`, `SizeOfImage=0x0B06D000`, `TimeDateStamp=0x6AF783D4`) and [`profiles/natives.1.0.2.1.json`](../../profiles/natives.1.0.2.1.json).

Machine-readable companion catalog: [ped-spawning-population-1.0.2.1.json](ped-spawning-population-1.0.2.1.json).

---

## Executive Summary

Every native ABI, cell offset, unread padding slot, hash width, `parEnumData` table, global address, and clamp behavior below is directly proven from x64 Capstone disassembly and `.data`/`.rdata` reads in `game_scarlett_master.exe`.

1. **Classic `PED::CREATE_PED`, `CREATE_RANDOM_PED`, and Sync `CLONE_PED` Are REMOVED — All `1.0.2.1` Ped Spawners Are Async (`u64` Task Handles) With Radians Heading & Unread Padding Slots:**
   - All `6` ped creation natives (`PED::_CREATE_PED_OUTFIT`, `_CREATE_PED_OUTFIT_VARIANT`, `_CREATE_PED_WITH_FLAGS`, `_CREATE_PED_VARIANT`, `_CREATE_PED_POPULATION_SET`, `_CREATE_ASYNC_PED_INSIDE_VEHICLE`) and both clone natives (`PED::_CLONE_PED_ASYNC`, `_CLONE_PED_ALT_ASYNC`) return an **8-byte `u64` RAGE 9 async task handle** via `CreateScriptAsyncHandle` (`0x0192D3C0`) — **NOT** a `16B` `Ped` `scrGuid`.
   - **Heading Is Strictly in RADIANS `(-pi, +pi]` (NOT Degrees):** `ValidatePedCreateParams` (`0x04BED74E..0x04BED7B0`) wraps heading modulo `2*pi` (`0x40C90FDB = 6.2831853f`) into `(-pi, +pi]` with zero `pi/180` conversion, and `CreatePedCore_Model` (`0x0115B613`) multiplies directly by `2/pi` (`0x3F22F983 = 0.63661975f`) for inline `sin/cos` rotation.
   - **Critical Unread Padding Slots:**
     - `PED::_CREATE_PED_OUTFIT` (`0x04BC8DC0`, 13 cells): **skips `+0x30` (cell 6)**!
     - `PED::_CREATE_PED_OUTFIT_VARIANT` (`0x04BC8CF0`, 14 cells): **skips `+0x38` (cell 7)**!
     - `PED::_CLONE_PED_ASYNC` (`0x04BC8A50`) & `_CLONE_PED_ALT_ASYNC` (`0x04BC89C0`, 8 cells): **skip `+0x20` (cell 4)**!
   - **Hash Width Split:** `PED::_CREATE_PED_OUTFIT*` and `STREAMING::*MODEL*` take **64-bit `MM3-64` model hashes** (`CBaseModelInfo+0x60`), whereas `PED::_CREATE_PED_WITH_FLAGS`, `_CREATE_PED_VARIANT`, `_CREATE_PED_POPULATION_SET`, and `_CREATE_ASYNC_PED_INSIDE_VEHICLE` take **32-bit `JOAAT32` archetype/pop-set hashes** resolved through Swiss-table `[0x09E2FF18]` (`0x001A3430`) or `[0x0A9EC8E0]` (`0x006DFD70`).
   - **Mandatory `scrThread` TLS & `scriptResourceId = 0` Rule:** `0x0115B522..0x0115B547` aborts unless an active `scrThread` (`state != 7`) is running, and `0x0192D3C0` dereferences `gs:[0x58]->[0]+0x1478`. Passing `scriptResourceId = -1` (bit 30 set) crashes `0x014A2270` out-of-bounds (`+0x1FFFFFFF8`) — **always pass `0`**.
   - **16-Byte `DELETE_PED` / `SET_PED_AS_NO_LONGER_NEEDED` Stack-Corruption Trap:** `PED::DELETE_PED` (`0x01A23369`), `ENTITY::DELETE_ENTITY` (`0x05ABEED7`), and `ENTITY::SET_PED_AS_NO_LONGER_NEEDED` (`0x01556AED`) all execute **`vmovups xmmword ptr [rsi], xmm0`**, zeroing **16 bytes** at the pointer passed in cell `+0x00`. Always back the pointer with `alignas(16) ScrGuid` (`16` bytes), and ensure script ownership via `ENTITY::SET_ENTITY_AS_MISSION_ENTITY`.
2. **Bodyguards, `CPedGroup` (`16B` Handles), `eAcquaintanceType` Re-Indexing & `PCF_NeverLeavesGroup`:**
   - **Ped Groups Are Now 16-Byte `PedGroup` `scrGuid` Handles (NOT `int32`):** `PED::GET_PED_GROUP_INDEX`, `CREATE_GROUP`, `SET_PED_AS_GROUP_LEADER` (which also adds a new 3rd arg `BOOL bForceReplaceLeader` at `+0x20`!), `SET_PED_AS_GROUP_MEMBER` (now supports up to **19 members** — `cmp eax, 0x12`), `SET_GROUP_FORMATION`, and `SET_GROUP_SEPARATION_RANGE` all operate on `16B` `PedGroup` handles.
   - **`PLAYER::GET_PLAYER_GROUP` (`0x04500FD0`) Is a TRAP:** It returns a `32-bit` `int` from a player interaction-option object (`RTTI 0x6FB75677`), **NOT** a `CPedGroup`. Always fetch the player's group via **`PED::GET_PED_GROUP_INDEX(playerPed)`**.
   - **`PED::SET_PED_NEVER_LEAVES_GROUP` Is REMOVED:** Use **`PED::SET_PED_CONFIG_FLAG(ped, 222 /*PCF_NeverLeavesGroup, 0xB0EEFEF6*/, true)`** (and flag **`31` = `PCF_KeepRelationshipGroupAfterCleanUp`**).
   - **`PED::ADD_RELATIONSHIP_GROUP` Takes `u32 JOAAT32` (NOT `const char*`):** `0x04BC66C5` loads `mov ecx, dword ptr [rax]`. Passing a string pointer truncates the address to 32 bits.
   - **CRITICAL `eAcquaintanceType` Re-Indexing (`0x8F0F2387` @ `.data:0x06D2FAC8`, `6` Entries `0..5`):** **`0 = ACQUAINTANCE_TYPE_PED_NONE`** (NOT Companion as in GTA V!), **`1 = ACQUAINTANCE_TYPE_PED_RESPECT`**, `2 = LIKE`, `3 = IGNORE`, `4 = DISLIKE`, `5 = HATE`. For allied bodyguards, use **`1` (`RESPECT`)** and/or assign the player's live relationship group hash from `PED::GET_PED_RELATIONSHIP_GROUP_HASH(playerPed)`.
   - **`PED::SET_PED_ACCURACY` (`0..100`):** Writes `accuracy * 0.01f` to `CPedCombatComponent+0x1730` (`eCombatFloats[66] = WeaponAccuracy`) and automatically sets `PerfectAccuracy` (`eCombatAttributes[79]`) when `accuracy == 100`.
3. **World Traffic & Ped Population Density (`Ghost Town Mode 0x` & `Traffic/Crowd Chaos 3x`):**
   - **CRITICAL `3x` TRAFFIC CHAOS DISCOVERY (Persistent Caps `0x0A4A7D1C` & `0x0A4A7D24`):**
     - `VEHICLE::SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME` (`0x04A9E360`) writes per-frame globals `0x0A4A7D14` (random traffic) and `0x0A4A7D20` (parked), which reset to `1.0f` every frame in `0x0095C700`.
     - **HOWEVER**, their consumers (`0x0513F348` and `0x04F566B8`) clamp the result with **`vminss`** against two **PERSISTENT** cap globals: **`0x0A4A7D1C`** (`g_RandomVehDensityCap`) and **`0x0A4A7D24`** (`g_ParkedVehDensityCap`). Calling `SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(3.0f)` alone is silently capped at `1.0f` unless you ALSO call **`VEHICLE::_SET_VEHICLE_DENSITY_MULTIPLIER_CAP(3.0f)`** (`0x5500241FDEFFE663`)!
     - Upstream misnaming: `VEHICLE::SET_AMBIENT_VEHICLE_RANGE_MULTIPLIER_THIS_FRAME` (`0xFA3FF61B2CBDA50C`) actually writes the **persistent** cap `0x0A4A7D1C` (not range, not per-frame).
   - **CRITICAL `3x` CROWD CHAOS TRAP (`vminss` Reduction-Only Ped Setters):**
     - `PedDensityPerFrameReset` (`0x0062F310`) resets all 8 floats at `0x06DD5880..0x06DD589F` to `1.0f` every frame (`vmovups ymmword ptr [0x06DD5880], ymm0`).
     - **`PED::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME`** (`0x03B6D4F0`) writes `0x06DD5880` **directly & unclamped** (`0x04ED4F00` has zero upper cap) -> works for **both `0.0f` and `3.0f`**!
     - **`PED::SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME`** (`0x03B6D520` -> `0x06DD588C`) and **`PED::_SET_WANDERING_PED_DENSITY_MULTIPLIER_THIS_FRAME`** (`0x03B6D500` -> `0x06DD5888`) execute **`vminss(cur, val)`** -> because `cur` starts every frame at `1.0f`, passing `3.0f` evaluates to `min(1.0f, 3.0f) == 1.0f` (**reduction-only** `[0.0f, 1.0f]` via native)!
   - **`MISC::CLEAR_AREA` Breaking ABI:** Consolidated to **4 cells (`0x20` bytes)**: `(Vector3_16B pos, f32 radius, u64 clearFlagsBitmask)`. Legacy `CLEAR_AREA_OF_VEHICLES/OBJECTS/COPS/PROJECTILES` are removed; `MISC::CLEAR_AREA_OF_PEDS`, `VEHICLE::_CLEAR_AMBIENT_VEHICLE_POPULATION`, and `PED::_CLEAR_ALL_PED_POPULATION` are LIVE.

---

## 1. Ped Spawning, Cloning & Deletion (`1.0.2.1`)

### 1.1 Architecture Overview

```mermaid
flowchart TD
    A["PED::_CREATE_PED_OUTFIT<br/>0xC3A8018F37C83A00 (+0x30 UNUSED)<br/>64-bit MM3-64 modelHash"] -->|"0x02145CF0 (r9b=1)"| CORE["CreatePedCore_Model<br/>0x0115B2F0"]
    B["PED::_CREATE_PED_OUTFIT_VARIANT<br/>0x84FAC91ED5FE7B56 (+0x38 UNUSED)"] -->|"0x04BEDAB0 (r9b=0)"| CORE
    C["PED::_CREATE_PED_WITH_FLAGS / _VARIANT<br/>32-bit JOAAT32 archetypeHash"] -->|"0x001A3430 ([0x09E2FF18])<br/>0x0115AF50"| CORE
    D["PED::_CREATE_PED_POPULATION_SET<br/>32-bit JOAAT32 popSetHash"] -->|"0x006DFD70 ([0x0A9EC8E0])<br/>0x0115AA20"| C
    CORE -->|"1. scrThread check (0x04F61E80, state!=7)<br/>2. ValidatePedCreateParams (0x04BED600)"| VAL["MI_TYPE_PED==6 | |x|,|y|<32768<br/>z<=-200 -> FindGroundZ 0x00FDBA70<br/>heading wrapped in RADIANS (-pi, pi]"]
    VAL -->|"3. Enqueue async (0x00C4FF40)<br/>4. Alloc GC handle (0x0192D3C0)"| ASYNC["Returns u64 Async Task Handle<br/>g_AsyncPedMgr [0x0AAD3CD0]+0x60"]
    ASYNC -->|"On spawn complete"| CB["OnAsyncPedCreated (0x01933530)<br/>0x002A6520(CPed*, &guid, 2)<br/>FulfillAsyncPedPromise (0x01F7B090)"]
    E["PED::_CREATE_ASYNC_PED_INSIDE_VEHICLE<br/>0xC66E5C39D8F38065"] -->|"[0x0AA552D0] == 0"| SYNC["CreatePedInsideVehSync (0x04C0CC00)<br/>CreatePedSync (0x03B6A750)"]
```

### 1.2 Removed Legacy Spawning & Deletion Natives

| Removed GTA V Native | Binary Proof (`1.0.2.1`) | Verified `1.0.2.1` Replacement |
| :--- | :--- | :--- |
| `PED::CREATE_PED` | Absent from `profiles/natives.1.0.2.1.json` & `.text` block `0x04BC8C20..0x04BC9120` | `PED::_CREATE_PED_OUTFIT` (`0xC3A8018F37C83A00`) or engine sync factory `0x03B6A750` |
| `PED::CREATE_RANDOM_PED` | Absent from `profiles/natives.1.0.2.1.json` | `PED::_CREATE_PED_POPULATION_SET` (`0x2871A7B6560A108E`) or runtime `CModelInfo` enum + `_CREATE_PED_OUTFIT` |
| `PED::CLONE_PED` | Absent from `profiles/natives.1.0.2.1.json` (`.text:0x04BC89C0..0x04BC8AE0` has async only) | `PED::_CLONE_PED_ASYNC` (`0x8028290CFD9E5C58`) / `_CLONE_PED_ALT_ASYNC` (`0xF6BF758C39719D5A`) |
| `PED::GET_PED_TYPE` | Absent from `profiles/natives.1.0.2.1.json` | `STREAMING::IS_MODEL_A_PED` (`0x292E82253C0F6216` -> `(info[0x99] & 7) == 6`) |

### 1.3 Direct Proof: Heading Units Are RADIANS `(-pi, +pi]`

Inside `ValidatePedCreateParams` (`0x04BED600`), heading enters in `xmm3` (`xmm6`) with **zero** degree-to-radian scaling (`0.0174532925f` is never loaded):

```asm
; ValidatePedCreateParams @ 0x04BED74E..0x04BED7B0
0x04BED74E: vbroadcastss xmm1, dword ptr [0x06159BE0] ; -3.14159265f (-pi)
0x04BED757: vmovss       xmm8, dword ptr [0x05FC6F80] ; +3.14159265f (+pi)
0x04BED76E: vmovss       xmm1, dword ptr [0x05FC6F84] ;  6.28318531f (2*pi)
0x04BED77A: call         0x05F40820                   ; fmodf(heading +/- pi, 2*pi) -> (-pi, +pi]
0x04BED7B0: vmovss       dword ptr [r14 + 0x14], xmm0 ; stored directly in radians
; CreatePedCore_Model @ 0x0115B613:
0x0115B613: vmulss       xmm0, xmm3, dword ptr [0x06159C48] ; * (2 / pi) = 0.63661975f for sin/cos!
```

Always convert degrees to radians (`headingDeg * (3.14159265f / 180.0f)`) before calling any `PED::_CREATE_PED_*` native!

### 1.4 Exact Cell Layouts — Ped Spawning, Cloning & Deletion Natives

#### `PED::_CREATE_PED_OUTFIT` (`0xC3A8018F37C83A00` @ `0x04BC8DC0` -> `0x02145CF0` -> `0x0115B2F0`) — 13 Cells (`0x68` Bytes)

| Cell | Offset | Type | Parameter | Verified Behavior & Notes |
| :---: | :--- | :--- | :--- | :--- |
| `0` | `+0x00` | `u64` | `modelHash64` | **64-bit `MM3-64`** (`CBaseModelInfo+0x60`); `0x04BED6B5` checks `(info[0x99] & 7) == 6` (`MI_TYPE_PED`) |
| `1..2` | `+0x08..+0x17` | `Vector3 (16B)` | `pos` | Packed `{x, y, z, pad}` via `vmovups xmm1, [rax+8]`; `|x|,|y| < 32768`; `z <= -200` calls `FindGroundZ` (`0x00FDBA70`) |
| `3` | `+0x18` | `f32` | `headingRad` | **RADIANS** (`(-pi, +pi]`) |
| `4` | `+0x20` | `BOOL` | `bRegisterAsNetworkObject` | Pass `0` (`false`) in single-player |
| `5` | `+0x28` | `BOOL` | `bScriptHostPed` | Pass `0` (`false`) in single-player |
| **`6`** | **`+0x30`** | **`u64` (UNUSED)** | **`unusedSlot6`** | **UNREAD BY STUB `0x04BC8DC0` — MUST pass `0`!** |
| `7..8` | `+0x38..+0x47` | `struct_12B` | `outfitSpec` | `qword[+0x38]` + `dword[+0x40]` copied to `params+0x54..+0x5F` (pass `0, 0` for default outfit) |
| `9` | `+0x48` | `BOOL` | `bApplyGroundHeightOffset` | If `true`, adds capsule/pelvis Z offset from `[0x0A9E88F0]` keyed by `[modelInfo+0x22C]` (`0x04BED743`) |
| `10` | `+0x50` | `scrArray*` | `optionalMetaTags` | Optional RAGE 9 script array of up to `16` `u32` tags (`0x0115B835`); pass `0` (`nullptr`) |
| `11` | `+0x58` | `u64` | `callbackHandle` | Passed to `0x0192D3C0`; pass `0` |
| `12` | `+0x60` | `i32` | `scriptResourceId` | Passed to `0x0192D3C0`; **MUST pass `0` — NEVER `-1`** (crashes `0x014A2270` OOB!) |

- **Return:** `u64` async task handle (`[ctx+8] = rax`). `PED::_CREATE_PED_OUTFIT` sets `r9b = 1` (`params+0x62 = 1`) and `params+0x46 = 0`.
- **`PED::_CREATE_PED_OUTFIT_VARIANT` (`0x84FAC91ED5FE7B56` @ `0x04BC8CF0` -> `0x04BEDAB0` -> `0x0115B2F0`) — 14 Cells (`0x70` Bytes):** Inserts `BOOL bVariantFlag` at `+0x20`, shifts `bNet`/`bScriptHost` to `+0x28`/`+0x30`, leaves **`+0x38` (cell 7) UNREAD**, shifts `outfitSpec` to `+0x40..+0x4F`, `bApplyGroundHeightOffset` to `+0x50`, `optionalMetaTags` to `+0x58`, `callbackHandle` to `+0x60`, `scriptResourceId` to `+0x68`, and passes `r9b = 0` to `0x0115B2F0`.

#### Complete Spawning, Cloning, Deletion & Model Streaming ABI Summary

| Native | Hash | Stub -> Impl RVA | Cells | Unread Slot | Exact Arg Cells (`scrValue* args`) | Return |
| :--- | :--- | :--- | ---: | :---: | :--- | :--- |
| `PED::_CREATE_PED_OUTFIT` | `0xC3A8018F37C83A00` | `0x04BC8DC0` -> `0x02145CF0` | 13 | **`+0x30`** | `+0x00 u64 model64`, `+0x08 Vec3(16B)`, `+0x18 f32 rad`, `+0x20/+0x28 BOOLs`, **`+0x30 PAD`**, `+0x38/+0x40 outfit(12B)`, `+0x48 BOOL zOff`, `+0x50 scrArray*`, `+0x58 u64 cb`, `+0x60 i32 resId(0)` | `u64` async |
| `PED::_CREATE_PED_OUTFIT_VARIANT` | `0x84FAC91ED5FE7B56` | `0x04BC8CF0` -> `0x04BEDAB0` | 14 | **`+0x38`** | `+0x00 u64 model64`, `+0x08 Vec3(16B)`, `+0x18 f32 rad`, `+0x20/+0x28/+0x30 BOOLs`, **`+0x38 PAD`**, `+0x40/+0x48 outfit(12B)`, `+0x50 BOOL zOff`, `+0x58 scrArray*`, `+0x60 u64 cb`, `+0x68 i32 resId(0)` | `u64` async |
| `PED::_CREATE_PED_WITH_FLAGS` | `0x0565F19B487129C6` | `0x04BC9040` -> `0x0115AB20` | 12 | *(none)* | `+0x00 u32 archHash32`, `+0x08 Vec3(16B)`, `+0x18 f32 rad`, `+0x20/+0x28/+0x30 BOOLs`, `+0x38 scrArray*`, `+0x40 BOOL`, `+0x48 f32[2]`, `+0x50 u64 cb`, `+0x58 i32 resId(0)` (`r9b=1`) | `u64` async |
| `PED::_CREATE_PED_VARIANT` | `0xCF902F3C2A90438D` | `0x04BC8F60` -> `0x04BEDA10` | 12 | *(none)* | Same as `_CREATE_PED_WITH_FLAGS` (`r9b=0`) | `u64` async |
| `PED::_CREATE_PED_POPULATION_SET` | `0x2871A7B6560A108E` | `0x04BC8E80` -> `0x0115AA20` | 12 | *(none)* | Same as `_CREATE_PED_WITH_FLAGS` (`+0x00 u32 popSetHash32` -> `0x006DFD70` -> `0x0115ABC0`) | `u64` async |
| `PED::_CREATE_ASYNC_PED_INSIDE_VEHICLE` | `0xC66E5C39D8F38065` | `0x04BF31A0` -> `0x04C0C590` | 9 | *(none)* | `+0x00 Veh(16B)`, `+0x10 u32 archHash32`, `+0x18 i32 seat(-1=drv)`, `+0x20/+0x28/+0x30 BOOLs`, `+0x38 u64 cb`, `+0x40 i32 resId(0)` | `u64` async |
| `PED::_CLONE_PED_ASYNC` | `0x8028290CFD9E5C58` | `0x04BC8A50` -> `0x04BEDDE0` | 8 | **`+0x20`** | `+0x00 Ped(16B)`, `+0x10 BOOL bNet`, `+0x18 BOOL bBlend`, **`+0x20 PAD`**, `+0x28 BOOL bCopy`, `+0x30 u64 cb`, `+0x38 i32 resId(0)` (`dl=1`) | `u64` async |
| `PED::_CLONE_PED_ALT_ASYNC` | `0xF6BF758C39719D5A` | `0x04BC89C0` -> `0x04BEDF60` | 8 | **`+0x20`** | Same as `_CLONE_PED_ASYNC` (`dl=0`) | `u64` async |
| `PED::DELETE_PED` | `0x066C9A3A33F10EBF` | `0x04BC9280` -> `0x01A232E0` | 1 | *(none)* | `+0x00 Ped_16B* pPedGuid` (**ZEROES 16 BYTES via `vmovups [rsi], xmm0` @ `0x01A23369`!**) | `void` |
| `ENTITY::DELETE_ENTITY` | `0x42E65B68B32C7387` | `0x03C06FF0` -> `0x05ABEE50` | 1 | *(none)* | `+0x00 Entity_16B* pEntityGuid` (**ZEROES 16 BYTES via `vmovups [rsi], xmm0` @ `0x05ABEED7`!**) | `void` |
| `ENTITY::_DELETE_ENTITY_DEFERRED` | `0x18DF83E9A16B15F6` | `0x03C06F90` -> `0x03C353D0` | 2 | *(none)* | `+0x00 Entity(16B)` (by value; skips `GtaScriptHandler` ownership check; gated by `0x02F5AB40`) | `void` |
| `ENTITY::SET_PED_AS_NO_LONGER_NEEDED` | `0xC9AB631CDA6A22BD` | `0x03C12F70` -> `0x01556AA0` | 1 | *(none)* | `+0x00 Ped_16B* pPedGuid` (**ZEROES 16 BYTES via `vmovups [rsi], xmm0` @ `0x01556AED`!** Identical to `SET_ENTITY_AS_NO_LONGER_NEEDED`) | `void` |
| `ENTITY::SET_ENTITY_AS_MISSION_ENTITY` | `0xF7D1A79123E63D77` | `0x03C12F00` -> `0x01852B70` | 4 | *(none)* | `+0x00 Entity(16B)`, `+0x10 BOOL bScriptHost`, `+0x18 BOOL bGrabFromOtherScript` | `void` |
| `STREAMING::REQUEST_MODEL` | `0x9DB903CF05D701C5` | `0x04461060` -> `0x019477F0` | 1 | *(none)* | `+0x00 u64 modelHash64` (`MM3-64`) | `void` |
| `STREAMING::HAS_MODEL_LOADED` | `0x622A2E49ED7C4747` | `0x044695E0` -> `0x01B95E00` | 1 | *(none)* | `+0x00 u64 modelHash64` (`MM3-64`) | `BOOL` |
| `STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED` | `0xD742B065B5269106` | `0x04460770` -> `0x04482280` | 1 | *(none)* | `+0x00 u64 modelHash64` (`MM3-64`) | `void` |

> **Ownership Requirement for `PED::DELETE_PED` & `SET_PED_AS_NO_LONGER_NEEDED`:**
> Both `0x01A2334F..0x01A23357` (`DELETE_PED`) and `0x01556B5B..0x01556B63` (`SET_PED_AS_NO_LONGER_NEEDED`) compare the ped's owning script handler against `GetCurrentScriptHandler()` (`0x00A54D90`). If you delete a ped created by another script or by world population, call `ENTITY::SET_ENTITY_AS_MISSION_ENTITY(ped, true, true)` first — otherwise `DELETE_PED` skips deletion while **still zeroing all 16 bytes of `*pPedGuid`**!

---

## 2. Bodyguards, Companion Groups, Relationships & Combat (`PED::`)

### 2.1 `CPedGroup` (`16B` Handles) & `CRelationshipManager` Layout

- **`CPedGroup` Handles Are `16B` `scrGuid`s:** Resolved by `0x059284D0` (mutable) / `0x05928500` (read-only).
  - `+0x40` (`stride 0xC0`): member ped pool handles (up to **19 members** — `0x04BE227C: cmp eax, 0x12; jg ret`, expanded from GTA V's 7).
  - `+0xE80`: leader ped pool handle (`RawPedPool` @ `0x0ABB6918`).
  - `+0x101C`: `float` separation range (enforced during `SET_PED_AS_GROUP_MEMBER` at `0x04BE22B5..0x04BE22D4`).
  - `+0x1250`: `CPedFormation*` active formation object.
- **`CRelationshipManager` (`0x0A9E9058` / `0x092DAFF0`):**
  - Sorted lookup array (`0x00113960` binary search): `*(void**)(base + 0x092DAFF0)` (`16B` entries `{ u32 hash, u32 pad, CRelationshipGroup* ptr }`), count `*(uint16_t*)(base + 0x092DAFF8)`.
  - `CRelationshipGroup` (`vtable 0x06538818` @ `0x03C60CE0`): `+0x10 u32 m_nameHash`, `+0x14 uint8_t m_relations[300]` (`cmp eax, 0x12B` @ `0x0214519B`), `+0x146 u16 m_index`, `+0x148 u8 m_flags` (bit `0` = script-owned, bit `6 / 0x40` = immutable pair).

### 2.2 Binary-Extracted `parEnumData` Tables

#### `eAcquaintanceType` (`0x8F0F2387` @ `.data:0x06D2FAC8`, `.rdata:0x06538630` — 6 Entries, 100% Cracked)

| Value | `atLiteralHashValue` | Verified Enumerator Name | GTA V Delta / Bodyguard Usage |
| :---: | :---: | :--- | :--- |
| **`0`** | `0x074830EB` | **`ACQUAINTANCE_TYPE_PED_NONE`** | **BREAKING:** `0` is **NONE**, NOT Companion! Resets relationship (replaces removed `CLEAR_RELATIONSHIP_BETWEEN_GROUPS`). |
| **`1`** | `0xAE622812` | **`ACQUAINTANCE_TYPE_PED_RESPECT`** | **Use `1` for allied Bodyguards / Companions!** |
| `2` | `0x25A5CDF1` | `ACQUAINTANCE_TYPE_PED_LIKE` | Friendly |
| `3` | `0x99A22764` | `ACQUAINTANCE_TYPE_PED_IGNORE` | Neutral / ignore |
| `4` | `0xABB21696` | `ACQUAINTANCE_TYPE_PED_DISLIKE` | Dislike |
| `5` | `0x3DA3EF61` | `ACQUAINTANCE_TYPE_PED_HATE` | Hostile (`SET_RELATIONSHIP_BETWEEN_GROUPS` rejects `> 5`) |

#### `eFormationType` (`0x97E05F75` @ `.data:0x06DD09D8`, `.rdata:0x065AD6B0` — 21 Entries) & `SET_GROUP_FORMATION` Remap (`.rdata:0x065ADB34`)

`PED::SET_GROUP_FORMATION` (`0x04BE2E90`) maps script IDs `0..16` via `0x0413BA80` (`.rdata:0x065ADB34`):

| Script ID (`SET_GROUP_FORMATION`) | Internal ID (`eFormationType`) | `atLiteralHashValue` | Verified Name |
| :---: | :---: | :---: | :--- |
| **`0`** | `0` | `0x7EEBC397` | **`FORMATION_LOOSE`** *(recommended bodyguard default)* |
| **`1`** | `1` | `0xD9958AFA` | **`FORMATION_SURROUND_FACING_INWARDS`** |
| **`2`** | `2` | `0xA67C6DCC` | **`FORMATION_SURROUND_FACING_AHEAD`** *(VIP escort ring)* |
| **`3`** | `3` | `0x1F186BB7` | **`FORMATION_LINE_ABREAST`** |
| *(internal only)* | `4` / `5` / `8` | `0xCE5183B4` / `0x0CB17C4B` / `0x8E2B0D7F` | `FORMATION_ARROWHEAD` / `FORMATION_V` / `FORMATION_SINGLE` |
| **`4`** | `7` | `0xE2B6A79F` | **`FORMATION_FOLLOW_IN_LINE`** |
| `5` | `9` | `0x79C5E7E6` | `FORMATION_CUSTOM` |
| `7` | `11` | `0x75171F6F` | `FORMATION_TWO_BY_TWO` |
| **`10`** | `14` | `0xEBA69384` | **`FORMATION_BUDDY`** |
| `6, 8, 9, 11..16` | `10, 12, 13, 15..20` | *(see JSON)* | `BINARY_HASH_ONLY` |

#### `ePopType` (`0x9B7F9EF6` @ `.data:0x06C0D448`, `.rdata:0x0652C770` — 11 Entries)

`0 = POPTYPE_UNKNOWN` (`0xAD60073D`), `1 = POPTYPE_RANDOM_PERMANENT` (`0x3C6B8733`), `2 = POPTYPE_RANDOM_PATROL` (`0x4EB97F4C`), `3 = POPTYPE_RANDOM_SCENARIO` (`0x09768FBE`), `4 = 0xA31BFFA9`, `5 = 0xF52FE1BF`, `6 = POPTYPE_PERMANENT` (`0x04C8BBA1`), `7 = POPTYPE_MISSION` (`0xDE6F1879`), `8 = POPTYPE_REPLAY` (`0x530C78C7`), `9 = POPTYPE_TOOL` (`0xE4F32312`), `10 = 0x28822597`.

#### Binary-Verified Relationship Group `JOAAT32` Hashes (`game_scarlett_master.exe`)

| Identifier | `JOAAT32` Hash | Binary Proof |
| :--- | :---: | :--- |
| **`REL_NO_RELATIONSHIP`** | `0x252FF97D` | Hardcoded immutable sentinel rejected at `0x05E8EC8C` & `0x05E8EC95` in `PED::SET_RELATIONSHIP_BETWEEN_GROUPS` |
| **`PLAYER`** | `0x6F0783F5` | `105` `.text` refs + `.rdata:0x063499A4` *(best practice: query live hash via `GET_PED_RELATIONSHIP_GROUP_HASH(playerPed)`)* |
| **`COP`** | `0xA49E591C` | `0x010D7942` in faction table initializer `0x010D7890` |
| **`MILITARY`** | `0xAD7B8C13` | `0x010D792B` in `0x010D7890` + `.rdata:0x0616F63C` |
| **`LAW`** | `0x11CA4541` | `0x010D7903` in `0x010D7890` (`24` `.text` refs) |
| `COMPANION` | `0x880E50D5` | `0x01BF061A` |
| `PRISONER` | `0x7EA26372` | `0x028403B1` |
| `MISSION2` | `0x80401068` | `0x003AE38D` (`15` `.text` refs) |
| `ALLIGATOR` / `DEER` / `CAT` | `0x5F66FD4B` / `0x31E50E10` / `0x4503A9A9` | `.rdata:0x0641B170` / `0x0641B17C` / `0x0641B1B8` |

> **Note on `CIVMALE` / `CIVFEMALE` / `ARMY`:** Those GTA V relationship group hashes do **not** appear hardcoded in `.text`/`.rdata`/`.data` of `game_scarlett_master.exe` (relationship tables are loaded from RPF metadata at runtime into `g_RelGroupArray` @ `0x092DAFF0`). Trainers can enumerate every live relationship group at runtime by reading `*(uint16_t*)(base + 0x092DAFF8)` entries from `*(uintptr_t*)(base + 0x092DAFF0)` (`stride 0x10`, `+0x00 u32 hash`) or verify a candidate hash via `PED::_IS_REGISTERED_RELATIONSHIP_GROUP(hash)`.

### 2.3 Verified Group, Relationship, Buddy & Combat Native ABI Table

| Native | Hash | Stub -> Impl RVA | Exact Arg Cells (`scrValue* args`) | Return | Verified Notes |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `PED::GET_PED_GROUP_INDEX` | `0x4B18598A0E9D1ECC` | `0x04BCC890` -> `0x05E8F3B0` | `+0x00 Ped(16B)` | **`PedGroup(16B)`** | Returns `16B` `scrGuid` (**use instead of `PLAYER::GET_PLAYER_GROUP`**) |
| `PLAYER::GET_PLAYER_GROUP` | `0xCF9B81F4F8A39054` | `0x04500FD0` -> `0x045170F0` | `+0x00 i32 handle` | `i32` | **TRAP:** Interaction-option group (`0x00FE7230`), NOT `CPedGroup`! |
| `PED::CREATE_GROUP` | `0xF011E5C26FC8F141` | `0x04BC8C20` -> `0x04BEDC80` | *(none)* | **`PedGroup(16B)`** | Zero args (GTA V `int unused` removed) |
| `PED::REMOVE_GROUP` | `0x89508FAC714D096F` | `0x04BD3F00` -> `0x05E8EF70` | `+0x00 PedGroup(16B)` | `void` | Destroys script group |
| `PED::DOES_GROUP_EXIST` | `0x060BF4418394F3DD` | `0x04BC9780` -> `0x04BE7B90` | `+0x00 PedGroup(16B)` | `BOOL` | Checks `0x05928500 != nullptr` |
| `PED::GET_GROUP_SIZE` | `0xA35F65BA7219601C` | `0x04BCAE70` -> `0x04BEB500` | `+0x00 PedGroup(16B)`, `+0x10 i32* hasLeader`, `+0x18 i32* count` | `void` | Writes `0/1` and member count |
| `PED::SET_PED_AS_GROUP_LEADER` | `0xAB9A0431D587E69F` | `0x04BD7AF0` -> `0x059283F0` | `+0x00 Ped(16B)`, `+0x10 PedGroup(16B)`, **`+0x20 BOOL bForce`** | `void` | **NEW 3rd arg:** pass `true` to replace existing leader |
| `PED::SET_PED_AS_GROUP_MEMBER` | `0x9A24CE4A60CB7F01` | `0x04BD7B80` -> `0x04BE21E0` | `+0x00 Ped(16B)`, `+0x10 PedGroup(16B)` | `void` | Max **19** members (`<= 18`); requires leader & within separation range |
| `PED::REMOVE_PED_FROM_GROUP` | `0x04EB943D128BFF80` | `0x04BD43F0` -> `0x04BE5690` | `+0x00 Ped(16B)` | `void` | Detaches ped from group |
| `PED::IS_PED_GROUP_MEMBER` | `0xCB98EE6E644FE1C7` | `0x04BD0840` -> `0x04BE7A90` | `+0x00 Ped(16B)`, `+0x10 PedGroup(16B)`, `+0x20 BOOL bPending` | `BOOL` | 3rd bool arg |
| `PED::IS_PED_IN_GROUP` | `0x2B53008BA76E353A` | `0x04BD0A70` -> `0x04BE7780` | `+0x00 Ped(16B)`, `+0x10 BOOL bSecondary` | `BOOL` | 2nd bool arg |
| `PED::GET_PED_AS_GROUP_LEADER` | `0x2A016C13A3319724` | `0x04BCB9F0` -> `0x04BEA870` | `+0x00 PedGroup(16B)` | `Ped(16B)` | Reads `group+0xE80` |
| `PED::GET_PED_AS_GROUP_MEMBER` | `0x30DC1268AEBAAB7C` | `0x04BCBA60` -> `0x04BEA7D0` | `+0x00 PedGroup(16B)`, `+0x10 i32 index` | `Ped(16B)` | Reads `group + 0x40 + index * 0xC0` |
| `PED::SET_GROUP_FORMATION` | `0x508173E131D0A03C` | `0x04BD7040` -> `0x04BE2E90` | `+0x00 PedGroup(16B)`, `+0x10 i32 formationId(0..16)` | `void` | Remaps via `.rdata:0x065ADB34` |
| `PED::SET_GROUP_FORMATION_SPACING` | `0xB3D736E9E262BAFF` | `0x04BD6FD0` -> `0x04BE2EE0` | `+0x00 PedGroup(16B)`, `+0x10 f32 sp`, `+0x18 f32 s1`, `+0x20 f32 s2` | `void` | Formation spacing |
| `PED::SET_GROUP_SEPARATION_RANGE` | `0x73011B1BBEFD387A` | `0x04BD70A0` -> `0x04BE2E40` | `+0x00 PedGroup(16B)`, `+0x10 f32 rangeMeters` | `void` | Updates `group+0x101C` |
| `PED::SET_PED_CAN_TELEPORT_TO_GROUP_LEADER` | `0x4C0DB9B8D1D0BDBF` | `0x04BD8430` -> `0x04BE1A70` | `+0x00 Ped(16B)`, `+0x10 PedGroup(16B)`, `+0x20 BOOL` | `void` | Sets bit 28 of `[0x04FA1860+0xE40]` |
| `PED::_SET_ENABLE_GROUP_FOLLOW` | `0x4E6F915D5756A313` | `0x04BD6AB0` -> `0x04BE3240` | `+0x00 PedGroup(16B)`, `+0x10 BOOL enable` | `void` | Enables group follow |
| `PED::SET_PED_KEEP_TASK` | `0xF043FD1068E2C789` | `0x04BD95E0` -> `0x02144690` | `+0x00 Ped(16B)`, `+0x10 BOOL toggle` | `void` | Sets `CPedECS_C40+0x24` bit 20 |
| `PED::ADD_RELATIONSHIP_GROUP` | `0xD6A6DBC9C781CF9A` | `0x04BC66A0` -> `0x04BEF710` | **`+0x00 u32 groupHash32`**, `+0x08 u32* outHash` | `BOOL` | **BREAKING:** `JOAAT32` hash, NOT `const char*`! |
| `PED::REMOVE_RELATIONSHIP_GROUP` | `0x54C6C25D4945DBBB` | `0x04BD4700` -> `0x05E8EF20` | `+0x00 u32 groupHash32` | `void` | Script-owned groups only (`+0x148 & 1`) |
| `PED::SET_PED_RELATIONSHIP_GROUP_HASH` | `0x7D62226D37F58B53` | `0x04BDA5D0` -> `0x01742A40` | `+0x00 Ped(16B)`, `+0x10 u32 groupHash32` | `void` | Assigns ped's active relationship group |
| `PED::GET_PED_RELATIONSHIP_GROUP_HASH` | `0x9D26A0FB82422FB7` | `0x04BCD6A0` -> `0x021454B0` | `+0x00 Ped(16B)` | `u32` | Queries ped's live relationship group hash |
| `PED::SET_RELATIONSHIP_BETWEEN_GROUPS` | `0xC8A5C85240DA1476` | `0x04BDB410` -> `0x05E8EC60` | `+0x00 i32 rel(0..5)`, `+0x08 u32 g1`, `+0x10 u32 g2` | `void` | `0=NONE, 1=RESPECT, 2=LIKE, 3=IGNORE, 4=DISLIKE, 5=HATE` |
| `PED::GET_RELATIONSHIP_BETWEEN_PEDS` | `0xF1508EDE145A52C5` | `0x04BCE450` -> `0x02145170` | `+0x00 Ped(16B)`, `+0x10 Ped(16B)` | `i32` | Reads `relGroupA+0x14[relGroupB_idx]` |
| `PED::SET_PED_ACCURACY` | `0xE2B62149851047A3` | `0x04BD78E0` -> `0x05E8EDD0` | `+0x00 Ped(16B)`, `+0x10 i32 accuracy(0..100)` | `void` | Writes `CPedCombatComponent+0x1730`; `100` also sets `PerfectAccuracy` (`attr 79`) |
| `PED::GET_PED_ACCURACY` | `0x1343F329C80B52A9` | `0x04BCB8E0` -> `0x04BEA930` | `+0x00 Ped(16B)` | `i32` | Returns `int(WeaponAccuracy * 100.0f)` or `-1` |
| `PED::SET_PED_COMBAT_ABILITY` | `0xC94D0257389DD3F2` | `0x03CD79C0` -> `0x0208D970` | `+0x00 Ped(16B)`, `+0x10 i32 ability(0..3)` | `void` | `0=Poor, 1=Average, 2=Professional, 3` |
| `PED::_BUDDY_ADD_PED` | `0xCB3636BCC4F7AAC1` | `0x04BC6FA0` -> `0x04BEF330` | `+0x00 Ped(16B) owner`, `+0x10 Ped(16B) buddy` | `void` | GTA VI native Buddy companion link (`0x007BA8D0`) |
| `PED::_SET_ENABLE_BUDDY_MODE` | `0xBF113FA5B6CEF325` | `0x04BD6A30` -> `0x04BE3280` | `+0x00 Ped(16B)`, `+0x10 BOOL enable` | `void` | Toggles Buddy AI mode (`0x039A7520`) |

### 2.4 Verified C++20 Bodyguard / Companion Spawn & Setup Sequence (`1.0.2.1`)

Because GTA VI `1.0.2.1` ships zero hardcoded ambient ped model names in `.rdata` (and legacy GTA V `s_m_*` / `a_m_*` names do not exist), a rock-solid bodyguard spawner **MUST**:
1. Pick a live, already-registered `64-bit MM3-64` ped model hash from **`CModelInfo`** (`(info[0x99] & 7) == 6`, see [`player-swap-and-mods-1.0.2.1.md`](player-swap-and-mods-1.0.2.1.md) §3.2) — or query the partner's model via `PERSCHAR::_GET_PERSCHAR_MODEL_NAME` (`0x39FE8C2E5FF208F9`).
2. Run inside an active `scrThread` (`state != 7`, TLS valid), stream the `64-bit` model via `STREAMING::REQUEST_MODEL` / `HAS_MODEL_LOADED`, and spawn via `PED::_CREATE_PED_OUTFIT` with **radians heading**, **dummy `0` at cell `+0x30`**, and **`scriptResourceId = 0`**.
3. Configure group membership (`16B` `PedGroup` from `PED::GET_PED_GROUP_INDEX`), `PCF_NeverLeavesGroup` (`222`), `PCF_KeepRelationshipGroupAfterCleanUp` (`31`), live player relationship group (`GET_PED_RELATIONSHIP_GROUP_HASH(playerPed)`), combat attributes (`AlwaysFight = 7`, `AlwaysEquipBestWeapon = 6`, `UseInfiniteClips = 107`), `SET_PED_COMBAT_ABILITY(2)`, and `SET_PED_ACCURACY(100)`.

```cpp
// Verified GTA VI 1.0.2.1 Bodyguard / Companion Spawn & Configuration (C++20)
// MUST run inside a live script-thread hook (scrThread state != 7).

namespace gta6_bodyguard {
    struct alignas(16) ScrGuid {
        uint64_t lo = 0;
        uint64_t hi = 0;
        bool valid() const { return lo != 0; }
    };

    struct alignas(16) Vec3Packed {
        float x, y, z, pad = 0.0f;
    };

    // Verified 1.0.2.1 Native Hashes
    constexpr uint64_t kRequestModel              = 0x9DB903CF05D701C5ULL;
    constexpr uint64_t kHasModelLoaded            = 0x622A2E49ED7C4747ULL;
    constexpr uint64_t kSetModelNoLongerNeeded    = 0xD742B065B5269106ULL;
    constexpr uint64_t kCreatePedOutfit           = 0xC3A8018F37C83A00ULL;
    constexpr uint64_t kDeletePed                 = 0x066C9A3A33F10EBFULL;
    constexpr uint64_t kSetEntityAsMissionEntity  = 0xF7D1A79123E63D77ULL;
    constexpr uint64_t kGetPedGroupIndex          = 0x4B18598A0E9D1ECCULL;
    constexpr uint64_t kCreateGroup               = 0xF011E5C26FC8F141ULL;
    constexpr uint64_t kDoesGroupExist            = 0x060BF4418394F3DDULL;
    constexpr uint64_t kSetPedAsGroupLeader       = 0xAB9A0431D587E69FULL;
    constexpr uint64_t kSetPedAsGroupMember       = 0x9A24CE4A60CB7F01ULL;
    constexpr uint64_t kSetGroupFormation         = 0x508173E131D0A03CULL;
    constexpr uint64_t kSetGroupSeparationRange   = 0x73011B1BBEFD387AULL;
    constexpr uint64_t kSetPedCanTeleportToLeader = 0x4C0DB9B8D1D0BDBFULL;
    constexpr uint64_t kSetPedConfigFlag          = 0x40BE3B9CE6EC01B3ULL;
    constexpr uint64_t kSetPedKeepTask            = 0xF043FD1068E2C789ULL;
    constexpr uint64_t kGetPedRelGroupHash        = 0x9D26A0FB82422FB7ULL;
    constexpr uint64_t kSetPedRelGroupHash        = 0x7D62226D37F58B53ULL;
    constexpr uint64_t kSetPedCombatAttributes    = 0xF86A1FE660886B8CULL;
    constexpr uint64_t kSetPedCombatAbility       = 0xC94D0257389DD3F2ULL;
    constexpr uint64_t kSetPedAccuracy            = 0xE2B62149851047A3ULL;

    // 1) Pick a guaranteed-valid 64-bit MM3-64 ped model hash from live CModelInfo
    //    (MI_TYPE_PED == 6 @ info+0x99; hash @ info+0x60).
    inline uint64_t PickLoadedPedModelHash64(uintptr_t gameBase, size_t pickIndex = 0) {
        const uintptr_t slotBase = *reinterpret_cast<const uintptr_t*>(gameBase + 0x076D5C98);
        const uint32_t  stride   = *reinterpret_cast<const uint32_t*>(gameBase + 0x076D5CA0);
        const uint32_t  maxSlots = *reinterpret_cast<const uint32_t*>(gameBase + 0x076D5CA8);
        const auto*     bitmap   = *reinterpret_cast<const uint8_t* const*>(gameBase + 0x076D5CC0);
        if (!slotBase || !stride || !bitmap || maxSlots > 0x3FFFFFu) return 0;

        uint64_t first = 0;
        size_t seen = 0;
        for (uint32_t s = 0; s < maxSlots; ++s) {
            if (((bitmap[s >> 3] >> (s & 7)) & 1u) == 0) continue;
            const auto* info = *reinterpret_cast<const uint8_t* const*>(slotBase + static_cast<size_t>(s) * stride);
            if (!info || (info[0x99] & 0x07u) != 6u) continue;
            const uint64_t h = *reinterpret_cast<const uint64_t*>(info + 0x60);
            if (!h) continue;
            if (!first) first = h;
            if (seen++ == pickIndex) return h;
        }
        return first;
    }

    // 2) Enqueue async ped spawn via PED::_CREATE_PED_OUTFIT (13 cells, +0x30 dummy 0, heading in RADIANS).
    template <typename InvokeFn>
    uint64_t EnqueueSpawnPed(uint64_t modelHash64, Vec3Packed pos, float headingDeg, InvokeFn&& invoke) {
        const float headingRad = headingDeg * (3.14159265358979323846f / 180.0f);
        uint64_t posLo = 0, posHi = 0;
        std::memcpy(&posLo, &pos.x, 8);
        std::memcpy(&posHi, &pos.z, 8);
        uint32_t radBits = 0;
        std::memcpy(&radBits, &headingRad, 4);

        // Exact 13-cell ABI for PED::_CREATE_PED_OUTFIT (0xC3A8018F37C83A00):
        //   +0x00: u64 modelHash64
        //   +0x08..+0x10: packed 16B Vector3
        //   +0x18: f32 headingRad (RADIANS!)
        //   +0x20: bNet = 0, +0x28: bScriptHost = 0
        //   +0x30: UNUSED PADDING SLOT = 0  <-- MANDATORY!
        //   +0x38, +0x40: outfitSpec = 0, 0
        //   +0x48: bApplyGroundHeightOffset = 1
        //   +0x50: optionalMetaTags = nullptr (0)
        //   +0x58: callbackHandle = 0
        //   +0x60: scriptResourceId = 0     <-- NEVER -1!
        return invoke.template CallU64(
            kCreatePedOutfit,
            modelHash64, posLo, posHi, uint64_t{radBits},
            uint64_t{0}, uint64_t{0},
            uint64_t{0},              // +0x30 unread padding slot
            uint64_t{0}, uint64_t{0}, // +0x38/+0x40 default outfitSpec
            uint64_t{1},              // +0x48 ground height offset
            uint64_t{0}, uint64_t{0}, // +0x50 metaTags, +0x58 cbHandle
            uint64_t{0});             // +0x60 scriptResourceId = 0
    }

    // 3) Configure a spawned Ped as a loyal Bodyguard of playerPed.
    template <typename InvokeFn>
    void ConfigureBodyguard(ScrGuid playerPed, ScrGuid guardPed, InvokeFn&& invoke) {
        if (!playerPed.valid() || !guardPed.valid()) return;

        // Fetch or create the player's 16B CPedGroup (NEVER use PLAYER::GET_PLAYER_GROUP!)
        ScrGuid group = invoke.template CallGuid(kGetPedGroupIndex, playerPed.lo, playerPed.hi);
        if (!group.valid() || !invoke.template CallBool(kDoesGroupExist, group.lo, group.hi)) {
            group = invoke.template CallGuid(kCreateGroup);
            invoke.template CallVoid(kSetPedAsGroupLeader,
                playerPed.lo, playerPed.hi, group.lo, group.hi, uint64_t{1} /*bForceReplace*/);
        }

        // Expand separation range BEFORE adding member (0x04BE22B5 checks group+0x101C)
        uint32_t rangeBits = 0; float range = 250.0f; std::memcpy(&rangeBits, &range, 4);
        invoke.template CallVoid(kSetGroupSeparationRange, group.lo, group.hi, uint64_t{rangeBits});
        invoke.template CallVoid(kSetGroupFormation, group.lo, group.hi, uint64_t{0} /*FORMATION_LOOSE*/);

        // Add bodyguard to group & enable leader teleportation
        invoke.template CallVoid(kSetPedAsGroupMember, guardPed.lo, guardPed.hi, group.lo, group.hi);
        invoke.template CallVoid(kSetPedCanTeleportToLeader,
            guardPed.lo, guardPed.hi, group.lo, group.hi, uint64_t{1});

        // Match player's live relationship group (no hardcoded GTA V strings needed!)
        const uint32_t playerRel = invoke.template CallU32(kGetPedRelGroupHash, playerPed.lo, playerPed.hi);
        if (playerRel != 0) {
            invoke.template CallVoid(kSetPedRelGroupHash, guardPed.lo, guardPed.hi, uint64_t{playerRel});
        }

        // Verified 1.0.2.1 ePedScriptConfigFlags (replaces removed SET_PED_NEVER_LEAVES_GROUP):
        invoke.template CallVoid(kSetPedConfigFlag, guardPed.lo, guardPed.hi, uint64_t{222} /*PCF_NeverLeavesGroup*/, uint64_t{1});
        invoke.template CallVoid(kSetPedConfigFlag, guardPed.lo, guardPed.hi, uint64_t{31}  /*PCF_KeepRelationshipGroupAfterCleanUp*/, uint64_t{1});
        invoke.template CallVoid(kSetPedKeepTask, guardPed.lo, guardPed.hi, uint64_t{1});

        // Verified 1.0.2.1 Combat Attributes & Accuracy:
        invoke.template CallVoid(kSetPedCombatAttributes, guardPed.lo, guardPed.hi, uint64_t{6}   /*AlwaysEquipBestWeapon*/, uint64_t{1});
        invoke.template CallVoid(kSetPedCombatAttributes, guardPed.lo, guardPed.hi, uint64_t{7}   /*AlwaysFight*/, uint64_t{1});
        invoke.template CallVoid(kSetPedCombatAttributes, guardPed.lo, guardPed.hi, uint64_t{43}  /*DisableFleeFromCombat*/, uint64_t{1});
        invoke.template CallVoid(kSetPedCombatAttributes, guardPed.lo, guardPed.hi, uint64_t{107} /*UseInfiniteClips*/, uint64_t{1});
        invoke.template CallVoid(kSetPedCombatAbility, guardPed.lo, guardPed.hi, uint64_t{2} /*CA_Professional*/);
        invoke.template CallVoid(kSetPedAccuracy, guardPed.lo, guardPed.hi, uint64_t{100} /*auto-sets PerfectAccuracy*/);
    }

    // 4) Safe 16-byte-aligned deletion (avoids vmovups stack corruption!)
    template <typename InvokeFn>
    void SafeDeletePed(ScrGuid& ped, InvokeFn&& invoke) {
        if (!ped.valid()) return;
        alignas(16) ScrGuid local = ped;
        invoke.template CallVoid(kSetEntityAsMissionEntity, local.lo, local.hi, uint64_t{1}, uint64_t{1});
        invoke.template CallVoid(kDeletePed, reinterpret_cast<uint64_t>(&local));
        ped = local; // zeroed by vmovups xmmword ptr [rsi], xmm0
    }
}
```

---

## 3. World Traffic & Ped Population Density (`VEHICLE::` / `PED::` / `POPULATION::` / `MISC::`)

### 3.1 Density Multiplier Pipeline & Per-Frame Reset Proof

```mermaid
flowchart LR
    subgraph VEH["Vehicle Population Multipliers"]
        V1["SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME<br/>SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME"] -->|"0x0095C720"| G1["0x0A4A7D14<br/>Reset to 1.0f/frame<br/>(0x0095C713)"]
        V2["SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME"] -->|"0x0095C760"| G2["0x0A4A7D20<br/>Reset to 1.0f/frame<br/>(0x0095C709)"]
        V3["_SET_VEHICLE_DENSITY_MULTIPLIER_CAP<br/>0x5500241FDEFFE663"] -->|"0x03109200 / 0x03109210"| CAPS["PERSISTENT CAPS!<br/>0x0A4A7D1C (random)<br/>0x0A4A7D24 (parked)"]
        G1 -->|"0x0513F348: vminss"| VEFF["Effective Random Traffic<br/>min(eff, [0x0A4A7D1C])"]
        CAPS --> VEFF
        G2 -->|"0x04F566B8: vminss"| PEFF["Effective Parked Traffic<br/>min(eff, [0x0A4A7D24])"]
        CAPS --> PEFF
    end
    subgraph PED["Ped Population Multipliers"]
        P1["SET_PED_DENSITY_MULTIPLIER_THIS_FRAME"] -->|"0x03B6D4F0 (direct write)"| PG1["0x06DD5880 (UNCLAMPED!)<br/>Reset to 1.0f/frame (0x0062F319)"]
        P2["SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME<br/>_SET_WANDERING_PED_DENSITY_MULTIPLIER_THIS_FRAME"] -->|"0x03B6D520 / 0x03B6D500<br/>vminss(cur, val)"| PG2["0x06DD588C / 0x06DD5888<br/>REDUCTION ONLY (<= 1.0f)!"]
    end
```

### 3.2 Complete Global Address, Reset & Clamp Table

| Global RVA | Type | Name | Per-Frame Reset | Setter Behavior | Consumer Clamp / `3x` Viability |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **`0x0A4A7D14`** | `float` | `g_RandomVehDensityMult` | `1.0f` @ `0x0095C713` | `\|cur-1\| <= 1e-6 ? val : min(cur, val)` (`0x0095C720`) | **Capped by `[0x0A4A7D1C]`** (`0x0513F348`) -> Raise cap to `3.0f`! |
| **`0x0A4A7D18`** | `float` | `g_VehDensityOnRoadsMult` | `1.0f` @ `0x0095C713` | `\|cur-1\| <= 1e-6 ? val : min(cur, val)` (`0x031091C0`) | **Unclamped** read @ `0x03110B65` -> `0x` & `3x` work directly! |
| **`0x0A4A7D1C`** | `float` | `g_RandomVehDensityCap` | **PERSISTENT** | Direct write (`0x03109200`) | **Upper cap on random traffic** (`0x0513F348`). Set to `3.0f` for Chaos! |
| **`0x0A4A7D20`** | `float` | `g_ParkedVehDensityMult` | `1.0f` @ `0x0095C709` | `\|cur-1\| <= 1e-6 ? val : min(cur, val)` (`0x0095C760`) | **Capped by `[0x0A4A7D24]`** (`0x04F566B8`) -> Raise cap to `3.0f`! |
| **`0x0A4A7D24`** | `float` | `g_ParkedVehDensityCap` | **PERSISTENT** | Direct write (`0x03109210`) | **Upper cap on parked vehicles** (`0x04F566B8`). Set to `3.0f` for Chaos! |
| **`0x06DD5880`** | `float` | `g_PedDensityMult` | `1.0f` @ `0x0062F319` | Direct unclamped write (`0x03B6D4F0`) | **Unclamped** (`[0x06DD5880] * [0x06DD5870]` @ `0x04ED4F00`) -> **`0x` & `3x` WORK!** |
| **`0x06DD5888`** | `float` | `g_WanderingPedDensityMult` | `1.0f` @ `0x0062F319` | `vminss(cur, val)` (`0x03B6D508`) | **REDUCTION ONLY `[0.0, 1.0]` via native!** Consumer `0x04EA85E5` unclamped. |
| **`0x06DD588C`** | `float` | `g_ScenarioPedDensityMult` | `1.0f` @ `0x0062F319` | `vminss(cur, val)` (`0x03B6D528`) | **REDUCTION ONLY `[0.0, 1.0]` via native!** |
| `0x06D31B58` | `float` | `g_MaxAmbientPedDensity` | **PERSISTENT** (`1.0f`) | Rejects outside `[0.0, 1.0]` (`0x03B6E490`) | `vminss` @ `0x000405D3` |
| `0x09274020..3B` | `float[7]` | `g_PopDensityScales` | **PERSISTENT** | Clamped `[0.0, 1.0]` (`0x03B6E4C0`) | Slots `5, 6, 4, 3, 0, 2` via `POPULATION::_SET_DENSITY_SCALE_1..6` |
| `0x06D31B5C..5F` | `u8[4]` | `g_AmbientPopTypeEnabled` | **PERSISTENT** | `BOOL` (`0x05F18500`) | Types `0, 1, 3, 2` via `POPULATION::_ENABLE_AMBIENT_POPULATION_TYPE` |
| `0x06D31B60..62` | `u8[3]` | `g_AmbientPopSubtypesEnabled` | **PERSISTENT** | `BOOL` (`0x0451B530`) | Mask bits `1, 2, 4` via `_SET_AMBIENT_POPULATION_SUBTYPES_ENABLED` |
| `0x09E2566C..6F` | `u8[4]` | `g_AmbientPopClearFlags` | Consumed by tick | `= 1` (`0x0451BBF0`) | Indexed via `.rdata:0x06625DC0[0..3]` (`_CLEAR_ALL_AMBIENT_POPULATION_OF_TYPE`) |
| `0x092DFAC0` | `u8` | `g_ClearAmbientVehPopFlag` | Cleared @ `0x03CECA39` | `= 1` (`0x03CEA980`) | Instant ambient vehicle sweep (`VEHICLE::_CLEAR_AMBIENT_VEHICLE_POPULATION`) |

### 3.3 Verified Population, Density & Area-Clear Native ABI Table

| Native | Hash | Stub -> Impl RVA | Exact Arg Cells (`scrValue* args`) | Verified Effect & Clamp |
| :--- | :--- | :--- | :--- | :--- |
| `VEHICLE::SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME` | `0x03D84ECC9F9C8B14` | `0x04A92990` -> `0x04A9E360` | `+0x00 f32 mult` | Sets `0x0A4A7D14` & `0x0A4A7D20` (pair with `_SET_VEHICLE_DENSITY_MULTIPLIER_CAP` for `> 1.0f`) |
| `VEHICLE::SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME` | `0x6F1E15F3E06E2BBB` | `0x04A90FD0` -> `0x0095C720` | `+0x00 f32 mult` | Sets `0x0A4A7D14` (per-frame) |
| `VEHICLE::SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME` | `0xC729E2B501205689` | `0x04A908C0` -> `0x0095C760` | `+0x00 f32 mult` | Sets `0x0A4A7D20` (per-frame) |
| `VEHICLE::_SET_VEHICLE_DENSITY_MULTIPLIER_ON_ROADS_THIS_FRAME` | `0x48E24B3273B0167D` | `0x04A92940` -> `0x031091C0` | `+0x00 f32 mult` | Sets `0x0A4A7D18` (per-frame, unclamped) |
| `VEHICLE::_SET_VEHICLE_DENSITY_MULTIPLIER_CAP` | `0x5500241FDEFFE663` | `0x04A928F0` -> `0x04A9E3A0` | `+0x00 f32 cap` | **Sets BOTH persistent caps `0x0A4A7D1C` & `0x0A4A7D24`!** |
| `VEHICLE::_SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_CAP` | `0xE0650B81A99AC517` | `0x04A90870` -> `0x03109210` | `+0x00 f32 cap` | Sets persistent `0x0A4A7D24` |
| `VEHICLE::SET_AMBIENT_VEHICLE_RANGE_MULTIPLIER_THIS_FRAME` | `0xFA3FF61B2CBDA50C` | `0x04A8E170` -> `0x03109200` | `+0x00 f32 cap` | **MISNAMED:** Sets persistent `0x0A4A7D1C` (random veh density cap) |
| `VEHICLE::_CLEAR_AMBIENT_VEHICLE_RANGE_MULTIPLIER` | `0x3210EACB106ACAB4` | `0x04A7F920` -> `0x04ABBB10` | *(none)* | Resets persistent `0x0A4A7D1C = 1.0f` |
| `VEHICLE::_CLEAR_PARKED_VEHICLE_DENSITY_MULTIPLIER` | `0xEDDCDDDD92A5C845` | `0x04A7FB90` -> `0x04ABB880` | *(none)* | Resets persistent `0x0A4A7D24 = 1.0f` |
| `VEHICLE::SET_VEHICLE_POPULATION_BUDGET` | `0x9A7EE6A1D6661AD0` | `0x03CD8BC0` -> `0x03CDC750` | `+0x00 i32 budget(0..2)` | Valid range `0..2` only (`cmp ecx, 2; jbe`) |
| `VEHICLE::_CLEAR_AMBIENT_VEHICLE_POPULATION` | `0xDDC1721536129101` | `0x03CCE090` -> `0x03CEA980` | *(none)* | Sets `0x092DFAC0 = 1` (instant ambient vehicle clear) |
| `VEHICLE::INSTANTLY_FILL_VEHICLE_POPULATION` | `0xCFD94ED0E00FF24B` | `0x04A88660` -> `0x01D001A0` | *(none)* | Triggers immediate traffic repopulation |
| `PED::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME` | `0x20E10293D13ADD21` | `0x04BD8960` -> `0x03B6D4F0` | `+0x00 f32 mult` | **Unclamped** write to `0x06DD5880` (`0x` & `3x` both work!) |
| `PED::SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME` | `0x5E3FC76785AA9EBC` | `0x04BDB5E0` -> `0x03B6D520` | `+0x00 f32 mult` | `vminss` reduction-only (`[0.0, 1.0]`) on `0x06DD588C` |
| `PED::_SET_WANDERING_PED_DENSITY_MULTIPLIER_THIS_FRAME` | `0x1DF591DA54F2AAC0` | `0x04BDBD40` -> `0x03B6D500` | `+0x00 f32 mult` | `vminss` reduction-only (`[0.0, 1.0]`) on `0x06DD5888` |
| `PED::_CLEAR_ALL_PED_POPULATION` | `0x61911F28A157AEF7` | `0x04BC7700` -> `0x02673540` | `+0x00 BOOL bScen`, `+0x08 BOOL p1`, `+0x10 BOOL p2` | Sweeps active ped pool `[0x09974C88]` |
| `PED::INSTANTLY_FILL_PED_POPULATION` | `0xF06B837EB8A6338C` | `0x04BCF1D0` -> `0x059A1450` | *(none)* | Triggers immediate ped repopulation |
| `POPULATION::_SET_MAX_AMBIENT_PED_DENSITY_MULTIPLIER` | `0x370CEFE995818886` | `0x04506C90` -> `0x03B6E490` | `+0x00 f32 max(0..1)` | Persistent `0x06D31B58` (strict `[0.0, 1.0]`) |
| `POPULATION::_SET_DENSITY_SCALE_1..6` | *(see JSON)* | `0x04BD6400..0x04BD6590` | `+0x00 f32 scale(0..1)` | Persistent `[0x09274018+8+slot*4]` clamped `[0.0, 1.0]` |
| `POPULATION::DISABLE_AMBIENT_ROAD_POPULATION` | `0x577DA37A39233D5C` | `0x044FE260` -> `0x031088C0` | `+0x00 BOOL p0`, `+0x08 BOOL p1` | Disables road traffic for active `scrThread` |
| `POPULATION::ENABLE_AMBIENT_ROAD_POPULATION` | `0x1ADD715E436F420B` | `0x044FE670` -> `0x03108C00` | *(none)* | Re-enables road traffic for active `scrThread` |
| `POPULATION::_CLEAR_AMBIENT_ROAD_POPULATION` | `0xAA022C2DAAC91D0E` | `0x044FD090` -> `0x01DC89C0` | *(none)* | Clears road vehicles |
| `POPULATION::_CLEAR_ALL_AMBIENT_POPULATION_OF_TYPE` | `0x7AF79158288C46A1` | `0x044FCF70` -> `0x0451BBF0` | `+0x00 i32 type(0..3)` | Sets `0x09E2566C..6F = 1` |
| `POPULATION::_ENABLE_AMBIENT_POPULATION_TYPE` | `0xBEF170AE2373F20A` | `0x044FE620` -> `0x05F18500` | `+0x00 BOOL enable`, `+0x08 i32 type(0..3)` | Persistent enable `0x06D31B5C..5F` |
| `MISC::CLEAR_AREA` | `0x15882A4EC477D569` | `0x03E82F40` -> `0x05A9A300` | `+0x00 Vec3(16B)`, `+0x10 f32 radius`, **`+0x18 u64 clearFlags`** | **BREAKING:** 4 cells only; `+0x18` is a 64-bit bitmask (`0x01D17C90`) |
| `MISC::CLEAR_AREA_OF_PEDS` | `0x13EF4B1E67AE2185` | `0x04BC77D0` -> `0x05B84430` | `+0x00 Vec3(16B)`, `+0x10 f32 radius`, `+0x18 BOOL`, `+0x20 BOOL`, `+0x28 i32 flags` | Spatial sphere clear (`0x04F8D270`, max 1024 peds; skips player) |

### 3.4 Verified C++20 `Ghost Town Mode (0x)` & `Traffic / Crowd Chaos (3x)`

```cpp
// Verified GTA VI 1.0.2.1 Population Density Control (Ghost Town 0x / Chaos 3x)
// Call TickPopulationMode() once per game frame on the script thread.

namespace gta6_population {
    constexpr uint64_t kSetVehDensityThisFrame         = 0x03D84ECC9F9C8B14ULL;
    constexpr uint64_t kSetVehDensityOnRoadsThisFrame  = 0x48E24B3273B0167DULL;
    constexpr uint64_t kSetVehDensityCap               = 0x5500241FDEFFE663ULL;
    constexpr uint64_t kClearAmbientVehPop             = 0xDDC1721536129101ULL;
    constexpr uint64_t kInstantlyFillVehPop            = 0xCFD94ED0E00FF24BULL;
    constexpr uint64_t kSetPedDensityThisFrame         = 0x20E10293D13ADD21ULL;
    constexpr uint64_t kSetScenarioPedDensityThisFrame = 0x5E3FC76785AA9EBCULL;
    constexpr uint64_t kSetWanderPedDensityThisFrame   = 0x1DF591DA54F2AAC0ULL;
    constexpr uint64_t kClearAllPedPop                 = 0x61911F28A157AEF7ULL;
    constexpr uint64_t kInstantlyFillPedPop            = 0xF06B837EB8A6338CULL;

    inline uint64_t F32Cell(float v) {
        uint32_t bits = 0; std::memcpy(&bits, &v, 4); return bits;
    }

    // One-shot sweep when toggling Ghost Town Mode ON
    template <typename InvokeFn>
    void EnterGhostTown(InvokeFn&& invoke) {
        invoke.template CallVoid(kSetVehDensityCap, F32Cell(0.0f));
        invoke.template CallVoid(kClearAmbientVehPop);
        invoke.template CallVoid(kClearAllPedPop, uint64_t{1}, uint64_t{1}, uint64_t{1});
    }

    // Per-frame tick for Ghost Town Mode (0x traffic & 0x peds)
    template <typename InvokeFn>
    void TickGhostTown(InvokeFn&& invoke) {
        const uint64_t z = F32Cell(0.0f);
        invoke.template CallVoid(kSetVehDensityThisFrame, z);
        invoke.template CallVoid(kSetVehDensityOnRoadsThisFrame, z);
        invoke.template CallVoid(kSetPedDensityThisFrame, z);
        invoke.template CallVoid(kSetScenarioPedDensityThisFrame, z);
        invoke.template CallVoid(kSetWanderPedDensityThisFrame, z);
    }

    // One-shot setup when toggling Traffic/Crowd Chaos (3x) ON
    template <typename InvokeFn>
    void EnterChaos3x(InvokeFn&& invoke) {
        // CRITICAL: Must raise persistent caps 0x0A4A7D1C & 0x0A4A7D24 to 3.0f
        // or 0x0513F348 / 0x04F566B8 will silently clamp vehicles to 1.0f!
        invoke.template CallVoid(kSetVehDensityCap, F32Cell(3.0f));
        invoke.template CallVoid(kInstantlyFillVehPop);
        invoke.template CallVoid(kInstantlyFillPedPop);
    }

    // Per-frame tick for Traffic/Crowd Chaos (3x)
    template <typename InvokeFn>
    void TickChaos3x(InvokeFn&& invoke) {
        const uint64_t m = F32Cell(3.0f);
        invoke.template CallVoid(kSetVehDensityThisFrame, m);
        invoke.template CallVoid(kSetVehDensityOnRoadsThisFrame, m);
        // NOTE: Use SET_PED_DENSITY_MULTIPLIER_THIS_FRAME (unclamped 0x06DD5880).
        // Do NOT rely on SET_SCENARIO_PED_DENSITY or _SET_WANDERING_PED_DENSITY for >1.0f
        // because they execute vminss(1.0f, mult) == 1.0f!
        invoke.template CallVoid(kSetPedDensityThisFrame, m);
    }

    // Cleanly restore default caps when turning either mode OFF
    template <typename InvokeFn>
    void RestoreNormalDensity(InvokeFn&& invoke) {
        invoke.template CallVoid(kSetVehDensityCap, F32Cell(1.0f));
    }
}
```

## In-game results

What happened when these natives were called in the running game (build `1.0.2.1`, offline single player, 2026-12) is in:

- [world-time-density](world-time-density-1.0.2.1.md): density, population type, nearby lists and pool capacities
- [entity-lifecycle](entity-lifecycle-1.0.2.1.md): async create, deleting and the reuse hazard
