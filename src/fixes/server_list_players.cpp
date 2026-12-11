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

#include "server_list_players.h"

#include "scheduler.h"
#include "sdk/schema/classes/CBasePlayerController.h"
#include "utils.hpp"
#include "vprof.hpp"

#include <engine2/isource2server.h>
#include <engine2/ivengineserver2.h>
#include <entitysystem.h>
#include <gameentitysystem.h>
#include <interfaces/interfaces.h>
#include <tier0/keyvalues.h>
#include <charconv>
#include <string_view>
#include <cmath>

CServerListPlayersFix::CServerListPlayersFix() :
    KHOOK_NEW(m_hSteamAPIActivated, &ISource2Server::GameServerSteamAPIActivated, this, nullptr, &CServerListPlayersFix::CSource2Server_GameServerSteamAPIActivated),
    KHOOK_NEW(m_hSteamAPIDeactivated, &ISource2Server::GameServerSteamAPIDeactivated, this, nullptr, &CServerListPlayersFix::CSource2Server_GameServerSteamAPIDeactivated)
{
}

void CServerListPlayersFix::ReadConfig(KeyValues* pConfig)
{
    m_flUpdateInterval = pConfig->GetFloat("update_interval", 5.0f);

    if (!std::isfinite(m_flUpdateInterval))
        m_flUpdateInterval = 5.0f;
    if (m_flUpdateInterval < 1.0f)
        m_flUpdateInterval = 1.0f;
    if (auto* hide = pConfig->FindKey("hide"))
    {
        for (auto* entry = hide->GetFirstSubKey(); entry; entry = entry->GetNextKey())
        {
            const std::string_view value = entry->GetString(nullptr, "");
            uint64_t id = 0;
            const auto result = std::from_chars(value.data(), value.data() + value.size(), id);
            if (result.ec == std::errc{} && result.ptr == value.data() + value.size() && id != 0)
                m_configHidden.insert(id);
        }
    }
}

bool CServerListPlayersFix::HidePlayer(uint64_t steamId64)
{
    return steamId64 != 0 && !m_configHidden.contains(steamId64) && m_runtimeHidden.insert(steamId64).second;
}

bool CServerListPlayersFix::ShowPlayer(uint64_t steamId64)
{
    return m_runtimeHidden.erase(steamId64) != 0;
}

bool CServerListPlayersFix::Load(const FixModules& modules, char* error, size_t maxlen)
{
    m_hSteamAPIActivated->Add(g_pSource2Server);
    m_hSteamAPIDeactivated->Add(g_pSource2Server);

    // Loaded after the API already came up (late load): there won't be another activation, so try it right away.
    m_bSteamAPIReady = SteamGameServer() != nullptr;

    m_pUpdateTimer = scheduler::AddTimer(m_flUpdateInterval, [this]() { UpdatePlayers(); }, TIMER_FLAG_REPEAT);

    Log("pushing player data to Steam every %.0f s (Steam API %s)", m_flUpdateInterval, m_bSteamAPIReady ? "ready" : "not up yet");
    return true;
}

void CServerListPlayersFix::Unload()
{
    if (m_hSteamAPIActivated)
        m_hSteamAPIActivated->Remove(g_pSource2Server);
    if (m_hSteamAPIDeactivated)
        m_hSteamAPIDeactivated->Remove(g_pSource2Server);

    delete m_hSteamAPIActivated;
    delete m_hSteamAPIDeactivated;
    m_hSteamAPIActivated = nullptr;
    m_hSteamAPIDeactivated = nullptr;

    scheduler::KillTimer(m_pUpdateTimer);
    m_pUpdateTimer = nullptr;

    m_bSteamAPIReady = false;
}

KHook::Return<void> CServerListPlayersFix::CSource2Server_GameServerSteamAPIActivated(ISource2Server* pThis)
{
    GF_VPROF("GameFixes::server_list_players::SteamAPIActivated");

    m_bSteamAPIReady = SteamGameServer() != nullptr;

    return { KHook::Action::Ignore };
}

KHook::Return<void> CServerListPlayersFix::CSource2Server_GameServerSteamAPIDeactivated(ISource2Server* pThis)
{
    GF_VPROF("GameFixes::server_list_players::SteamAPIDeactivated");

    m_bSteamAPIReady = false;

    return { KHook::Action::Ignore };
}

void CServerListPlayersFix::UpdatePlayers()
{
    GF_VPROF("GameFixes::server_list_players::UpdatePlayers");

    if (!m_bSteamAPIReady)
        return;

    ISteamGameServer* pGameServer = SteamGameServer();
    CGameEntitySystem* pEntitySystem = GameEntitySystem();
    CGlobalVars* pGlobals = g_pEngineServer->GetServerGlobals();
    if (!pGameServer || !pEntitySystem || !pGlobals)
        return;

    for (int i = 0; i < pGlobals->maxClients; i++)
    {
        const CSteamID* pSteamId = g_pEngineServer->GetClientSteamID(CPlayerSlot(i));
        if (!pSteamId)
            continue;

        auto* pController = static_cast<CBasePlayerController*>(pEntitySystem->GetEntityInstance(CEntityIndex(i + 1)));
        if (!pController || !pController->IsConnected())
            continue;

        if (!m_configHidden.empty() || !m_runtimeHidden.empty())
        {
            const auto id = pSteamId->ConvertToUint64();
            if (m_configHidden.contains(id) || m_runtimeHidden.contains(id))
                continue;
        }

        pGameServer->BUpdateUserData(*pSteamId, pController->GetPlayerName(), g_pSource2GameClients->GetPlayerScore(CPlayerSlot(i)));
    }
}
