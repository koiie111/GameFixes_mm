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

#include "plugin.h"

#include "fixes/abstract_entity.h"
#include "fixes/beam_crash.h"
#include "fixes/block_peerlist.h"
#include "fixes/cstv_bot_quota.h"
#include "fixes/demo_record.h"
#include "fixes/fix.h"
#include "fixes/hammer_id.h"
#include "fixes/input_activator_crash.h"
#include "fixes/rampbug.h"
#include "fixes/server_list_players.h"
#include "fixes/slow_animation.h"
#include "fixes/steam_ban.h"
#include "fixes/sv_cheats.h"
#include "fixes/team_limit.h"
#include "fixes/voice_flood.h"
#include "fixes/water_jump.h"
#include "scheduler.h"
#include <engine2/gamesessionconfiguration.h>
#include "utils.hpp"
#include "vprof.hpp"

#include <dynlibutils/module.hpp>
#include <entitysystem.h>
#include <interfaces/interfaces.h>
#include <tier0/buffer_string.h>
#include <tier0/keyvalues.h>
#include <tier0/tier0_strtools.h>

#include <cstdio>

#define VERSION_STRING SEMVER " @ " GITHUB_SHA
#define BUILD_TIMESTAMP __DATE__ " " __TIME__

using namespace DynLibUtils;

Plugin g_Plugin;
PLUGIN_EXPOSE(Plugin, g_Plugin);

bool Plugin::Load(PluginId id, ISmmAPI* ismm, char* error, size_t maxlen, bool late)
{
    PLUGIN_SAVEVARS();

    GET_V_IFACE_CURRENT(GetServerFactory, g_pSource2Server, ISource2Server, SOURCE2SERVER_INTERFACE_VERSION);
    GET_V_IFACE_CURRENT(GetServerFactory, g_pSource2GameClients, ISource2GameClients, SOURCE2GAMECLIENTS_INTERFACE_VERSION);
    GET_V_IFACE_CURRENT(GetEngineFactory, g_pEngineServer, IVEngineServer2, SOURCE2ENGINETOSERVER_INTERFACE_VERSION);
    GET_V_IFACE_CURRENT(GetEngineFactory, g_pCVar, ICvar, CVAR_INTERFACE_VERSION);
    GET_V_IFACE_CURRENT(GetEngineFactory, g_pSchemaSystem, ISchemaSystem, SCHEMASYSTEM_INTERFACE_VERSION);
    GET_V_IFACE_CURRENT(GetEngineFactory, g_pGameResourceServiceServer, IGameResourceService, GAMERESOURCESERVICESERVER_INTERFACE_VERSION);
    GET_V_IFACE_CURRENT(GetEngineFactory, g_pNetworkServerService, INetworkServerService, NETWORKSERVERSERVICE_INTERFACE_VERSION);
    GET_V_IFACE_CURRENT(GetFileSystemFactory, g_pFullFileSystem, IFileSystem, FILESYSTEM_INTERFACE_VERSION);

    CModule libserver(g_pSource2Server);
    CModule libengine(g_pEngineServer);
    CModule libnetworksystem(WIN_LINUX("networksystem", "libnetworksystem"));
    const FixModules modules{libserver, libengine, libnetworksystem};

    scheduler::Init();
    if (!LoadFixes(modules, error, maxlen))
        return false;

    m_tickScheduler = scheduler::HasTimers();
    if (!m_frameFixes.empty() || m_tickScheduler)
    {
        m_hGameFrame = new std::remove_pointer_t<decltype(m_hGameFrame)>(
            &ISource2Server::GameFrame, this, nullptr, &Plugin::CSource2Server_GameFrame);
        m_hGameFrame->Add(g_pSource2Server);
        if (!m_hGameFrame->IsActive())
        {
            std::snprintf(error, maxlen, "could not install GameFrame hook");
            return false;
        }
    }
    if (!m_startupFixes.empty())
    {
        m_hStartupServer = new std::remove_pointer_t<decltype(m_hStartupServer)>(
            &INetworkServerService::StartupServer, this, &Plugin::INetworkServerService_StartupServer, nullptr);
        m_hStartupServer->Add(g_pNetworkServerService);
        if (!m_hStartupServer->IsActive())
        {
            std::snprintf(error, maxlen, "could not install StartupServer hook");
            return false;
        }
    }

    g_SMAPI->AddListener(this, this);

    return true;
}

bool Plugin::Unload(char* error, size_t maxlen)
{
    // Metamod unloads a plugin whose Load failed too, and a second Unload finds the hooks already deleted.
    if (m_hGameFrame)
        m_hGameFrame->Remove(g_pSource2Server);
    if (m_hStartupServer)
        m_hStartupServer->Remove(g_pNetworkServerService);

    delete m_hGameFrame;
    delete m_hStartupServer;
    m_hGameFrame = nullptr;
    m_hStartupServer = nullptr;

    m_frameFixes.clear();
    m_startupFixes.clear();
    for (auto it = m_fixes.rbegin(); it != m_fixes.rend(); ++it)
        (*it)->Unload();
    m_fixes.clear();

    scheduler::Shutdown();

    return true;
}

KHook::Return<void> Plugin::CSource2Server_GameFrame(ISource2Server* pThis, bool simulating, bool bFirstTick, bool bLastTick)
{
    GF_VPROF("GameFixes::GameFrame");

    if (m_tickScheduler)
        scheduler::Tick(simulating);

    for (auto* fix : m_frameFixes)
        fix->OnGameFrame(simulating);

    return { KHook::Action::Ignore };
}

KHook::Return<void> Plugin::INetworkServerService_StartupServer(INetworkServerService* pThis, const GameSessionConfiguration_t& config, ISource2WorldSession* pSession, const char* pszMapName)
{
    GF_VPROF("GameFixes::StartupServer");

    scheduler::RemoveMapChangeTimers();

    for (auto* fix : m_startupFixes)
        fix->OnStartupServer(config, pszMapName);

    return { KHook::Action::Ignore };
}

std::vector<std::unique_ptr<CFix>> Plugin::CreateFixes()
{
    std::vector<std::unique_ptr<CFix>> fixes;
    fixes.push_back(std::make_unique<CAbstractEntityFix>());
    fixes.push_back(std::make_unique<CBeamCrashFix>());
    fixes.push_back(std::make_unique<CBlockPeerListFix>());
    fixes.push_back(std::make_unique<CCstvBotQuotaFix>());
    fixes.push_back(std::make_unique<CDemoRecordFix>());
    fixes.push_back(std::make_unique<CHammerIdFix>());
    fixes.push_back(std::make_unique<CSlowAnimationFix>());
    fixes.push_back(std::make_unique<CSteamBanFix>());
    fixes.push_back(std::make_unique<CTeamLimitFix>());
    fixes.push_back(std::make_unique<CInputActivatorCrashFix>());
    fixes.push_back(std::make_unique<CSvCheatsFix>());
    fixes.push_back(std::make_unique<CServerListPlayersFix>());
    fixes.push_back(std::make_unique<CRampbugFix>());
    fixes.push_back(std::make_unique<CWaterJumpFix>());
    fixes.push_back(std::make_unique<CVoiceFloodFix>());
    return fixes;
}

bool Plugin::LoadFixes(const FixModules& modules, char* error, size_t maxlen)
{
    CBufferStringGrowable<255> gameDir;
    g_pEngineServer->GetGameDir(gameDir);

    char szConfigPath[512];
    V_snprintf(szConfigPath, sizeof(szConfigPath), "%s/addons/game_fixes/game_fixes.ini", gameDir.Get());

    KeyValues::AutoDelete config("game_fixes");
    if (!config->LoadFromFile(g_pFullFileSystem, szConfigPath))
    {
        std::snprintf(error, maxlen, "Failed to load %s", szConfigPath);
        return false;
    }

    for (auto& fix : CreateFixes())
    {
        KeyValues* pBlock = config->FindKey(fix->GetName());
        if (!pBlock || !pBlock->GetBool("enable"))
        {
            META_LOG(this, "%s: disabled\n", fix->GetName());
            // Its KHook objects were made in the constructor and only Unload deletes them.
            fix->Unload();
            continue;
        }

        fix->ReadConfig(pBlock);

        char szError[256] = "";
        if (!fix->Load(modules, szError, sizeof(szError)))
        {
            META_LOG(this, "%s: NOT loaded -- %s\n", fix->GetName(), szError);
            fix->Unload();
            continue;
        }

        META_LOG(this, "%s: loaded\n", fix->GetName());
        if (fix->NeedsGameFrame())
            m_frameFixes.push_back(fix.get());
        if (fix->NeedsStartupServer())
            m_startupFixes.push_back(fix.get());
        m_fixes.push_back(std::move(fix));
    }

    return true;
}

CFix* Plugin::FindFix(const char* pszName) const
{
    for (const auto& fix : m_fixes)
    {
        if (!V_strcmp(fix->GetName(), pszName))
            return fix.get();
    }

    return nullptr;
}

void* Plugin::OnMetamodQuery(const char* iface, int* ret)
{
    if (!V_strcmp(iface, GAMEFIXES_INTERFACE_VERSION_002))
    {
        if (ret)
            *ret = META_IFACE_OK;
        return static_cast<IGameFixes002*>(this);
    }
    if (!V_strcmp(iface, GAMEFIXES_INTERFACE_VERSION))
    {
        if (ret)
            *ret = META_IFACE_OK;

        return static_cast<IGameFixes*>(this);
    }

    if (ret)
        *ret = META_IFACE_FAILED;

    return nullptr;
}

bool Plugin::SteamBanAllowAccount(uint64_t steamId64)
{
    auto* pFix = static_cast<CSteamBanFix*>(FindFix("steam_ban"));
    return pFix && pFix->AllowAccount(steamId64);
}

bool Plugin::SteamBanDisallowAccount(uint64_t steamId64)
{
    auto* pFix = static_cast<CSteamBanFix*>(FindFix("steam_ban"));
    return pFix && pFix->DisallowAccount(steamId64);
}

bool Plugin::ServerListPlayersHide(uint64_t steamId64)
{
    auto* fix = static_cast<CServerListPlayersFix*>(FindFix("server_list_players"));
    return fix && fix->HidePlayer(steamId64);
}

bool Plugin::ServerListPlayersShow(uint64_t steamId64)
{
    auto* fix = static_cast<CServerListPlayersFix*>(FindFix("server_list_players"));
    return fix && fix->ShowPlayer(steamId64);
}

///////////////////////////////////////

const char* Plugin::GetLicense() { return "GPLv3"; }
const char* Plugin::GetVersion() { return VERSION_STRING; }
const char* Plugin::GetDate() { return BUILD_TIMESTAMP; }
const char* Plugin::GetLogTag() { return "GameFixes"; }
const char* Plugin::GetAuthor() { return reinterpret_cast<const char*>(u8"Slynx (˙·٠● S l y n x ●٠·˙)"); }
const char* Plugin::GetDescription() { return "CS2 server fixes, each toggled in game_fixes.ini"; }
const char* Plugin::GetName() { return "Game Fixes"; }
const char* Plugin::GetURL() { return "https://slynxdev.cz"; }
