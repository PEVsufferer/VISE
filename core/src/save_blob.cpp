#include <vise/save_blob.hpp>

#include <algorithm>
#include <mutex>
#include <optional>

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  ifdef _MSC_VER
#    include <intrin.h>
#    define VISE_SAVE_BLOB_CALLER() _ReturnAddress()
#  else
#    define VISE_SAVE_BLOB_CALLER() __builtin_return_address(0)
#  endif

#  include <array>
#  include <atomic>
#  include <cstdarg>
#  include <cstdio>
#  include <cstring>
#  include <unordered_map>
#endif

namespace vise::core {

namespace {

// The first load after the game starts reads the same save up to three times
// (the last one ~20 s on); the same blobs again this soon are the same load.
// Once a payload was set it is a new load: carrying data the player reloaded
// away into later saves is worse than a script seeing one load too many.
constexpr std::uint64_t same_load_ms = 60000u;

struct Entry {
    std::string data;
    bool present = false;
    bool known = false; // read at the current generation's load, or asked for before any
};

struct State {
    std::mutex mutex;
    std::map<std::string, Entry, std::less<>> entries;
    std::uint64_t generation = 0u;
    bool read_once = false;
    std::string last_read_container;
    std::uint64_t last_read_at = 0u;
    bool set_since_read = false;
    bool reading = false;
};

State& state()
{
    static State instance;
    return instance;
}

// The entry for `name`, made when there is room; null otherwise. Under the mutex.
Entry* entry_for(State& s, std::string_view name)
{
    const auto it = s.entries.find(name);
    if (it != s.entries.end())
        return &it->second;
    if (s.entries.size() >= save_blob_max_names)
        return nullptr;
    Entry& made = s.entries[std::string(name)];
    made.known = s.generation == 0u;
    return &made;
}

} // namespace

bool save_blob_name_ok(std::string_view name) noexcept
{
    if (name.empty() || name.size() > save_blob_max_name || name == "Save Game Data" ||
        name == "Save Game Header")
        return false;
    return std::all_of(name.begin(), name.end(),
                       [](char c) { return c >= 0x20 && c <= 0x7E; });
}

SaveBlobStatus save_blob_current(std::string_view name, std::uint64_t& generation,
                                 std::string& data, bool& present, bool& known)
{
    if (!save_blob_name_ok(name))
        return SaveBlobStatus::bad_name;
    State& s = state();
    std::lock_guard lock(s.mutex);
    Entry* const entry = entry_for(s, name);
    if (!entry)
        return SaveBlobStatus::too_many;
    generation = s.generation;
    data = entry->data;
    present = entry->present;
    known = entry->known;
    return SaveBlobStatus::ok;
}

SaveBlobStatus save_blob_set(std::string_view name, std::uint64_t generation, const void* data,
                             std::size_t size)
{
    if (!save_blob_name_ok(name))
        return SaveBlobStatus::bad_name;
    if (size > save_blob_max_bytes || (!data && size != 0u))
        return SaveBlobStatus::too_large;
    State& s = state();
    std::lock_guard lock(s.mutex);
    Entry* const entry = entry_for(s, name);
    if (!entry)
        return SaveBlobStatus::too_many;
    if (generation != s.generation || !entry->known || s.reading)
        return SaveBlobStatus::stale;
    entry->data.assign(static_cast<const char*>(data), size);
    entry->present = true;
    s.set_since_read = true;
    return SaveBlobStatus::ok;
}

namespace save_blob_state {

std::map<std::string, bool> names()
{
    State& s = state();
    std::lock_guard lock(s.mutex);
    std::map<std::string, bool> out;
    for (const auto& [name, entry] : s.entries)
        out.emplace(name, entry.known);
    return out;
}

void read_begins()
{
    State& s = state();
    std::lock_guard lock(s.mutex);
    s.reading = true;
}

bool loaded(const std::string& container, const SaveBlobRead& read, std::uint64_t now_ms)
{
    State& s = state();
    std::lock_guard lock(s.mutex);
    s.reading = false;
    bool same_load = s.read_once && !s.set_since_read && container == s.last_read_container &&
                     now_ms - s.last_read_at < same_load_ms;
    // Nothing was set since the last read, so a known entry still holds what
    // that read gave. Names not known then are left out of the comparison.
    for (auto it = read.begin(); same_load && it != read.end(); ++it) {
        const auto entry = s.entries.find(it->first);
        if (entry == s.entries.end() || !entry->second.known)
            continue;
        same_load = entry->second.present == it->second.has_value() &&
                    (!it->second || entry->second.data == *it->second);
    }
    s.read_once = true;
    s.last_read_container = container;
    s.last_read_at = now_ms;
    if (same_load)
        return false;
    ++s.generation;
    s.set_since_read = false;
    for (auto& [name, entry] : s.entries) {
        const auto it = read.find(name);
        entry.known = it != read.end();
        entry.present = entry.known && it->second.has_value();
        entry.data = entry.present ? *it->second : std::string{};
    }
    return true;
}

void to_write(std::map<std::string, std::string>& write, std::vector<std::string>& erase)
{
    State& s = state();
    std::lock_guard lock(s.mutex);
    for (const auto& [name, entry] : s.entries) {
        if (entry.present)
            write.emplace(name, entry.data);
        else if (entry.known)
            erase.push_back(name);
    }
}

void reset()
{
    State& s = state();
    std::lock_guard lock(s.mutex);
    s.entries.clear();
    s.generation = 0u;
    s.read_once = false;
    s.last_read_container.clear();
    s.last_read_at = 0u;
    s.set_since_read = false;
    s.reading = false;
}

} // namespace save_blob_state

#ifdef _WIN32

namespace {

using HR = long;

// The game save provider and the interface id the 1.0.2.1 title asks for.
constexpr GUID provider_id = {0x704c3f58u, 0xe629u, 0x4cc2u,
                              {0xb1, 0x97, 0x30, 0x51, 0x1b, 0x99, 0x6f, 0xe2}};
constexpr GUID interface_id = {0x1bfff3afu, 0xf14au, 0x40a3u,
                               {0x8e, 0x35, 0x9a, 0xda, 0x90, 0x65, 0x93, 0xf9}};

constexpr std::size_t slot_create_container = 0x80u / 8u;
constexpr std::size_t slot_close_container = 0x88u / 8u;
constexpr std::size_t slot_read_blobs = 0xA0u / 8u;
constexpr std::size_t slot_read_async = 0xA8u / 8u;
constexpr std::size_t slot_create_update = 0xB8u / 8u;
constexpr std::size_t slot_close_update = 0xC0u / 8u;
constexpr std::size_t slot_write_blob = 0xC8u / 8u;
constexpr std::size_t slot_delete_blob = 0xD0u / 8u;
constexpr std::size_t slot_submit_async = 0xE0u / 8u;

constexpr char data_blob[] = "Save Game Data";
constexpr HR blob_not_found = static_cast<HR>(0x80830008u); // E_GS_BLOB_NOT_FOUND
constexpr char story_prefix[] = "SARC";

using CreateContainerFn = HR(__stdcall*)(void*, void*, const char*, void**);
using CloseFn = void(__stdcall*)(void*, void*);
using ReadBlobsFn = HR(__stdcall*)(void*, void*, const char* const*, std::uint32_t*,
                                   std::size_t, std::uint8_t*);
using ReadAsyncFn = HR(__stdcall*)(void*, void*, const char* const*, std::uint32_t, void*);
using CreateUpdateFn = HR(__stdcall*)(void*, void*, const char*, void**);
using WriteBlobFn = HR(__stdcall*)(void*, void*, const char*, const std::uint8_t*,
                                   std::size_t);
using DeleteBlobFn = HR(__stdcall*)(void*, void*, const char*);
using SubmitAsyncFn = HR(__stdcall*)(void*, void*, void*);
using LoadLibraryExAFn = void*(__stdcall*)(const char*, void*, DWORD);
using GetProcAddressFn = void*(__stdcall*)(void*, const char*);
using QueryApiImplFn = HR(__stdcall*)(const GUID*, const GUID*, void**);

CreateContainerFn g_create_container = nullptr;
CloseFn g_close_container = nullptr;
ReadBlobsFn g_read_blobs = nullptr;
ReadAsyncFn g_read_async = nullptr;
CreateUpdateFn g_create_update = nullptr;
CloseFn g_close_update = nullptr;
WriteBlobFn g_write_blob = nullptr;
DeleteBlobFn g_delete_blob = nullptr;
SubmitAsyncFn g_submit_async = nullptr;

SaveBlobLog g_log = nullptr;
std::uint64_t g_image_base = 0u;
std::atomic<bool> g_installed{false};

std::mutex g_handles;
std::unordered_map<void*, std::string> g_containers;
std::unordered_map<void*, std::string> g_updates;

void logf(bool warn, const char* format, ...)
{
    if (!g_log)
        return;
    char line[256];
    va_list args;
    va_start(args, format);
    std::vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    g_log(warn, line);
}

bool is_story(const std::string& name)
{
    return name.rfind(story_prefix, 0) == 0;
}

std::string container_name(void* container)
{
    std::lock_guard lock(g_handles);
    const auto it = g_containers.find(container);
    return it == g_containers.end() ? std::string{} : it->second;
}

bool reads_data(const char* const* names, std::uint32_t count)
{
    if (!names || count == 0u)
        return true;
    for (std::uint32_t i = 0; i < count; ++i) {
        if (names[i] && std::strcmp(names[i], data_blob) == 0)
            return true;
    }
    return false;
}

// Reads the blob of every name asked for from the container the title just
// read a story save from (one read per name, as the title reads its own).
// Only "not found" means the save has none; a name whose read failed is left
// out, so its blob in the save is neither written nor deleted.
void on_story_read(void* self, void* container, const std::string& name, const char* how,
                   void* caller)
{
    save_blob_state::read_begins();
    save_blob_state::SaveBlobRead read;
    std::size_t found = 0u;
    std::vector<std::uint8_t> buffer(save_blob_max_bytes + 256u);
    for (const auto& [blob, known] : save_blob_state::names()) {
        (void)known;
        const char* names[] = {blob.c_str()};
        std::uint32_t count = 1u;
        const HR hr = g_read_blobs(self, container, names, &count, buffer.size(), buffer.data());
        if (hr == blob_not_found) {
            read.emplace(blob, std::nullopt);
            continue;
        }
        // The public API's blob entry: name, size (u32) at +8, data at +16.
        std::uint32_t size = 0u;
        const std::uint8_t* at = nullptr;
        if (hr >= 0 && count == 1u) {
            std::memcpy(&size, buffer.data() + 8u, sizeof(size));
            std::memcpy(&at, buffer.data() + 16u, sizeof(at));
        }
        if (!at || size > save_blob_max_bytes) {
            logf(true, "save blob: %s not read from %s (hr 0x%08lX, %u bytes), kept as it is",
                 blob.c_str(), name.c_str(), static_cast<unsigned long>(hr), size);
            continue;
        }
        read.emplace(blob, std::string(reinterpret_cast<const char*>(at), size));
        ++found;
    }
    const auto from = reinterpret_cast<std::uint64_t>(caller);
    const bool fresh = save_blob_state::loaded(name, read, GetTickCount64());
    logf(false, "save blob: %s read by the title (%s, caller +0x%llX): %zu of ours, %s", name.c_str(),
         how, static_cast<unsigned long long>(from >= g_image_base ? from - g_image_base : from),
         found, fresh ? "new generation" : "same load");
}

HR __stdcall create_container(void* self, void* provider, const char* name, void** out)
{
    const HR hr = g_create_container(self, provider, name, out);
    if (hr >= 0 && out && *out && name) {
        std::lock_guard lock(g_handles);
        g_containers[*out] = name;
    }
    return hr;
}

void __stdcall close_container(void* self, void* container)
{
    {
        std::lock_guard lock(g_handles);
        g_containers.erase(container);
    }
    g_close_container(self, container);
}

HR __stdcall read_blobs(void* self, void* container, const char* const* names,
                        std::uint32_t* count, std::size_t size, std::uint8_t* out)
{
    const std::uint32_t wanted = count ? *count : 0u;
    const HR hr = g_read_blobs(self, container, names, count, size, out);
    if (hr >= 0 && reads_data(names, wanted)) {
        const std::string name = container_name(container);
        if (is_story(name))
            on_story_read(self, container, name, "read_blobs", VISE_SAVE_BLOB_CALLER());
    }
    return hr;
}

HR __stdcall read_async(void* self, void* container, const char* const* names,
                        std::uint32_t count, void* block)
{
    const HR hr = g_read_async(self, container, names, count, block);
    if (hr >= 0 && reads_data(names, count)) {
        const std::string name = container_name(container);
        if (is_story(name))
            on_story_read(self, container, name, "read_async", VISE_SAVE_BLOB_CALLER());
    }
    return hr;
}

HR __stdcall create_update(void* self, void* container, const char* display, void** out)
{
    const HR hr = g_create_update(self, container, display, out);
    if (hr >= 0 && out && *out) {
        std::lock_guard lock(g_handles);
        const auto it = g_containers.find(container);
        if (it != g_containers.end())
            g_updates[*out] = it->second;
    }
    return hr;
}

void __stdcall close_update(void* self, void* update)
{
    {
        std::lock_guard lock(g_handles);
        g_updates.erase(update);
    }
    g_close_update(self, update);
}

HR __stdcall submit_async(void* self, void* update, void* block)
{
    std::string name;
    {
        std::lock_guard lock(g_handles);
        const auto it = g_updates.find(update);
        if (it != g_updates.end())
            name = it->second;
    }
    if (is_story(name)) {
        std::map<std::string, std::string> write;
        std::vector<std::string> erase;
        save_blob_state::to_write(write, erase);
        // A failed write or delete leaves that save's blob as it was; the
        // title's own save goes on regardless.
        for (const auto& [blob, data] : write) {
            const HR hr = g_write_blob(self, update, blob.c_str(),
                                       reinterpret_cast<const std::uint8_t*>(data.data()), data.size());
            logf(hr < 0, "save blob: %s into %s, %zu bytes (hr 0x%08lX)", blob.c_str(), name.c_str(),
                 data.size(), static_cast<unsigned long>(hr));
        }
        for (const auto& blob : erase) {
            const HR hr = g_delete_blob(self, update, blob.c_str());
            logf(hr < 0, "save blob: %s removed from %s (hr 0x%08lX)", blob.c_str(), name.c_str(),
                 static_cast<unsigned long>(hr));
        }
    }
    return g_submit_async(self, update, block);
}

// The table is the runtime's and stays for the process's life; the slots are
// never put back.
bool swap_slot(void** vtable, std::size_t slot, void* detour)
{
    DWORD old_protect = 0;
    if (!VirtualProtect(&vtable[slot], sizeof(void*), PAGE_READWRITE, &old_protect))
        return false;
    InterlockedExchangePointer(&vtable[slot], detour);
    DWORD ignored = 0;
    (void)VirtualProtect(&vtable[slot], sizeof(void*), old_protect, &ignored);
    return true;
}

bool plausible(const IMAGE_IMPORT_DESCRIPTOR& d, std::uint32_t image_size)
{
    return d.Name != 0u && d.Name < image_size && d.OriginalFirstThunk != 0u &&
           d.OriginalFirstThunk < image_size && d.FirstThunk != 0u && d.FirstThunk < image_size;
}

void* find_in_descriptor(const std::uint8_t* base, std::uint32_t image_size,
                         const IMAGE_IMPORT_DESCRIPTOR& desc, const char* function)
{
    const auto* names = reinterpret_cast<const IMAGE_THUNK_DATA64*>(base + desc.OriginalFirstThunk);
    const auto* bound = reinterpret_cast<const IMAGE_THUNK_DATA64*>(base + desc.FirstThunk);
    for (; names->u1.AddressOfData != 0u; ++names, ++bound) {
        if (IMAGE_SNAP_BY_ORDINAL64(names->u1.Ordinal) || names->u1.AddressOfData >= image_size)
            continue;
        const auto* by_name =
            reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
        if (std::strcmp(reinterpret_cast<const char*>(by_name->Name), function) == 0)
            return reinterpret_cast<void*>(static_cast<uintptr_t>(bound->u1.Function));
    }
    return nullptr;
}

// The bound address of an import by name, from the title's import table.
// larp maps the title with its import directory pointing at the table's
// empty terminator (it binds the slots itself), so an empty directory is
// read backwards from there.
void* find_import(std::uint64_t image_base, const char* function)
{
    const auto* base = reinterpret_cast<const std::uint8_t*>(static_cast<uintptr_t>(image_base));
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return nullptr;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return nullptr;
    const std::uint32_t image_size = nt->OptionalHeader.SizeOfImage;
    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (dir.VirtualAddress == 0u || dir.VirtualAddress >= image_size)
        return nullptr;
    const auto* first = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress);
    if (first->Name != 0u) {
        for (const auto* desc = first; plausible(*desc, image_size); ++desc) {
            if (void* found = find_in_descriptor(base, image_size, *desc, function))
                return found;
        }
        return nullptr;
    }
    constexpr std::uint32_t max_descriptors = 1024u;
    for (std::uint32_t i = 1u; i <= max_descriptors &&
                               i * sizeof(IMAGE_IMPORT_DESCRIPTOR) <= dir.VirtualAddress;
         ++i) {
        const auto& desc = first[-static_cast<std::ptrdiff_t>(i)];
        if (!plausible(desc, image_size))
            break;
        if (void* found = find_in_descriptor(base, image_size, desc, function))
            return found;
    }
    return nullptr;
}

} // namespace

const char* install_save_blob(std::uint64_t image_base, SaveBlobLog log) noexcept
{
    if (g_installed.load())
        return "already installed";
    g_log = log;
    g_image_base = image_base;
    const auto load = reinterpret_cast<LoadLibraryExAFn>(find_import(image_base, "LoadLibraryExA"));
    const auto proc = reinterpret_cast<GetProcAddressFn>(find_import(image_base, "GetProcAddress"));
    if (!load || !proc)
        return "LoadLibraryExA/GetProcAddress not in the title's imports";
    void* runtime = load("xgameruntime.dll", nullptr, 0u);
    if (!runtime)
        return "xgameruntime.dll did not load through the title's loader";
    const auto query = reinterpret_cast<QueryApiImplFn>(proc(runtime, "QueryApiImpl"));
    if (!query)
        return "QueryApiImpl not found";
    void* object = nullptr;
    if (query(&provider_id, &interface_id, &object) < 0 || !object)
        return "the runtime has no game save object for this interface id";
    void** vtable = *reinterpret_cast<void***>(object);
    if (!vtable || !vtable[slot_write_blob] || !vtable[slot_delete_blob])
        return "game save method table incomplete";
    g_write_blob = reinterpret_cast<WriteBlobFn>(vtable[slot_write_blob]);
    g_delete_blob = reinterpret_cast<DeleteBlobFn>(vtable[slot_delete_blob]);
    // Originals are set before each slot swaps, as the detours call them.
    g_create_container = reinterpret_cast<CreateContainerFn>(vtable[slot_create_container]);
    g_close_container = reinterpret_cast<CloseFn>(vtable[slot_close_container]);
    g_read_blobs = reinterpret_cast<ReadBlobsFn>(vtable[slot_read_blobs]);
    g_read_async = reinterpret_cast<ReadAsyncFn>(vtable[slot_read_async]);
    g_create_update = reinterpret_cast<CreateUpdateFn>(vtable[slot_create_update]);
    g_close_update = reinterpret_cast<CloseFn>(vtable[slot_close_update]);
    g_submit_async = reinterpret_cast<SubmitAsyncFn>(vtable[slot_submit_async]);

    const std::array<std::pair<std::size_t, void*>, 7> slots = {{
        {slot_create_container, reinterpret_cast<void*>(&create_container)},
        {slot_close_container, reinterpret_cast<void*>(&close_container)},
        {slot_create_update, reinterpret_cast<void*>(&create_update)},
        {slot_close_update, reinterpret_cast<void*>(&close_update)},
        {slot_read_blobs, reinterpret_cast<void*>(&read_blobs)},
        {slot_read_async, reinterpret_cast<void*>(&read_async)},
        {slot_submit_async, reinterpret_cast<void*>(&submit_async)},
    }};
    std::size_t swapped = 0;
    for (; swapped < slots.size(); ++swapped) {
        if (!swap_slot(vtable, slots[swapped].first, slots[swapped].second))
            break;
    }
    if (swapped != slots.size()) {
        const std::array<void*, 7> originals = {
            reinterpret_cast<void*>(g_create_container), reinterpret_cast<void*>(g_close_container),
            reinterpret_cast<void*>(g_create_update), reinterpret_cast<void*>(g_close_update),
            reinterpret_cast<void*>(g_read_blobs), reinterpret_cast<void*>(g_read_async),
            reinterpret_cast<void*>(g_submit_async)};
        for (std::size_t i = 0; i < swapped; ++i)
            (void)swap_slot(vtable, slots[i].first, originals[i]);
        return "a game save slot could not be swapped";
    }
    g_installed.store(true);
    return nullptr;
}

bool save_blob_installed() noexcept
{
    return g_installed.load();
}

#else

const char* install_save_blob(std::uint64_t, SaveBlobLog) noexcept
{
    return "the game save API is Windows only";
}

bool save_blob_installed() noexcept
{
    return false;
}

#endif

} // namespace vise::core
