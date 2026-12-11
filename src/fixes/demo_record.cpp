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

#include "demo_record.h"

#include <engine2/gamesessionconfiguration.h>
#include "utils.hpp"
#include "sdk/schema/classes/CBasePlayerController.h"
#include <const.h>
#include <gameentitysystem.h>
#include <netmessages.pb.h>
#include "vprof.hpp"

#include <dynlibutils/module.hpp>

#include <cstdio>

using namespace DynLibUtils;

CDemoRecordFix::CDemoRecordFix() :
    KHOOK_NEW(m_hDisconnect, &CServerSideClientBase::Disconnect, this, &CDemoRecordFix::CServerSideClient_Disconnect, nullptr)
{
}

bool CDemoRecordFix::Load(const FixModules& modules, char* error, size_t maxlen)
{
    m_tvEnable = std::make_unique<CConVarRef<bool>>("tv_enable");

    CMemory pVTable = modules.engine.GetVirtualTableByName("CServerSideClient");
    if (!pVTable)
    {
        std::snprintf(error, maxlen, "CServerSideClient vtable not found");
        return false;
    }

    m_VTable.m_pVTFs = pVTable.RCast<void**>();
    m_hDisconnect->AddGlobal(AsHookTarget<CServerSideClientBase>(m_VTable));

    Log("hooked CServerSideClient::Disconnect on vtable %p, tv_enable is %s", pVTable.GetPtr(), IsTvEnabled() ? "on" : "off");
    return true;
}

void CDemoRecordFix::Unload()
{
    if (m_VTable.m_pVTFs && m_hDisconnect)
        m_hDisconnect->RemoveGlobal(AsHookTarget<CServerSideClientBase>(m_VTable));

    delete m_hDisconnect;
    m_hDisconnect = nullptr;
    m_VTable.m_pVTFs = nullptr;
    m_tvEnable.reset();
}

bool CDemoRecordFix::IsTvEnabled() const
{
    return m_tvEnable && m_tvEnable->IsValidRef() && m_tvEnable->Get();
}

void CDemoRecordFix::OnStartupServer(const GameSessionConfiguration_t& config, const char* pszMapName)
{
    if (m_blockedKicks)
        Log("blocked %u GOTV kicks on the last map", m_blockedKicks);
    m_blockedKicks = 0;
    if (!IsTvEnabled() || config.max_clients() >= ABSOLUTE_PLAYER_LIMIT)
        return;

    // The engine reads max_clients after this Pre hook, so the GOTV slot comes on top of the configured player count instead of eating one.
    Log("GOTV is enabled, expanding the session's maxplayers (%u -> %u)", config.max_clients(), config.max_clients() + 1);
    const_cast<GameSessionConfiguration_t&>(config).set_max_clients(config.max_clients() + 1);
}

KHook::Return<void> CDemoRecordFix::CServerSideClient_Disconnect(CServerSideClientBase* pThis, ENetworkDisconnectionReason reason, const char* pszInternalReason)
{
    GF_VPROF("GameFixes::demo_record::Disconnect");

    if (pThis && pThis->m_bIsHLTV && reason == NETWORK_DISCONNECT_KICKED && IsTvEnabled() && HasHumanPlayer())
    {
        Log("GOTV is enabled, blocking the GOTV client's disconnect");
        return { KHook::Action::Supersede };
    }

    return { KHook::Action::Ignore };
}

bool CDemoRecordFix::HasHumanPlayer() const
{
    auto* entities = GameEntitySystem();
    auto* globals = g_pEngineServer->GetServerGlobals();
    if (!entities || !globals)
        return true;

    for (int i = 0; i < globals->maxClients; ++i)
    {
        auto* controller = static_cast<CBasePlayerController*>(entities->GetEntityInstance(CEntityIndex(i + 1)));
        if (controller && controller->IsConnected() && !controller->IsBot() && !controller->IsHLTV())
            return true;
    }
    return false;
}
