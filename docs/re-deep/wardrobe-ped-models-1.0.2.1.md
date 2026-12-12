# GTA VI Xbox Series 1.0.2.1 Deep Binary RE: Ped Model Changer, Object Spawner & Character Customizer / Wardrobe

- **Target binary (read-only):** `game_scarlett_master.exe` (PE64, `ImageBase = 0x140000000`, `SizeOfImage = 0x0B06D000`, `TimeDateStamp = 0x6AF783D4`)
- **Verification method:** Direct x64 Capstone disassembly of native stubs, implementations, engine core routines, `.pdata` bounds, `.rdata` constants, and `.data` global catalogs.
- **Conventions:**
  - Every native stub acquires the global native lock `g_NativeMutex` (`0x0AAD44E0`) via `0x00004B40` and releases it via `0x04D9DAB0`.
  - Script argument buffer slots (`scrNativeCallContext::m_args`, `[rsi+0x00]`) are 8-byte cells (`+0x00`, `+0x08`, `+0x10`, ...).
  - Entity / Ped / Vehicle / Object handles are **16-byte `scrGuid` structs** (2 cells, `vmovups xmm0, [rax+off]`).
  - Packed `Vector3` arguments occupy **16 bytes** (2 cells, `vmovups xmm0, [rax+off]`, `{float x, y, z, pad}`).
  - Model hashes are **64-bit MM3-64** (`MurmurHash3_x64_128_lo64_seed0_lowercase`, `0x04F66DE0` via `0x04F66800` ns=5).
  - Outfit / Kit / Preset / Tag / PersChar / Facial Mood hashes are **32-bit JOAAT32** (`0x04FC2180`).

---

## Critical ABI Hazards & Breakages (Read First!)

1. **`PLAYER::SET_PLAYER_MODEL` (`0x895CEAF912BFC7FF`) IS DEAD (WRITE-ONLY RING BUFFER):**
   - `0x0451BDA0` appends `{u8 playerIndex, u32 pedPoolHandle=0x1FFFF, u64 modelHash64, u8 flag}` to a 16-slot ring buffer at `0x06D31698` (tail `0x06D31818`, count `0x06D31820`). Once `count > 15`, it silently returns without writing.
   - Exhaustive RIP-relative scan across the entire `.text` section (`0x5F3FA00` bytes) proves **ZERO consumers ever read `0x06D31698` or decrement `0x06D31820`** (the only other writer is `0x0451D160`).
   - **Working Ped Model Changer pipeline:** `STREAMING::REQUEST_MODEL(u64)` -> poll `STREAMING::HAS_MODEL_LOADED(u64)` -> `PED::_CREATE_PED_OUTFIT` (13 cells, **UNREAD PADDING at `+0x30`**, heading in **RADIANS**, `scriptResourceId = 0`) -> resolve spawned `Ped` 16B `scrGuid` via `g_RawPedPool` (`0x0ABB6918`) snapshot/diff + `0x002A6520` -> `PLAYER::_CHANGE_PLAYER_TO_PED` (`0x0AB768C90340657C`, 6 cells) -> release model via `STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED`.
2. **UNREAD PADDING CELLS (Passing misaligned args shifts all trailing parameters!):**
   - `PED::_CREATE_PED_OUTFIT` (`0xC3A8018F37C83A00`): **cell 6 (`+0x30`) UNREAD** — pass `0`.
   - `OBJECT::CREATE_OBJECT` (`0x62D7F2A8EC299D67`): **cell 5 (`+0x28`) UNREAD** — pass `0`.
   - `OBJECT::CREATE_OBJECT_NO_OFFSET` (`0xB5D931480F975EE7`): **cell 5 (`+0x28`) UNREAD** — pass `0`.
   - `OBJECT::GET_CLOSEST_OBJECT_OF_TYPE` (`0xB6C9BC961EBC05DD`): **cell 4 (`+0x20`) UNREAD** — pass `0`.
   - `PED::KNOCK_OFF_PED_PROP` (`0xC99EA0B790287E95`): **cell 2 (`+0x10`) UNREAD** — pass `0`.
3. **RADIANS, NOT DEGREES:**
   - `PED::_CREATE_PED_OUTFIT` heading (`+0x18`) is in **RADIANS** (`(-pi, +pi]`).
   - `ENTITY::ATTACH_ENTITY_TO_ENTITY` `rotOffset` (`+0x38..+0x47`) is in **RADIANS** — proven in `0x03C36A4C..0x03C36AF2` which multiplies directly by `0.5f` (`0x05FC6EDC`) and `1/pi = 0.31830987f` (`0x06159B48`) for half-angle quaternion trig with zero `pi/180` conversion.
4. **ASYNC RETURN HANDLES & `scrThread` TLS HAZARDS:**
   - `OBJECT::CREATE_OBJECT`, `OBJECT::CREATE_OBJECT_NO_OFFSET`, `PED::_CREATE_PED_OUTFIT`, `STREAMING::_REQUEST_MODEL_ASYNC`, and `MISC::_FETCH_OUTFIT_COLLECTION_KITS_ASYNC` return a **`u64` async task handle** (NOT a 16-byte entity `scrGuid`).
   - All of these (plus `PED::_SET_PLAYER_FACIAL_MOOD` and `PED::_CLEAR_PLAYER_FACIAL_MOOD`) dereference active script-thread TLS `gs:[0x58]->[0]+0x1478` (`0x0192D3C0` / `0x04BDF949` / `0x04BEE203`). **MUST be invoked on the game script thread, NEVER from the ImGui/render thread.**
   - Passing `scriptResourceId = -1` (bit 30 set) crashes `0x014A2270` OOB at `[0x098C4858] + 0x1FFFFFFF8`. **Always pass `scriptResourceId = 0`.**
5. **`OBJECT::DELETE_OBJECT` 16-BYTE ZERO WRITE:**
   - `0x019BAFB1` executes `vmovups xmmword ptr [rcx], xmm0` to clear the caller's handle. Passing a pointer to a 4-byte or 8-byte variable causes a **stack buffer overflow**. Always pass a `NativeHandle` (16-byte) pointer.
6. **`_IS_THIS_MODEL_AN_OBJECT` DOES NOT USE `CBaseModelInfo+0x99 & 7`:**
   - `0x04482590` first checks the secondary sorted table in `CModelInfo` bucket `+0x48` (`0x00E2A370`); if absent, it checks **`(CBaseModelInfo+0x52 & 2) != 0`** (bit 1 of byte `+0x52`), NOT `CBaseModelInfo+0x99 & 7`.
7. **RAGE 9 MANAGED `scrArray**` OUT-PARAMETERS:**
   - `PED::GET_PED_NEARBY_PEDS` (`0x04BCB640`) and `MISC::_GET_ELEMENTS_OF_OUTFIT` (`0x03E85370`) allocate RAGE 9 GC-managed script arrays via `0x00AEB590` (write barrier at `0x0ABCE178`/`0x0ABCE1E8`) and store the pointer into `*(scrArray**)outArg`. They do **not** accept GTA V stack-array structs. Use direct memory pool/catalog enumeration instead.

---

## 1. Ped Model Changer, Streaming & World Ped Enumeration

### 1.1 Ped Model Swap & Streaming Native ABI Table

| Native | Hash | Stub RVA | Impl RVA | Cells (`Bytes`) | Exact Cell Layout | Return | Status / Notes |
|---|---|---|---|---|---|---|---|
| `PLAYER::SET_PLAYER_MODEL` | `0x895CEAF912BFC7FF` | `0x044FCDC0` | `0x0451BDA0` | 3 (`0x18`) | `+0x00 u8 playerIndex`, `+0x08 u64 modelHash64`, `+0x10 BOOL flag` | `void` | **DEAD WRITE-ONLY QUEUE** (`0x06D31698[16]`, zero readers in `.text`). Do NOT use. |
| `PLAYER::_CHANGE_PLAYER_TO_PED` | `0x0AB768C90340657C` | `0x044FCEA0` | `0x0451BC50` -> `0x0284A940` | 6 (`0x30`) | `+0x00 u8 playerIndex`, `+0x08..+0x17 Ped_16B`, `+0x18 BOOL bKeepTasks`, `+0x20 BOOL p3`, `+0x28 BOOL p4` | `BOOL` | **LIVE WORKING SYNC SWAP.** Calls `0x05C72EF0` -> `0x01EBA830`. Works on ANY valid `CPed*` (NPC, wildlife, spawned ped) — no protagonist restriction. Pass `p4 = false` (or `true` to clean old ped ECS C12 via `0x039A94D0`). |
| `PED::_CREATE_PED_OUTFIT` | `0xC3A8018F37C83A00` | `0x04BC8DC0` | `0x02145CF0` -> `0x0115B2F0` | 13 (`0x68`) | `+0x00 u64 modelHash64`, `+0x08..+0x17 Vec3_16B`, `+0x18 f32 headingRad`, `+0x20 BOOL bNet`, `+0x28 BOOL bHost`, **`+0x30 UNUSED(0)`**, `+0x38..+0x47 outfitSpec(u64,u32)`, `+0x48 BOOL bGroundOffset`, `+0x50 scrArray* tags(0)`, `+0x58 u64 cb(0)`, `+0x60 i32 resId(0)` | `u64` async handle | **LIVE.** Validates `MI_TYPE_PED == 6` (`0x04BED6B5`). Heading in **RADIANS**. Requires `scrThread` TLS. Pass `resId = 0` (NEVER `-1`). |
| `STREAMING::REQUEST_MODEL` | `0x9DB903CF05D701C5` | `0x04461060` | `0x019477F0` -> `0x01947800` | 1 (`0x08`) | `+0x00 u64 modelHash64` | `void` | **LIVE.** Passes `dl=0` to `0x01947800`. Registers script resource type `0x0F` with current script handler (`0x00A54D90`). |
| `STREAMING::_REQUEST_MODEL_ASYNC` | `0x8D3BF9249A7145EE` | `0x04461000` | `0x04481A50` | 3 (`0x18`) | `+0x00 u64 modelHash64`, `+0x08 u64 callbackHandle(0)`, `+0x10 i32 scriptResId(0)` | `u64` async handle | **LIVE.** Calls `0x01947800(..., dl=1)`. Requires `scrThread` TLS. |
| `STREAMING::HAS_MODEL_LOADED` | `0x622A2E49ED7C4747` | `0x044695E0` | `0x01B95E00` | 1 (`0x08`) | `+0x00 u64 modelHash64` | `BOOL` | **LIVE.** For `MI_TYPE_PED == 6` checks `0x04F16110`; for other types checks streaming slot state. |
| `STREAMING::IS_MODEL_VALID` | `0xF848F103C6D37271` | `0x0445F9B0` | `0x0166AE10` | 1 (`0x08`) | `+0x00 u64 modelHash64` | `BOOL` | **LIVE.** Calls `CModelInfo::GetBaseModelInfoFromHashKey` (`0x000BF810`) and verifies `(index & 0x3FFFFF) != 0x3FFFFF`. |
| `STREAMING::IS_MODEL_A_PED` | `0x292E82253C0F6216` | `0x044604E0` | `0x020F31C0` | 1 (`0x08`) | `+0x00 u64 modelHash64` | `BOOL` | **LIVE.** `([CBaseModelInfo + 0x99] & 7) == 6`. |
| `STREAMING::IS_MODEL_A_VEHICLE` | `0xD21824F5CAB09D98` | `0x04460540` | `0x05E523C0` | 1 (`0x08`) | `+0x00 u64 modelHash64` | `BOOL` | **LIVE.** `([CBaseModelInfo + 0x99] & 7) == 5`. |
| `STREAMING::_IS_THIS_MODEL_AN_OBJECT` | `0xF3059961D8B11E46` | `0x044605A0` | `0x04482590` | 1 (`0x08`) | `+0x00 u64 modelHash64` | `BOOL` | **LIVE.** Returns `true` if `0x00E2A370` finds valid index (`!= 0x3FFFFF`) in bucket `+0x48`, OR `([CBaseModelInfo + 0x52] & 2) != 0`. |
| `STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED` | `0xD742B065B5269106` | `0x04460770` | `0x04482280` | 1 (`0x08`) | `+0x00 u64 modelHash64` | `void` | **LIVE.** Releases script resource type `0x0F` via `0x00A54D90`. Safe no-op if no script handler. |
| `ENTITY::GET_ENTITY_MODEL` | `0x6DEF2C9A2589560C` | `0x03C0A460` | `0x00C51630` | 2 (`0x10`) | `+0x00..+0x0F Entity_16B` | `u64` modelHash64 | **LIVE.** Returns full 64-bit MM3-64 model hash (`[CBaseModelInfo + 0x60]`). |
| `PED::GET_CLOSEST_PED` | `0x58807E9B3CC54789` | `0x04BCA8C0` | `0x04BEB910` | 10 (`0x50`) | `+0x00..+0x0F Vec3_16B`, `+0x10 f32 radius`, `+0x18 BOOL p4`, `+0x20 BOOL p5`, `+0x28 Ped_16B* outPed`, `+0x30 BOOL p7`, `+0x38 BOOL p8`, `+0x40 BOOL p9`, `+0x48 BOOL p10` | `BOOL` | **LIVE.** Writes 16-byte `Ped` handle to `*outPed` if found. |
| `PED::GET_PED_NEARBY_PEDS` | `0x8173B594DC070A03` | `0x04BCB640` | `0x04BEAD50` | 4 (`0x20`) | `+0x00..+0x0F Ped_16B`, `+0x10 scrArray** outPeds`, `+0x18 i32 ignoreType` | `void` | **LIVE (RAGE 9 GC HEAP ARRAY!).** Allocates managed `scrArray*` via `0x00AEB590`. Prefer `g_RawPedPool` (`0x0ABB6918`) directly. |

### 1.2 `CModelInfo` Live Enumeration Layout (Verified from `0x000BF810`, `0x04E929D0`, `0x026777A0`, `0x00E2A370`)

All loaded ped, vehicle, and object archetypes live in the global `CModelInfo` store:

| Global / Offset | RVA / Offset | Type | Purpose |
|---|---|---|---|
| `g_ModelSlotArray` | `0x076D5C98` | `uintptr_t` | Base pointer of model pointer slots |
| `g_ModelSlotStride` | `0x076D5CA0` | `uint32_t` | Byte stride per slot (`ptr = *(CBaseModelInfo**)(base + idx * stride)`) |
| `g_ModelMaxSlots` | `0x076D5CA8` | `uint32_t` | Total slot capacity (`GetMaxModelSlots` @ `0x026777A0`) |
| `g_ModelOccupiedBitmap` | `0x076D5CC0` | `uint8_t*` | Bit `idx & 7` of byte `idx >> 3` is `1` iff slot `idx` is occupied |
| `g_ModelHashBuckets` | `0x076D5CD0` | `Bucket[N]` | Hash buckets, stride `0x58` bytes |
| `g_ModelHashBucketCount` | `0x076D5CD4` | `uint32_t` | Bucket count `N` (`bucket = hash64 % N`) |
| `Bucket + 0x0C` / `+ 0x10` | `+0x0C` / `+0x10` | `u32` / `u64*` | Primary bucket count & `hash64[]` array (`+0x20` = `u32*` slot indices) |
| `Bucket + 0x58` / `+ 0x50` | `+0x58` / `+0x50` | `u16` / `Entry16*` | Secondary sorted `(u64 hash64, u32 idx)` array queried by `0x00E2A370` (`_IS_THIS_MODEL_AN_OBJECT` fast path!) |
| `CBaseModelInfo + 0x52` | `+0x52` | `uint8_t` | **Bit 1 (`& 0x02`) = `bIsObject`** (checked by `_IS_THIS_MODEL_AN_OBJECT` @ `0x044825CB`) |
| `CBaseModelInfo + 0x60` | `+0x60` | `uint64_t` | Full 64-bit MM3-64 model hash |
| `CBaseModelInfo + 0x99` | `+0x99` | `uint8_t` | Low 3 bits (`& 0x07`): `5 = MI_TYPE_VEHICLE`, `6 = MI_TYPE_PED` |
| `CBaseModelInfo + 0x264` | `+0x264` | `uint32_t` | Ped body-type key (`== 0xF6A70676` -> `bodyType 0`, `!= 0xF6A70676` -> `bodyType 1`, see `0x02799490`) |

**Safe Runtime Enumeration Algorithm (SEH-guarded):**
1. Iterate `idx = 0 .. g_ModelMaxSlots - 1`.
2. Check `(g_ModelOccupiedBitmap[idx >> 3] & (1u << (idx & 7))) != 0`.
3. Read `CBaseModelInfo* info = *(CBaseModelInfo**)(g_ModelSlotArray + idx * g_ModelSlotStride)`. Skip if null.
4. Read `uint64_t hash64 = *(uint64_t*)(info + 0x60)`. Skip if `0`.
5. Classify:
   - **Ped model:** `(*(uint8_t*)(info + 0x99) & 0x07) == 6`
   - **Vehicle model:** `(*(uint8_t*)(info + 0x99) & 0x07) == 5`
   - **Object / Prop model:** `(*(uint8_t*)(info + 0x52) & 0x02) != 0` (and/or present in `g_ModelHashBuckets` secondary table `+0x48` via `0x00E2A370`) AND not ped/vehicle (`(type & 7) != 5 && (type & 7) != 6`).

### 1.3 Live World Ped Pool (`g_RawPedPool` @ `0x0ABB6918`)

Verified directly from `0x04FDEC90` (`ped_pool_resolver`), `0x0451D160`, and `0x027ADA74`. **`g_RawPedPool` uses the EXACT same 0x38-byte `RawPool` layout as `g_RawVehiclePool` (`0x0ABBE8C8`) already implemented in `scarlett_runtime.cpp`:**

```cpp
struct RawEntityPool {
    uintptr_t storage;    // +0x00: base of CPed array
    uint32_t  stride;     // +0x08: byte stride per CPed
    uint32_t  capacity;   // +0x0C: max pool slots
    uint32_t  used;       // +0x10
    uint32_t  reserved;   // +0x14
    uintptr_t pages;      // +0x18
    uint64_t  free_head;  // +0x20
    uintptr_t slots;      // +0x28: uint32_t[capacity] slot state/gen words
    uint32_t  mask;       // +0x30: active bitmask (occupied iff (slots[i] & mask) == mask)
    uint32_t  padding;    // +0x34
};
```

- **Global pointer:** `RawEntityPool* pool = *(RawEntityPool**)(base + 0x0ABB6918);`
- **Active slot predicate:** `((slots[i] & pool->mask) == pool->mask)` (verified `andn r9d, r8d, [rcx+0x30]` at `0x04FDECC3` / `0x027ADA8A`).
- **`CPed*` pointer:** `uintptr_t cped = pool->storage + i * pool->stride;`
- **Convert `CPed*` -> 16-byte `Ped` `scrGuid`:** Call `0x002A6520(cped, &out_guid, 2)` (already wrapped as `seh_entity_to_guid` in `scarlett_runtime.cpp`!).
- **Read ped model hash directly:** `CBaseModelInfo* mi = *(CBaseModelInfo**)(cped + 0x20); uint64_t hash64 = *(uint64_t*)(mi + 0x60);` (verified at `0x03E99E7A..0x03E99E83`).
- **Snapshot/diff pattern for `PED::_CREATE_PED_OUTFIT`:** Snapshot `g_RawPedPool` before calling `PED::_CREATE_PED_OUTFIT`, then poll `g_RawPedPool` on subsequent script ticks for the newly occupied slot matching `modelHash64` (identical to `snapshot_vehicle_pool` / `find_spawned_vehicle` in `scarlett_runtime.cpp`), convert to 16-byte `Ped` `scrGuid` via `0x002A6520`, and pass directly to `PLAYER::_CHANGE_PLAYER_TO_PED(0, newPed, false, false, false)`.

---

## 2. Object Spawner & Entity Attachment

### 2.1 Object & Attachment Native ABI Table

| Native | Hash | Stub RVA | Impl RVA | Cells (`Bytes`) | Exact Cell Layout | Return | Status / Notes |
|---|---|---|---|---|---|---|---|
| `OBJECT::CREATE_OBJECT` | `0x62D7F2A8EC299D67` | `0x04C12A70` | `0x04C21710` -> `0x04C217D0` | 10 (`0x50`) | `+0x00 u64 modelHash64`, `+0x08..+0x17 Vec3_16B pos`, `+0x18 BOOL bNet`, `+0x20 BOOL bHost`, **`+0x28 UNUSED(0)`**, `+0x30 BOOL bForceObj`, `+0x38 u32 flags`, `+0x40 u64 cbHandle(0)`, `+0x48 i32 scriptResId(0)` | `u64` async handle | **LIVE.** Calls `0x04C217D0(..., r8b=0, bDynamic=0)`. Requires `scrThread` TLS. Bounds: `\|x\|,\|y\| < 32768`, `\|z\| < 2700`; `z <= -200` runs `FindGroundZ`. Pass `scriptResId = 0`. |
| `OBJECT::CREATE_OBJECT_NO_OFFSET` | `0xB5D931480F975EE7` | `0x04C129C0` | `0x04C22070` -> `0x04C217D0` | 11 (`0x58`) | `+0x00 u64 modelHash64`, `+0x08..+0x17 Vec3_16B pos`, `+0x18 BOOL bNet`, `+0x20 BOOL bHost`, **`+0x28 UNUSED(0)`**, `+0x30 BOOL bDynamic`, `+0x38 BOOL bForceObj`, `+0x40 u32 flags`, `+0x48 u64 cbHandle(0)`, `+0x50 i32 scriptResId(0)` | `u64` async handle | **LIVE.** Calls `0x04C217D0(..., r8b=1, bDynamic=arg6)`. Requires `scrThread` TLS. Pass `scriptResId = 0`. |
| `OBJECT::DELETE_OBJECT` | `0x78DD3D9C6CE6EBD9` | `0x04C12DE0` | `0x019BAF90` -> `0x019BB030` | 1 (`0x08`) | `+0x00 Entity_16B* objectHandlePtr` | `void` | **LIVE.** Resolves via `0x0133BBD0` (RTTI `0x9CEC50B6`) and zeroes all 16 bytes via `vmovups [rcx], xmm0`. |
| `OBJECT::PLACE_OBJECT_ON_GROUND_PROPERLY` | `0x11DF055CA757AF15` | `0x04C16080` | `0x01A26700` | 4 (`0x20`) | `+0x00..+0x0F Entity_16B object`, `+0x10 BOOL p1`, `+0x18 BOOL p2` | `BOOL` | **LIVE.** Probes 10.0m (`0x06159BD0`) via `0x01A267B0`. |
| `OBJECT::GET_CLOSEST_OBJECT_OF_TYPE` | `0xB6C9BC961EBC05DD` | `0x04C132F0` | `0x04C20020` | 6 (`0x30`) | `+0x00..+0x0F Vec3_16B pos`, `+0x10 f32 radius`, `+0x18 u64 modelHash64`, **`+0x20 UNUSED(0)`**, `+0x28 BOOL bIsMission` | `Object_16B` (`scrGuid`) | **LIVE.** Useful to grab the 16-byte `Object` handle of a just-spawned prop after `CREATE_OBJECT*` completes! |
| `ENTITY::ATTACH_ENTITY_TO_ENTITY` | `0x54F86920946442C7` | `0x03C05B90` | `0x03C36900` | 14 (`0x70`) | `+0x00..+0x0F Entity_16B entity1`, `+0x10..+0x1F Entity_16B entity2`, `+0x20 i32 boneIndex`, `+0x28..+0x37 Vec3_16B posOffset`, `+0x38..+0x47 Vec3_16B rotOffsetRad`, `+0x48 BOOL bP5(flag 0x10/0x20)`, `+0x50 BOOL bSoftPin(flag 0x40)`, `+0x58 BOOL bCollision(flag 0x200)`, `+0x60 BOOL bIsPed(flag 0x400)`, `+0x68 i32 rotOrder` | `void` | **LIVE (RADIANS!).** Zero unread padding. `rotOffsetRad` is in **RADIANS** (multiplied by `0.5f` and `1/pi` directly). `rotOrder` indexes `.rdata:0x066FDDB0` (`stride 0x20`). |
| `ENTITY::ATTACH_ENTITY_TO_ENTITY_PHYSICALLY` | `0x5E9BCB7E49D65BC3` | `0x03C05B30` | `0x05DAB340` | 3 (`0x18`) | `+0x00..+0x0F Entity_16B entity1`, `+0x10 void* attachParamsStructPtr` | `void` | **LIVE (REFACTORED ABI).** Takes pointer to a parameter struct instead of GTA V's 17 scalar args. Use `ATTACH_ENTITY_TO_ENTITY` instead. |
| `ENTITY::DETACH_ENTITY` | `0x4071352C9B321629` | `0x03C071E0` | `0x03C351A0` | 4 (`0x20`) | `+0x00..+0x0F Entity_16B entity`, `+0x10 BOOL bDynamic`, `+0x18 BOOL bCollision` | `void` | **LIVE.** Resolves via `0x007BA630`, calls `0x0031EBD0`. |

### 2.2 Binary-Verified Prop Names in `.rdata` & Runtime Discovery

Exhaustive scan of `.rdata` for `prop_`, `Prop_`, `p_cs_`, `p_amb_`, `v_res_`, `v_ret_`, `v_ind_`, `v_ilev_`, and `xm_prop_` confirms the retail console master strips world prop names into RPF manifests. The only prop/object archetypes embedded in the executable are:

| Archetype Name | `.rdata` RVA | MM3-64 (`u64`) | Notes |
|---|---|---|---|
| `Prop_Am_CS_Construction_Lift_01a_Anim` | `0x0677FB3B` | `0x2C99CD370F6D3C78` | ElevatorManager construction lift prop (`0x018DA1EA`) |
| `digger_batchlod` | `0x06783EB9` | `0x0F828B7EB52D3D7F` | Construction BatchLOD equipment (`0x030E56C1`) |
| `bulldozer_batchlod` | `0x06783EA6` | `0xEF24DB635D63C5D7` | Construction BatchLOD equipment (`0x030E5818`) |
| `dump_batchlod` | `0x06783EC9` | `0x192FE84A3ACCA51C` | Construction BatchLOD equipment (`0x030E588D`) |
| `crane_batchlod` | `0x06783ED7` | `0xD046F493065B4D13` | Construction BatchLOD equipment (`0x030E5902`) |
| *(unhashed constant)* | — | `0x0C686280B006F6B0` | Hardcoded `CModelInfo` lookup at `0x02E7BF40` |

**Recommended Object Spawner Discovery:** Walk `CModelInfo` (`0x076D5C98`..`0x076D5CD4`, section 1.2) at runtime to enumerate all currently loaded object/prop `u64` hashes (`(CBaseModelInfo+0x52 & 2) != 0` or secondary bucket `+0x48`), spawn via `OBJECT::CREATE_OBJECT_NO_OFFSET` (remembering `+0x28 = 0`, `scriptResId = 0`), and capture the spawned 16-byte `Object` handle via `OBJECT::GET_CLOSEST_OBJECT_OF_TYPE(pos, 5.0f, modelHash64, /*UNUSED*/ 0, false)`.

---

## 3. Character Customizer, Wardrobe, Outfit Collections & Ped Visuals

### 3.1 Outfit Collection, Preset & Wardrobe Native ABI Table

> **Handle conventions:**
> - `collectionHandle` is a **`u32`** (low 16 bits = slot index in `0x078A34D0`, upper 16 bits = generation; **`(h & 0xFFFF) == 0xFFFF` is INVALID**).
> - `OutfitItemPair` (`u64`) packs **two `u32` JOAAT32 hashes** in a single 8-byte script cell: `lo32 = itemOrKitHash32`, `hi32 = variantHash32` (`0` = default variant).
> - `OutfitRequest` (`12B`) occupies 2 cells (`+0x00 u64`, `+0x08 u32`).

| Native | Hash | Stub RVA | Impl RVA | Cells (`Bytes`) | Exact Cell Layout | Return | Notes / Thread-Safety |
|---|---|---|---|---|---|---|---|
| `PED::_SET_PRESET_OUTFIT_FOR_PED` | `0x047A20AA90AD25A6` | `0x04BDB2C0` | `0x04BDF7D0` -> `0x02964D80` | 3 (`0x18`) | `+0x00..+0x0F Ped_16B`, `+0x10 u32 presetOutfitHash32` | `BOOL` | **LIVE.** Validates `presetOutfitHash32` in `g_PresetOutfitCatalog` (`0x0AB567B8`/`0x0AB567C0` via `0x014739B0`; passing `0` clears). Writes `[comp + 0x314] = hash`. |
| `PED::_GET_EQUIPPED_OUTFIT_FOR_PED` | `0xC876053467457493` | `0x03E855A0` | `0x03EB2130` | 2 (`0x10`) | `+0x00..+0x0F Ped_16B` | `u32` outfitHash32 | **LIVE.** Reads ped ECS comp (`0x050A16E0` + `0x158`) via `0x03997EA0`; returns `0` if none. |
| `MISC::_REQUEST_OUTFIT_COLLECTION` | `0xF3C87E2F9F2FF6B1` | `0x03E8F4A0` | `0x03E99A40` -> `0x01AD8D40` | 0 (`0x00`) | *(none)* | `u32` collectionHandle | **LIVE.** Allocates an empty outfit collection handle (tag `r8b=6`). Free with `_RELEASE_OUTFIT_COLLECTION`. |
| `MISC::_COPY_PED_OUTFIT_TO_COLLECTION` | `0xB50C7619AE6B8700` | `0x03E83710` | `0x03EB82B0` -> `0x01AD8A60` | 3 (`0x18`) | `+0x00..+0x0F Ped_16B`, `+0x10 u32 collectionHandle` | `BOOL` | **LIVE.** Copies ped's current outfit items into `collectionHandle`. |
| `MISC::_COPY_APPEARANCE_OF_PED_TO_OUTFIT_COLLECTION` | `0xC4A66B60B1AB2291` | `0x03E835F0` | `0x03EB83C0` | 3 (`0x18`) | `+0x00..+0x0F Ped_16B`, `+0x10 u32 collectionHandle` | `BOOL` | **LIVE.** Copies ped's full appearance (outfit + physical/hair/face overrides) into `collectionHandle`. |
| `MISC::_FORCE_APPLY_OUTFIT_FROM_COLLECTION_TO_PED` | `0x445E49C55E96BD9E` | `0x03E84630` | `0x03EB3960` -> `0x02772770` | 5 (`0x28`) | `+0x00 u32 collectionHandle`, `+0x08 u64 itemOrKitPair(lo32,hi32)`, `+0x10..+0x1F Ped_16B`, `+0x20 u32 flags` | `BOOL` | **LIVE.** Immediately applies `collectionHandle` (plus optional extra `itemOrKitPair`, pass `0` for none) to `Ped`. Pass `flags = 0` (bit 7 controls `0x80` internal flag). |
| `MISC::_FORCE_APPLY_OUTFIT_AND_OVERRIDES_FROM_COLLECTION_TO_PED` | `0xE8D8030504D180D3` | `0x03E845B0` | `0x03EB39E0` -> `0x02772770` | 7 (`0x38`) | `+0x00 u32 collectionHandle`, `+0x08 u64 basePair`, `+0x10..+0x1F Ped_16B`, `+0x20 u64 overridePair1`, `+0x28 u64 overridePair2`, `+0x30 u32 flags` | `BOOL` | **LIVE.** Same core `0x02772770` with two additional packed `(u32, u32)` override pairs. |
| `MISC::_GET_DEFAULT_OUTFIT_COLLECTION_FOR_PERSCHAR` | `0x9FB536C1F4096ED3` | `0x03E85170` | `0x03EB2DA0` -> `0x027C30E0` | 3 (`0x18`) | `+0x00 u32 persCharHash32`, `+0x08 u32 subKeyHash32`, `+0x10 u32* outZoneOrContextHash` | `u32` collectionHandle | **LIVE.** Looks up `g_PersCharDefaultOutfits` (`0x0AB569C8`/`0x0AB569D0`). Writes active context hash (or fallback `0xE4DF46D5`) to `*outZoneOrContextHash` — **MUST pass valid `u32*` pointer, NEVER nullptr!** |
| `MISC::_RELEASE_OUTFIT_COLLECTION` | `0x8D7FC24751107432` | `0x03E8EE50` | `0x03E9A140` -> `0x01AD8A70` | 1 (`0x08`) | `+0x00 u32 collectionHandle` | `void` | **LIVE.** No-op if `(h & 0xFFFF) == 0xFFFF` or still referenced (`0x02776B30`). |
| `MISC::_INSERT_OUTFIT_COLLECTION_ITEM` | `0x702229C7017811F7` | `0x03E82810` | `0x03EB9560` -> `0x01D8E120` | 2 (`0x10`) | `+0x00 u32 collectionHandle`, `+0x08 u64 itemPair(lo32=itemOrKitHash32, hi32=variantHash32)` | `BOOL` | **LIVE.** `lo32` must be `!= 0`. Looks up `g_OutfitItemCatalogs` (`0x00065FB0`) first; if not a single item, looks up `g_OutfitKitCatalogs` (`0x03E479A0`) and recursively inserts every item in the kit! |
| `MISC::_REMOVE_OUTFIT_COLLECTION_ITEM` | `0x015459341C6A1F83` | `0x03E8F0B0` | `0x03E99F20` -> `0x02777040` | 2 (`0x10`) | `+0x00 u32 collectionHandle`, `+0x08 u32 itemHash32` | `BOOL` | **LIVE.** Removes `itemHash32` from `collectionHandle`. |
| `MISC::_REMOVE_OUTFIT_COLLECTION_ITEMS_WITH_TAG` | `0xE046A2B252AF148F` | `0x03E8F170` | `0x03E99EF0` -> `0x027A4A80` | 2 (`0x10`) | `+0x00 u32 collectionHandle`, `+0x08 u32 tagHash32` | `BOOL` | **LIVE.** Removes all items matching `tagHash32`. |
| `MISC::_GET_ELEMENTS_OF_OUTFIT` | `0x279EBA5C6B88DD2F` | `0x03E85370` | `0x03EB2840` | 3 (`0x18`) | `+0x00 u32 collectionHandle`, `+0x08 scrArray** outPairs`, `+0x10 u32 filterFlags` | `BOOL` | **LIVE (RAGE 9 GC HEAP!).** Bit 0 of `filterFlags` includes restricted items. Allocates managed `scrArray` via `0x04F61F00`/`0x04F61F30`. Prefer reading `collection+0x48` directly. |
| `MISC::_HAS_OUTFIT_REQUEST_LOADED` | `0xFCB8DFE9665755DB` | `0x03E89020` | `0x03EAECF0` -> `0x019E4DD0` | 2 (`0x10`) | `+0x00..+0x0B OutfitRequest_12B (u64, u32)` | `BOOL` | **LIVE.** |
| `MISC::_RELEASE_OUTFIT_REQUEST` | `0x73D9CF64D8561193` | `0x03E8EEA0` | `0x05DC35A0` | 2 (`0x10`) | `+0x00..+0x0B OutfitRequest_12B (u64, u32)` | `void` | **LIVE.** |
| `MISC::_GET_OUTFIT_TAG_HASHES` | `0xEC3033DE5262205E` | `0x03E86B90` | `0x03EB08D0` | 1 (`0x08`) | `+0x00 u32 itemOrTagHash32` | `scrArray*` (`u64`) | **LIVE (RAGE 9 GC HEAP).** Queries `g_OutfitTagSwissTable` (`0x098F8130`/`0x098F8138`). |
| `MISC::_FETCH_OUTFIT_COLLECTION_KITS_ASYNC` | `0x7CB2C44217AD78A0` | `0x03E840E0` | `0x03EB5E50` | 3 (`0x18`) | `+0x00 u32 collectionHandle`, `+0x08 u64 cbHandle(0)`, `+0x10 i32 scriptResId(0)` | `u64` async handle | **LIVE.** Requires `scrThread` TLS. |
| `PED::_REMOVE_OUTFIT_KIT_FROM_PED` | `0xD91AA37E72B91618` | `0x03E8F1D0` | `0x03E99E20` | 3 (`0x18`) | `+0x00..+0x0F Ped_16B`, `+0x10 u32 itemOrKitHash32` | `void` | **LIVE.** Detects ped `bodyType` via `0x02799490`, removes single item (`0x019E50C0`) or full kit (`0x027AB790`). |
| `PED::IS_META_PED_USING_COMPONENT` | `0xB9548C32BD16DC09` | `0x03E8BF70` | `0x03EA03D0` | 3 (`0x18`) | `+0x00..+0x0F Ped_16B`, `+0x10 u32 componentHash32` | `BOOL` | **LIVE.** |
| `PED::REQUEST_META_PED_COMPONENT` | `0x79066333149CF13C` | `0x03CD5F60` | `0x03CDF0F0` | 5 (`0x28`) | `+0x00..+0x0F Ped_16B`, `+0x10 BOOL p1`, `+0x18 BOOL p2`, `+0x20 u32 componentHash32` | `u32` requestId | **LIVE.** |
| `PED::_IS_META_PED_VARIATION_REQUEST_VALID` | `0x9C41AE345C272F36` | `0x03E8BFD0` | `0x03EA03C0` | 2 (`0x10`) | `+0x00..+0x0B OutfitRequest_12B (u64, u32)` | `BOOL` | **LIVE.** |

### 3.2 Ped Dirt, Wetness, Hair, Sweat, Facial Mood & Props Native ABI Table

| Native | Hash | Stub RVA | Impl RVA | Cells (`Bytes`) | Exact Cell Layout | Return | Verified Behavior / Ranges / Hazards |
|---|---|---|---|---|---|---|---|
| `PED::_SET_OUTFIT_DIRT_LEVEL` | `0x93CA7214A2F6FBF2` | `0x04BD7530` | `0x04BE2760` | 3 (`0x18`) | `+0x00..+0x0F Ped_16B`, `+0x10 f32 level` | `void` | **LIVE.** Clamps `level` to **`[0.0, 1.0]`** (`0x05FC6ED8`), writes `[ECS_04F12500 + 0x97C]`. |
| `PED::CLEAR_PED_ENV_DIRT` | `0x597BAD5A9A7A26AA` | `0x04BC7E70` | `0x0583C730` | 2 (`0x10`) | `+0x00..+0x0F Ped_16B` | `void` | **LIVE.** Clears dirt on `ECS_04E726B0` via `0x0583C770` + `0x0583C7B0`. |
| `PED::_GET_PED_DIRT_LEVEL` | `0xE9FD50E9639E69CC` | `0x04BCC4C0` | `0x04BE9EB0` | 2 (`0x10`) | `+0x00..+0x0F Ped_16B` | `f32` | **LIVE.** Companion getter (`ECS_04E726B0 + 0x154`). |
| `PED::_SET_OUTFIT_WETNESS_LEVEL` | `0xF035151831499B64` | `0x04BD75C0` | `0x04BE2720` | 3 (`0x18`) | `+0x00..+0x0F Ped_16B`, `+0x10 f32 level` | `void` | **LIVE.** Writes `level` (`[0.0, 1.0]`) directly to `[ECS_04E726B0 + 0x3A8]`. |
| `PED::_SET_PED_WETNESS_AMOUNT` | `0x8F175D3406300A44` | `0x04BDAAC0` | `0x04BDFE50` | 3 (`0x18`) | `+0x00..+0x0F Ped_16B`, `+0x10 f32 amount` | `void` | **LIVE.** Companion setter: writes `amount` to `ECS_04E726B0 +0x3A0 / +0x3A4 / +0x3AC` and notifies `0x029693F0`. |
| `PED::CLEAR_PED_WETNESS` | `0x255BC181638DF889` | `0x04BC8650` | `0x058BE3B0` | 2 (`0x10`) | `+0x00..+0x0F Ped_16B` | `void` | **LIVE.** Clears body, hair, and outfit wetness across 3 ECS components. |
| `PED::_GET_PED_WETNESS_AMOUNT` | `0x4C68AA237855126A` | `0x04BCDBA0` | `0x02145390` | 2 (`0x10`) | `+0x00..+0x0F Ped_16B` | `f32` | **LIVE.** Returns `max(comp+0x3A0, comp+0x3AC)`. |
| `PED::_SET_PED_HAIR_WETNESS` | `0x10128FD6A87EE4A5` | `0x04BD9040` | `0x05E8ED30` | 3 (`0x18`) | `+0x00..+0x0F Ped_16B`, `+0x10 f32 wetness` | `void` | **LIVE.** Resets hair dryness timer (`0x006CF5D0`) and sets hair wetness via `0x006CF720` (`[0.0, 1.0]`, duration `2.0f`). |
| `PED::SET_PED_SWEAT` | `0xA69C82E0D84FBFA0` | `0x04BDA790` | `0x021444F0` | 3 (`0x18`) | `+0x00..+0x0F Ped_16B`, `+0x10 f32 sweat` | `void` | **LIVE.** If `sweat >= 0.0f`, sets `[ECS_04E726B0 + 0x368] = 1` and `[+0x374] = sweat` (`[0.0, 100.0]` / `[0.0, 1.0]`). |
| `PED::_CLEAR_PED_SWEAT` | `0xEBD9415696ACCF5C` | `0x04BC8440` | `0x05E8F480` | 2 (`0x10`) | `+0x00..+0x0F Ped_16B` | `void` | **LIVE.** Zeroes `[ECS_04E726B0 + 0x374] = 0.0f`. |
| `PED::_GET_PED_SWEAT` | `0x3EBFABE9D5A7677E` | `0x04BCD940` | `0x02145420` | 2 (`0x10`) | `+0x00..+0x0F Ped_16B` | `f32` | **LIVE.** Reads `[ECS_04E726B0 + 0x374]`. |
| `PED::_SET_PLAYER_FACIAL_MOOD` | `0x59791CA11BEAE9E6` | `0x04BDB120` | `0x04BDF8E0` -> `0x00863610` | 4 (`0x20`) | `+0x00..+0x0F Ped_16B`, `+0x10 u32 moodHash32`, `+0x18 u32 priorityIdx(0..6)` | `void` | **LIVE — REQUIRES `scrThread` TLS (`gs:[0x58]->[0]+0x1478 != 0`)!** `priorityIdx` MUST be `0..6` (rejects `>= 7`), maps via `.rdata:0x066E54B8` to `{2, 6, 10, 15, 33, 47, 50}`. Validated against ped facial clipset (`0x0398F520`). Hardcoded special mood hashes in `0x006B0824` / `0x031AD4F2`: `0x65D316E0`, `0x0B416790`. |
| `PED::_CLEAR_PLAYER_FACIAL_MOOD` | `0xCFD4D778F92C407C` | `0x04BC8770` | `0x04BEE1C0` -> `0x004F2EF0` | 2 (`0x10`) | `+0x00..+0x0F Ped_16B` | `void` | **LIVE — REQUIRES `scrThread` TLS (`gs:[0x58]->[0]+0x1478 != 0`)!** |
| `PED::KNOCK_OFF_PED_PROP` | `0xC99EA0B790287E95` | `0x04BD25E0` | `0x04BE69B0` | 6 (`0x30`) | `+0x00..+0x0F Ped_16B`, **`+0x10 UNUSED(0)`**, `+0x18 BOOL bHat`, `+0x20 BOOL bGlasses`, `+0x28 BOOL bHelmet` | `void` | **LIVE (UNREAD PADDING AT `+0x10`!).** `(bHat \|\| bHelmet)` detaches slot 0 (`0x74A70540` via `0x027ADA50`); `bGlasses` detaches slot 1 (`0x0D2D1929` via `0x027ADD20`). |
| `PED::_RESET_ALL_PED_PROPS_VISIBILITY` | `0xCAFC7CEBDD4BECF4` | `0x03C11BD0` | `0x03C29040` | 2 (`0x10`) | `+0x00..+0x0F Ped_16B` | `void` | **LIVE.** Clears bit 6 of `ECS_04EF6280+0x53` and restores visibility on up to 6 attached props (`0x0522CFB0` -> `0x01D0B690(..., 2)`). |

---

## 4. Live Runtime Wardrobe / Outfit Catalogs (`COutfitManager` @ `0x0AB566B0`)

Unlike vehicle mods (which live in `g_ItemDatabaseBase` `0x0AB83EC0` / `g_ModItemCatalog` `0x0AB83EB8`), **GTA VI 1.0.2.1 stores all loaded clothing items, variants, outfit kits, preset outfits, and PersChar default outfits in the dedicated `COutfitManager` singleton at `0x0AB566B0` (vtable `0x0655A238`, initialized at `0x05C7C9D0`, lock `0x098D4618`):**

### 4.1 `COutfitManager` Global Layout (`0x0AB566B0`)

| Global / Field | RVA | Type | Exact Layout / Purpose |
|---|---|---|---|
| `g_OutfitCatalogLock` | `0x098D4618` | `sysCriticalSectionToken` | Acquired around `COutfitItemCatalog` mutations (`0x0026A9E8`) |
| `g_OutfitManager.itemCatalogCount` | `0x0AB566BC` | `uint32_t` | Number of body-type item catalogs (up to `2`) |
| `g_OutfitManager.itemCatalogs` | `0x0AB566C0` | `COutfitItemCatalog*` | Array of `0x30`-byte catalogs (defaults to inline `0x0AB566C8`; index `0` = `CBaseModelInfo+0x264 == 0xF6A70676`, index `1` = `!= 0xF6A70676`) |
| `g_OutfitManager.kitCatalogCount` | `0x0AB5672C` | `uint32_t` | Number of body-type kit catalogs (up to `2`) |
| `g_OutfitManager.kitCatalogs` | `0x0AB56730` | `COutfitKitCatalog*` | Array of `0x30`-byte kit catalogs (defaults to inline `0x0AB56738`) |
| `g_PresetOutfitCatalog.groupCount` | `0x0AB567B8` | `uint32_t` | Swiss table group count for `PED::_SET_PRESET_OUTFIT_FOR_PED` (`0x014739B0`) |
| `g_PresetOutfitCatalog.groups` | `0x0AB567C0` | `void*` | Swiss table groups, **stride `0x210`** (`[0..15]` ctrl bytes where `ctrl < 0x80` = occupied; `[0x10..0x20F]` = 16 entries * **`0x20` bytes**, entry `+0x00` = **`u32 presetOutfitHash32`**) |
| `g_PersCharDefaultOutfits.entries` | `0x0AB569C8` | `void*` | Sorted array of `0x38`-byte PersChar default outfit records (`0x027C3000` / `0x027C30E0`) |
| `g_PersCharDefaultOutfits.count` | `0x0AB569D0` | `uint16_t` | Count of entries in `0x0AB569C8` |
| `g_DynamicOutfitHashes` | `0x0AB56A30` | `uint32_t[]` | Count at `0x0AB56A2C`; JOAAT32 of `"DYNAMIC_OUTFIT_%02d"` (`0x00FB6620`) |
| `g_OutfitTagSwissTable.groupCount` | `0x098F8130` | `uint32_t` | Swiss table of outfit tags (`0x02B12EE0`); groups at `0x098F8138`, stride `0x190` (16 ctrl + 16 * `0x18` entries) |
| `g_OutfitCollectionPool` | `0x078A34D0` | `struct` | Lock at `0x07895AB8`; count at `0x078A34D4`; entries at `0x078A34D8`, stride `0x80` (`+0x48` cap, `+0x4C` count, `+0x50` `OutfitItemPair*`, `+0x78` u16 gen) |

### 4.2 Exact `COutfitItemCatalog` / `COutfitKitCatalog` Struct (`0x30` Bytes)

Verified from `0x03E24460` (items), `0x03E22FC0` (kits), `0x00FB65A0`, and `0x0026A9E0`:

```cpp
struct COutfitCatalog {
    uintptr_t vtable;          // +0x00
    uint32_t  capacity;        // +0x08 (e.g. 0x88B8 = 35000 for items)
    uint32_t  count;           // +0x0C (number of dense items/kits)
    uintptr_t dense_array;     // +0x10 (COutfitItem[count] stride 0x58, or COutfitKit[count] stride 0x50)
    uint32_t  swiss_groups_n;  // +0x18 (number of 0xD0-byte Swiss table groups)
    uintptr_t swiss_groups;    // +0x20 (stride 0xD0: 16 ctrl bytes + 16 * 12B {u32 hash32, u32 denseIdx, u32 pad})
    uint8_t   is_ready;        // +0x28 (must be == 1 before walking)
    uint8_t   pad[7];          // +0x29
};
static_assert(sizeof(COutfitCatalog) == 0x30);
```

- **Enumerating ALL real loaded Preset Outfits (for `PED::_SET_PRESET_OUTFIT_FOR_PED`):**
  Walk `g = 0 .. *(u32*)(base + 0x0AB567B8) - 1`, group ptr `grp = *(uintptr_t*)(base + 0x0AB567C0) + g * 0x210`. For `s = 0..15`, if `*(uint8_t*)(grp + s) < 0x80`, read `uint32_t presetHash = *(uint32_t*)(grp + 0x10 + s * 0x20)`. Every non-zero `presetHash` is guaranteed valid for `PED::_SET_PRESET_OUTFIT_FOR_PED(ped, presetHash)`!
- **Enumerating ALL real loaded Clothing Items + Variants (for `MISC::_INSERT_OUTFIT_COLLECTION_ITEM`):**
  Determine ped's `bodyType`: read `mi = *(uintptr_t*)(cped + 0x20)`, `bodyType = (*(uint32_t*)(mi + 0x264) == 0xF6A70676u) ? 0u : 1u`.
  Read `cat = *(uintptr_t*)(base + 0x0AB566C0) + bodyType * 0x30`. Check `cat.is_ready == 1`.
  Walk `g = 0 .. cat.swiss_groups_n - 1`, `grp = cat.swiss_groups + g * 0xD0`. For `s = 0..15`, if `*(uint8_t*)(grp + s) < 0x80`:
  - `uint32_t itemHash = *(uint32_t*)(grp + 0x10 + s * 12);`
  - `uint32_t denseIdx = *(uint32_t*)(grp + 0x10 + s * 12 + 4);`
  - `uintptr_t itemPtr = cat.dense_array + denseIdx * 0x58;`
  - `int32_t variantCount = *(int32_t*)(itemPtr + 0x0C);`
  - `uintptr_t variantsPtr = *(uintptr_t*)(itemPtr + 0x10);` (stride `0xB8`; `variantHash = *(uint32_t*)(variantsPtr + v * 0xB8)`)
  - `uint32_t slotOrTagHash = *(uint32_t*)(itemPtr + 0x18);`
  - Pack `(uint64_t(variantHash) << 32) | uint64_t(itemHash)` and pass to `MISC::_INSERT_OUTFIT_COLLECTION_ITEM(coll, packedPair)` -> `MISC::_FORCE_APPLY_OUTFIT_FROM_COLLECTION_TO_PED(coll, 0, ped, 0)`!
- **Enumerating ALL real loaded Outfit Kits:**
  Same Swiss table walk on `*(uintptr_t*)(base + 0x0AB56730) + bodyType * 0x30` (stride `0xD0` groups, `0x50`-byte `COutfitKit` entries: `+0x3C = u32 itemCount`, `+0x40 = u64* itemPairs`). Passing a kit's `kitHash` as `lo32` (`hi32 = 0`) to `MISC::_INSERT_OUTFIT_COLLECTION_ITEM` automatically expands and inserts the entire outfit kit!

## In-game results

What happened when these natives were called in the running game (build `1.0.2.1`, offline single player, 2026-12) is in:

- [outfits-and-peds-tasks](outfits-and-peds-tasks-1.0.2.1.md): outfit collections and their natives
- [skeleton-pose](skeleton-pose-1.0.2.1.md): writing ped pose
