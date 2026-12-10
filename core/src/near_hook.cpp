#include <vise/near_hook.hpp>

#include <algorithm>
#include <cstring>
#include <limits>
#include <string_view>

// VISE_NEAR_HOOK_WIN64 comes from near_hook.hpp.
#if VISE_NEAR_HOOK_WIN64
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <tlhelp32.h>
#endif

namespace vise::core {
namespace {

void set_error(std::string* out_error, std::string_view message)
{
    if (out_error != nullptr)
        out_error->assign(message);
}

#if VISE_NEAR_HOOK_WIN64

constexpr std::size_t block_size = 4096u;
constexpr std::size_t stub_offset = 0u;
constexpr std::size_t trampoline_offset = 32u;
// A little under 2 GB either way, so every byte of the block is in rel32 range.
constexpr std::uintptr_t near_range = 0x7FF00000u;

void write_abs_jmp64(uint8_t* dst, std::uintptr_t address) noexcept
{
    // FF 25 00 00 00 00 <u64> : jmp qword ptr [rip + 0]
    dst[0] = 0xFFu;
    dst[1] = 0x25u;
    dst[2] = 0x00u;
    dst[3] = 0x00u;
    dst[4] = 0x00u;
    dst[5] = 0x00u;
    const uint64_t addr64 = static_cast<uint64_t>(address);
    std::memcpy(dst + 6u, &addr64, sizeof(addr64));
}

std::uintptr_t align_down(std::uintptr_t v, std::uintptr_t a) noexcept
{
    return v - (v % a);
}

bool align_up_checked(std::uintptr_t v, std::uintptr_t a, std::uintptr_t& out) noexcept
{
    const std::uintptr_t rem = v % a;
    if (rem == 0u) {
        out = v;
        return true;
    }
    const std::uintptr_t add = a - rem;
    if (v > std::numeric_limits<std::uintptr_t>::max() - add)
        return false;
    out = v + add;
    return true;
}

void* try_alloc_at(std::uintptr_t addr) noexcept
{
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(reinterpret_cast<void*>(addr), &mbi, sizeof(mbi)) == 0)
        return nullptr;
    if (mbi.State != MEM_FREE || mbi.RegionSize < block_size)
        return nullptr;
    return VirtualAlloc(reinterpret_cast<void*>(addr), block_size, MEM_RESERVE | MEM_COMMIT,
                        PAGE_READWRITE);
}

// Allocates block_size bytes within near_range of `target`: first below it,
// nearest first, then above it.
void* alloc_near(std::uintptr_t target) noexcept
{
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    const std::uintptr_t gran = std::max<std::uintptr_t>(si.dwAllocationGranularity, 4096u);
    const auto app_min = reinterpret_cast<std::uintptr_t>(si.lpMinimumApplicationAddress);
    const auto app_max = reinterpret_cast<std::uintptr_t>(si.lpMaximumApplicationAddress);
    std::uintptr_t min_aligned = 0u;
    if (!align_up_checked(app_min, gran, min_aligned))
        return nullptr;
    const std::uintptr_t lo =
        std::max<std::uintptr_t>(target > near_range ? target - near_range : 0u, min_aligned);
    const std::uintptr_t max_near =
        target <= std::numeric_limits<std::uintptr_t>::max() - near_range
            ? target + near_range
            : std::numeric_limits<std::uintptr_t>::max();
    const std::uintptr_t hi = std::min<std::uintptr_t>(max_near, app_max);

    std::uintptr_t addr = align_down(target, gran);
    while (addr >= lo && addr - lo >= gran) {
        addr -= gran;
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(reinterpret_cast<void*>(addr), &mbi, sizeof(mbi)) == 0)
            break;
        if (mbi.State == MEM_FREE) {
            if (void* p = try_alloc_at(addr))
                return p;
        } else {
            // Skip the rest of this allocation in one step.
            const auto alloc_base = reinterpret_cast<std::uintptr_t>(mbi.AllocationBase);
            std::uintptr_t next_addr = 0u;
            if (alloc_base != 0u && alloc_base < addr &&
                align_up_checked(alloc_base, gran, next_addr) && next_addr <= addr)
                addr = next_addr;
        }
    }

    if (!align_up_checked(target, gran, addr))
        return nullptr;
    while (hi >= block_size && addr <= hi - block_size) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(reinterpret_cast<void*>(addr), &mbi, sizeof(mbi)) == 0)
            break;
        if (mbi.State == MEM_FREE) {
            if (void* p = try_alloc_at(addr))
                return p;
            if (addr > std::numeric_limits<std::uintptr_t>::max() - gran)
                break;
            addr += gran;
        } else {
            const auto base_addr = reinterpret_cast<std::uintptr_t>(mbi.BaseAddress);
            if (mbi.RegionSize > std::numeric_limits<std::uintptr_t>::max() - base_addr)
                break;
            const std::uintptr_t region_end = base_addr + mbi.RegionSize;
            std::uintptr_t next_region = 0u;
            if (!align_up_checked(region_end, gran, next_region))
                break;
            if (addr > std::numeric_limits<std::uintptr_t>::max() - gran)
                break;
            addr = std::max(next_region, addr + gran);
        }
    }
    return nullptr;
}

// Replaces the 8-byte aligned word at `word_addr` if it still holds `expected`.
bool swap_code_word(std::uintptr_t word_addr, uint64_t expected, uint64_t desired) noexcept
{
    DWORD old_prot = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(word_addr), 8u, PAGE_EXECUTE_READWRITE, &old_prot))
        return false;
    const auto prior = static_cast<uint64_t>(InterlockedCompareExchange64(
        reinterpret_cast<volatile LONG64*>(word_addr), static_cast<LONG64>(desired),
        static_cast<LONG64>(expected)));
    DWORD restore_prot = 0;
    (void)VirtualProtect(reinterpret_cast<void*>(word_addr), 8u, old_prot, &restore_prot);
    (void)FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(word_addr), 8u);
    return prior == expected;
}

// The aligned 8-byte word at `word_addr`, read in one access.
uint64_t read_code_word(std::uintptr_t word_addr) noexcept
{
    return *reinterpret_cast<const volatile uint64_t*>(word_addr);
}

// Every other thread of the process, suspended while this lives, as Detours
// does around a patch: a thread stopped inside the bytes about to change would
// resume in the middle of the new jump. Nothing is allocated and no lock is
// taken while threads are suspended (the handles live in a fixed array).
class OtherThreadsSuspended {
public:
    OtherThreadsSuspended() noexcept = default;
    ~OtherThreadsSuspended() noexcept { resume(); }
    OtherThreadsSuspended(const OtherThreadsSuspended&) = delete;
    OtherThreadsSuspended& operator=(const OtherThreadsSuspended&) = delete;

    // false: a thread could not be listed or suspended; none is left suspended.
    bool suspend() noexcept
    {
        const DWORD pid = GetCurrentProcessId();
        const DWORD self = GetCurrentThreadId();
        HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (snapshot == INVALID_HANDLE_VALUE)
            return false;
        bool listed = true;
        THREADENTRY32 entry{};
        entry.dwSize = sizeof(entry);
        if (!Thread32First(snapshot, &entry)) {
            listed = false;
        } else {
            do {
                if (entry.th32OwnerProcessID == pid && entry.th32ThreadID != self) {
                    if (count_ == threads_.size() || !suspend_one(pid, entry.th32ThreadID)) {
                        listed = false;
                        break;
                    }
                }
                entry.dwSize = sizeof(entry);
            } while (Thread32Next(snapshot, &entry));
            if (listed && GetLastError() != ERROR_NO_MORE_FILES)
                listed = false;
        }
        (void)CloseHandle(snapshot);
        if (!listed)
            resume();
        return listed;
    }

    // Whether a suspended thread's next instruction lies in (lo, hi): inside
    // the bytes about to change, past their first. GetThreadContext also waits
    // for the suspension to take effect. A thread whose place can't be read
    // counts as inside, unless it has exited.
    bool any_inside(std::uintptr_t lo, std::uintptr_t hi) const noexcept
    {
        for (std::size_t i = 0; i < count_; ++i) {
            CONTEXT context{};
            context.ContextFlags = CONTEXT_CONTROL;
            if (!GetThreadContext(threads_[i], &context)) {
                if (WaitForSingleObject(threads_[i], 0) == WAIT_OBJECT_0)
                    continue;
                return true;
            }
            const auto rip = static_cast<std::uintptr_t>(context.Rip);
            if (rip > lo && rip < hi)
                return true;
        }
        return false;
    }

    void resume() noexcept
    {
        for (std::size_t i = 0; i < count_; ++i) {
            (void)ResumeThread(threads_[i]);
            (void)CloseHandle(threads_[i]);
        }
        count_ = 0;
    }

private:
    // Suspends one of this process's threads and records it. True also when
    // the thread has exited since the snapshot; false when a live thread could
    // not be suspended, so the patch must not go in.
    bool suspend_one(DWORD pid, DWORD id) noexcept
    {
        HANDLE thread = OpenThread(SYNCHRONIZE | THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT |
                                       THREAD_QUERY_LIMITED_INFORMATION,
                                   FALSE, id);
        if (thread == nullptr)
            return GetLastError() == ERROR_INVALID_PARAMETER; // no thread has this id now
        const DWORD owner = GetProcessIdOfThread(thread);
        if (owner != pid) {
            // Another process's thread reusing the id means ours has exited;
            // 0 means the owner is unknown, so it can't be skipped safely.
            (void)CloseHandle(thread);
            return owner != 0u;
        }
        if (SuspendThread(thread) != static_cast<DWORD>(-1)) {
            threads_[count_++] = thread;
            return true;
        }
        const bool exited = WaitForSingleObject(thread, 0) == WAIT_OBJECT_0;
        (void)CloseHandle(thread);
        return exited;
    }

    std::array<HANDLE, 2048> threads_{};
    std::size_t count_ = 0;
};

// Install attempts while a thread stays inside the bytes to patch, 1 ms apart.
constexpr int patch_attempts = 50;

#endif // VISE_NEAR_HOOK_WIN64

} // namespace

NearHook::~NearHook() noexcept
{
    (void)uninstall();
}

bool NearHook::install(void* target,
                       void* detour,
                       void* context,
                       std::span<const uint8_t> expected_prologue,
                       std::size_t move_len,
                       std::string* out_error,
                       std::atomic<void*>* out_trampoline)
{
    if (out_error != nullptr)
        out_error->clear();

    if (installed_) {
        set_error(out_error, "near hook is already installed");
        return false;
    }
    if (target == nullptr) {
        set_error(out_error, "near hook target must not be null");
        return false;
    }
    if (detour == nullptr) {
        set_error(out_error, "near hook detour must not be null");
        return false;
    }
    if (target == detour) {
        set_error(out_error, "near hook target and detour must not be the same address");
        return false;
    }
    if (move_len < min_move_len || move_len > max_move_len) {
        set_error(out_error, "near hook move_len must be between 5 and 16 bytes");
        return false;
    }
    if (expected_prologue.size() < move_len || expected_prologue.size() > 64u) {
        set_error(out_error, "near hook expected_prologue must be move_len to 64 bytes");
        return false;
    }
    const auto target_addr = reinterpret_cast<std::uintptr_t>(target);
    const auto detour_addr = reinterpret_cast<std::uintptr_t>(detour);
    if (target_addr > std::numeric_limits<std::uintptr_t>::max() - expected_prologue.size()) {
        set_error(out_error, "near hook target range overflows address space");
        return false;
    }
    if (detour_addr > target_addr && detour_addr < target_addr + patch_len) {
        set_error(out_error, "near hook detour must not overlap target patch range");
        return false;
    }
    const std::uintptr_t word_addr = target_addr & ~static_cast<std::uintptr_t>(7u);
    const std::size_t word_offset = target_addr - word_addr;
    if (word_offset + patch_len > 8u) {
        set_error(out_error, "near hook target's first 5 bytes must lie within one aligned 8-byte word");
        return false;
    }

#if VISE_NEAR_HOOK_WIN64

    // One snapshot: the patched word, read in one access, then the expected
    // bytes. The trampoline and the compare-exchange both come from it, so a
    // change made after it can't slip into either.
    const auto* target_bytes = static_cast<const uint8_t*>(target);
    const uint64_t original_word = read_code_word(word_addr);
    std::array<uint8_t, 64> snapshot{};
    std::memcpy(snapshot.data(), target_bytes, expected_prologue.size());
    uint8_t word_bytes[8];
    std::memcpy(word_bytes, &original_word, sizeof(word_bytes));
    if (std::memcmp(word_bytes + word_offset, snapshot.data(),
                    std::min<std::size_t>(8u - word_offset, expected_prologue.size())) != 0) {
        set_error(out_error, "near hook target changed while it was being read");
        return false;
    }
    if (std::memcmp(snapshot.data(), expected_prologue.data(), expected_prologue.size()) != 0) {
        set_error(out_error, "near hook target prologue does not match expected bytes");
        return false;
    }

    void* block = alloc_near(target_addr);
    if (block == nullptr) {
        set_error(out_error, "no free memory within 2 GB of the near hook target");
        return false;
    }
    auto* block_bytes = static_cast<uint8_t*>(block);
    const auto stub_addr = reinterpret_cast<std::uintptr_t>(block_bytes + stub_offset);
    const std::uintptr_t patch_end = target_addr + patch_len;
    int32_t disp32 = 0;
    if (stub_addr >= patch_end) {
        const std::uintptr_t delta = stub_addr - patch_end;
        if (delta > static_cast<std::uintptr_t>(std::numeric_limits<int32_t>::max())) {
            (void)VirtualFree(block, 0, MEM_RELEASE);
            set_error(out_error, "near hook stub is out of rel32 range");
            return false;
        }
        disp32 = static_cast<int32_t>(delta);
    } else {
        const std::uintptr_t delta = patch_end - stub_addr;
        constexpr std::uintptr_t max_neg =
            static_cast<std::uintptr_t>(std::numeric_limits<int32_t>::max()) + 1u;
        if (delta > max_neg) {
            (void)VirtualFree(block, 0, MEM_RELEASE);
            set_error(out_error, "near hook stub is out of rel32 range");
            return false;
        }
        disp32 = (delta == max_neg) ? std::numeric_limits<int32_t>::min()
                                    : -static_cast<int32_t>(delta);
    }

    // Stub: mov rdx, context ; jmp [rip+0] -> detour
    uint8_t* stub = block_bytes + stub_offset;
    stub[0] = 0x48u;
    stub[1] = 0xBAu;
    const uint64_t ctx64 = static_cast<uint64_t>(reinterpret_cast<std::uintptr_t>(context));
    std::memcpy(stub + 2u, &ctx64, sizeof(ctx64));
    write_abs_jmp64(stub + 10u, reinterpret_cast<std::uintptr_t>(detour));

    // Trampoline: the moved instructions, then jmp [rip+0] -> target + move_len
    uint8_t* tramp = block_bytes + trampoline_offset;
    std::memcpy(tramp, snapshot.data(), move_len);
    write_abs_jmp64(tramp + move_len, target_addr + move_len);

    DWORD block_old_prot = 0;
    if (!VirtualProtect(block, block_size, PAGE_EXECUTE_READ, &block_old_prot)) {
        (void)VirtualFree(block, 0, MEM_RELEASE);
        set_error(out_error, "VirtualProtect failed for near hook stub");
        return false;
    }
    (void)FlushInstructionCache(GetCurrentProcess(), block, block_size);

    word_bytes[word_offset] = 0xE9u; // jmp rel32
    std::memcpy(word_bytes + word_offset + 1u, &disp32, sizeof(disp32));
    uint64_t patched_word = 0;
    std::memcpy(&patched_word, word_bytes, sizeof(patched_word));

    // Patch with every other thread suspended and none stopped inside the 5
    // bytes; the expected bytes are checked again there, so another writer
    // (suspended with the rest) can't have changed them since the snapshot.
    std::string_view failure = "a thread stayed inside the near hook target's first 5 bytes";
    bool patched = false;
    for (int attempt = 0; attempt < patch_attempts && !patched; ++attempt) {
        OtherThreadsSuspended others;
        if (!others.suspend()) {
            failure = "the process's threads could not be suspended for the patch";
            break;
        }
        if (others.any_inside(target_addr, target_addr + patch_len)) {
            others.resume();
            Sleep(1);
            continue;
        }
        if (std::memcmp(target_bytes, snapshot.data(), expected_prologue.size()) != 0) {
            failure = "near hook target changed while it was being patched";
            break;
        }
        void* const previous_trampoline =
            out_trampoline != nullptr ? out_trampoline->load(std::memory_order_acquire) : nullptr;
        if (out_trampoline != nullptr)
            out_trampoline->store(tramp, std::memory_order_release);
        if (!swap_code_word(word_addr, original_word, patched_word)) {
            if (out_trampoline != nullptr)
                out_trampoline->store(previous_trampoline, std::memory_order_release);
            failure = "near hook target changed while it was being patched";
            break;
        }
        patched = true;
    }
    if (!patched) {
        (void)VirtualFree(block, 0, MEM_RELEASE);
        set_error(out_error, failure);
        return false;
    }

    target_ = target;
    block_ = block;
    trampoline_ = tramp;
    original_word_ = original_word;
    patched_word_ = patched_word;
    installed_ = true;
    return true;
#else
    (void)context;
    (void)out_trampoline;
    set_error(out_error, "near hook is only supported on Windows x64");
    return false;
#endif
}

bool NearHook::uninstall() noexcept
{
    if (!installed_ || target_ == nullptr)
        return false;

#if VISE_NEAR_HOOK_WIN64
    // Restores only this hook's 5 bytes, as long as they still hold its jump,
    // and keeps what another writer put in the rest of the word.
    const auto target_addr = reinterpret_cast<std::uintptr_t>(target_);
    const std::uintptr_t word_addr = target_addr & ~static_cast<std::uintptr_t>(7u);
    const std::size_t word_offset = target_addr - word_addr;
    uint8_t ours[8];
    uint8_t original[8];
    std::memcpy(ours, &patched_word_, sizeof(ours));
    std::memcpy(original, &original_word_, sizeof(original));
    bool restored = false;
    for (int attempt = 0; attempt < 8 && !restored; ++attempt) {
        const uint64_t current = read_code_word(word_addr);
        uint8_t bytes[8];
        std::memcpy(bytes, &current, sizeof(bytes));
        if (std::memcmp(bytes + word_offset, ours + word_offset, patch_len) != 0)
            return false; // no longer this hook's jump
        std::memcpy(bytes + word_offset, original + word_offset, patch_len);
        uint64_t desired = 0;
        std::memcpy(&desired, bytes, sizeof(desired));
        restored = swap_code_word(word_addr, current, desired);
    }
    if (!restored)
        return false;

    // block_ stays allocated on purpose: see the class comment.
    target_ = nullptr;
    block_ = nullptr;
    trampoline_ = nullptr;
    original_word_ = 0;
    patched_word_ = 0;
    installed_ = false;
    return true;
#else
    return false;
#endif
}

void* NearHook::trampoline() const noexcept
{
    return trampoline_;
}

bool NearHook::installed() const noexcept
{
    return installed_;
}

} // namespace vise::core
