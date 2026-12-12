# GTA VI Xbox Series 1.0.2.1: script engine and starting missions from code (tested in game)

Build `1.0.2.1` (`game_scarlett_master.exe`, Xbox Series package), offline single player, 2026-12-08 to 2026-12-11. Everything here was run in the game or recorded from a real run and read afterwards; items that are only a reading of script bytecode are not included. Addresses written `image+X` are offsets from the module base. A script's hash is the `joaat` of its bare name (no `.zscript`); a mission id (the hash that names a mission in game tables) is **not** the script hash.

## 1. Starting a script from code

- **Natives.** `START_NEW_SCRIPT_WITH_NAME_HASH` (`0x5ACCC56D14E3983C`, RVA `0x03DDF420`) takes (script hash, argument object, entry hash). `_SET_PROGRAM_GUID_FOR_THREAD` (`0x2387008DF9672C78`, `0x03E912E0`) takes (thread id, lo, hi, id) and sets three qwords on the thread. `_SETUP_SCRIPT_THREAD_PAUSED` (`0x16D61BD21189FA24`, `0x03E921F0`) takes (thread id, paused). All three worked from code. Calling set-GUID and unpause in the same tick as the start is the working order.
- **Arguments.** An entry that takes one argument needs exactly one reference to an object. No argument: the start is refused and no thread appears. A null object: the thread starts and the game crashes when the script reads it. A hand-built object, or one from another heap, crashes inside the native dispatcher (type id resolved as -1); pass an object allocated the way the game allocates script objects, with the real launch descriptor (type hash `0xD1BA5181F20C7C5C`, found by hash in the always-loaded `native` module).
- **Captured arguments only replay in the session that made them:** they hold per-session type handles and object ids. An older blob crashed a worker thread on stale handles; a same-session blob started the mission cleanly.
- **Launch record layout.** Every captured record parses as one envelope: an argument packet holding an array of {type handle, wrapper} entries. Between two starts of one mission in one session only five bytes differ. The mission's script hash is not in the record; it travels in the start native's own arguments. A single generic 252-byte record worked for different missions; only the mission id inside the program GUID changes.
- **Program GUID.** In a normal start the launcher and the mission thread carry the same GUID; its third part is the mission id.
- **Mission flag.** `SET_MISSION_FLAG` is `0x37A6A63FE57FA549` at RVA `0x03E90DF0`. A decompile table that names RVA `0x03E90E40` `SET_MISSION_FLAG` is wrong: that handler is `_SET_PED_SWAP_ACTIVE`.
- **Stopping a thread.** `_REQUEST_THREAD_EXIT` sets thread+0x3A8 = 3 and thread+0x39D = 0; the thread leaves at its next `IS_THREAD_EXIT_REQUESTED`. Three idle launcher threads left the table and read state 7.
- **Messages between scripts.** `_CALL_SCRIPT_THREAD_METHOD` (`0x57CD9BE02CC675FC`, `0x029CC430`) takes (thread id, method hash, object). The object is serialised like launch data. Captured objects can be delivered into the main script after a start and were accepted. **Hazard:** sending them *before* the mission script exists crashed the game; 130 ms, 260 ms and 1200 ms after the start was stable.

## 2. Intro scenes

- `TAKE_OWNERSHIP_OF_ANIM_SCENE` returns 0 when the scene was created outside a script thread (the engine skips registering with the script handler when the current thread id is 0). Creating the scene from a real script thread and pinning it made the take-over return a valid handle.
- In a real start the mission flag is set and the intro scene started *before* the mission script starts; the cutscene itself moves the characters. Replaying that order played the full 23.8 s cutscene and warped the player correctly.
- `_REGISTER_ANIM_SCENE_BY_NAME` does not overwrite an existing entry: pre-registering a duplicate left the mission waiting on the unstarted duplicate. Reuse the existing scene.
- A scene streams only when the player is near it: from about 2.5 km nothing loaded after 8 s; from 75 m it loaded in 1.4-2.0 s.
- **Hazard:** `_TAG_GET_PED`, `_TAG_GET_PERSCHAR_PED`, `_TAG_GET_VEHICLE` fault (0xC0000005) when called outside a mission; the tag scope does not exist in free roam.

## 3. Mission start flows

- **Company Cars, direct start:** captured launch data, three captured messages, its intro scene made and started from code, and its GUID, from free roam near the contact. Cutscene 23.8 s, the player warped to the dealership, stage 1 and its objectives appeared, fully playable.
- **Contact option fired from code:** a contact's "start mission" option (Company Cars, verb `0xDCD2ACDB`) can be fired with no key input when the player is near the contact. The option object is created the first time the player focuses the contact in a play session; 2.3 km away it does not exist. Option objects are found by id in a handle pool at image+`0x98F84A0` (class `0xD5CBB7E8`; id = index<<8 | generation) in under 1 ms; a heap scan took about 30 s and missed the live one.
- **Lawyer Up** does not start from the mission script alone. A normal start runs three scripts: a helper (phone call) about 305 frames before the launcher, the launcher, then the mission about 608 frames after it. A mission-only start runs but nothing happens on screen (it waits for its intro scene). A launcher started from code set itself up in about 6 frames, then tested the player position against four trigger volumes every frame; once the player stood in one it played the intro and called the main script. The story main script, not the launcher, starts the mission, after the launcher calls the main script's method `0x8841BD6` once. Delivering the launcher's usual message pair changed nothing for 60 s: it follows the intro, it does not cause it. On a save that offers the mission, the game starts its own launcher as well.

## 4. Starting a mission at a stage, with no launcher

- Missions with an open-world intro (Slam Dunk, Credit Check, Lawyer Up) started with the generic record and no launcher wait at stage 0 forever: the stage-0 code takes over its intro scene and waits, and with no launcher the take-over returns nothing.
- **Stage jump:** one extra launch-data entry (a `shared`-module object holding a flag byte and a stage hash, entry type hash `0xE9CB98105C3E68A7`) makes the mission runner warp the player to that stage's start position and begin there, skipping stage 0 and the intro cutscene. Slam Dunk: warped to its stage, six objectives recorded, seen on screen. A different object type (`worldevents`) was accepted but did nothing: it is a message, not a launch-data entry.
- Gone Fishing has no launcher and warps the player itself, so it starts correctly from 9.4 km away with no stage given.
- Slam Dunk also started at stage 2 (ran, six objectives, cutscene).
- **Hazards:** skipping a mission started this way crashed the game (the skip goes to the story controller's active mission). Quitting with no mission running crashed once. Starting a second mission right after restarting the first crashed in the streaming teardown; wait about 30 s. Quitting the Prologue after starting it, or switching away from Gone Fishing during its cutscene, left the game in the Prologue state with no mission script; starting a known-good mission and then restarting or quitting it cleared it.
- **Mass load:** streaming all 693 scripts through `_LOAD_SCRIPT_MODULE_ASYNC`, eight per 4 s without releasing the handles, killed the game 37 s in. Loading one script at a time works.

## 5. Results of real starts

A stage-1 sweep (21 missions started once at their default stage and watched for 25 s) plus 8 missions with individual tests gave 29 recorded results of 146 story missions; the other 117 are untested. "Works" means a mission thread was running; objectives were not recorded for every row.

| Result | Count | Missions |
| :--- | :--- | :--- |
| Works from code | 17 | Company Cars (direct start), Gone Fishing, Slam Dunk, Credit Check, the Prologue, Lab Fees, Unwanted Attention, Hey Arnold!, Feng Shui, Buck Me, Day Release, Swamped, Don Gone, Recalibration, Tourist Trap, Home Sweet Home, Discharge Time |
| Starts but stuck | 1 | Lawyer Up (mission-only start) |
| Fails, no thread | 7 | Gear Up, Just a Scratch, Clean Up After Donnie, Down to Earth, What's in the Bag?, Car Service, Girls' Trip |
| Crashed the game | 4 | Pipework, Coming Home, Clear Skies, Just Moved In |

The Prologue's stage-0 start plays the intro cutscene, but the game died twice 3-8 s in and ran in full once under different graphics settings; treat it as unreliable. After two failed starts the game crashed shortly after the retry (Just a Scratch).

## 6. Reading the script store and threads live

- All scripts are entries in a hash map at image+`0x9DD7C48` ({u32 hash, u32 slot, u32 next}, 12 bytes; buckets at +`0x9DD7C58`, count at +`0x9DD7C60`); slot objects are in a pool at image+`0x9DD7BC8`. A slot's first qword is the program, or 0 while unloaded. Only scripts the save has needed are loaded. A script that is not loaded can be loaded without a launcher: mark it requested (image+`0x4FEFC40`) and poll the streamed-in check (image+`0x4DA2360`) until it returns 1.
- Threads are in a table at image+`0x9DF7858`. Per thread: program pointer +0x270, script hash +0x2B8, state byte +0x344 (live threads read 2, a finished slot 7), thread id +0x348, program GUID as three qwords at +0x410/+0x418/+0x420. The thread id in the table differs from what `GET_ID_OF_THIS_THREAD` returns inside the thread (29 against 41 in one test).
- Pause: `_SETUP_SCRIPT_THREAD_PAUSED(threadId, 1)` pauses a thread and `0` resumes it (verified on a launcher).
- Program header (from a live copy): hash at +0x10, entry count +0xC8, entry table pointer +0x100 (records {hash, pc, argCount}), code base +0xE8, code length +0xF8, dependency table +0x144/+0x148.

## 7. Recording native calls

A recording is a binary log: a 16-byte header, then 64 bytes per call (RVA, script key, frame, argument count, return count, thread id, five argument cells, zero past the argument count, then the first return cell). Cells are typed: an integer is `0x100000000 * tag + value`, so mask with `0xFFFFFFFF` before comparing hashes. Floats are raw bits; pointers differ between runs. Calls made from script threads carry the script and thread; about a third (14,000 of 42,000 in a 5 s recording) come from other contexts and carry only a pointer key. A start is heavy: 1.1 million calls (71 MB) for about a minute; cap every readout.

Method that worked: (1) arm one launch-data capture per script involved, plus a full recording, while nothing runs (a capture armed after the event records nothing); (2) make the event happen once and dump helper scripts during it (they unload within minutes); (3) read script starts first, then one script's calls with return values, then a window of frames around the event; (4) replay from code with the captured data, the messages, the scene and the GUID, with the player near the scene. To attribute calls without script names, pause one thread and record again: pausing the Lawyer Up launcher removed 55 of 443 distinct calls.
