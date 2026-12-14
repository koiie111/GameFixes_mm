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

#include "sv_cheats.h"

#include "sdk/schema/classes/CBasePlayerController.h"
#include "vprof.hpp"
#include <algorithm>
#include <cstdio>
#include <dynlibutils/module.hpp>

#include <engine2/isource2server.h>
#include <engine2/ivengineserver2.h>
#include <entitysystem.h>
#include <gameentitysystem.h>
#include <interfaces/interfaces.h>
#include <tier0/convar.h>
#include <tier0/tier0_strtools.h>

namespace
{
    CBaseEntity* PawnInSlot(CPlayerSlot slot)
    {
        auto* entities = GameEntitySystem();
        if (!entities || !slot.IsValid() || slot.Get() >= ABSOLUTE_PLAYER_LIMIT)
            return nullptr;
        auto* controller = static_cast<CBasePlayerController*>(entities->GetEntityInstance(CEntityIndex(slot.Get() + 1)));
        return controller && controller->IsConnected() ? controller->GetPawn() : nullptr;
    }
}

bool CSvCheatsFix::Load(const FixModules& modules, char* error, size_t maxlen)
{
    const auto noclip = g_pCVar->FindConCommand("noclip");
    if (!m_cheats.IsValidRef() || !noclip.IsValidRef())
    {
        std::snprintf(error, maxlen, "sv_cheats or noclip unavailable");
        return false;
    }

    // Hook the game callback itself. ICvar::DispatchConCommand also runs
    // "meta unload", which would try to remove its own in-flight detour.
    auto* cvar = static_cast<CCvar*>(g_pCVar);
    const auto index = noclip.GetAccessIndex();
    const auto callbackIndex = noclip.GetCallbackIndex();
    if (!cvar->m_ConCommandList.IsValidIndex(index) ||
        &cvar->m_ConCommandList[index] != noclip.GetRawData() ||
        !cvar->m_CallbackInfoList.IsValidIndex(callbackIndex))
    {
        std::snprintf(error, maxlen, "could not resolve noclip's engine callback");
        return false;
    }
    const auto& callback = cvar->m_CallbackInfoList[callbackIndex].m_CB;
    if (!callback.IsValid() || callback.m_bIsInterface || callback.m_bIsVoidCallback ||
        callback.m_bIsContextLess)
    {
        std::snprintf(error, maxlen, "unsupported noclip callback kind");
        return false;
    }
    DynLibUtils::CModule owner{DynLibUtils::CMemory(reinterpret_cast<void*>(callback.m_fnCommandCallback))};
    if (!owner || owner.GetPtr() != modules.server.GetPtr())
    {
        std::snprintf(error, maxlen, "noclip callback is outside the game server module");
        return false;
    }
    m_noclipCallback = new std::remove_pointer_t<decltype(m_noclipCallback)>(
        callback.m_fnCommandCallback, this, &CSvCheatsFix::BeforeCommand, &CSvCheatsFix::AfterCommand);

    s_pInstance = this;
    g_pCVar->InstallGlobalChangeCallback(&CSvCheatsFix::OnConVarChanged);
    m_bCallbackInstalled = true;
    return true;
}

void CSvCheatsFix::Unload()
{
    if (m_bCallbackInstalled)
        g_pCVar->RemoveGlobalChangeCallback(&CSvCheatsFix::OnConVarChanged);
    m_bCallbackInstalled = false;
    s_pInstance = nullptr;

    delete m_noclipCallback;
    m_noclipCallback = nullptr;
    m_pending.clear();
    m_tracked.clear();
}

KHook::Return<void> CSvCheatsFix::BeforeCommand(const CCommandContext& ctx, const CCommand&)
{
    const auto slot = ctx.GetPlayerSlot();
    auto* pawn = m_cheats.GetBool() ? PawnInSlot(slot) : nullptr;
    m_pending.push_back({pawn ? pawn->GetRefEHandle() : CEntityHandle(), slot,
                         pawn ? pawn->m_MoveType() : MOVETYPE_NONE});
    return { KHook::Action::Ignore };
}

KHook::Return<void> CSvCheatsFix::AfterCommand(const CCommandContext&, const CCommand&)
{
    if (!m_pending.empty())
    {
        const auto before = m_pending.back();
        m_pending.pop_back();
        if (!KHook::WasOriginalFunctionSkipped())
            RememberNoclip(before);
    }
    return { KHook::Action::Ignore };
}

void CSvCheatsFix::RememberNoclip(const NoclipState& before)
{
    if (!before.pawn.IsValid())
        return;
    auto* pawn = PawnInSlot(before.slot);
    if (!pawn || pawn->GetRefEHandle() != before.pawn || pawn->m_MoveType() != MOVETYPE_NOCLIP)
    {
        std::erase_if(m_tracked, [&](const auto& entry) { return entry.pawn == before.pawn; });
        return;
    }
    if (before.moveType != MOVETYPE_NOCLIP)
    {
        std::erase_if(m_tracked, [&](const auto& entry) { return entry.pawn == before.pawn; });
        m_tracked.push_back({before.pawn, before.slot, pawn->m_nActualMoveType()});
    }
}

void CSvCheatsFix::OnGameFrame(bool)
{
    if (m_tracked.empty())
        return;
    GF_VPROF("GameFixes::sv_cheats::OnGameFrame");
    std::erase_if(m_tracked, [](const auto& entry)
    {
        auto* pawn = PawnInSlot(entry.slot);
        return !pawn || pawn->GetRefEHandle() != entry.pawn || pawn->m_MoveType() != MOVETYPE_NOCLIP
            || pawn->m_nActualMoveType() != entry.moveType;
    });
}

void CSvCheatsFix::OnStartupServer(const GameSessionConfiguration_t&, const char*)
{
    m_pending.clear();
    m_tracked.clear();
}

void CSvCheatsFix::OnConVarChanged(ConVarRefAbstract* pConVar, CSplitScreenSlot nSlot, const char* pszNewValue, const char* pszOldValue, ConVarUserInfoSet_t* pUserInfo)
{
    if (!s_pInstance || !pConVar || pConVar->GetAccessIndex() != s_pInstance->m_cheats.GetAccessIndex())
        return;
    GF_VPROF("GameFixes::sv_cheats::OnConVarChanged");
    if (pszNewValue && !V_atoi(pszNewValue))
        s_pInstance->OnSvCheatsDisabled();
}

void CSvCheatsFix::OnSvCheatsDisabled()
{
    for (auto& pending : m_pending)
        pending.pawn = {};
    for (const auto& entry : m_tracked)
    {
        auto* pawn = PawnInSlot(entry.slot);
        if (!pawn || pawn->GetRefEHandle() != entry.pawn || pawn->m_MoveType() != MOVETYPE_NOCLIP
            || pawn->m_nActualMoveType() != entry.moveType)
            continue;
        pawn->m_MoveType() = MOVETYPE_WALK;
        pawn->m_nActualMoveType() = MOVETYPE_WALK;
        pawn->m_vecAbsVelocity() = vec3_origin;
        pawn->m_MoveType.NetworkStateChanged();
    }
    m_tracked.clear();
}
