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

#pragma once

#include "fix.h"
#include <khook.hpp>

class CBasePlayerController;

class CCstvBotQuotaFix final : public CFix
{
public:
    const char* GetName() const override { return "cstv_bot_quota"; }
    bool Load(const FixModules& modules, char* error, size_t maxlen) override;
    void Unload() override;
    bool NeedsStartupServer() const override { return true; }
    void OnStartupServer(const GameSessionConfiguration_t&, const char*) override;

private:
    static KHook::Return<bool> BeginSelection(int team);
    static KHook::Return<bool> EndSelection(int team);
    static KHook::Return<bool> CheckCandidate(const void* team, const CBasePlayerController* first, const CBasePlayerController* second);

    KHook::Function<bool, int>* m_select = nullptr;
    KHook::Function<bool, const void*, const CBasePlayerController*, const CBasePlayerController*>* m_candidate = nullptr;
    static inline thread_local unsigned m_selectionDepth = 0;
};
