// OverlayD3D11 worker lifecycle. The test process has no game window, so the
// worker waits for one without creating a window or a D3D11 device; that is
// enough to check what runs when the worker ends.

#include "../src/menu_ui.hpp"
#include "../src/overlay_d3d11.hpp"

#include <atomic>
#include <cstdio>

namespace {

int g_failures = 0;

#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::fprintf(stderr, "FAIL (line %d): %s\n", __LINE__, #cond); \
            ++g_failures;                                                 \
        }                                                                 \
    } while (0)

void test_worker_exit_callback_runs_once_per_worker() {
    vise_menu::MenuUi ui;
    vise_menu::OverlayD3D11 overlay;
    std::atomic<int> exits{0};
    auto hud = []() { return vise_menu::HudState{}; };
    auto on_exit = [&exits]() { exits.fetch_add(1, std::memory_order_acq_rel); };

    // A stop straight after start may reach the worker before its loop does;
    // the exit callback still runs.
    CHECK(overlay.start(&ui, hud, {}, on_exit));
    overlay.stop();
    CHECK(!overlay.is_running());
    CHECK(exits.load() == 1);

    // A second worker runs it again, once.
    CHECK(overlay.start(&ui, hud, {}, on_exit));
    overlay.stop();
    CHECK(exits.load() == 2);

    // stop() on a stopped overlay runs nothing more.
    overlay.stop();
    CHECK(exits.load() == 2);
}

void test_no_exit_callback_is_fine() {
    vise_menu::MenuUi ui;
    vise_menu::OverlayD3D11 overlay;
    CHECK(overlay.start(&ui, []() { return vise_menu::HudState{}; }));
    overlay.stop();
    CHECK(!overlay.is_running());
}

} // namespace

int main() {
    test_worker_exit_callback_runs_once_per_worker();
    test_no_exit_callback_is_fine();
    if (g_failures > 0) {
        std::fprintf(stderr, "vise_menu_overlay_tests FAILED (%d failure(s))\n", g_failures);
        return 1;
    }
    std::puts("vise_menu_overlay_tests PASS");
    return 0;
}
