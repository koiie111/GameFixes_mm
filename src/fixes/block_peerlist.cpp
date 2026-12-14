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

#include "block_peerlist.h"

#include "vprof.hpp"

#include <dynlibutils/module.hpp>
#include <netmessages.pb.h>
#include <networksystem/inetworkmessages.h>

#include <cstdio>

using namespace DynLibUtils;

CBlockPeerListFix::CBlockPeerListFix() :
    KHOOK_NEW(m_hSendNetMessage, &INetChannel::SendNetMessage, this, &CBlockPeerListFix::CNetChan_SendNetMessage, nullptr)
{
}

bool CBlockPeerListFix::Load(const FixModules& modules, char* error, size_t maxlen)
{
    // Every client's channel is a CNetChan; one hook on its vtable covers all of them, by the SDK's slot rather than a signature.
    CMemory pVTable = modules.networksystem.GetVirtualTableByName("CNetChan");
    if (!pVTable)
    {
        std::snprintf(error, maxlen, "CNetChan vtable not found");
        return false;
    }

    m_VTable.m_pVTFs = pVTable.RCast<void**>();
    m_hSendNetMessage->AddGlobal(AsHookTarget<INetChannel>(m_VTable));

    if (!m_hSendNetMessage->IsActive())
    {
        std::snprintf(error, maxlen, "could not hook CNetChan::SendNetMessage");
        return false;
    }

    Log("hooked CNetChan::SendNetMessage on vtable %p", pVTable.GetPtr());
    return true;
}

void CBlockPeerListFix::Unload()
{
    if (m_VTable.m_pVTFs && m_hSendNetMessage)
        m_hSendNetMessage->RemoveGlobal(AsHookTarget<INetChannel>(m_VTable));

    delete m_hSendNetMessage;
    m_hSendNetMessage = nullptr;
    m_VTable.m_pVTFs = nullptr;
}

void CBlockPeerListFix::OnStartupServer(const GameSessionConfiguration_t& config, const char* pszMapName)
{
    // Counted on the send threads, reported here on the main thread.
    if (const uint64_t nDropped = m_nDropped.exchange(0))
        Log("%llu svc_PeerList message(s) dropped on the last map", static_cast<unsigned long long>(nDropped));
}

KHook::Return<bool> CBlockPeerListFix::CNetChan_SendNetMessage(INetChannel* pThis, const CNetMessage* pData, NetChannelBufType_t bufType)
{
    GF_VPROF("GameFixes::block_peerlist::SendNetMessage");

    if (!pData || pData->GetMessageId() != svc_PeerList)
        return { KHook::Action::Ignore, true };

    m_nDropped.fetch_add(1, std::memory_order_relaxed);

    // Answered true: the message counts as sent, it just never leaves.
    return { KHook::Action::Supersede, true };
}
