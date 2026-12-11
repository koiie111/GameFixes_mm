/**
 * vim: set ts=4 sw=4 tw=99 noet:
 * =============================================================================
 * GameFixes_mm
 * Copyright (C) 2026 Michal "Slynx (˙·٠● S l y n x ●٠·˙)" Přikryl.
 * =============================================================================
 *
 * This program is free software; you can redistribute it and/or modify it under
 * the terms of the GNU General Public License, version 3.0, as published by the
 * Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along with
 * this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 * Authors:
 *   - Michal "Slynx (˙·٠● S l y n x ●٠·˙)" Přikryl
 *
 * Project: GameFixes_mm
 */

#include "scheduler.h"

#include "vprof.hpp"

#include <algorithm>
#include <chrono>
#include <limits>
#include <memory>
#include <vector>

double g_dUniversalTime = 0.0;

namespace
{
    using Clock = std::chrono::steady_clock;
    Clock::time_point s_lastTick;
    double s_nextThink = std::numeric_limits<double>::infinity();
    std::vector<std::unique_ptr<Timer>> s_timers;
    // The only producer is the StartupServer hook on the game thread.
    std::vector<std::function<void()>> s_pending;
    std::vector<std::function<void()>> s_running;
    bool s_dispatching = false;

    void ReapTimers()
    {
        std::erase_if(s_timers, [](const auto& timer) { return timer->KillMe; });
        s_nextThink = std::numeric_limits<double>::infinity();
        for (const auto& timer : s_timers)
            s_nextThink = (std::min)(s_nextThink, timer->ExecTime);
    }
}

namespace scheduler
{
    void Init()
    {
        g_dUniversalTime = 0.0;
        s_lastTick = Clock::now();
    }

    void Shutdown()
    {
        s_pending.clear();
        // Map changes can occur synchronously from a timer callback.
        for (const auto& timer : s_timers)
            timer->KillMe = true;
        if (!s_dispatching)
            ReapTimers();
    }

    bool HasTimers()
    {
        return !s_timers.empty();
    }

    void NextFrame(std::function<void()> task)
    {
        s_pending.push_back(std::move(task));
    }

    Timer* AddTimer(float interval, std::function<void()> callback, int flags)
    {
        auto& timer = s_timers.emplace_back(
            std::make_unique<Timer>(interval, g_dUniversalTime + interval, std::move(callback), flags));
        s_nextThink = (std::min)(s_nextThink, timer->ExecTime);
        return timer.get();
    }

    void KillTimer(Timer* timer)
    {
        for (const auto& candidate : s_timers)
        {
            if (candidate.get() != timer)
                continue;
            candidate->KillMe = true;
            if (!s_dispatching)
                ReapTimers();
            return;
        }
    }

    void Tick(bool simulating)
    {
        GF_VPROF("GameFixes::scheduler::Tick");
        if (!s_pending.empty())
        {
            s_running.swap(s_pending);
            for (const auto& task : s_running)
                task();
            s_running.clear();
        }

        const auto now = Clock::now();
        g_dUniversalTime += simulating ? std::chrono::duration<double>(now - s_lastTick).count() : 0.015;
        s_lastTick = now;
        if (g_dUniversalTime < s_nextThink)
            return;

        s_dispatching = true;
        const auto count = s_timers.size();
        for (bool repeating : {false, true})
        {
            for (auto i = count; i > 0; --i)
            {
                Timer& timer = *s_timers[i - 1];
                if (timer.KillMe || bool(timer.Flags & TIMER_FLAG_REPEAT) != repeating || g_dUniversalTime < timer.ExecTime)
                    continue;
                timer.Callback();
                if (repeating)
                    timer.ExecTime = g_dUniversalTime + timer.Interval;
                else
                    timer.KillMe = true;
            }
        }
        s_dispatching = false;
        ReapTimers();
    }

    void RemoveMapChangeTimers()
    {
        for (const auto& timer : s_timers)
            if (timer->Flags & TIMER_FLAG_NO_MAPCHANGE)
                timer->KillMe = true;
        if (!s_dispatching)
            ReapTimers();
    }
}
