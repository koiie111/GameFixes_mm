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

#include "slow_animation.h"

#include "scheduler.h"
#include <cmath>
#include <cstring>
#include <utility>
#include "sdk/schema/classes/CBasePlayerController.h"
#include <engine2/gamesessionconfiguration.h>
#include "vprof.hpp"

#include <engine2/isource2server.h>
#include <engine2/ivengineserver2.h>
#include <entitysystem.h>
#include <gameentitysystem.h>
#include <interfaces/interfaces.h>
#include <tier0/keyvalues.h>
#include <tier0/tier0_strtools.h>

void CSlowAnimationFix::ReadConfig(KeyValues* pConfig)
{
    m_flReloadInterval = pConfig->GetFloat("reload_interval", 1800.0f);

    // Anything shorter would just keep flipping the map around.
    if (!std::isfinite(m_flReloadInterval))
        m_flReloadInterval = 1800.0f;
    if (m_flReloadInterval < 60.0f)
        m_flReloadInterval = 60.0f;
}

bool CSlowAnimationFix::Load(const FixModules& modules, char* error, size_t maxlen)
{
    m_pReloadTimer = scheduler::AddTimer(m_flReloadInterval, [this]() { OnReloadTimer(); }, TIMER_FLAG_REPEAT);

    Log("checking for an empty server every %.0f s", m_flReloadInterval);
    return true;
}

void CSlowAnimationFix::Unload()
{
    scheduler::KillTimer(m_pReloadTimer);
    m_pReloadTimer = nullptr;
}

void CSlowAnimationFix::OnStartupServer(const GameSessionConfiguration_t& config, const char* pszMapName)
{
    const auto generation = ++m_mapGeneration;
    const auto remaining = std::exchange(m_pendingTimelimit, std::nullopt);
    const bool sameMap = pszMapName && std::strcmp(m_szMap, pszMapName) == 0;
    V_snprintf(m_szMap, sizeof(m_szMap), "%s", (pszMapName && pszMapName[0]) ? pszMapName : "unknown");
    m_dMapStartTime = g_dUniversalTime;

    Log("map snapshot '%s'", m_szMap);

    if (!sameMap || !remaining)
        return;

    const float flRemaining = *remaining;

    // The map's own cfg runs after StartupServer and would overwrite the value; one frame later is past that.
    scheduler::NextFrame([this, flRemaining, generation]()
    {
        if (generation != m_mapGeneration)
            return;

        ConVarRefAbstract timelimit("mp_timelimit");
        if (!timelimit.IsValidRef() || !timelimit.IsConVarDataAvailable())
            return;
        const float flValue = flRemaining > 0.0f ? flRemaining : 0.1f;
        timelimit.SetFloat(flValue);
        Log("restored mp_timelimit %.1f (requested %.1f)", timelimit.GetFloat(), flValue);
    });
}

void CSlowAnimationFix::OnReloadTimer()
{
    GF_VPROF("GameFixes::slow_animation::OnReloadTimer");

    if (!m_szMap[0])
    {
        Log("reload skipped: no map snapshot yet (loaded mid-map, waiting for the next StartupServer)");
        return;
    }

    const int iPlayers = CountHumanPlayers();
    if (iPlayers < 0)
        return;
    if (iPlayers > 0)
    {
        Log("reload skipped: %d human player(s) on '%s', next check in %.0f s", iPlayers, m_szMap, m_flReloadInterval);
        return;
    }

    if (!std::strcmp(m_szMap, "unknown"))
        return;

    const float flElapsedMinutes = static_cast<float>(g_dUniversalTime - m_dMapStartTime) / 60.0f;
    // Resolve the registered ConVar here. During a cold plugin load this
    // game ConVar may still be a reference or have a different storage type.
    ConVarRefAbstract timelimit("mp_timelimit");
    const float flTimelimit = timelimit.IsValidRef() && timelimit.IsConVarDataAvailable()
        ? timelimit.GetFloat() : 0.0f;

    m_pendingTimelimit.reset();
    if (flTimelimit > 0.0f)
    {
        m_pendingTimelimit = flTimelimit - flElapsedMinutes;
        Log("timelimit %.1f min, elapsed %.1f min -> restoring %.1f min after the reload", flTimelimit, flElapsedMinutes, *m_pendingTimelimit);
    }

    if (g_pEngineServer->IsMapValid(m_szMap))
    {
        Log("server empty -> ChangeLevel('%s')", m_szMap);
        g_pEngineServer->ChangeLevel(m_szMap, nullptr);
    }
    else
    {
        // Not a stock map -> a workshop one, which only changelevels by id.
        char szCommand[320];
        V_snprintf(szCommand, sizeof(szCommand), "ds_workshop_changelevel %s", m_szMap);
        Log("server empty -> '%s'", szCommand);
        g_pEngineServer->ServerCommand(szCommand);
    }
}

int CSlowAnimationFix::CountHumanPlayers() const
{
    CGameEntitySystem* pEntitySystem = GameEntitySystem();
    CGlobalVars* pGlobals = g_pEngineServer->GetServerGlobals();
    if (!pEntitySystem || !pGlobals)
        return -1;

    int iPlayers = 0;
    for (int i = 0; i < pGlobals->maxClients; i++)
    {
        auto* pController = static_cast<CBasePlayerController*>(pEntitySystem->GetEntityInstance(CEntityIndex(i + 1)));
        if (pController && pController->IsConnected() && !pController->IsBot() && !pController->IsHLTV())
            iPlayers++;
    }

    return iPlayers;
}
