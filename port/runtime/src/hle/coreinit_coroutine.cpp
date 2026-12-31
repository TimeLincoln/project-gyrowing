// coreinit coroutines: functions with their own stacks that hand control to each other. The
// recompiled code runs on the host stack, so each coroutine needs a host stack of its own, and the
// guest registers are put aside while it is not running.
#ifdef _WIN32  // fibers
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <ucontext.h>
#endif

#include <map>
#include <memory>
#include <mutex>

#include "../runtime.h"

namespace {
constexpr size_t kHostStack = 1 << 20;

struct Coroutine {
#ifdef _WIN32
    void* fiber = nullptr;
    bool own = false;              // made by OSInitCoroutine, not a thread's own
#else
    ucontext_t ctx{};
    std::unique_ptr<char[]> stack; // empty for a thread's own context
#endif
    Cpu regs{};                    // as they were when it switched away; before the first run, r1
    uint32_t entry = 0;
};

std::mutex g_mutex;
std::map<uint32_t, std::unique_ptr<Coroutine>> g_coroutines;  // by guest OSCoroutine*
thread_local Cpu* t_cpu;

Coroutine& find(uint32_t guest) {
    std::lock_guard<std::mutex> lk(g_mutex);
    auto& p = g_coroutines[guest];
    if (!p) p = std::make_unique<Coroutine>();
    return *p;
}

void start(uint32_t guest) {
    Coroutine& co = find(guest);
    Cpu* c = t_cpu;
    c->pc = co.entry;
    ppc_dispatch(c);
    fatal("coroutine %08X returned from its entry %08X", guest, co.entry);
}
#ifdef _WIN32
void WINAPI start_fiber(void* guest) { start(uint32_t(uintptr_t(guest))); }
#endif
}  // namespace

// (OSCoroutine*, entry, stack top)
HLE(coreinit, OSInitCoroutine) {
    const uint32_t guest = arg(c, 0);
    Coroutine& co = find(guest);
    co.entry = arg(c, 1);
    co.regs = *c;
    co.regs.r[1] = arg(c, 2) - 8;
#ifdef _WIN32
    if (co.own && co.fiber && co.fiber != GetCurrentFiber()) DeleteFiber(co.fiber);
    co.fiber = CreateFiber(kHostStack, start_fiber, reinterpret_cast<void*>(uintptr_t(guest)));
    co.own = true;
    if (!co.fiber) fatal("coroutine %08X: no fiber", guest);
#else
    co.stack = std::make_unique<char[]>(kHostStack);
    getcontext(&co.ctx);
    co.ctx.uc_stack.ss_sp = co.stack.get();
    co.ctx.uc_stack.ss_size = kHostStack;
    co.ctx.uc_link = nullptr;
    makecontext(&co.ctx, reinterpret_cast<void (*)()>(start), 1, guest);
#endif
}

// (from, to)
HLE(coreinit, OSSwitchCoroutine) {
    Coroutine &from = find(arg(c, 0)), &to = find(arg(c, 1));
    if (&from == &to) return;
    from.regs = *c;
    const uint32_t core = c->core;
    void* const thread = c->thread;
    *c = to.regs;
    c->core = core;
    c->thread = thread;
    t_cpu = c;
#ifdef _WIN32
    // only a fiber can switch: a thread becomes one the first time it leaves
    from.fiber = IsThreadAFiber() ? GetCurrentFiber() : ConvertThreadToFiber(nullptr);
    SwitchToFiber(to.fiber);
#else
    swapcontext(&from.ctx, &to.ctx);
#endif
    // switched back: by now `c` holds the other coroutine's registers
    const uint32_t here = c->core;
    *c = from.regs;
    c->core = here;
}
