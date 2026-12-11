#pragma once

// Blobs of the scripts' own in the title's story saves, one per name.
//
// A story save is an XGameSave container `SARC<nnnn>` whose blobs the title
// reads by name ("Save Game Data", "Save Game Header"); it ignores and keeps
// any other blob. The title reaches the game save API through the runtime:
// LoadLibraryExA("xgameruntime.dll") and GetProcAddress("QueryApiImpl") from
// its import table, then one object per (provider, interface id) whose method
// table follows the public API. VISE takes the object the same way and wraps
// seven of its slots (Windows only): when the title reads a story save's data
// VISE reads the blob of every name scripts asked for from the same container
// and starts a new generation; on each update of a story save it writes each
// name's payload, or deletes its blob when it holds none.
//
// A script reads the current generation and its name's payload, and may
// replace the payload only for the generation it has seen, so a load that
// happened meanwhile is never overwritten by older data. A name first asked
// for after a load was not read from that save: it can be set, and its blob
// is written or deleted, only from the next load on.

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace vise::core {

using SaveBlobLog = void (*)(bool warn, const char* line);

inline constexpr std::size_t save_blob_max_bytes = 4096u;
inline constexpr std::size_t save_blob_max_names = 16u;
inline constexpr std::size_t save_blob_max_name = 64u;

// Finds the runtime through the title's imports and wraps the slots. Returns
// nullptr on success, else why not (nothing installed). Windows only.
const char* install_save_blob(std::uint64_t image_base, SaveBlobLog log) noexcept;

bool save_blob_installed() noexcept;

// 1..64 printable ASCII characters, not one of the title's own blob names.
bool save_blob_name_ok(std::string_view name) noexcept;

enum class SaveBlobStatus {
    ok,
    bad_name,  // see save_blob_name_ok
    too_many,  // save_blob_max_names names asked for already
    too_large, // more than save_blob_max_bytes
    stale,     // not the current generation, or the name was not read in it
};

// Generation 0 until the first story save is read. `present` is false when
// the loaded save had no blob of that name (and nothing was set since).
// Asks for the name from now on.
SaveBlobStatus save_blob_current(std::string_view name, std::uint64_t& generation,
                                 std::string& data, bool& present);

SaveBlobStatus save_blob_set(std::string_view name, std::uint64_t generation, const void* data,
                             std::size_t size);

// The state the Windows detours drive, open for the test host.
namespace save_blob_state {

// The names asked for, each with whether it is known for the current
// generation (read at its load, or asked for before any load).
std::map<std::string, bool> names();

// A story save's blobs were read: `found` holds those of the names asked
// for that it has. False when it is the same load again or the title reading
// back what VISE just wrote (no new generation).
bool loaded(const std::string& container, const std::map<std::string, std::string>& found,
            std::uint64_t now_ms);

// What to write into a story save now: a payload per name to write, and the
// names whose blob to delete. Marks the written payloads as VISE's own.
void to_write(std::map<std::string, std::string>& write, std::vector<std::string>& erase,
              std::uint64_t now_ms);

void reset();

} // namespace save_blob_state

} // namespace vise::core
