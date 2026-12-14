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

#include "cstv_bot_quota.h"

#include "plugin.h"
#include "sdk/schema/classes/CBasePlayerController.h"
#include "vprof.hpp"

#include <cstdio>

bool CCstvBotQuotaFix::Load(const FixModules& modules, char* error, size_t maxlen)
{
    using namespace DynLibUtils;
    const auto select = modules.server.FindPattern(ParseStringPattern(WIN_LINUX("48 89 5C 24 18 55 56 57 41 56 41 57 48 8B EC 48 83 EC 50 8B F9 89 4D 38 48 8D 4D 38 C7 45 3C 01 00 00 00 48 8D 55 E8 E8 ? ? ? ?", "55 48 89 E5 41 57 41 56 41 55 41 89 FD 41 54 53 48 83 EC 58 4C 8D 25 ? ? ? ? 89 7D A0 C7 45 90 00 00 00 00 C7 45 A4 01 00 00 00 49 8B 04 24 8B 50 10 85")));
    const auto candidate = modules.server.FindPattern(ParseStringPattern(WIN_LINUX("48 85 D2 74 0E 0F B6 82 ? ? ? ? 39 01 74 03 32 C0 C3 4D 85 C0 74 0E 41 0F B6 80 ? ? ? ? 39 01 0F 94 C0 C3 B0 01 C3", "48 85 F6 74 13 0F B6 8E ? ? ? ? 31 C0 39 0F 74 06 C3 0F 1F 44 00 00 B8 01 00 00 00 48 85 D2 74 F0 0F B6 82 ? ? ? ? 39 07 0F 94 C0 C3")));
    if (!select || !candidate)
    {
        std::snprintf(error, maxlen, "bot quota selector or candidate predicate missing");
        return false;
    }

    m_candidate = new std::remove_pointer_t<decltype(m_candidate)>(
        &CCstvBotQuotaFix::CheckCandidate, nullptr);
    m_candidate->Configure(candidate.GetPtr());
    m_select = new std::remove_pointer_t<decltype(m_select)>(
        &CCstvBotQuotaFix::BeginSelection, &CCstvBotQuotaFix::EndSelection);
    m_select->Configure(select.GetPtr());
    return true;
}

void CCstvBotQuotaFix::Unload()
{
    delete m_select;
    delete m_candidate;
    m_select = nullptr;
    m_candidate = nullptr;
    m_selectionDepth = 0;
}

void CCstvBotQuotaFix::OnStartupServer(const GameSessionConfiguration_t&, const char*)
{
    m_selectionDepth = 0;
}

KHook::Return<bool> CCstvBotQuotaFix::BeginSelection(int)
{
    GF_VPROF("GameFixes::cstv_bot_quota::Begin");
    ++m_selectionDepth;
    return { KHook::Action::Ignore, false };
}

KHook::Return<bool> CCstvBotQuotaFix::EndSelection(int)
{
    GF_VPROF("GameFixes::cstv_bot_quota::End");
    if (m_selectionDepth)
        --m_selectionDepth;
    return { KHook::Action::Ignore, false };
}

KHook::Return<bool> CCstvBotQuotaFix::CheckCandidate(const void*, const CBasePlayerController* first, const CBasePlayerController*)
{
    // The engine also uses the predicate outside bot-quota selection.
    if (!m_selectionDepth || !first)
        return { KHook::Action::Ignore, false };

    GF_VPROF("GameFixes::cstv_bot_quota::CheckCandidate");
    if (const_cast<CBasePlayerController*>(first)->IsHLTV())
        return { KHook::Action::Supersede, false };
    return { KHook::Action::Ignore, false };
}
