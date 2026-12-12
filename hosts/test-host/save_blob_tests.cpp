#include <vise/save_blob.hpp>

#include <cstdint>
#include <cstdio>
#include <map>
#include <optional>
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
    bool known = false;
};

Got get(const char* name)
{
    Got got;
    got.status = save_blob_current(name, got.generation, got.data, got.present, got.known);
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
    save_blob_state::to_write(write, erase);
    CHECK(write.size() == 1u && write["stats"] == "v0" && erase.empty());

    // A load of a save with our blob: a new generation with its payload.
    CHECK(save_blob_state::loaded("SARC0001", {{"stats", "v1"}}, 100000u));
    got = get("stats");
    CHECK(got.generation == 1u && got.present && got.data == "v1");
    CHECK(set("stats", 0u, "old") == SaveBlobStatus::stale);

    // The same blobs read again soon, nothing set since: the same load.
    CHECK(!save_blob_state::loaded("SARC0001", {{"stats", "v1"}}, 110000u));
    CHECK(get("stats").generation == 1u && get("stats").data == "v1");

    // Once a payload was set, the same save read again is a reload: its
    // payload comes back.
    CHECK(set("stats", 1u, "v2") == SaveBlobStatus::ok);
    CHECK(save_blob_state::loaded("SARC0001", {{"stats", "v1"}}, 115000u));
    got = get("stats");
    CHECK(got.generation == 2u && got.data == "v1");

    // Another save, or the same one after a minute, is a load even with the
    // same blobs.
    CHECK(save_blob_state::loaded("SARC0002", {{"stats", "v1"}}, 120000u));
    CHECK(save_blob_state::loaded("SARC0002", {{"stats", "v1"}}, 200000u));
    CHECK(get("stats").generation == 4u);

    // Other bytes for a known name: a load.
    CHECK(save_blob_state::loaded("SARC0002", {{"stats", "v3"}}, 201000u));
    CHECK(get("stats").generation == 5u && get("stats").data == "v3");

    // A save without our blob: none, and the next save deletes ours.
    CHECK(save_blob_state::loaded("SARC0003", {{"stats", std::nullopt}}, 300000u));
    got = get("stats");
    CHECK(got.generation == 6u && !got.present && got.data.empty());
    write.clear();
    erase.clear();
    save_blob_state::to_write(write, erase);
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
    CHECK(late.status == SaveBlobStatus::ok && late.generation == 1u && !late.present && !late.known);
    CHECK(get("early").known);
    CHECK(set("late", 1u, "lost") == SaveBlobStatus::stale);
    std::map<std::string, std::string> write;
    std::vector<std::string> erase;
    save_blob_state::to_write(write, erase);
    CHECK(write.size() == 1u && write.count("early") == 1u && erase.empty());
    CHECK(save_blob_state::names().at("late") == false);

    // The same load read again with the late name in it: still the same
    // load, and the late name stays unknown until the next one.
    CHECK(!save_blob_state::loaded("SARC0001", {{"early", "e"}, {"late", "l"}}, 110000u));
    CHECK(set("late", 1u, "lost") == SaveBlobStatus::stale);

    CHECK(save_blob_state::loaded("SARC0002", {{"early", "e"}, {"late", "l"}}, 300000u));
    CHECK(get("late").present && get("late").data == "l");
    CHECK(set("late", 2u, "l2") == SaveBlobStatus::ok);
    return true;
}

// A name asked for while a load reads the save (after the names were taken)
// is not in that read: not known, so neither set nor deleted. Also before the
// first load, where a new name is known at once.
bool test_name_during_read()
{
    save_blob_state::reset();
    CHECK(get("first").status == SaveBlobStatus::ok);
    CHECK(get("during").status == SaveBlobStatus::ok);
    CHECK(save_blob_state::loaded("SARC0001", {{"first", "f"}}, 100000u));
    CHECK(save_blob_state::names().at("during") == false);
    CHECK(set("during", 1u, "x") == SaveBlobStatus::stale);
    std::map<std::string, std::string> write;
    std::vector<std::string> erase;
    save_blob_state::to_write(write, erase);
    CHECK(write.size() == 1u && write.count("first") == 1u && erase.empty());
    return true;
}

// A failed read is no "missing": the name is not known for that load, and
// its blob in the save is neither written nor deleted.
bool test_failed_read()
{
    save_blob_state::reset();
    CHECK(get("stats").status == SaveBlobStatus::ok);
    CHECK(save_blob_state::loaded("SARC0001", {{"stats", "v1"}}, 100000u));
    CHECK(set("stats", 1u, "v2") == SaveBlobStatus::ok);
    CHECK(save_blob_state::loaded("SARC0002", {}, 200000u));
    const Got got = get("stats");
    CHECK(got.generation == 2u && !got.present && !got.known);
    CHECK(set("stats", 2u, "v3") == SaveBlobStatus::stale);
    std::map<std::string, std::string> write;
    std::vector<std::string> erase;
    save_blob_state::to_write(write, erase);
    CHECK(write.empty() && erase.empty());
    return true;
}

// While the title reads a story save a set is refused: the read's outcome
// decides what it belongs to. Before the first load a name is known at once.
bool test_set_during_read()
{
    save_blob_state::reset();
    const Got first = get("stats");
    CHECK(first.known && first.generation == 0u);
    CHECK(save_blob_state::loaded("SARC0001", {{"stats", "v1"}}, 100000u));
    CHECK(set("stats", 1u, "v2") == SaveBlobStatus::ok);
    save_blob_state::read_begins();
    CHECK(set("stats", 1u, "v3") == SaveBlobStatus::stale);
    CHECK(save_blob_state::loaded("SARC0002", {{"stats", "w1"}}, 200000u));
    const Got got = get("stats");
    CHECK(got.generation == 2u && got.data == "w1" && got.known);
    CHECK(set("stats", 2u, "w2") == SaveBlobStatus::ok);

    // The same load read again: refused during the read, accepted after it.
    save_blob_state::reset();
    CHECK(get("stats").status == SaveBlobStatus::ok);
    CHECK(save_blob_state::loaded("SARC0001", {{"stats", "v1"}}, 100000u));
    save_blob_state::read_begins();
    CHECK(set("stats", 1u, "v2") == SaveBlobStatus::stale);
    CHECK(!save_blob_state::loaded("SARC0001", {{"stats", "v1"}}, 110000u));
    CHECK(set("stats", 1u, "v2") == SaveBlobStatus::ok);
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
        {"name_during_read", test_name_during_read},
        {"failed_read", test_failed_read},
        {"set_during_read", test_set_during_read},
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
