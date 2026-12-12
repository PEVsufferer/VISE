#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <vise/offline_core.hpp>
#include <vise.hpp>

#include <cstdio>
#include <string_view>

namespace {

struct SmokeLogState {
    int saw_init = 0;
    int saw_unload = 0;
};

void smoke_log(void* ctx, vise_log_level_t /*level*/, vise_str_view_t message) noexcept {
    auto* st = static_cast<SmokeLogState*>(ctx);
    const std::string_view text = message.data ? vise::view(message) : std::string_view{};
    if (text.find("[vise-mnk] xinput1_4 virtual pad bridge not present") != std::string_view::npos ||
        text.find("[vise-mnk] active:") != std::string_view::npos ||
        text.find("[vise-mnk] standby:") != std::string_view::npos) {
        ++st->saw_init;
    }
    if (text.find("[vise-mnk] unloaded cleanly") != std::string_view::npos) {
        ++st->saw_unload;
    }
    if (!text.empty()) {
        std::fwrite(text.data(), 1, text.size(), stdout);
        std::fputc('\n', stdout);
    }
}

int fail(const char* reason) {
    std::fprintf(stderr, "vise_mnk_offline_smoke FAIL: %s\n", reason);
    return 1;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2 || argv[1] == nullptr || argv[1][0] == '\0') {
        return fail("missing path to vise-mnk.asi");
    }

    HMODULE mod = LoadLibraryA(argv[1]);
    if (mod == nullptr) {
        return fail("LoadLibraryA failed for vise-mnk.asi");
    }

    auto entry = reinterpret_cast<vise_plugin_entry_fn>(
        GetProcAddress(mod, "vise_plugin_init"));
    auto shutdown = reinterpret_cast<vise_plugin_shutdown_fn>(
        GetProcAddress(mod, "vise_plugin_shutdown"));
    if (entry == nullptr || shutdown == nullptr) {
        FreeLibrary(mod);
        return fail("missing vise_plugin_init or vise_plugin_shutdown export");
    }

    SmokeLogState logs{};
    {
        vise::offline::Core core(&smoke_log, &logs, false);
        vise::offline::Core::Plugin session(core);

        if (session.start(entry, shutdown) != VISE_OK) {
            FreeLibrary(mod);
            return fail("plugin start returned non-OK status");
        }
        if (session.info() == nullptr || vise::view(session.info()->name) != "vise-mnk") {
            session.stop();
            FreeLibrary(mod);
            return fail("unexpected plugin metadata name");
        }

        for (int i = 0; i < 65; ++i) {
            if (core.dispatch(1.0 / 60.0) != VISE_OK) {
                session.stop();
                FreeLibrary(mod);
                return fail("core.dispatch failed during offline tick");
            }
            if (session.faulted()) {
                session.stop();
                FreeLibrary(mod);
                return fail("plugin faulted during offline tick");
            }
        }

        session.stop();
    }

    FreeLibrary(mod);

    if (logs.saw_init != 1) {
        return fail("expected initial startup log");
    }
    if (logs.saw_unload != 1) {
        return fail("expected clean shutdown log");
    }

    std::puts("vise_mnk_offline_smoke PASS");
    return 0;
}
