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

// svc_PeerList hands every client the other players' SteamIDs with a
// they_hear_you / you_hear_them pair, and clients take it as leave to open
// Steam P2P voice sessions with each other. It is dropped in the net channel
// before it is sent, so clients never accept a P2P voice session. Voice still
// flows through the server as usual.
#pragma once

#include "fix.h"
#include "plugin.h"
#include "utils.hpp"

#include <dynlibutils/virtual.hpp>
#include <networksystem/inetchannel.h>

#include <atomic>
#include <cstddef>
#include <cstdint>

class CBlockPeerListFix final : public CFix
{
public:
    CBlockPeerListFix();

    const char* GetName() const override { return "block_peerlist"; }

    bool Load(const FixModules& modules, char* error, size_t maxlen) override;
    void Unload() override;

    bool NeedsStartupServer() const override { return true; }
    void OnStartupServer(const GameSessionConfiguration_t& config, const char* pszMapName) override;

public: // Hooks
    KHook::Return<bool> CNetChan_SendNetMessage(INetChannel* pThis, const CNetMessage* pData, NetChannelBufType_t bufType);

    KHook::Virtual<INetChannel, bool, const CNetMessage*, NetChannelBufType_t>* m_hSendNetMessage = nullptr;

private:
    // CNetChan's vtable (from libnetworksystem), the hook's stand-in object.
    DynLibUtils::VirtualTable m_VTable;

    // Clients are sent to from their own send jobs, so the hook runs on
    // several threads at once.
    std::atomic<uint64_t> m_nDropped{ 0 };
};
