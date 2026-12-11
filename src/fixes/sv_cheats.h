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

// Turning sv_cheats off leaves anyone who was in noclip flying around with
// it. Watches the cvar through ICvar's global change callback and puts every
// such pawn back to MOVETYPE_WALK the moment it flips to 0.
#pragma once

#include "fix.h"
#include "plugin.h"
#include <const.h>
#include <entityhandle.h>
#include <vector>

#include <icvar.h>

class CSvCheatsFix final : public CFix
{
public:
    const char* GetName() const override { return "sv_cheats"; }

    bool Load(const FixModules& modules, char* error, size_t maxlen) override;
    void Unload() override;

    bool NeedsGameFrame() const override { return true; }
    bool NeedsStartupServer() const override { return true; }
    void OnGameFrame(bool simulating) override;
    void OnStartupServer(const GameSessionConfiguration_t&, const char*) override;

private:
    struct NoclipState
    {
        CEntityHandle pawn;
        CPlayerSlot slot;
        MoveType_t moveType{};
    };
    void RememberNoclip(const NoclipState& before);
    KHook::Return<void> BeforeCommand(ICvar*, ConCommandRef, const CCommandContext&, const CCommand&);
    KHook::Return<void> AfterCommand(ICvar*, ConCommandRef, const CCommandContext&, const CCommand&);
    KHook::Virtual<ICvar, void, ConCommandRef, const CCommandContext&, const CCommand&>* m_dispatch = nullptr;
    ConCommandRef m_noclip;
    ConVarRefAbstract m_cheats{"sv_cheats"};
    std::vector<NoclipState> m_pending;
    std::vector<NoclipState> m_tracked;

    // ICvar hands out one plain function pointer per callback, so the one
    // fix instance is reached through s_pInstance.
    static void OnConVarChanged(ConVarRefAbstract* pConVar, CSplitScreenSlot nSlot, const char* pszNewValue, const char* pszOldValue, ConVarUserInfoSet_t* pUserInfo);
    void OnSvCheatsDisabled();

    static inline CSvCheatsFix* s_pInstance = nullptr;
    bool m_bCallbackInstalled = false;
};
