#include "../pad_merge.hpp"

#include <cstdint>
#include <cstdio>

namespace {

struct Pad {
    std::uint16_t wButtons;
    std::uint8_t bLeftTrigger;
    std::uint8_t bRightTrigger;
    std::int16_t sThumbLX;
    std::int16_t sThumbLY;
    std::int16_t sThumbRX;
    std::int16_t sThumbRY;
};

int fail(const char* msg)
{
    std::fprintf(stderr, "vise_xinput_pad_merge_tests FAIL: %s\n", msg);
    return 1;
}

} // namespace

int main()
{
    using vise::xinput::merge_pads;

    // Buttons are ORed, the stronger trigger wins, sticks add.
    {
        const Pad real{0x1001u, 40u, 200u, 1000, -2000, 300, 0};
        const Pad virt{0x4001u, 90u, 10u, 500, 700, -300, 32000};
        const Pad out = merge_pads(real, virt);
        if (out.wButtons != 0x5001u)
            return fail("buttons must be ORed");
        if (out.bLeftTrigger != 90u || out.bRightTrigger != 200u)
            return fail("each trigger must be the stronger of the two");
        if (out.sThumbLX != 1500 || out.sThumbLY != -1300 || out.sThumbRX != 0 || out.sThumbRY != 32000)
            return fail("sticks must be added");
    }

    // Sticks clamp to the int16 range on both ends.
    {
        const Pad real{0u, 0u, 0u, 30000, -30000, 32767, -32768};
        const Pad virt{0u, 0u, 0u, 30000, -30000, 1, -1};
        const Pad out = merge_pads(real, virt);
        if (out.sThumbLX != 32767 || out.sThumbLY != -32768 || out.sThumbRX != 32767 || out.sThumbRY != -32768)
            return fail("stick sums must clamp to [-32768, 32767]");
    }

    // A neutral virtual pad leaves the real pad as it is.
    {
        const Pad real{0xF3FFu, 255u, 1u, -32768, 32767, -5, 5};
        const Pad virt{};
        const Pad out = merge_pads(real, virt);
        if (out.wButtons != real.wButtons || out.bLeftTrigger != real.bLeftTrigger ||
            out.bRightTrigger != real.bRightTrigger || out.sThumbLX != real.sThumbLX ||
            out.sThumbLY != real.sThumbLY || out.sThumbRX != real.sThumbRX || out.sThumbRY != real.sThumbRY) {
            return fail("a neutral virtual pad must not change the real pad");
        }
    }

    std::printf("vise_xinput_pad_merge_tests: all checks passed\n");
    return 0;
}
