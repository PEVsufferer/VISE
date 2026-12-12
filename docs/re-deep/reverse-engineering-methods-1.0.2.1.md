# GTA VI `1.0.2.1` — Reverse-Engineering Methods That Worked In The Running Game (How-Tos)

> **Build:** `1.0.2.1` (`game_scarlett_master.exe`, Xbox Series package), offline single player, sessions 2026-12-06 to 2026-12-11.
> **Scope:** short, reusable how-tos for modders, each used to find something that was then confirmed in game: hunting tables in live memory, hunting per-object state through code, recording native calls and reading them offline, the stage-table method for missions, finding which scripts take part in an event, reading script threads live, and running a game function in an emulator to see what memory it touches. Tools are described by what they do: you need (a) a **debug port that answers text commands inside the running game** (call a native, read memory, search the heap, set hooks, record calls, pause a script thread), and (b) ordinary offline scripting.
> **Conventions:** RVAs are title-image RVAs (base `0x140000000`); `image+X` is module base plus `X`. Heap addresses change every run: store layouts and the way to re-find a thing, not addresses. Script hash = `joaat` of the bare script name (no extension).
> Results from these methods are in [natives-verified-1.0.2.1.md](../natives-verified-1.0.2.1.md), [zones-pathfind-scripts-1.0.2.1.md](./zones-pathfind-scripts-1.0.2.1.md) and [vehicles-driving-traffic-1.0.2.1.md](./vehicles-driving-traffic-1.0.2.1.md).

## 0. Safety rules that paid for themselves

- Look a native up before calling it; unknown calls have crashed the game and a restart is minutes. Test **one call at a time**.
- Write down the player position before anything risky; teleport back once the world is up, never during loading.
- Cap every readout. One frame of a call recording can hold thousands of calls; an uncapped print is a million lines.
- Read memory in `0x1000`-byte chunks. A 64 KB read fails as a whole on one unreadable page.
- Read first, write second. Every method below starts read-only.
- Do not scan or stream everything: streaming all 693 scripts eight at a time without releasing handles killed the game after 37 s (2026-12-09). Load one at a time.

## 1. Hash-and-find: locating a table in live memory

Use when you want a static table (voices, weapons, interaction definitions, names) and know one value from it. `in game`, 2026-12.

1. **Seed.** Start from something known to exist: a hash from a hook log, the hash of a known name (`joaat("jason")` = `0x257E5BAC`), a text string, or a live value such as a road-node id returned by a native.
2. **Search the heap for the seed** (`u32`, a byte pattern, or text, ASCII and UTF-16). The search covers private read-write memory only, stops at **40 hits** and runs asynchronously; one search at a time per game. A common value fills the cap: search a pair or a longer pattern.
3. **Classify the hits.** Scattered, unaligned hits inside random data are noise or packed hash lists. Hits at a regular stride (about every `0x1500` bytes for the speech banks) mean many copies of one record type. A single hit inside a run of same-shaped records is the table.
4. **Dump `0x200` bytes either side** and read it as hex, floats and strings together.
5. **Find the period.** Look for a hash at the same offset every `N` bytes, a constant field, `ff ff ff ff` markers, pointers (`0x1_xxxx_xxxx` or `0x2_xxxx_xxxx` is heap, `0x7ff8...` is the image). Sorted hashes mean a lookup table; a `0x80`-filled control block means a hash map; `ptr, u16 count, u16 capacity` is an array header.
6. **Walk the run** forwards and backwards while the keys stay sorted, and drop junk at the edges by validating each record. A header often holds the count (`{u32 x, u32 count}` then records); a `{self pointer, size}` pair just before the data is an allocator header and marks the block start.
7. **Use each finding as the next seed.** Example: seeding a voice hash found a sorted `{voice hash, u32 offset}` table; subtracting each offset from each bank address and taking the most common difference gave the blob base, and all 858 banks then matched `base + offset`.
8. **Intersect several seeds.** Group hits by `address >> 16` and keep the 64 KB pages where most seeds land (this found a definition table of five sorted hashes at stride `0x50`).
9. **Verify against the game.** Every row must hold: each bank lands on `base + offset`; a decoded position equals the live position native; a road-node id resolves to the road through `GET_VEHICLE_NODE_POSITION`.

Naming unknown hashes: the tables found this way hold hashes, not names, and a text search of the memory the heap search covers found only your own command buffer (the executable image does hold some name strings, but the search does not cover it). Hash candidate names and intersect them with the dumped hash set. Most names use `joaat` of the lowercase name; **speech contexts use the unfinished one-at-a-time hash** (no final avalanche; `oaat("generic_greet")` = `0x9C023ECA`); weapons use `joaat("weapon_...")`; voices use `joaat` of the voice file name. **Model hashes are 64-bit** (`GET_ENTITY_MODEL`), so a 32-bit joaat does not name them. Candidate names come from other code and notes, or from 2-3 token combinations of a word list (about a million strings in seconds). A label from another tool is not a name until you have hashed it.

Pitfalls: another agent's search running makes a bare search return **their** result, so check that hits fit your seed; heap addresses and record positions move; an "overwritten" array was really a start `0x20` bytes off (recompute `known record - k × stride`); a list with a rising cost field and scattered points is a path-finding frontier, not a route; the player may be driving, so test the driver against the player before treating a car as ambient.

## 2. Hunting per-object state through code

Use when the thing you want changes (an AI plan, a junction state, a route). Searching for values fails, because a float route point never repeats exactly. `in game`, 2026-12-08.

1. **Start from a visible effect and find its writer.** Put a write watch on a field you know (a car's packed position at slot `+0x70`) and read the writer's address; or hook a function known to run per object (the single writer of vehicle control inputs). The first writer is usually physics; keep climbing to the code that *decides* the value.
2. **Filter to one object.** Hook with a register offset that reads the owner pointer and keep only calls for one car you can see (a taxi you are riding in). One known object turns noise into a trace.
3. **Climb callers** with a static decompile of the writer and its callers, until you reach a function taking `(this, object)`. Its `this` is the state object (here the vehicle's top AI task).
4. **Map the state object.** Dump `0x400-0x600` bytes and label the vtable (`image+RVA`), the back pointer to your object, child and parent pointers (`+0x18` child, child `+0x20` parent), and arrays. Follow pointers one hop. The route array sat at task `+0x268`, records every `0xA0` bytes.
5. **Find all instances without a hook.** A class's vtable address is identical in every instance: scan the heap range where one instance lives for that `u64`; each hit's `+0x10` is the owner. The heap search of section 1 does **not** cover every heap (it missed the task heap entirely): when it returns nothing for something that exists, scan the range yourself.
6. **Find what a field means by predicting the future.** Snapshot every `f32` and byte of the object for many objects about once a second, then rank fields by how well they predict the speed 2 s later, the moment a car stops, or a change that happens before an event. This found the junction state byte (turns 2 about 40 m before a red) and the stop distance, and showed that no commanded-speed field exists in the task. Always compare against the baseline "nothing changes".
7. **Look for a clock behind periodic events.** Log event times per place and look for a shared beat and fixed offsets (traffic greens: a 13.5 s beat, 27 s cycle). Then test the cause: shifting the game timer by 6750 ms moved every signalled green by the same amount.

Pitfalls: a pool global can be a pointer to the header (one more hop; one wrong hop makes every filter drop everything); a parent task can wrap the one you want (walk `+0x18` down until the vtable matches); freed objects linger in hook logs; "nearest ped" is not the owner of a car; hooks give no return address, so climb with watches or static decompiles; a module that runs on import (a helper that paints something when imported) needs a `__main__` guard.

## 3. Recording native calls and reading them offline

A recording is a binary log of every native call scripts make: it answers which natives were called, with which arguments, in which frame, and by which script.

**Format (decoded from files):** 16-byte header, then **64 bytes per call**: RVA (`u32`), script key (`u32`), frame (`u32`), argument count (`u8`), return count (`u8`), thread id (`u16`), five 8-byte argument cells (cells past the argument count are zero), and the first returned cell. `in game`, 2026-12-09.

**Cells are typed.** An integer is `0x100000000 × tag + value` (tag 1 mostly, tag 2 also occurs): always **mask with `0xFFFFFFFF` before comparing a hash**. A float is its raw bits, two `f32` often sharing a cell. Pointers differ between runs, so match them as wildcards. A tool that answers "no start of ..." usually forgot the mask.

**Recipe**

1. **Arm everything while nothing is running.** Capture of a script's launch argument fires once, at the next start of that script. A capture armed after the event recorded nothing (first attempt, 2026-12-09).
2. **Start the recording** (all calls, or filtered by script or native) and ask for **one normal run** of the event. Stop the recording as soon as it is over: a start is heavy (1.1 million calls, 71 MB for about a minute; a quiet 8 minutes was 7 MB).
3. **Dump helper scripts while the event runs.** A helper (a phone-call script) was gone from memory two minutes later.
4. **Read offline in this order:** (1) which scripts started, with frame, hash and name; (2) one script's calls with return values; (3) a window of frames around the event; (4) the difference between two runs. Anchor on a hash's low 32 bits.
5. **Compare runs as rates.** Record an idle baseline and the action twice; what is in both action runs and not the baseline is signal.

**Which script made a call.** The recorder names the script and thread for calls made on a script thread (found through the game's own thread-local block and accepted only if the id is in the thread table). About a third of calls (14,000 of 42,000 in a 5 s recording) come from other contexts and carry only a stable pointer-based key. For recordings without names use the **pause-delta**: record, pause one thread, record again, compare; the natives that vanish belong to that thread (on a launcher this removed 55 of 443 distinct calls and did not by itself show what it waited on).

Other facts: a direct start from code appears in a recording only if recording was already running. A file is overwritten by a later start of the same name.

**Replay.** The recording gave a recipe that started a mission from code in game: the same natives, in the same order, on the same frames, with the player near the scene.

## 4. Finding which scripts take part in an event

`in game`, 2026-12-09. Make a **probe recording** of one normal run of the event, then list every script start in it with frame, hash and name. For one mission this showed three scripts: a helper (a phone call) started about 305 frames before the launcher, the launcher, and the mission about 608 frames after the launcher. Before relying on a table that maps a mission to a script, check it: a table row held the mission **id** where the script **hash** belongs (the id is not the script hash), and a capture armed on the wrong hash recorded nothing. Only the main story script (not the launcher) called the start native for the mission; look for the start native's caller, not the script you expected.

## 5. The stage-table method (missions)

A mission script holds a static dictionary of **stage hash to stage number**. Reading it offline lets you start a mission at a stage from code. Offline reading, then confirmed in game, 2026-12-09 to 2026-12-11.

1. Dump the script (section 6) and decompile it or read the raw bytecode.
2. **Match the compiled shape of an array initialiser:** an array-creation opcode, then, for `k = 0, 1, 2, ...`, a duplicate, the constant `k`, a 32-bit hash constant, and a store. The integer `k` on each entry **is** the stage ordinal, so the order is explicit in the code, not inferred. The run length is the number of consecutive entries.
3. **Corroborate:** find the dispatch function that compares each stage hash (a `hash -> number` mapper, or a dispatcher that builds one class per stage). If every hash in the table is compared inside one function, the table is the stage table and not an audio or decor dictionary that merely looks alike.
4. **Record a confidence** (explicit order plus corroborated identity = high).
5. **Start from the table in game:** add one entry to the mission's launch data (an object holding a flag byte and the stage hash); the runner warps the player to that stage's start and begins there, skipping stage 0 and the intro scene.

Results: 105 scripts tabulated (103 high confidence, 1 medium, 1 low); 99 have a stage 1 hash. Of 25 scripts started at the table's stage 1, 15 ran (Slam Dunk also at stage 2) and 10 gave no thread or crashed; the other 74 stage 1 rows are a rule, not tested. A mission that takes over an intro scene by name, started with no stage entry, waits at stage 0 forever without its launcher. Things that crashed: skipping a mission that was started this way, quitting with no mission script running, and starting a second mission within about 30 s of a restart (wait, from free roam).

## 6. Reading script threads live

`in game`, read-only, 2026-12-09. Scripts are bytecode run by a native interpreter, so read them with a bytecode decoder, not a native decompiler.

| What | Where |
| :--- | :--- |
| Script store | hash map at `image+0x9DD7C48` of `{u32 hash, u32 slot, u32 next}` (12 bytes), buckets at `+0x9DD7C58`, count at `+0x9DD7C60`; slot objects in a pool at `image+0x9DD7BC8`. First qword of a slot object is the program, or 0 while unloaded |
| Thread table | `image+0x9DF7858`. Per thread: program pointer `+0x270`, script hash `+0x2B8`, **state byte `+0x344`** (live threads read 2, a finished slot reads 7), thread id `+0x348`, program GUID as three qwords `+0x410/+0x418/+0x420` |
| Program header (in a dump) | script hash `+0x10`, entry count `+0xC8`, entry table pointer `+0x100` (records `{hash, pc, argCount}`), code base `+0xE8` (program `+0x180`), code length `+0xF8`, dependency table count and pointer `+0x144/+0x148` |

Recipes:

- **List threads:** read the table; id, state, script hash. A listed id differs from what `GET_ID_OF_THIS_THREAD` returns inside the thread (29 against 41 in one test): use the listing's id for control calls.
- **Pause and resume a thread:** `_SETUP_SCRIPT_THREAD_PAUSED(threadId, 1)` pauses and `0` resumes (checked on a launcher thread).
- **Stop an idle thread without restarting:** `_REQUEST_THREAD_EXIT` makes it leave at its next exit check; three idle launcher threads left the table and read state 7.
- **Dump a script:** copy the loaded program object out of memory read-only to a file and decode it offline. Only scripts the save has needed are loaded; load an unloaded one by marking it requested then polling the streamed-in check until it returns 1 (an unknown hash is answered "not in the script store"). Helpers unload within minutes: dump during the event.
- **Entry table inside a dump:** `table offset = qword at 0x100 - (qword at 0xE8 - 0x180)`; a script that takes one argument must be started with exactly one reference to a real object (no argument: start refused; null object: the script dereferences it at once and the game crashes).

## 7. Running a game function offline to see what memory it touches

For a function you want to understand without risking the game: run its **real code in an x86-64 emulator** with no game running. `offline`; one first test only (a ped component getter read the ped entity id field at `ped+0x9C`, 4 bytes), 2026-12.

1. Load the executable image from disk.
2. Give each pointer argument a **tripwire region**: a block whose 8-byte slots hold markers (region, offset). Log every read and write to it (offset, size). A marker used as an address becomes a pointer field with its own region.
3. Skip calls out of the function (log them, return a fresh region) so only this function runs; or follow them if needed.
4. For a native handler, pass a context `{args, ret, argc, retc}` as the first argument.
5. Read the log as a field map: which offsets the function reads, which it writes, which are pointers.

Limits: one path per run (the inputs pick it); globals hold their **on-disk** values, not live ones, so lookups into live pools or tables fail and the run stops; code that waits on game state takes fallback paths. A mode that fetches the pages the emulated code touches from a running game and caches them for offline reruns was written but only tested against a stand-in; treat it as unproven.

## 8. Not confirmed

- Live inspection of a script's locals, stack and frames, and sampling where a running thread's instruction pointer sits, were written (read-only) but no result was recorded.
- Thread states 3-6 and the kind nibble of a wait handle are from decompiled code; only 2 (live) and 7 (finished) were observed.
- The meaning of script-to-script method hashes is unknown; they are visible in recordings only.
- The pause-delta method shows what a thread calls, not what it waits for.
- Stage 1 rows not started in game (74 of the 99 with a hash) are a rule, not a test.
- The emulator method has one recorded test.

## 9. See also

- [zones-pathfind-scripts-1.0.2.1.md](./zones-pathfind-scripts-1.0.2.1.md) — scripts, zones and path-finding (static)
- [modding-guide.md](../modding-guide.md) — loading and writing mods
- [natives-verified-1.0.2.1.md](../natives-verified-1.0.2.1.md) — verified natives
