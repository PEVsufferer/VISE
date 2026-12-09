#include <vise/game_watchdog.hpp>

#include <vise/fault_guard.hpp>

namespace vise::core {

namespace {

void set_quit_bit_thunk(void* user)
{
    // The game only ever reads this byte or sets the same bit, so a plain
    // read-modify-write loses nothing; volatile keeps the write.
    auto* flag = static_cast<volatile std::uint8_t*>(user);
    *flag = static_cast<std::uint8_t>(*flag | 1u);
}

} // namespace

bool stop_game_watchdog(std::uint8_t* flag) noexcept
{
    if (flag == nullptr)
        return false;
    return !invoke_guarded(set_quit_bit_thunk, flag).faulted;
}

} // namespace vise::core
