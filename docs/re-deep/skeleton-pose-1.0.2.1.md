# GTA VI Xbox Series `1.0.2.1` - Ped Skeleton and Pose: The Pose Pass, Why Early Writes Vanish, Reading Poses, Cloth

Scope: build `1.0.2.1` (`game_scarlett_master.exe`, Xbox Series package), offline single player, play sessions of 2026-12-10 and 2026-12-11, layout work of 2026-12-10 and 2026-12-11. This page separates what was **seen in a run** from what was **read in the instructions** of the pose pass, because the second kind drove a hook design that has not yet been proven on screen. Addresses are title-image RVAs (image base `0x140000000`). Related: [ped-flags-anims-tasks-1.0.2.1.md](ped-flags-anims-tasks-1.0.2.1.md) (animation natives), [wardrobe-ped-models-1.0.2.1.md](wardrobe-ped-models-1.0.2.1.md) (what a ped wears).

Tags: **[played]** result seen or logged in a running game; **[code]** read from disassembly of the exe, no run confirms it yet; **[mem]** read from a live process.

---

## 1. Functions

| Function | RVA | Finding |
| :--- | :--- | :--- |
| `ped_skeleton_of(CPed*) -> state*` | `0x04E258A0` | Returns a skeleton/pose state pointer or 0. It resolves for **ambient (crowd) peds as well as the player**: 497 frames were captured from the nearest crowd peds in one session. **[played] 2026-12-10, 21:14-21:28.** Body: calls `0x04E258F0`; when that returns a pointer it returns a lookup on `[ptr+0x170]`/`[ptr+0x1A0]`, otherwise `*(*(ped+0xF0)+0x10)` (0 when `ped+0xF0` is null). **[code]** |
| `eval_pose(state, frame, records)` | `0x04DA5740` | The forward-kinematics pass. It computes **every posed bone's local transform itself** from an animation frame, then the model-space transform. It runs once per posed skeleton on worker threads. **[code]; the consequence in section 2 is [played]** |
| one bone's local transform | `0x04DA5A80` | `(out, frame, record, defaults)`; called per bone from `0x04DA5991`. **[code]** |
| parent index / model-space accessor | `0x04DA5A50` / `0x04DA5AE0` | `(state, bone) -> parent, -1 for a root` / `(state, slot) -> model-space transform`. **[code]** |
| `_SET_PED_MODE_TYPE`-style stance, prone | `0x04BE0420` | Not exercised in game; see "Not confirmed". |

## 2. The key result: writes before the pass are erased

**Writing bone rotations into the skeleton's local-transform array before `eval_pose` runs has no visible effect.** The pass recomputes each posed bone's local transform from the animation frame and stores it over whatever was there. A hook that wrote received rotations into that array just before the call counted hundreds of bones "applied" per run, for a whole day of builds, and nothing was ever drawn: no limb motion, a kneeling clerk stayed upright. **[played] 2026-12-10, 21:14-21:28.** The cause was then read from the instructions of the pass (the store at `*state + slot*0x30` comes after any earlier write).

Consequences for a modder:

- The skeleton the pass overwrites is not the place to *write* a pose before the call.
- Counting "applied" bones from your own write is not evidence that anything is drawn. Verify on screen.

## 3. Layout of the pass (read from the instructions)

All **[code]**; a build that uses it was **not yet seen in game** when written (2026-12-10 22:03), so treat the offsets as a map to verify, not as proven.

**Arguments** (`0x04DA5789`-`0x04DA5799`):

| Register | Meaning |
| :--- | :--- |
| `rcx` state | the skeleton state (below) |
| `rdx` frame | animation frame, an array of floats. A channel is the 16-byte `float4` at `frame + index*4`; the record's index counts **floats**, not channels. A build that multiplied by 16 instead read garbage and was replaced. |
| `r8` records | 12 bytes per bone: `u16` channel index of position (`+0`), rotation (`+2`), scale (`+4`), each `& 0x7FFF`; six more bytes the pass does not read. A channel whose four floats are all `0xFFFFFFFF` means "use the default" (from the fourth argument of `0x04DA5A80`). |

**State:**

- `*state` is the bone array, stride `0x30` (rotation `float[4]`, position `float[4]`, scale `float[4]`): local transforms at `slot*0x30`, model-space transforms at `(posed + 1 + slot)*0x30`. The last model-space transform (slot `posed - 1`) starts at `posed*0x60` and ends at `posed*0x60 + 0x30`, so the transforms span `posed*0x60 + 0x30` bytes and the slot table below starts right where they end.
- `*(u32*)(state+0x1D8)` is the **posed bone count** (bones that have a slot), not a buffer index.
- `*(u32*)(state+0x14)` is the number of bone groups; group pointers are at `state+0x18+8*g`; a group's bone count is a `u16` at `group+0x6C`. **The skeleton's bone count is those added up.** The pass does not read a bone-count field.
- The **slot table** is `i16` per bone at `*state + posed*0x60 + 0x30`; `-1` skips the bone. It is indexed by the **posed count, not the bone count** (a first build had that wrong and was caught by re-reading `0x04DA5950` before any run). Slots are handed out in bone order, so the s-th posed bone has slot `s`.

**Per bone (in bone order):** read the slot; compute the local transform from `frame`; store it at `*state + slot*0x30`; multiply by the parent's model-space transform and store at `*state + (posed+1+slot)*0x30`.

## 4. What a hook can do

| Where | Effect | Status |
| :--- | :--- | :--- |
| Before the pass, writing the local array | erased by the pass | **[played]** no effect |
| Before the pass, **writing the frame channels** the pass will read (`frame[record.rot]`) | the game computes positions, scale and parents from them | works: the body followed the written pose on screen **[played, 2026-12-11]** (section 6, section 7) |
| Before the pass, **reading** `frame[record.rot]` | reads the animation's own rotations for the ped being posed | captured counts logged **[played]**; the rotations read from one ped were written to another's pass and the copy followed (section 6) |
| After the pass, model-space array | what is rendered and what weapon attachment reads | needs a hook that runs after the original; **not tried** |
| Inside the pass, right after `0x04DA5991` | would work but runs per posed bone of every skeleton on worker threads | **not used** |

Ground and capsule collision come from the ped's root transform, not from the bone poses.

## 5. Recipe: reading a ped's bone rotations

1. Hook the pass entry `0x04DA5740` and save `rdx` and `r8` before the prologue runs (the thunk must capture the real second and third arguments).
2. For each bone `b` with `slot != -1`, take the `u16` at byte `12*b + 2` of `records`, `& 0x7FFF`, as the rotation index; it counts floats, so the rotation is the four floats `((float*)frame)[index]` to `[index + 3]`, i.e. the 16 bytes at byte address `frame + index*4`. Skip a channel that is all ones.
3. Mask the index with `0x7FFF`. A bone with bit 15 set has no track and reads one shared stand-in channel; several bones may read the same channel.
4. Resolve which skeleton you are in by comparing `rcx` with `ped_skeleton_of(ped)` for the ped of interest.
5. Log `skeleton seen once: <bones> bones, <posed> posed`; a small posed count is the first thing to check when nothing is drawn.

## 5a. Replicating a pose onto another ped

Because the pass recomputes every bone from the animation frame (section 2), a pose is copied by the **frame channels**, not by writing bones afterwards. Method that worked: read the source ped's rotations at its pass entry (section 5), carry them per bone, and write them into the **copy's** frame channels at the copy's pass entry, for all posed bones (section 7). Bones that move by position (many clothing bones) need their positions too. Two kinds of bone are **not written** and are left to the copy's own animation, and the hook counts them in its log: a bone with no track of its own (bit 15 set; it reads the stand-in channel shared by all such bones), and a bone whose rotation channel another bone of the same skeleton also reads. A value written to a shared channel would turn every bone that reads it, and only the last write would survive. Any animation then shows on the copy, because the pose is copied and not the task that produced it **[played, seen on screen, 2026-12-11]**. Clothing needs its own feed (section 6).

## 6. Cloth: the symptom and the fix

**Symptom, seen [played] 2026-12-11.** On a ped posed by writing its bones to within 5 cm of the reference ped's pose, cloth-simulated clothing did not follow: a shirt back stayed upright when the body bent, and shorts stretched into a tube when the ped kneeled. Leaving the bones past index 64 alone changed nothing. So the deformation is **not driven by the bones one writes in the pose pass**.

**Cause.** The garments' secondary motion is a job (`0x048B0590`) that runs in the same animation batch **before** the pose job and reads the ped's **own animation frame**, so a copy's shirt and shorts followed its own standing idle while the body bent or knelt.

**Fix, seen working [played] 2026-12-11 (checked by eye).** A hook before that job puts the received pose into the frame the copy's cloth jobs read (matched by skeleton). With the cloth jobs fed, the copy's shirt and shorts follow a bend and a kneel. Cloth is particle-simulated and uploaded to a GPU buffer, not extra bones, which is why writing more bones never helped.

## 7. How many bones to write

The pose state reports its **posed bone count** at `state + 0x1D8` **[code]**. A player model has several hundred posed bones: the body's own bones first, then clothing and attachment bones. Our first sync wrote only the **first 64 posed bones in bone order** (a cap we chose, not a game limit). With only those written, bones of the arms, hands, neck and head were among those left visibly off the reference pose **[played, 2026-12-11, from our build notes, no log kept]**, so 64 is **not enough**. The sync was then extended to send the remaining bones too, in pages of 64 and only those that had turned. The cloth symptom of section 6 was seen with all bones written, and leaving the bones past 64 alone changed nothing in it. We do not know which bones the first 64 are by name, and the slot order can shift as a ped moves (section 8).

## 7a. Measured error and what was seen

One game process, the player's ped as the original and a second ped as the copy; the copy's skeleton is written every frame at its pass entry from frames read off the original, and both skeletons are read the same way and compared per bone.

- **Measured, 2026-12-11:** average / maximum angle between the two local rotations of **0.6 / 1.7 degrees** (standing and walking, the copy's playout delay about 0.37 s, error at the copy's own time 0.3 / 0.7 degrees). The pelvis was within about 1-2 cm. **This covers only the main pose slots (up to 64)**: the extra bones are not in the number, and the log line does not print how many bones were compared.
- **Seen on screen:** standing, walking and running match; the copy keeps up when the original runs.
- **Not tested:** jump, melee, climb, ragdoll, vehicle entry, and the smallest set of bones.
- **Stream gaps:** when frames stopped arriving for a while the copy fell back to its own animation and snapped, up to 20-27 degrees off. Resending a full frame every second while the original stands still fixed it **[played, 2026-12-11]**. A playout delay that jumped made arms twitch; easing the delay fixed it.
- **Cloth:** on copies that got only the 64 main slots the shirt hem and similar bones stayed stuck; when the extra bones were sent as well, the clothing followed the original on screen. With the cloth job fed (section 6) the shirt and shorts followed a bend and a kneel.

## 8. Not confirmed

- **A bone count per model** (a player model reporting 884 or 888 bones in 10-11 parts): no log line for it is in our notes. Re-measure with the log line in section 5 before quoting it. The angle error in section 7a does have a log line, but it covers the main 64 slots only.
- Whether the same holds for every crowd ped and every model: the player model and a copy were seen to match, but no per-model results were kept.
- By-bone-id versus by-slot writing: slot order shifting as a ped moves was observed, but no figures were kept.
- The smallest set of bones that moves a character correctly: nobody tested a reduced set; only 64 (arms, hands, neck and head were off) and all bones were tried.
- Jump, melee, climb, ragdoll and vehicle entry copied by pose.
- Cloth fix details: it was checked by eye for a bend and a kneel; no measurement and no other animations were recorded.
- Stance and prone control, and the locomotion component's stance field: decompile only.
