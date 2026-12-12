<!-- SPDX-License-Identifier: MIT -->
# GTA VI Xbox Series `1.0.2.1` — Ped Config/Reset/Combat Flags (`parEnumData`), Ragdoll / Euphoria & Animation / Scenario Task Native ABI Audit

Direct static reverse-engineering reference verified against `game_scarlett_master.exe` (Xbox Series / Scarlett `1.0.2.1`, PE64 `ImageBase=0x140000000`, `SizeOfImage=0x0B06D000`, `TimeDateStamp=0x6AF783D4`) and [`profiles/natives.1.0.2.1.json`](../../profiles/natives.1.0.2.1.json).

Machine-readable companion catalog: [ped-flags-anims-tasks-1.0.2.1.json](ped-flags-anims-tasks-1.0.2.1.json).

---

## Executive Summary

Every flag ID, enum hash, native ABI cell offset, and ECS struct offset below is proven directly from x64 disassembly and `.data`/`.rdata` reads in `game_scarlett_master.exe`. Uncracked hashes are explicitly marked `BINARY_HASH_ONLY`.

1. **Massive Ped Flag Renumbering & `PED::SET_PED_RESET_FLAG` Removal (`ePedScriptConfigFlags` = `1,116` Flags):**
   - **`PED::SET_PED_CONFIG_FLAG` (`0x40BE3B9CE6EC01B3`)** and **`PED::GET_PED_CONFIG_FLAG` (`0x376D4AEC811ACEE7`)** index **`ePedScriptConfigFlags`** (`0x8FBDF0C8` @ `.data:0x06DD5BB0`, `.rdata:0x061F04A0`, **`1,116` entries `0..1115`** — `cmp edx, 0x45B; ja ret`), **NOT** the smaller internal `ePedConfigFlags` (`137` entries @ `.data:0x06D2F9A8`).
   - **Never pass GTA V flag IDs!** High-value modder flags were completely renumbered (and in some cases inverted):
     - **Seatbelt (No Fly-Through Windscreen):** **`6` (`0x006`) = `PCF_DisableExitThroughWindscreen`** (`0xC65DF32A`) — **INVERTED vs. GTA V's `32` (`WillFlyThroughWindscreen`)**: set `true` to enable seatbelt!
     - **No Critical Hits / Headshot Immunity:** **`209` (`0x0D1`) = `PCF_NoCriticalHits`** (`0xC897B948`) — replaces removed `PED::SET_PED_SUFFERS_CRITICAL_HITS` and renumbered from GTA V's `2`!
     - **Infinite Stamina (Single Flag):** **`540` (`0x21C`) = `PCF_InfiniteStamina`** (`0xB8BC3E42`).
     - **Prevent Auto-Shuffle to Driver Seat:** **`51` (`0x033`) = `PCF_PreventAutoShuffleToDriversSeat`** (`0xB4330555`, was `184` in GTA V).
     - **Disable Explosion Reactions:** **`59` (`0x03B`) = `PCF_DisableExplosionReactions`** (`0x88B9AC1C`, was `208` in GTA V).
     - **Disable Player Impact Ragdoll:** **`194` (`0x0C2`)** (`0x424AE057`, `BINARY_HASH_ONLY`) — directly proven by `PED::SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT` (`0x04BE1BE0`), which writes `!toggle` into `CPedECS_C40 + 0x28` bit 2.
     - **Disable Player Lock-On:** **`724` (`0x2D4`) = `PCF_DisablePlayerLockon`** (`0x36556A69`).
   - **`PED::SET_PED_RESET_FLAG` (`0xC1E8A365BF3B29F2`) and `PED::GET_PED_RESET_FLAG` (`0xAF9E59B1B1FBF2A0`) are REMOVED** from `1.0.2.1` (while internal `ePedResetFlags` with `191` entries remains at `.data:0x06D30408`). Script-accessible ped flags now split across `CPedECS_C40` (`SET_PED_CONFIG_FLAG`), `CPedECS_C20` (`_SET_PED_GAMEPLAY_FLAG` / `_GET_PED_FLAG` / `_SET_PED_GAMEPLAY_RESPONSE_FLAG`), and `CPedDamageModifier+0x1C4` (`_SET_BIT_IN_PED_HEALTH_CONFIG_FLAGS`).
2. **`eCombatAttributes` (`163` Entries) & `0x6B` (`UseInfiniteClips`) Proven:**
   - Extracted from `.data:0x06DF58F0` -> `.rdata:0x062E7D10` (`163` entries `0..162`, matching `cmp edx, 0xA2` in `0x0208D8AE`). Uses **unprefixed PascalCase** (`AlwaysFight = 7`, `AlwaysFlee = 8`, `PerfectAccuracy = 79`, `UseCover = 102`).
   - Attribute **`107` (`0x6B`)** is proven to be **`UseInfiniteClips`** (`0x45269A5B`). When enabled on NPCs via `SET_PED_COMBAT_ATTRIBUTES`, `0x0208D8ED..0x0208D960` automatically synchronizes `CWeaponInventory+0x2BE` bit 0 (`0x02EE5150`).
3. **Ragdoll / Euphoria (`CPedECS_C38`, `CPedECS_C06`) & Bike Knock-Off:**
   - `PED::SET_PED_TO_RAGDOLL` is **removed**; replaced by **`PED::_REQUEST_RAGDOLL_FOR_PED`** (`0x54B629567F80CD9A`) taking a `RagdollParams*` struct pointer (`+0x00 u32 typeHash`: `0xE7A8CDF1` `"script"`, `0x4349E22B` `"relax"`, `0xDD91088F` `"explosion"`, `0x1D381118`, `0xDE96CE13`).
   - `PED::SET_RAGDOLL_BLOCKING_FLAGS` & `CLEAR_RAGDOLL_BLOCKING_FLAGS` use a **21-bit mask (`0x001FFFFF`)** backed by `eRagdollBlockingFlags` (`0x5B94B4B3` @ `.data:0x06D9E748`, `18/21` entries cracked).
   - `PED::SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE` accepts **5 states (`0..4`)**; state `4` also sets `PCF_CanActivateRagdollWhenVehicleUpsideDown` (flag `37`) on script/mission peds.
4. **Breaking Animation & Scenario Task ABI Changes (`STREAMING::`, `TASK::`, `ENTITY::`):**
   - **ALL `STREAMING::*ANIM_DICT*` and `*CLIP_SET*` natives now take a 32-bit `JOAAT32` hash — NOT `const char*`!** Passing a string pointer truncates the pointer to 32 bits and silently fails.
   - **`ENTITY::IS_ENTITY_PLAYING_ANIM`, `GET_ENTITY_ANIM_CURRENT_TIME`, `STOP_ENTITY_ANIM`, and `TASK::STOP_ANIM_TASK` ALL take `u32` `JOAAT32` hashes** for `animDict` and `animClip` (and `IS_ENTITY_PLAYING_ANIM` requires `taskFlag & 1` or returns `false` immediately).
   - **`TASK::TASK_PLAY_ANIM` & `TASK_PLAY_ANIM_ADVANCED` are REMOVED** — replaced by **`TASK::PLAY_ENTITY_SCRIPTED_ANIM` (`0xB818030E885E113A`)**, which takes `(Entity[16B], const ScriptedAnimParams*)` with **zero GC type-header check** (safe for native C++ structs!).
   - **`TASK::TASK_START_SCENARIO_IN_PLACE` (`0xD3102DEA56E81C60`) CRASH TRAP:** `+0x10` is a 64-bit Swiss-table key, `+0x18` is skipped, and `+0x20` dereferences a managed RAGE 9 `scrString` header (`[ptr+0x14] & 4`). Native C++ trainers MUST use **`TASK::TASK_START_SCENARIO_IN_PLACE_HASH` (`0xEDD6EAB0ADB4ABC9`)** or **`TASK::TASK_START_SCENARIO_AT_POSITION` (`0xCB50C32EB2E09E03`)** instead!
   - **`TASK::TASK_GO_STRAIGHT_TO_COORD` (`0xB0E190742894A84B`) PACKED-STRUCT TRAP:** Cells `+0x10..+0x5F` (`80` bytes / `10` cells) are read as a **native 4-byte-packed C++ struct passed by value** (`+0x20 f32 moveBlendRatio`, `+0x24 i32 timeoutMs` packed in the same 8-byte cell!). Passing separate 8-byte script cells puts `0` in `timeoutMs` and silently aborts!
   - **Skipped/Unused Script Cells:** `TASK::STOP_ANIM_PLAYBACK` skips `+0x10`; `TASK::TASK_START_SCENARIO_IN_PLACE` skips `+0x18`; `TASK::TASK_VEHICLE_DRIVE_TO_COORD` skips `+0x40` (removed legacy `modelHash`).

---

## 1. Removed Legacy GTA V Natives & Verified `1.0.2.1` Replacements

| Removed GTA V Native | Legacy Hash | Binary Proof | Verified `1.0.2.1` Replacement |
| :--- | :--- | :--- | :--- |
| `PED::SET_PED_RESET_FLAG` | `0xC1E8A365BF3B29F2` | Absent from `natives.1.0.2.1.json` & `.text` gap `0x04BDA5D0..0x04BDA630` | `PED::SET_PED_CONFIG_FLAG` (`ePedScriptConfigFlags`), `PED::_SET_PED_GAMEPLAY_FLAG` |
| `PED::GET_PED_RESET_FLAG` | `0xAF9E59B1B1FBF2A0` | Absent from `natives.1.0.2.1.json` | `PED::GET_PED_CONFIG_FLAG`, `PED::_GET_PED_FLAG` |
| `PED::SET_PED_SUFFERS_CRITICAL_HITS` | `0xEBD76F2359F190AC` | Absent from `natives.1.0.2.1.json` | `PED::SET_PED_CONFIG_FLAG(ped, 209 /*PCF_NoCriticalHits*/, !enable)` |
| `PED::SET_PED_TO_RAGDOLL` | `0xAE99FB955581844A` | Absent from `natives.1.0.2.1.json` | `PED::_REQUEST_RAGDOLL_FOR_PED` (`0x54B629567F80CD9A`) |
| `TASK::TASK_PLAY_ANIM` | `0xEA47FE3719165B94` | Absent from `natives.1.0.2.1.json` & `.text` gap `0x044C7A40..0x044C7AD0` | `TASK::PLAY_ENTITY_SCRIPTED_ANIM` (`0xB818030E885E113A`) |
| `TASK::TASK_PLAY_ANIM_ADVANCED` | `0x83CDB10EA29B370B` | Absent from `natives.1.0.2.1.json` | `TASK::PLAY_ENTITY_SCRIPTED_ANIM` (`ScriptedAnimParams+0x58` pos / `+0x68` rot) |

---

## 2. Ped Config, Gameplay, Combat & Ragdoll ECS Architecture

```mermaid
flowchart TD
    P["Ped (16B scrGuid)<br/>ResolvePed 0x0526E340 -> entity+0x9C ecsId"]
    P --> C40["CPedECS_C40 (0x04EF6280)<br/>+0x10..+0x9B m_scriptConfigFlags (1116 bits)<br/>+0x9C..+0x127 m_secondaryConfigFlags (1116 bits)"]
    P --> C20["CPedECS_C20 (0x04EDA820)<br/>+0x2F0/+0x2F4 GameplayFlags (slot 0/1)<br/>+0x2F8/+0x2FC GameplayResponseFlags (slot 0/1)<br/>+0x110 CPedDamageModifier (+0x1C4 healthConfigFlags)"]
    P --> C0F["CPedCombatComponent (0x052DA260 / CPedECS_C0F)<br/>+0x15B0 movement | +0x15C8 attrs (163 bits)<br/>+0x15E4 ability | +0x15E8 range | +0x1628 floats (85)"]
    P --> C38["CPedECS_C38 (0x050F21C0) — Ragdoll/NM<br/>+0x4A4 timestamp | +0x4AC state (0/2/6)<br/>+0x4B0 corpseFriction | +0x58C bDisableRagdoll"]
    P --> C06["CPedECS_C06 (0x04F12500)<br/>RagdollBlockingFlags (21 bits, 0x1FFFFF)"]
    P --> C49["CPedECS_C49 (0x0528EE90)<br/>+0x10 bit 1: !ragdollOnCollision"]
```

### 2.1 `PED::SET_PED_CONFIG_FLAG` Permission Validator (`0x01267470`) & On-Change Hooks (`0x012674E0`)

Before writing `CPedECS_C40 + 0x10`, `0x01267370` runs `0x01267470`, which restricts specific `ePedScriptConfigFlags` IDs (using `CPedECS_C33` player-ped check `0x04E52850` and mission-ped check `([ped+0xE8] & 0x380000) == 0x180000`):

| Permission Class | Validator RVA | Restricted Flag IDs (`ePedScriptConfigFlags`) |
| :--- | :---: | :--- |
| **Never script-writable** (always rejected) | `0x04BDFD40` | `107 (0x06B)`, `142 (0x08E)`, `177 (0x0B1)`, `383 (0x17F)`, `384 (0x180)` |
| **Blocked on Player Peds** (NPC-only) | `0x04BDFD70` | `144 (0x090)`, `257 (0x101)`, `292 (0x124)`, `796 (0x31C)` |
| **Player-Ped-Only** (blocked on NPCs) | `0x04BDFDA0` | `248 (0x0F8)`, `293 (0x125)` |
| **Mission / Script-Ped-Only** | `0x04BDFDC0` | `200 (0x0C8)` |

After updating the bit, `0x012674E0` fires immediate side-effect hooks for `130 (0x082)` (on `true` -> `0x00916C10`), `200 (0x0C8)` (`0x0157B6C0(ped, 4)`), and `505 (0x1F9)` (`0x05B362B0` on `[CPedECS_04DA6540+0x10B8]+0xCD8`).

---

## 3. Binary-Extracted `parEnumData` Tables (`.data` / `.rdata`)

All descriptors follow RAGE 9's `0x20`-byte `parEnumData` layout in `.data` pointing to 12-byte `{ uint32_t atLiteralHashValue; int32_t value; uint32_t pad; }` arrays in `.rdata`. Every cracked name below was mathematically verified via `joaat_literal(name) == binary_hash`.

### 3.1 Summary of All Extracted `parEnumData` Descriptors

| Enum Table | Type Hash | `.data` RVA | `.rdata` RVA | Count | Valid Range / Mask | Prefix / Convention |
| :--- | :---: | :---: | :---: | ---: | :--- | :--- |
| **`ePedScriptConfigFlags`** | `0x8FBDF0C8` | `0x06DD5BB0` | `0x061F04A0` | **1,116** | `0..1115` (`0x45B`) | `PCF_<PascalCase>` (**active script enum**) |
| **`ePedConfigFlags`** | `0xCC278880` | `0x06D2F9A8` | `0x061EEA60` | 137 | `0..136` | `CPED_CONFIG_FLAG_<PascalCase>` (internal/meta) |
| **`ePedResetFlags`** | `0x298BB421` | `0x06D30408` | `0x061EF0E0` | 191 | `0..190` | `CPED_RESET_FLAG_<PascalCase>` (internal; native removed) |
| **`eCombatAttributes`** | `0x11286914` | `0x06DF58F0` | `0x062E7D10` | **163** | `0..162` (`0xA2`) | Unprefixed `<PascalCase>` (alphabetical) |
| **`eCombatFloats`** | `0x3BD9124C` | `0x0690F508` | `0x062EA430` | **85** | `0..84` (`0x54`) | Unprefixed `<PascalCase>` (alphabetical) |
| **`eCombatAbility`** | `0xE793438C` | `0x0690CF70` | `0x062E86D0` | 4 | `0..3` | `CA_<PascalCase>` |
| **`eRagdollBlockingFlags`** | `0x5B94B4B3` | `0x06D9E748` | `0x06338F60` | **21** | `0..20` (`0x1FFFFF`) | `RBF_<UPPER_SNAKE>` |
| **`eRagdollType`** | `0x13A96E5D` | `0x06C173B8` | `0x065300F0` | 4 | `0..3` | `BINARY_HASH_ONLY` |
| **`eAnimFlags`** | `0xD856B7BB` | `0x06DED570` | `0x06338460` | 64 | 64-bit bitfield | `ScriptedAnimParams+0x38` |
| **`eAnimPlayerFlags`** | `0x0D67B273` | `0x069BE0B8` | `0x06339070` | 32 | `0..31` | `APF_<UPPER_SNAKE>` |
| **`eIkControlFlags`** | `0x230BFCF8` | `0x06DED590` | `0x06338C50` | 64 | 64-bit bitfield | `AIK_<UPPER_SNAKE>` (`ScriptedAnimParams+0x48`) |
| **`eDrivingFlags`** | `0x7400946B` | `0x06A04208` | `0x06351730` | 31 | `0..30` | `DF_<PascalCase>` (default wander = `0x104083`) |

### 3.2 High-Value Modder Flags in `ePedScriptConfigFlags` (`PED::SET_PED_CONFIG_FLAG`)

All 79 cracked `PCF_*` entries are in the companion JSON; the highest-impact trainer/modder flags are highlighted below:

| ID (Dec) | ID (Hex) | `atLiteralHashValue` | Verified Name | GTA V Delta / Notes |
| ---: | :---: | :---: | :--- | :--- |
| **`6`** | `0x006` | `0xC65DF32A` | **`PCF_DisableExitThroughWindscreen`** | **SEATBELT!** Inverted & renumbered from GTA V `32` (`true` = seatbelt ON!) |
| `7` | `0x007` | `0xB2080C90` | `PCF_DontInfluenceWantedLevel` | Ped ignores/doesn't alter wanted level |
| `16` | `0x010` | `0xF551F7C3` | `PCF_DontReactFromExplosions` | Suppresses explosion reaction |
| `17` | `0x011` | `0x2B64DDA2` | `PCF_DontReactFromFire` | Suppresses fire reaction |
| `21` | `0x015` | `0x12D5C9CC` | `PCF_FallsOutOfVehicleWhenKilled` | Renumbered from GTA V `128` |
| `25` | `0x019` | `0x17F0DE03` | `PCF_DisableMelee` | Disables melee attacks |
| **`37`** | `0x025` | `0x78D313B7` | **`PCF_CanActivateRagdollWhenVehicleUpsideDown`** | Also auto-set by `SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE(ped, 4)` (`0x04C03570`) |
| **`51`** | `0x033` | `0xB4330555` | **`PCF_PreventAutoShuffleToDriversSeat`** | Renumbered from GTA V `184` |
| **`59`** | `0x03B` | `0x88B9AC1C` | **`PCF_DisableExplosionReactions`** | Renumbered from GTA V `208` |
| `64` | `0x040` | `0xDCCB4C7D` | `PCF_OnlyRequireOnePressToExitVehicle` | Single-tap vehicle exit |
| `65` | `0x041` | `0x1D0AAB0F` | `PCF_ForceExitToSkyDive` | Force skydive on aircraft exit |
| `131` | `0x083` | `0x25BB01F1` | `PCF_DisableGrappleByPlayer` | Blocks player grapple |
| `180` | `0x0B4` | `0x59D3A97A` | `PCF_KeepTasksAfterCleanUp` | Preserves tasks on cleanup |
| `182` | `0x0B6` | `0x10AA850B` | `PCF_ForceDieInCar` | Ped dies inside vehicle |
| **`194`** | `0x0C2` | `0x424AE057` | *(BINARY_HASH_ONLY — inverted player-impact ragdoll)* | Directly toggled inverted by `SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT` (`0x04BE1BE0`) |
| `197` | `0x0C5` | `0x42879AEF` | `PCF_BlockWeaponSwitching` | Locks active weapon |
| **`209`** | `0x0D1` | `0xC897B948` | **`PCF_NoCriticalHits`** | **HEADSHOT/CRIT IMMUNITY!** Renumbered from GTA V `2` |
| **`211`** | `0x0D3` | `0xBFDE5149` | **`PCF_DrownsInWater`** | Renumbered from GTA V `3` (`false` = no drowning) |
| `212` | `0x0D4` | `0xBAD60714` | `PCF_DiesInstantlyWhenSwimming` | Instant death in water |
| `213` | `0x0D5` | `0x74A7BF09` | `PCF_DrownsInSinkingVehicle` | Renumbered from GTA V `4` |
| `215` | `0x0D7` | `0x8C7C276B` | `PCF_StayInCarOnJack` | Prevents being dragged out when jacked |
| `216` | `0x0D8` | `0xD788383D` | `PCF_CanBeShotInVehicle` | Renumbered from GTA V `1` |
| `310` | `0x136` | `0xE68FAAFB` | `PCF_CanLosePropsOnDamage` | Hat/glasses knockoff toggle (`false` = keep props) |
| `519` | `0x207` | `0xEF907EF5` | `PCF_DisableCrouching` | Disables crouch |
| `527` | `0x20F` | `0x23896A68` | `PCF_DisableJumping` | Disables jump |
| `528` | `0x210` | `0x21415551` | `PCF_DisableClimbing` | Disables climb |
| **`540`** | `0x21C` | `0xB8BC3E42` | **`PCF_InfiniteStamina`** | **Single-flag Infinite Stamina!** |
| `546` | `0x222` | `0xD94D07DA` | `PCF_DontCloseVehicleDoor` | Leaves car door open after exit |
| `634` | `0x27A` | `0xA8EF7EF1` | `PCF_DisableTalk` | Mutes ped dialogue |
| **`724`** | `0x2D4` | `0x36556A69` | **`PCF_DisablePlayerLockon`** | Blocks player auto-aim lockon |
| `790` | `0x316` | `0xC44A4F80` | `PCF_DisableTakeOffArmour` | Prevents removing body armour |
| `801` | `0x321` | `0x5646B1C8` | `PCF_DisableSurrender` | Prevents law surrender |

### 3.3 Key `eCombatAttributes` (`0..162`, `.data:0x06DF58F0`, `56` Verified) & `eCombatAbility`

| ID (Dec) | ID (Hex) | `atLiteralHashValue` | Verified Name | Notes |
| ---: | :---: | :---: | :--- | :--- |
| `0` | `0x00` | `0x8ED55012` | `Invalid` | Sentinel |
| `6` | `0x06` | `0x23FD561F` | `AlwaysEquipBestWeapon` | Auto-selects strongest weapon |
| `7` | `0x07` | `0x937D2130` | `AlwaysFight` | Never flees combat |
| `8` | `0x08` | `0x31FB21D5` | `AlwaysFlee` | Always flees |
| `10` | `0x0A` | `0x58550E5A` | `BlindFireInCover` | Allows blind-fire |
| `13` | `0x0D` | `0x1EB4F781` | `CanArrest` | Enables arrest behavior |
| `16` | `0x10` | `0x41DDA706` | `CanCharge` | Enables combat charge |
| `22` | `0x16` | `0xD0ED2FC8` | `CanExecuteTarget` | Allows executions |
| `23` | `0x17` | `0x2F3CAA2B` | `CanFightArmedPedsWhenNotArmed` | Unarmed brawling vs armed |
| `38` | `0x26` | `0xAE7BF64F` | `DisableBulletReactions` | Ignores bullet flinch |
| `43` | `0x2B` | `0x841765BB` | `DisableFleeFromCombat` | Suppresses combat flee |
| `61` | `0x3D` | `0xF364D54F` | `DoDrivebys` | Enables vehicle drivebys |
| `75` | `0x4B` | `0x6AC22CA7` | `LeaveVehicles` | Allows exiting vehicles in combat |
| `79` | `0x4F` | `0xCAC68476` | `PerfectAccuracy` | 100% AI accuracy |
| `102` | `0x66` | `0xEE273021` | `UseCover` | Uses cover system |
| **`107`** | **`0x6B`** | **`0x45269A5B`** | **`UseInfiniteClips`** | **Infinite clip (no reload)!** Auto-syncs `CWeaponInventory+0x2BE` bit 0 on NPCs (`0x0208D960`) |
| `115` | `0x73` | `0x6322ED22` | `UseVehicle` | Uses vehicles in combat |
| `116` | `0x74` | `0xF0D3FC18` | `UseVehicleAttack` | Rams/attacks with vehicle |
| `135` | `0x87` | `0x6A56EE40` | `DisableVehiclePursuit` | Disables car chase |
| `136`/`137` | `0x88`/`0x89` | `0x80194842`/`0x3F6FC63A` | *(BINARY_HASH_ONLY)* | Sets `[CPedECS_051CADA0+0x180C] = 1` (`0x0208D939`) |

- **`eCombatAbility`** (`.data:0x0690CF70`, `4` entries): `0 = CA_Poor` (`0x67CDB063`), `1 = CA_Average` (`0x27AECD48`), `2 = CA_Professional` (`0xFFBC7392`), `3 = 0xA697F2EA` (`BINARY_HASH_ONLY`).
- **`eCombatFloats`** (`.data:0x0690F508`, `85` entries `0..84`): `0 = Invalid`, `2 = AttackWindowDistanceForCover`, `3 = AutomobileSpeedModifier`, `4 = BulletImpactDetectionRange`, `20 = FightProficiency`, `21 = HeliSpeedModifier`, `30 = MaxShootingDistance`, `44 = MinimumDistanceToTarget`, `66 = WeaponAccuracy`, `81 = BlindFireChance` (full 17 verified in JSON).

### 3.4 Complete `eRagdollBlockingFlags` (`0x5B94B4B3`, `.data:0x06D9E748`, `21` Bits = `0x001FFFFF`)

| Bit | Mask | `atLiteralHashValue` | Name |
| ---: | :---: | :---: | :--- |
| `0` | `0x000001` | `0x6A9291B4` | `RBF_BULLET_IMPACT` |
| `1` | `0x000002` | `0x9664E1A9` | `RBF_VEHICLE_IMPACT` |
| `2` | `0x000004` | `0x79DC2A75` | `RBF_FIRE` |
| `3` | `0x000008` | `0x2CCA6E54` | `RBF_ELECTROCUTION` |
| `4` | `0x000010` | `0xE996E5CA` | `RBF_PLAYER_IMPACT` |
| `5` | `0x000020` | `0x1D0AC2B8` | `RBF_EXPLOSION` |
| `6` | `0x000040` | `0xF024819D` | `RBF_IMPACT_OBJECT` |
| `7` | `0x000080` | `0x92CAE5D4` | `RBF_MELEE` |
| `8` | `0x000100` | `0x09404726` | `RBF_RUBBER_BULLET` |
| `9` | `0x000200` | `0x52773169` | `RBF_FALLING` |
| `10` | `0x000400` | `0x81E6550D` | `RBF_WATER_JET` |
| `11` | `0x000800` | `0xBAA15F7F` | `RBF_DROWNING` |
| `12` | `0x001000` | `0x9F52E2C4` | `RBF_ALLOW_BLOCK_DEAD_PED` |
| `13` | `0x002000` | `0x2D2DB182` | `RBF_PLAYER_BUMP` |
| `14` | `0x004000` | `0x80BBF9D4` | `RBF_PLAYER_RAGDOLL_BUMP` |
| `15` | `0x008000` | `0x2632B42D` | `RBF_PED_RAGDOLL_BUMP` |
| `16` | `0x010000` | `0x1BF00C36` | `RBF_VEHICLE_GRAB` |
| `17` | `0x020000` | `0x7D16B7A3` | `RBF_SMOKE_GRENADE` |
| `18` | `0x040000` | `0xE89F4805` | *(BINARY_HASH_ONLY)* |
| `19` | `0x080000` | `0x30BA6C58` | *(BINARY_HASH_ONLY)* |
| `20` | `0x100000` | `0xE6DA6AFB` | *(BINARY_HASH_ONLY)* |

### 3.5 Verified `eDrivingFlags` (`0x7400946B`, `.data:0x06A04208`, `31` Bits)

Default `TASK_VEHICLE_DRIVE_WANDER` mask proven at `0x01B7E18C` / `0x01B7E263` is **`0x00104083`**:
- Bit `0` (`0x00000001`): `DF_StopForCars` *(in default)*
- Bit `1` (`0x00000002`): `DF_StopForPeds` *(in default)*
- Bit `7` (`0x00000080`): `DF_StopAtLights` *(in default)*
- Bit `8` (`0x00000100`): `DF_GoOffRoadWhenAvoiding`
- Bit `9` (`0x00000200`): `DF_DriveIntoOncomingTraffic`
- Bit `10` (`0x00000400`): `DF_DriveInReverse` *(auto-OR'd by `TASK_VEHICLE_DRIVE_TO_COORD` when `mode == 2` @ `0x044DA942`)*
- Bit `14` (`0x00004000`): `0x94A8D93D` (`BINARY_HASH_ONLY`, *in default*)
- Bit `19` (`0x00080000`): `DF_UseShortCutLinks`
- Bit `20` (`0x00100000`): `DF_ChangeLanes` *(in default)*
- Bit `24` (`0x01000000`): `DF_PlaneTaxiMode`
- Bit `30` (`0x40000000`): `DF_ForceJoinInRoadDirection`

---

## 4. Ped Flags, Combat & Ragdoll Native ABI Table (All LIVE, Zero Stubs)

All `Ped`/`Entity`/`Vehicle` handles occupy **2 script cells (`16` bytes)**.

| Native | Hash | Stub -> Impl RVA | Cells | Exact Arg Cells (`scrValue* args`) | Return | Verified Notes |
| :--- | :--- | :--- | ---: | :--- | :--- | :--- |
| `PED::SET_PED_CONFIG_FLAG` | `0x40BE3B9CE6EC01B3` | `0x04BD8670` -> `0x01267310` | 4 | `+0x00 Ped(16B)`, `+0x10 i32 flagId(0..1115)`, `+0x18 BOOL` | `void` | Indexes `ePedScriptConfigFlags` in `CPedECS_C40+0x10` |
| `PED::GET_PED_CONFIG_FLAG` | `0x376D4AEC811ACEE7` | `0x04BCC150` -> `0x02145910` | 3 | `+0x00 Ped(16B)`, `+0x10 i32 flagId(0..1115)` | `BOOL` | Checks `C40+0x10` OR `C40+0x9C` (3rd GTA V arg removed!) |
| `PED::_SET_PED_GAMEPLAY_FLAG` | `0x1EA21DD31BB8EA95` | `0x04BD8E60` -> `0x021446D0` | 5 | `+0x00 Ped(16B)`, `+0x10 i32 id`, `+0x18 BOOL val`, `+0x20 BOOL slot` | `void` | Writes `CPedECS_C20 + (slot ? 0x2F4 : 0x2F0)` |
| `PED::_GET_PED_FLAG` | `0x25561F473062A7F5` | `0x04BCC640` -> `0x04BE9DC0` | 3 | `+0x00 Ped(16B)`, `+0x10 i32 id` | `BOOL` | Reads `CPedECS_C20+0x2F0` OR `+0x2F4` |
| `PED::_SET_PED_GAMEPLAY_RESPONSE_FLAG` | `0x1E9DC3DD4AF70C88` | `0x04BD8ED0` -> `0x04BE11F0` | 5 | `+0x00 Ped(16B)`, `+0x10 i32 id`, `+0x18 BOOL val`, `+0x20 BOOL slot` | `void` | Writes `CPedECS_C20 + (slot ? 0x2FC : 0x2F8)` |
| `PED::_GET_PED_GAMEPLAY_RESPONSE_FLAG` | `0xA037B6BDB9712179` | `0x04BCC6A0` -> `0x04BE9D60` | 3 | `+0x00 Ped(16B)`, `+0x10 i32 id` | `BOOL` | Reads `C20+0x2F8/+0x2FC` + global fallback `0x07BB7E44` |
| `PED::_SET_BIT_IN_PED_HEALTH_CONFIG_FLAGS` | `0x97A08EC5E58CA267` | `0x04BDD2D0` -> `0x04BDD660` | 4 | `+0x00 Ped(16B)`, `+0x10 i32 bitIdx`, `+0x18 BOOL` | `void` | Writes `CPedDamageModifier+0x1C4` |
| `PED::SET_PED_COMBAT_ATTRIBUTES` | `0xF86A1FE660886B8C` | `0x03CD7A40` -> `0x0208D8A0` | 4 | `+0x00 Ped(16B)`, `+0x10 i32 attr(0..162)`, `+0x18 BOOL` | `void` | `CPedCombatComponent+0x15C8`; `0x6B`=`UseInfiniteClips` |
| `PED::_GET_PED_COMBAT_ATTRIBUTE` | `0x91D61B1C33D4DFA6` | `0x03CD2A40` -> `0x03CE1CE0` | 3 | `+0x00 Ped(16B)`, `+0x10 i32 attr(0..162)` | `BOOL` | Reads `CPedCombatComponent+0x15C8` |
| `PED::SET_PED_COMBAT_ABILITY` | `0xC94D0257389DD3F2` | `0x03CD79C0` -> `0x0208D970` | 3 | `+0x00 Ped(16B)`, `+0x10 i32 ability(0..3)` | `void` | Writes `CPedCombatComponent+0x15E4` |
| `PED::SET_PED_COMBAT_MOVEMENT` | `0x65042FA8B2635EFF` | `0x03CD7CC0` -> `0x05DAD230` | 3 | `+0x00 Ped(16B)`, `+0x10 i32 movement` | `void` | Writes `CPedCombatComponent+0x15B0` |
| `PED::SET_PED_COMBAT_RANGE` | `0x4DC1B684C39F98B8` | `0x03CD7D40` -> `0x05DAD200` | 3 | `+0x00 Ped(16B)`, `+0x10 i32 range` | `void` | Writes `CPedCombatComponent+0x15E8` |
| `PED::SET_COMBAT_FLOAT` | `0xBE1267E300BE4B4E` | `0x03CD6A00` -> `0x0208DAD0` | 4 | `+0x00 Ped(16B)`, `+0x10 i32 id(0..84)`, `+0x18 f32` | `void` | Writes `CPedCombatComponent+0x1628 + id*4` |
| `PED::GET_COMBAT_FLOAT` | `0xFAF7F6F5AD20075E` | `0x03CD0FA0` -> `0x03CE3090` | 3 | `+0x00 Ped(16B)`, `+0x10 i32 id(0..84)` | `f32` | Reads `CPedCombatComponent` float |
| `PED::SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE` | `0xE4B883B7859ACA96` | `0x04BF8DA0` -> `0x04C034C0` | 3 | `+0x00 Ped(16B)`, `+0x10 i32 state(0..4)` | `void` | Expanded to `0..4`; state `4` also sets `PCF[37]` |
| `PED::SET_PED_CAN_RAGDOLL` | `0xA95AB1D54ED7C88F` | `0x04BD83B0` -> `0x04BE1B40` | 3 | `+0x00 Ped(16B)`, `+0x10 BOOL toggle` | `void` | Transitions `C38+0x4AC` (`0`=off, `2`=on); aborts active NM |
| `PED::SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT` | `0x16F545DA2066C11A` | `0x04BD8330` -> `0x04BE1BE0` | 3 | `+0x00 Ped(16B)`, `+0x10 BOOL toggle` | `void` | Writes `!toggle` into `C40` flag `194` (`0xC2`) |
| `PED::IS_PED_RAGDOLL` | `0xA7E3A4AAB81B1688` | `0x04BD1410` -> `0x02144A90` | 2 | `+0x00 Ped(16B)` | `BOOL` | `(CPedECS_C38+0x4AC & 0xF) == 6` |
| `PED::_REQUEST_RAGDOLL_FOR_PED` | `0x54B629567F80CD9A` | `0x04BD49E0` -> `0x04BE4600` | 3 | `+0x00 Ped(16B)`, `+0x10 const RagdollParams*` | `BOOL` | Struct-ptr ABI (`+0x00 typeHash`, `+0x04 min`, `+0x08 max`, `+0x0C mode`) |
| `PED::SET_RAGDOLL_BLOCKING_FLAGS` | `0x988D727BD996A138` | `0x04BDB3B0` -> `0x04BDF6B0` | 3 | `+0x00 Ped(16B)`, `+0x10 u32 mask(& 0x1FFFFF)` | `void` | Sets `eRagdollBlockingFlags` in `CPedECS_C06` |
| `PED::CLEAR_RAGDOLL_BLOCKING_FLAGS` | `0x302FF5B42792EFE0` | `0x04BC8860` -> `0x04BEE130` | 3 | `+0x00 Ped(16B)`, `+0x10 u32 mask(& 0x1FFFFF)` | `void` | Clears `eRagdollBlockingFlags` in `CPedECS_C06` |
| `PED::_SET_PED_TO_DISABLE_RAGDOLL` | `0xAA6EFD3E734DAAC3` | `0x04BDA8E0` -> `0x04BE0090` | 3 | `+0x00 Ped(16B)`, `+0x10 BOOL disable` | `void` | Writes `CPedECS_C38+0x58C` |
| `PED::_SET_PED_RAGDOLL_ON_COLLISION` | `0x12D28EC456982957` | `0x04BDA460` -> `0x04BE02D0` | 3 | `+0x00 Ped(16B)`, `+0x10 BOOL enable` | `void` | Writes `!enable` to `CPedECS_C49+0x10` bit 1 |
| `PED::_SET_PED_RAGDOLL_BONE_SCALE` | `0x703C39E53E856B33` | `0x04BDA4E0` -> `0x04BE0290` | 5 | `+0x00 Ped(16B)`, `+0x10 i32 bone`, `+0x18 Vec3(16B)` | `void` | Packed 16B `Vec3` -> `0x02D77480` on `CPedECS_C38` |
| `PED::_SET_PED_SUPPRESS_LOW_LOD_RAGDOLL` | `0x295DD86469A6A4C9` | `0x04BDBA80` -> `0x04BDF340` | 3 | `+0x00 Ped(16B)`, `+0x10 BOOL suppress` | `void` | Writes `CPedECS_C05+0x12D = suppress`, `+0x12E = 0` |
| `PED::_IS_RAGDOLL_TIMER_ACTIVE_FOR_PED` | `0x65E43BCA5614451F` | `0x04BD2070` -> `0x04BE6CE0` | 2 | `+0x00 Ped(16B)` | `BOOL` | `g_GameTimeMs <= *(u32*)(0x0062EC60(ecsId)+0x198)` |
| `PED::SET_CORPSE_RAGDOLL_FRICTION` | `0x8794E410D8CADCC5` | `0x04BD5ED0` -> `0x04BE3800` | 3 | `+0x00 Ped(16B)`, `+0x10 f32 friction` | `void` | Writes `CPedECS_C38+0x4B0` |

---

## 5. Animation & Scenario Task ABI Audit (`STREAMING::`, `ENTITY::`, `TASK::`)

All 24 audited animation, clip-set, scenario, locomotion, driving, and combat task natives are **100% LIVE** (zero stubbed no-ops), but almost every signature has breaking RAGE 9 ABI changes vs. GTA V.

### 5.1 Complete Verified Animation & Task Native ABI Table

| Native | Hash | Stub -> Impl RVA | Cells | Exact Arg Cells (`scrValue* args`) | Return | Critical Breaking Changes / Traps |
| :--- | :--- | :--- | ---: | :--- | :--- | :--- |
| `STREAMING::REQUEST_ANIM_DICT` | `0xCDE06B4B579D5D52` | `0x04469DE0` -> `0x0446BE10` | **1** | `+0x00 u32 dictHash` | `void` | **`JOAAT32` hash, NOT `const char*`!** Remapped via `0x00311360` |
| `STREAMING::HAS_ANIM_DICT_LOADED` | `0xFF64BF35D8009017` | `0x04469400` -> `0x0446CCC0` | **1** | `+0x00 u32 dictHash` | `BOOL` | **`JOAAT32` hash, NOT `const char*`!** |
| `STREAMING::REMOVE_ANIM_DICT` | `0xAC5CC2B9B89CEBAF` | `0x04469C50` -> `0x0446C130` | **1** | `+0x00 u32 dictHash` | `void` | **`JOAAT32` hash** (asset type `0x0D`) |
| `STREAMING::DOES_ANIM_DICT_EXIST` | `0xF280EAF2AC80BB34` | `0x04468BB0` -> `0x0446D550` | **1** | `+0x00 u32 dictHash` | `BOOL` | **`JOAAT32` hash** |
| `STREAMING::REQUEST_CLIP_SET` | `0x857DFED91089EE4A` | `0x04469E30` -> `0x0446BD10` | **1** | `+0x00 u32 clipSetHash` | `void` | **`JOAAT32` hash** (Swiss-table, asset type `0x27`) |
| `STREAMING::HAS_CLIP_SET_LOADED` | `0x25E33C4DE0DC2949` | `0x044694C0` -> `0x0446CB90` | **1** | `+0x00 u32 clipSetHash` | `BOOL` | **`JOAAT32` hash** |
| `STREAMING::REMOVE_CLIP_SET` | `0x1183290F7E805E4E` | `0x04469CA0` -> `0x0446C050` | **1** | `+0x00 u32 clipSetHash` | `void` | **`JOAAT32` hash** |
| `ENTITY::IS_ENTITY_PLAYING_ANIM` | `0x593B6EB7211B62A3` | `0x03C0E3E0` -> `0x03C2C2E0` | **5** | `+0x00 Ent(16B)`, `+0x10 u32 dictHash`, `+0x18 u32 clipHash`, `+0x20 i32 taskFlag` | `BOOL` | **`JOAAT32` hashes!** **Bit 0 of `taskFlag` MUST be set** (`test r9b, 1` @ `0x03C2C2E7`) or returns `false`! |
| `ENTITY::GET_ENTITY_ANIM_CURRENT_TIME` | `0x61D7758C9D8ADFC7` | `0x03C09840` -> `0x03C31080` | **4** | `+0x00 Ent(16B)`, `+0x10 u32 dictHash`, `+0x18 u32 clipHash` | `f32` | **`JOAAT32` hashes!** |
| `ENTITY::STOP_ENTITY_ANIM` | `0x79216EA6879A6E26` | `0x03C17410` -> `0x03C22710` | **5** | `+0x00 Ent(16B)`, `+0x10 u32 dictHash`, `+0x18 u32 clipHash`, `+0x20 f32 blendOut` | `void` | **`JOAAT32` hashes!** Order is `(dictHash, clipHash)` (swapped vs GTA V!) |
| `TASK::PLAY_ENTITY_SCRIPTED_ANIM` | `0xB818030E885E113A` | `0x044C15B0` -> `0x044F2930` | **3** | `+0x00 Ent(16B)`, `+0x10 const ScriptedAnimParams*` | `void` | **Replaces `TASK_PLAY_ANIM`!** Zero GC header check — safe for raw `0x90`-byte C++ struct (layout in §5.2) |
| `TASK::STOP_ANIM_TASK` | `0x2BF15FF56800C95E` | `0x044C41A0` -> `0x044EC5A0` | **5** | `+0x00 Ped(16B)`, `+0x10 u32 dictHash`, `+0x18 u32 clipHash`, `+0x20 f32 blendOut` | `void` | **`JOAAT32` hashes!** |
| `TASK::STOP_ANIM_PLAYBACK` | `0x2DC73A2E11F7366D` | `0x044C4140` -> `0x044EC740` | **4** | `+0x00 Ped(16B)`, **`+0x10 UNUSED`**, `+0x18 BOOL secondary` | `void` | **Cell `+0x10` is SKIPPED by stub (`0x044C416A`)!** |
| `TASK::_CREATE_ANIM_CLIP_NODE_FROM_DICTIONARY` | `0x2D63BC57552DFC2E` | `0x04952EA0` -> `0x05B17990` | **3** | `+0x00 u32 dictHash`, `+0x08 u32 clipHash`, `+0x10 BOOL p2` | `u64` | Lock-free binary search in clip dict mgr (`0x01DB6650`) |
| `TASK::TASK_START_SCENARIO_IN_PLACE` | `0xD3102DEA56E81C60` | `0x044C8680` -> `0x044DD820` | **9** | `+0x00 Ped(16B)`, `+0x10 u64 scenId`, **`+0x18 UNUSED`**, `+0x20 scrString* condAnim`, `+0x28 i32 ms`, `+0x30 BOOL enter`, `+0x38 f32 hdg`, `+0x40 BOOL p6` | `void` | **TRAP:** `+0x10` is 64-bit Swiss-table key; `+0x20` derefs managed `scrString*` (`[ptr+0x14]&4`)! Use `_HASH` instead! |
| `TASK::TASK_START_SCENARIO_IN_PLACE_HASH` | `0xEDD6EAB0ADB4ABC9` | `0x044C85F0` -> `0x05E528C0` | **8** | `+0x00 Ped(16B)`, `+0x10 u32 scenHash`, `+0x18 i32 ms`, `+0x20 BOOL enter`, `+0x28 u32 condHash`, `+0x30 f32 hdg`, `+0x38 BOOL p6` | `void` | **Recommended C++-safe scenario native!** Plain `JOAAT32` hashes, `<0` ms = infinite |
| `TASK::TASK_START_SCENARIO_AT_POSITION` | `0xCB50C32EB2E09E03` | `0x044C8540` -> `0x044DDB80` | **12** | `+0x00 Ped(16B)`, `+0x10 u32 scenHash`, `+0x18 Vec3(16B)`, `+0x28 f32 hdgRad`, `+0x30 i32 ms`, `+0x38 BOOL sit`, `+0x40 BOOL tp`, `+0x48 u32 condHash`, `+0x50 f32 p7`, `+0x58 BOOL p8` | `void` | `JOAAT32` hash, packed 16B `Vec3`, heading in **radians** |
| `TASK::TASK_USE_NEAREST_SCENARIO_TO_COORD` | `0x9991D4F1CDD40215` | `0x044C8AD0` -> `0x044DCE90` | **10** | `+0x00 Ped(16B)`, `+0x10 Vec3(16B)`, `+0x20 f32 rad`, `+0x28 i32 ms`, `+0x30..+0x48 4x BOOL` | `void` | Packed 16B `Vec3` + 4 trailing `BOOL`s |
| `TASK::TASK_GO_STRAIGHT_TO_COORD` | `0xB0E190742894A84B` | `0x044C5BE0` -> `0x044E7260` | **12** | `+0x00 Ped(16B)`, **`+0x10..+0x5F` 80B packed C++ struct** | `void` | **PACKED-STRUCT TRAP (§5.3)!** `+0x20 f32 speed` & `+0x24 i32 timeoutMs` share one 8B cell! |
| `TASK::TASK_VEHICLE_DRIVE_TO_COORD` | `0x9A6288581D5D55D0` | `0x044C9120` -> `0x044DA7D0` | **12** | `+0x00 Ped(16B)`, `+0x10 Veh(16B)`, `+0x20 Vec3(16B)`, `+0x30 f32 spd`, `+0x38 i32 mode`, **`+0x40 UNUSED`**, `+0x48 i32 flags`, `+0x50 f32 stopRng`, `+0x58 f32 strDist` | `void` | **Cell `+0x40` SKIPPED!** `mode == 2` ORs `0x400` (`DF_DriveInReverse`). Auto-resolves Z if too low |
| `TASK::_TASK_VEHICLE_DRIVE_TO_COORD_2` | `0x04EFA25D0FEF70FE` | `0x044C9090` -> `0x044DAB10` | **9** | `+0x00 Veh(16B)`, `+0x10 Vec3(16B)`, `+0x20 f32 spd`, `+0x28 i32 mode`, `+0x30 i32 flags`, `+0x38 f32 stopRng`, `+0x40 f32 strDist` | `void` | Vehicle-only variant (no Ped, no skipped cell) |
| `TASK::TASK_VEHICLE_DRIVE_WANDER` | `0x62CC82FFB7FEBD6A` | `0x044C9430` -> `0x01B7E0E0` | **7** | `+0x00 Ped(16B)`, `+0x10 Veh(16B)`, `+0x20 f32 spd`, `+0x28 i32 flags`, `+0x30 BOOL p4` | `void` | Speed clamped `<= 256.0f` (`0x0615B98C`); default flags `0x104083` |
| `TASK::TASK_ENTER_VEHICLE` | `0xB92F63573DF1AF55` | `0x04BFA020` -> `0x05803700` | **8** | `+0x00 Ped(16B)`, `+0x10 Veh(16B)`, `+0x20 i32 timeoutMs`, `+0x28 i32 seat`, `+0x30 f32 spd`, `+0x38 i32 flags` | `void` | **`timeoutMs` MUST be `-1` or `> 0`** (`0` silently aborts @ `0x058037EF`!). `seat`: `-1`=driver, `-2`=any |
| `TASK::TASK_COMBAT_PED` | `0xF8453B7B0E991B7B` | `0x044C4990` -> `0x044EA980` | **8** | `+0x00 Ped(16B)`, `+0x10 Target(16B)`, `+0x20 i32 combatFlags`, `+0x28 i32 threatFlags`, `+0x30 i32 durMs`, `+0x38 i32 p5` | `void` | Expanded to 8 cells (`durMs` scaled `* 0.001f`) |

### 5.2 Verified `ScriptedAnimParams` Struct Layout (`TASK::PLAY_ENTITY_SCRIPTED_ANIM` `0x04A4E870`)

`0x044F294D` passes `rdi = params + 0x08` to `0x04A4E870` (no GC type-header check; write-barrier in `0x044C15D1` ignores raw C++ pointers outside the GC heap):

| `params` Offset | `rdi` Offset | Type | Field / Disassembly Proof |
| :---: | :---: | :--- | :--- |
| `+0x00` | — | `uint64_t` | Reserved / 8-byte header (`0`, unread by `0x044F2930`/`0x04A4E870`) |
| `+0x08` | `+0x00` | `uint32_t` | `animDictHash` (`JOAAT32`, `0x04A4F51E`) |
| `+0x0C` | `+0x04` | `uint32_t` | `animClipHash` (`JOAAT32`, `0x04A4F528`) |
| `+0x10` / `+0x14` | `+0x08` / `+0x0C` | `float[2]` | `blendInDelta`, `blendOutDelta` (`vmovsd` @ `0x04A4F52F`) |
| `+0x18` | `+0x10` | `float` | `playbackRate` (`0x04A4F53A`) |
| `+0x1C` | `+0x14` | `int32_t` | `durationOrMode` (`0x04A4F507`) |
| `+0x20` / `+0x24` | `+0x18` / `+0x1C` | `float[2]` | `startPhase`, `weight` (`0x04A4F470`, `0x04A4F47E`) |
| `+0x38` | `+0x30` | `uint64_t` | `eAnimFlags` (`0x04A4F4A4` -> `0x000F2130`) |
| `+0x40` | `+0x38` | `uint64_t` | `secondaryAnimFlags` (bit 0 also checked at `0x044F2BC0`) |
| `+0x48` | `+0x40` | `uint64_t` | `eIkControlFlags` (`0x04A4F4EC` -> `0x000F2130`) |
| `+0x58` | `+0x50` | `float[3]` | `initialPos` (`x, y, z`, `0x04A4F55C..0x04A4F57E`) |
| `+0x68` | `+0x60` | `float[3]` | `initialRot` (`x, y, z`, `0x04A4F587..0x04A4F59D`) |
| `+0x7C` | `+0x74` | `uint64_t` | `filterHash` (`0x04A4F6D3`) |
| `+0x88` | `+0x80` | `uint8_t` | `bFlag` (`0x04A4F112`) |

### 5.3 Verified Packed By-Value Struct (`TASK::TASK_GO_STRAIGHT_TO_COORD` `0x044C5BE0` -> `0x044E7260`)

```cpp
// Passed directly in cells +0x10..+0x5F (10 cells = 80 bytes after 16B Ped!)
struct GoStraightToCoordParams {
    float    x, y, z, pad0;       // args+0x10 (rdi+0x00): target world coord
    float    moveBlendRatio;      // args+0x20 (rdi+0x10): walk=1.0f, run=2.0f, sprint=3.0f
    int32_t  timeoutMs;           // args+0x24 (rdi+0x14): MUST be -1 or > 0 (0 silently aborts!)
    uint8_t  bStopAtEnd;          // args+0x28 (rdi+0x18): inverted into [r12+0x2FD]
    uint8_t  pad1[3];
    float    distanceToSlide;     // args+0x2C (rdi+0x1C): written to [r12+0x2F4]
    float    targetHeadingRad;    // args+0x30 (rdi+0x20): used if lookAtEnt==0 && lookAtCoord==0
    uint64_t lookAtEntLo;         // args+0x34 (rdi+0x24): optional 16B Entity scrGuid
    uint64_t lookAtEntHi;         // args+0x3C (rdi+0x2C)
    uint8_t  pad2[12];
    float    lookAtX, lookAtY, lookAtZ, pad3; // args+0x50 (rdi+0x40): optional look-at Vec3
};
static_assert(sizeof(GoStraightToCoordParams) == 0x50);
```

## In-game results

What happened when these natives were called in the running game (build `1.0.2.1`, offline single player, 2026-12) is in:

- [outfits-and-peds-tasks](outfits-and-peds-tasks-1.0.2.1.md): ped tasks, ragdoll, shooting and weapons
