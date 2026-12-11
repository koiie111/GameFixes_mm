#include "../src/scheduler.h"
#include <cassert>
#include <vector>

int main()
{
    scheduler::Init();
    std::vector<int> calls;
    auto* repeating = scheduler::AddTimer(0.030f, [&] { calls.push_back(1); }, TIMER_FLAG_REPEAT);
    scheduler::Tick(true);
    assert(calls.empty());
    scheduler::NextFrame([&]
    {
        calls.push_back(2);
        scheduler::NextFrame([&] { calls.push_back(3); });
    });
    scheduler::Tick(false);
    assert((calls == std::vector{2}));
    scheduler::Tick(false);
    assert((calls == std::vector{2, 3, 1}));
    scheduler::KillTimer(repeating);

    auto* cancelled = scheduler::AddTimer(0, [&] { assert(false); });
    scheduler::AddTimer(0, [&]
    {
        scheduler::KillTimer(cancelled);
        scheduler::AddTimer(0, [&] { calls.push_back(5); });
        calls.push_back(4);
    });
    scheduler::Tick(false);
    assert(calls.back() == 4);
    scheduler::Tick(false);
    assert(calls.back() == 5);

    Timer* self = nullptr;
    self = scheduler::AddTimer(0, [&] { scheduler::KillTimer(self); }, TIMER_FLAG_REPEAT);
    scheduler::AddTimer(0, [] { assert(false); }, TIMER_FLAG_NO_MAPCHANGE);
    scheduler::RemoveMapChangeTimers();
    scheduler::Tick(false);
    assert(!scheduler::HasTimers());
    scheduler::NextFrame([] { assert(false); });
    scheduler::Shutdown();
    scheduler::Shutdown();
    scheduler::Init();
    scheduler::Tick(false);
}
