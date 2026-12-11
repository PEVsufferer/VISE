#include <vise/save_blob.hpp>

#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

using namespace vise::core;

namespace {

#define CHECK(expr)                                                                   \
    do {                                                                              \
        if (!(expr)) {                                                                \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #expr); \
            return false;                                                             \
        }                                                                             \
    } while (0)

struct Got {
    SaveBlobStatus status = SaveBlobStatus::ok;
    std::uint64_t generation = 0u;
    std::string data{};
    bool present = false;
};

Got get(const char* name)
{
    Got got;
    got.status = save_blob_current(name, got.generation, got.data, got.present);
    return got;
}

SaveBlobStatus set(const char* name, std::uint64_t generation, const std::string& data)
{
    return save_blob_set(name, generation, data.data(), data.size());
}

bool test_names()
{
    save_blob_state::reset();
    CHECK(save_blob_name_ok("Ober Stats"));
    CHECK(!save_blob_name_ok(""));
    CHECK(!save_blob_name_ok("Save Game Data"));
    CHECK(!save_blob_name_ok("Save Game Header"));
    CHECK(!save_blob_name_ok("tab\there"));
    CHECK(!save_blob_name_ok(std::string(65, 'x')));
    CHECK(save_blob_name_ok(std::string(64, 'x')));
    CHECK(get("Save Game Data").status == SaveBlobStatus::bad_name);
    for (int i = 0; i < 16; ++i)
        CHECK(get(("mod " + std::to_string(i)).c_str()).status == SaveBlobStatus::ok);
    CHECK(get("one too many").status == SaveBlobStatus::too_many);
    CHECK(get("mod 3").status == SaveBlobStatus::ok);
    return true;
}

bool test_load_set_save()
{
    save_blob_state::reset();
    Got got = get("stats");
    CHECK(got.status == SaveBlobStatus::ok && got.generation == 0u && !got.present);
    // Before any load: set and saved.
    CHECK(set("stats", 0u, "v0") == SaveBlobStatus::ok);
    CHECK(set("stats", 0u, std::string(4097, 'x')) == SaveBlobStatus::too_large);
    std::map<std::string, std::string> write;
    std::vector<std::string> erase;
    save_blob_state::to_write(write, erase, 1000u);
    CHECK(write.size() == 1u && write["stats"] == "v0" && erase.empty());

    // A load of a save with our blob: a new generation with its payload.
    CHECK(save_blob_state::loaded("SARC0001", {{"stats", "v1"}}, 100000u));
    got = get("stats");
    CHECK(got.generation == 1u && got.present && got.data == "v1");
    CHECK(set("stats", 0u, "old") == SaveBlobStatus::stale);
    CHECK(set("stats", 1u, "v2") == SaveBlobStatus::ok);

    // The same blobs read again soon are the same load.
    CHECK(!save_blob_state::loaded("SARC0001", {{"stats", "v1"}}, 110000u));
    CHECK(get("stats").generation == 1u && get("stats").data == "v2");

    // The title reading back what we just wrote is no load either.
    write.clear();
    erase.clear();
    save_blob_state::to_write(write, erase, 200000u);
    CHECK(write["stats"] == "v2");
    CHECK(!save_blob_state::loaded("SARC0002", {{"stats", "v2"}}, 201000u));

    // A save without our blob: none, and the next save deletes ours.
    CHECK(save_blob_state::loaded("SARC0003", {}, 300000u));
    got = get("stats");
    CHECK(got.generation == 2u && !got.present && got.data.empty());
    write.clear();
    erase.clear();
    save_blob_state::to_write(write, erase, 301000u);
    CHECK(write.empty() && erase.size() == 1u && erase[0] == "stats");
    return true;
}

// A name first asked for after a load was not read from that save: nothing
// of it is set, written or deleted until the next load.
bool test_late_name()
{
    save_blob_state::reset();
    CHECK(get("early").status == SaveBlobStatus::ok);
    CHECK(save_blob_state::loaded("SARC0001", {{"early", "e"}}, 100000u));
    const Got late = get("late");
    CHECK(late.status == SaveBlobStatus::ok && late.generation == 1u && !late.present);
    CHECK(set("late", 1u, "lost") == SaveBlobStatus::stale);
    std::map<std::string, std::string> write;
    std::vector<std::string> erase;
    save_blob_state::to_write(write, erase, 101000u);
    CHECK(write.size() == 1u && write.count("early") == 1u && erase.empty());
    CHECK(save_blob_state::names().at("late") == false);

    CHECK(save_blob_state::loaded("SARC0002", {{"early", "e"}, {"late", "l"}}, 300000u));
    CHECK(get("late").present && get("late").data == "l");
    CHECK(set("late", 2u, "l2") == SaveBlobStatus::ok);
    return true;
}

bool test_not_installed()
{
    CHECK(!save_blob_installed());
#ifndef _WIN32
    CHECK(install_save_blob(0u, nullptr) != nullptr);
#endif
    return true;
}

} // namespace

int main()
{
    struct Test {
        const char* name;
        bool (*fn)();
    };
    const Test tests[] = {
        {"names", test_names},
        {"load_set_save", test_load_set_save},
        {"late_name", test_late_name},
        {"not_installed", test_not_installed},
    };
    int failed = 0;
    for (const auto& test : tests) {
        const bool ok = test.fn();
        std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", test.name);
        if (!ok)
            ++failed;
    }
    return failed == 0 ? 0 : 1;
}
