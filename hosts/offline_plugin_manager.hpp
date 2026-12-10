#pragma once

#include <vise/offline_core.hpp>

#include "offline_plugin.hpp"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace vise::offline {

namespace detail {

inline bool has_asi_extension(const std::filesystem::path& path)
{
    const auto ext = path.extension().u8string();
    if (ext.size() != 4)
        return false;

    const auto to_ascii_lower = [](char8_t ch) noexcept -> char8_t {
        if (ch >= u8'A' && ch <= u8'Z')
            return static_cast<char8_t>(ch - u8'A' + u8'a');
        return ch;
    };

    return ext[0] == u8'.' &&
           to_ascii_lower(ext[1]) == u8'a' &&
           to_ascii_lower(ext[2]) == u8's' &&
           to_ascii_lower(ext[3]) == u8'i';
}

inline PluginLoadDiagnostic make_not_regular_file_error(const std::filesystem::path& path,
                                                        const std::error_code& ec,
                                                        bool is_symlink = false)
{
    PluginLoadDiagnostic result{};
    result.error = PluginLoadError::module_load_failed;
    result.status = VISE_ERR_UNAVAILABLE;
    result.plugin_name = plugin_display_name(path);
    if (ec) {
        result.message = "failed to load plugin module '" + result.plugin_name +
                         "': " + ec.message();
    } else if (is_symlink) {
        result.message = "failed to load plugin module '" + result.plugin_name +
                         "': symbolic links are not allowed";
    } else {
        result.message = "failed to load plugin module '" + result.plugin_name +
                         "': path is not a regular file";
    }
    return result;
}

inline PluginLoadDiagnostic make_already_loaded_error(const std::filesystem::path& path)
{
    PluginLoadDiagnostic result{};
    result.error = PluginLoadError::init_failed;
    result.status = VISE_ERR_ALREADY_REGISTERED;
    result.plugin_name = plugin_display_name(path);
    result.message = "plugin '" + result.plugin_name + "' is already loaded";
    return result;
}

} // namespace detail

class PluginManager {
public:
    struct DirectoryLoadReport {
        std::size_t loaded = 0;
        std::vector<PluginLoadDiagnostic> failures;
        std::vector<std::string> plain;
    };

    explicit PluginManager(Core& core) noexcept
        : core_(core)
    {
    }

    ~PluginManager()
    {
        unload_all();
    }

    PluginManager(const PluginManager&) = delete;
    PluginManager& operator=(const PluginManager&) = delete;
    PluginManager(PluginManager&&) = delete;
    PluginManager& operator=(PluginManager&&) = delete;

    PluginLoadDiagnostic load_plugin(const std::filesystem::path& path)
    {
        std::error_code ec;
        const auto sym_status = std::filesystem::symlink_status(path, ec);
        if (ec)
            return detail::make_not_regular_file_error(path, ec);
        if (std::filesystem::is_symlink(sym_status))
            return detail::make_not_regular_file_error(path, {}, /*is_symlink=*/true);
        if (!std::filesystem::is_regular_file(sym_status))
            return detail::make_not_regular_file_error(path, {});

        std::error_code canon_ec;
        const auto canonical_path = std::filesystem::weakly_canonical(path, canon_ec);
        const auto& normalized = canon_ec ? path : canonical_path;
        for (const auto& existing : plugins_) {
            std::error_code eq_ec;
            const bool same = (!existing.canonical_path.empty() && existing.canonical_path == normalized) ||
                              (std::filesystem::equivalent(existing.path, path, eq_ec) && !eq_ec);
            if (same)
                return detail::make_already_loaded_error(path);
        }

        auto module = std::make_unique<OfflineModule>(path);
        auto session = std::make_unique<Core::Plugin>(core_);

        auto diagnostic = start_offline_plugin(*module, *session);
        if (diagnostic.error == PluginLoadError::missing_required_export &&
            diagnostic.missing_export == "vise_plugin_init") {
            return keep_plain(std::move(module));
        }
        if (diagnostic.error != PluginLoadError::none || diagnostic.status != VISE_OK) {
            session->stop();
            session.reset();
            module.reset();
            return diagnostic;
        }

        LoadedPlugin loaded{};
        loaded.path = path;
        loaded.canonical_path = normalized;
        loaded.display_name = diagnostic.plugin_name.empty()
                                  ? plugin_display_name(path)
                                  : diagnostic.plugin_name;
        loaded.module = std::move(module);
        loaded.session = std::move(session);
        plugins_.push_back(std::move(loaded));
        return diagnostic;
    }

    DirectoryLoadReport load_directory(const std::filesystem::path& directory)
    {
        DirectoryLoadReport report{};

        std::error_code ec;
        std::filesystem::directory_iterator it(directory, ec);
        if (ec)
            return report;

        struct Candidate {
            std::u8string sort_key;
            std::filesystem::path path;
        };

        std::vector<Candidate> candidates;
        const std::filesystem::directory_iterator end;
        while (it != end) {
            const auto& entry = *it;
            std::error_code entry_ec;
            const auto sym_status = entry.symlink_status(entry_ec);
            const bool regular = !entry_ec &&
                                 !std::filesystem::is_symlink(sym_status) &&
                                 std::filesystem::is_regular_file(sym_status);
            if (regular && detail::has_asi_extension(entry.path())) {
                candidates.push_back(Candidate{
                    entry.path().filename().u8string(),
                    entry.path(),
                });
            }
            it.increment(ec);
            if (ec)
                break;
        }

        std::sort(candidates.begin(), candidates.end(),
                  [](const Candidate& lhs, const Candidate& rhs) {
                      if (lhs.sort_key != rhs.sort_key)
                          return lhs.sort_key < rhs.sort_key;
                      return lhs.path.u8string() < rhs.path.u8string();
                  });

        for (const auto& candidate : candidates) {
            auto diagnostic = load_plugin(candidate.path);
            if (diagnostic.plain) {
                report.plain.push_back(std::move(diagnostic.plugin_name));
            } else if (diagnostic.error == PluginLoadError::none && diagnostic.status == VISE_OK) {
                ++report.loaded;
            } else {
                report.failures.push_back(std::move(diagnostic));
            }
        }

        return report;
    }

    void unload_all() noexcept
    {
        for (auto it = plugins_.rbegin(); it != plugins_.rend(); ++it) {
            if (it->session) {
                it->session->stop();
                it->session.reset();
            }
        }
        for (auto it = plugins_.rbegin(); it != plugins_.rend(); ++it) {
            it->module.reset();
        }
        plugins_.clear();
        while (!plain_.empty())
            plain_.pop_back();
    }

    std::size_t loaded_count() const noexcept
    {
        return plugins_.size();
    }

    std::vector<std::string> plain_names() const
    {
        std::vector<std::string> names;
        names.reserve(plain_.size());
        for (const auto& module : plain_)
            names.push_back(plugin_display_name(module->path()));
        return names;
    }

    std::vector<std::string> loaded_names() const
    {
        std::vector<std::string> names;
        names.reserve(plugins_.size());
        for (const auto& plugin : plugins_)
            names.push_back(plugin.display_name);
        return names;
    }

    template <typename Function>
    Function find_loaded_symbol(const char* name) const noexcept
    {
        if (!name || name[0] == '\0')
            return nullptr;
        for (const auto& entry : plugins_) {
            if (!entry.module)
                continue;
            if (auto sym = entry.module->symbol<Function>(name))
                return sym;
        }
        return nullptr;
    }

private:
    struct LoadedPlugin {
        std::filesystem::path path;
        std::filesystem::path canonical_path;
        std::string display_name;
        std::unique_ptr<OfflineModule> module;
        std::unique_ptr<Core::Plugin> session;
    };

    PluginLoadDiagnostic keep_plain(std::unique_ptr<OfflineModule> module)
    {
        PluginLoadDiagnostic result{};
        result.plain = true;
        result.plugin_name = plugin_display_name(module->path());
        result.message = "loaded plain ASI '" + result.plugin_name +
                         "' (no vise_plugin_init, so VISE keeps it loaded but does not call it)";
        plain_.push_back(std::move(module));
        return result;
    }

    Core& core_;
    std::vector<LoadedPlugin> plugins_;
    std::vector<std::unique_ptr<OfflineModule>> plain_;
};

using DirectoryLoadReport = PluginManager::DirectoryLoadReport;

} // namespace vise::offline
