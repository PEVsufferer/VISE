#pragma once

#include <algorithm>
#include <cstdint>

namespace vise::xinput {

// How the XInput proxy combines its virtual pad with a real pad on slot 0
// (vise_xinput_set_virtual_pad_mode).
inline constexpr std::uint32_t virtual_pad_mode_fallback = 0u; // the real pad wins; the virtual pad fills an empty slot
inline constexpr std::uint32_t virtual_pad_mode_merge = 1u;    // both at once, combined by merge_pads

inline std::int16_t add_stick_axes(std::int16_t a, std::int16_t b) noexcept
{
    const std::int32_t sum = static_cast<std::int32_t>(a) + static_cast<std::int32_t>(b);
    return static_cast<std::int16_t>(std::clamp<std::int32_t>(sum, -32768, 32767));
}

// Combines two XINPUT_GAMEPAD-shaped values: buttons ORed, the stronger of
// each trigger, sticks added and clamped to the int16 range.
template <typename Pad>
Pad merge_pads(const Pad& real, const Pad& virtual_pad) noexcept
{
    Pad out = real;
    out.wButtons = static_cast<std::uint16_t>(real.wButtons | virtual_pad.wButtons);
    out.bLeftTrigger = std::max(real.bLeftTrigger, virtual_pad.bLeftTrigger);
    out.bRightTrigger = std::max(real.bRightTrigger, virtual_pad.bRightTrigger);
    out.sThumbLX = add_stick_axes(real.sThumbLX, virtual_pad.sThumbLX);
    out.sThumbLY = add_stick_axes(real.sThumbLY, virtual_pad.sThumbLY);
    out.sThumbRX = add_stick_axes(real.sThumbRX, virtual_pad.sThumbRX);
    out.sThumbRY = add_stick_axes(real.sThumbRY, virtual_pad.sThumbRY);
    return out;
}

} // namespace vise::xinput
