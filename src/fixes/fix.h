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

// What every fix looks like to the plugin.
#pragma once

#include <cstddef>

class KeyValues;
class GameSessionConfiguration_t;

namespace DynLibUtils { class CModule; }

// The game modules a fix may need to scan, resolved once by the plugin.
struct FixModules
{
    DynLibUtils::CModule& server;
    DynLibUtils::CModule& engine;
    DynLibUtils::CModule& networksystem;
};

class CFix
{
public:
    virtual ~CFix() = default;

    // Key of this fix's block in game_fixes.ini; also its prefix in the log.
    virtual const char* GetName() const = 0;

    // Reads the fix's own options from its ini block. Only called when the
    // block has "enable" "1", right before Load().
    virtual void ReadConfig(KeyValues* pConfig) {}

    // Installs the fix. On failure, writes why into error and returns false;
    // the plugin logs it, calls Unload() and leaves just this fix off, the
    // others still load. KHook hooks only come down in their destructor, so
    // a fix owns them through plain pointers and deletes them in Unload().
    // Unload() also runs, without Load(), for a fix disabled in the ini, so it
    // must cope with whatever Load() left unset.
    virtual bool Load(const FixModules& modules, char* error, size_t maxlen) = 0;
    virtual void Unload() {}

    // Forwarded from the plugin's own engine hooks (one shared hook each).
    // StartupServer is Pre, so config is still editable.
    virtual bool NeedsGameFrame() const { return false; }
    virtual bool NeedsStartupServer() const { return false; }
    virtual void OnStartupServer(const GameSessionConfiguration_t& config, const char* pszMapName) {}
    virtual void OnGameFrame(bool simulating) {}

    // Once, when the game's event manager shows up (its first
    // LoadEventsFromFile, so the game's own events are registered by then) --
    // the place to AddListener().

protected:
    // "<name>: <message>" through metamod's logger.
    void Log(const char* pszFormat, ...) const;
};
