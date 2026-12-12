#include <vise/ped_spawn.hpp>

namespace {
using namespace vise::core;
uint32_t pins = 0u;
uint32_t releases = 0u;
uint32_t complete = 0u;
uintptr_t owner = 1u;
bool ready = true;

void handler(PedSpawnCall* call)
{
    call->result[0] = 0x123456u;
}

void pin(void* holder, void*)
{
    *static_cast<uint32_t*>(holder) = ++pins;
}

void release(void* holder, void*)
{
    if (*static_cast<uint32_t*>(holder))
        ++releases;
}

bool spawn(PedSpawnNative& state)
{
    NativeCallContext ctx{};
    ctx.push_u64(1u);
    ctx.push_u64(0u);
    ctx.push_u64(0u);
    ctx.push_f32(0.0f);
    return ped_spawn_native(&state, ctx) == VISE_OK && ctx.return_i32() == 1;
}
} // namespace

int main()
{
    PedSpawnNative state{};
    state.game = {reinterpret_cast<void*>(&handler), reinterpret_cast<void*>(&handler)};
    state.thread_ready = []() noexcept { return ready; };
    state.collector = []() noexcept { return owner; };
    state.finished = [](uintptr_t, uint32_t handle) noexcept { return handle <= complete; };
    state.pin_task = &pin;
    state.unpin_task = &release;
    for (unsigned i = 0; i < 32u; ++i) {
        if (!spawn(state))
            return 1;
    }
    if (spawn(state) || pins != 32u || releases)
        return 2;
    complete = 1u;
    owner = 2u;
    collect_ped_tasks(state);
    owner = 1u;
    ready = false;
    collect_ped_tasks(state);
    ready = true;
    if (releases || !spawn(state) || releases != 1u || pins != 33u)
        return 3;
    state.stopping = true;
    complete = pins;
    collect_ped_tasks(state);
    collect_ped_tasks(state);
    if (spawn(state) || state.pending != 0u || releases != pins)
        return 4;
    return 0;
}
