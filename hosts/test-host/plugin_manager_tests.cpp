#include <vise.hpp>

#include "fixtures.hpp"
#include "../offline_plugin_manager.hpp"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace {

using vise::offline::Core;
using vise::offline::PluginLoadError;
using vise::offline::PluginManager;

struct FixtureLogs {
    unsigned hello_init = 0;
    unsigned hello_ticks = 0;
    unsigned c_ticks = 0;
    unsigned c_stops = 0;
    unsigned incompatible_abi_init = 0;
    unsigned incompatible_abi_ticks = 0;
    unsigned incompatible_abi_stops = 0;
};

void capture_log(void* ctx, vise_log_level_t, vise_str_view_t message) noexcept
{
    auto& logs = *static_cast<FixtureLogs*>(ctx);
    const auto text = message.data ? vise::view(message) : std::string_view{};
    if (text == "hello-asi loaded")
        ++logs.hello_init;
    if (text == "hello-asi tick")
        ++logs.hello_ticks;
    if (text == "C fixture tick")
        ++logs.c_ticks;
    if (text == "C fixture shutdown")
        ++logs.c_stops;
    if (text == "incompatible ABI fixture registered")
        ++logs.incompatible_abi_init;
    if (text == "incompatible ABI fixture tick")
        ++logs.incompatible_abi_ticks;
    if (text == "incompatible ABI fixture shutdown")
        ++logs.incompatible_abi_stops;
}

int fail(const char* reason)
{
    std::fprintf(stderr, "VISE plugin manager tests: %s\n", reason);
    return 1;
}

bool contains(std::string_view text, std::string_view needle) noexcept
{
    return text.find(needle) != std::string_view::npos;
}

class ScopedTempDir {
public:
    ScopedTempDir() = default;

    ~ScopedTempDir()
    {
        if (!path_.empty()) {
            std::error_code ec;
            std::filesystem::remove_all(path_, ec);
        }
    }

    ScopedTempDir(const ScopedTempDir&) = delete;
    ScopedTempDir& operator=(const ScopedTempDir&) = delete;

    bool create(std::string_view prefix)
    {
        std::error_code ec;
        const auto base = std::filesystem::temp_directory_path(ec);
        if (ec)
            return false;

        const auto stamp = static_cast<unsigned long long>(
            std::chrono::steady_clock::now().time_since_epoch().count());
        for (unsigned attempt = 0; attempt < 128; ++attempt) {
            const auto candidate = base / (std::string(prefix) + "-" +
                                           std::to_string(stamp) + "-" +
                                           std::to_string(attempt));
            if (std::filesystem::create_directory(candidate, ec) && !ec) {
                path_ = candidate;
                return true;
            }
            ec.clear();
        }
        return false;
    }

    const std::filesystem::path& path() const noexcept
    {
        return path_;
    }

private:
    std::filesystem::path path_;
};

bool copy_fixture(const char8_t* source, const std::filesystem::path& destination)
{
    std::error_code ec;
    return std::filesystem::copy_file(std::filesystem::path(source),
                                      destination,
                                      std::filesystem::copy_options::overwrite_existing,
                                      ec) && !ec;
}

bool module_resident(const std::filesystem::path& path)
{
#ifdef _WIN32
    return GetModuleHandleW(path.filename().c_str()) != nullptr;
#else
    void* handle = dlopen(path.c_str(), RTLD_NOW | RTLD_NOLOAD);
    if (!handle)
        return false;
    dlclose(handle);
    return true;
#endif
}

int test_directory_load_and_isolation()
{
    // Declare temp_dir before Core and PluginManager so DLL modules are unloaded
    // before Windows deletes the temporary directory on scope exit.
    ScopedTempDir temp_dir;
    if (!temp_dir.create("vise-plugin-manager-test"))
        return fail("could not create temporary test directory");

    if (!copy_fixture(hello_fixture, temp_dir.path() / "01-hello.asi") ||
        !copy_fixture(missing_export_fixture, temp_dir.path() / "02-missing.asi") ||
        !copy_fixture(incompatible_abi_fixture, temp_dir.path() / "03-bad-abi.asi") ||
        !copy_fixture(c_fixture, temp_dir.path() / "04-c-abi.asi")) {
        return fail("could not copy plugin fixtures into temporary directory");
    }

    {
        std::ofstream notes(temp_dir.path() / "notes.txt");
        if (!notes)
            return fail("could not create ignored notes.txt file");
        notes << "non-plugin file\n";
    }

    FixtureLogs logs;
    Core core(capture_log, &logs);
    PluginManager manager(core);

    const auto report = manager.load_directory(temp_dir.path());
    if (report.loaded != 2 || manager.loaded_count() != 2)
        return fail("expected exactly 2 valid plugins loaded");

    const std::vector<std::string> expected_names{"01-hello.asi", "04-c-abi.asi"};
    if (manager.loaded_names() != expected_names)
        return fail("loaded plugin names did not match deterministic order");

    const auto plain_path = temp_dir.path() / "02-missing.asi";
    const std::vector<std::string> expected_plain{"02-missing.asi"};
    if (report.plain != expected_plain || manager.plain_names() != expected_plain)
        return fail("module without vise_plugin_init was not kept as a plain ASI");

    if (!module_resident(plain_path))
        return fail("plain ASI was unloaded right after loading");

    if (report.failures.size() != 1)
        return fail("expected exactly 1 failed plugin diagnostic");

    const auto& abi_diag = report.failures[0];
    if (abi_diag.error != PluginLoadError::incompatible_abi ||
        abi_diag.start.failure != Core::StartFailure::abi_major_mismatch ||
        !contains(abi_diag.message, "03-bad-abi.asi") ||
        !contains(abi_diag.message, "2.0")) {
        std::fprintf(stderr, "unexpected failure[0]: %s\n", abi_diag.message.c_str());
        return fail("incompatible ABI diagnostic mismatch");
    }

    if (core.dispatch(0.375) != VISE_OK ||
        logs.hello_ticks != 1 ||
        logs.c_ticks != 1 ||
        logs.incompatible_abi_ticks != 0) {
        return fail("dispatch did not run both valid plugins with 0 ticks from bad plugin");
    }

    manager.unload_all();
    if (logs.c_stops != 1 || manager.loaded_count() != 0 || !manager.loaded_names().empty())
        return fail("unload_all did not stop and clear loaded plugins");

    if (!manager.plain_names().empty() || module_resident(plain_path))
        return fail("unload_all did not release the plain ASI");

    if (core.dispatch(0.375) != VISE_OK ||
        logs.hello_ticks != 1 ||
        logs.c_ticks != 1 ||
        logs.incompatible_abi_ticks != 0) {
        return fail("callbacks ran after unload_all");
    }

    return 0;
}

int test_non_regular_and_extension_filtering()
{
    ScopedTempDir temp_dir;
    if (!temp_dir.create("vise-plugin-manager-filter"))
        return fail("could not create filter temporary test directory");

    std::error_code ec;
    const auto nested_dir = temp_dir.path() / "nested";
    if (!std::filesystem::create_directory(nested_dir, ec) || ec)
        return fail("could not create nested subdirectory");

    if (!copy_fixture(hello_fixture, temp_dir.path() / "UPPER.ASI") ||
        !copy_fixture(c_fixture, nested_dir / "ignored-nested.asi")) {
        return fail("could not copy filter test fixtures");
    }

    FixtureLogs logs;
    Core core(capture_log, &logs);
    {
        PluginManager manager(core);

        const auto dir_diag = manager.load_plugin(temp_dir.path());
        if (dir_diag.error != PluginLoadError::module_load_failed || manager.loaded_count() != 0)
            return fail("load_plugin did not reject directory path cleanly");

        const auto missing_diag = manager.load_plugin(temp_dir.path() / "does-not-exist.asi");
        if (missing_diag.error != PluginLoadError::module_load_failed || manager.loaded_count() != 0)
            return fail("load_plugin did not reject non-existent path cleanly");

        const auto report = manager.load_directory(temp_dir.path());
        const std::vector<std::string> expected_names{"UPPER.ASI"};
        if (report.loaded != 1 ||
            !report.failures.empty() ||
            manager.loaded_count() != 1 ||
            manager.loaded_names() != expected_names) {
            return fail("load_directory did not apply non-recursive ASCII case-insensitive .asi filter");
        }

        if (core.dispatch(0.375) != VISE_OK || logs.hello_ticks != 1 || logs.c_ticks != 0)
            return fail("unexpected tick counts during filter test");
    }

    if (core.dispatch(0.375) != VISE_OK || logs.hello_ticks != 1 || logs.c_ticks != 0)
        return fail("destructor did not unload plugins cleanly");

    return 0;
}

class ScopedCurrentPath {
public:
    explicit ScopedCurrentPath(const std::filesystem::path& target)
    {
        std::error_code ec;
        previous_ = std::filesystem::current_path(ec);
        if (ec)
            return;
        std::filesystem::current_path(target, ec);
        if (!ec)
            active_ = true;
    }

    ~ScopedCurrentPath()
    {
        if (active_) {
            std::error_code ec;
            std::filesystem::current_path(previous_, ec);
        }
    }

    ScopedCurrentPath(const ScopedCurrentPath&) = delete;
    ScopedCurrentPath& operator=(const ScopedCurrentPath&) = delete;

    bool active() const noexcept { return active_; }

private:
    std::filesystem::path previous_;
    bool active_ = false;
};

int test_relative_path_loading()
{
    ScopedTempDir temp_dir;
    if (!temp_dir.create("vise-plugin-manager-rel"))
        return fail("could not create relative-path temporary test directory");

    if (!copy_fixture(hello_fixture, temp_dir.path() / "01-hello.asi") ||
        !copy_fixture(c_fixture, temp_dir.path() / "02-c-abi.asi")) {
        return fail("could not copy relative-path test fixtures");
    }

    ScopedCurrentPath cwd(temp_dir.path());
    if (!cwd.active())
        return fail("could not switch current working directory for relative-path test");

    {
        FixtureLogs logs;
        Core core(capture_log, &logs);
        PluginManager manager(core);

        const auto diag = manager.load_plugin(std::filesystem::path("01-hello.asi"));
        if (diag.error != PluginLoadError::none ||
            diag.status != VISE_OK ||
            manager.loaded_count() != 1 ||
            manager.loaded_names() != std::vector<std::string>{"01-hello.asi"}) {
            std::fprintf(stderr, "relative load_plugin failed: %s\n", diag.message.c_str());
            return fail("load_plugin did not load bare relative filename");
        }

        if (core.dispatch(0.375) != VISE_OK || logs.hello_ticks != 1)
            return fail("dispatch failed after relative load_plugin");
    }

    {
        FixtureLogs logs;
        Core core(capture_log, &logs);
        PluginManager manager(core);

        const auto report = manager.load_directory(std::filesystem::path("."));
        const std::vector<std::string> expected_names{"01-hello.asi", "02-c-abi.asi"};
        if (report.loaded != 2 ||
            !report.failures.empty() ||
            manager.loaded_count() != 2 ||
            manager.loaded_names() != expected_names) {
            return fail("load_directory('.') did not load relative directory plugins cleanly");
        }

        if (core.dispatch(0.375) != VISE_OK || logs.hello_ticks != 1 || logs.c_ticks != 1)
            return fail("dispatch failed after relative load_directory");
    }

    return 0;
}

} // namespace

int main()
{
    if (const int status = test_directory_load_and_isolation(); status != 0)
        return status;
    if (const int status = test_non_regular_and_extension_filtering(); status != 0)
        return status;
    if (const int status = test_relative_path_loading(); status != 0)
        return status;

    std::puts("VISE plugin manager tests: passed");
    return 0;
}
