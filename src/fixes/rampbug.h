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

// Surf ramps: a movement trace that stops a hair short of a ramp, or lands on
// its edge, hands TryPlayerMove a plane the player never really hit, and the
// player is flung off -- a rampbug. Every trace of the pass is redone from a
// small offset along the last plane the player was known to be on, and a
// result the game then mangles is put back where it belongs; CategorizePosition
// gets the same treatment on the way down a ramp. CS2KZ's fix, as carried by
// CS2Fixes-RampbugFix (github.com/Interesting-exe/CS2Fixes-RampbugFix). It
// lessens rampbugs, it does not end them.
//
// The game's own TryPlayerMove now pushes the end point off a single hit plane
// (Valve's own mitigation), so putting our walk back over the game's
// ("tryplayermove_override") is off by default; the walk still runs, for the
// last valid plane CategorizePosition works with. What a player was on is
// forgotten when the game moves them outside the pass (a teleport).
#pragma once

#include "fix.h"
#include <const.h>
#include <entityhandle.h>
#include "plugin.h"
#include "sdk/game/shared/movedata.h"
#include "utils.hpp"

#include <gametrace.h>
#include <mathlib/vector.h>

class CBasePlayerPawn;
class CCSPlayer_MovementServices;
// The player's bounds; s2sdk dropped the bbox_t eiface.h used to have.
struct PlayerBounds_t
{
    Vector mins;
    Vector maxs;
};

class CRampbugFix final : public CFix
{
public:
    CRampbugFix();

    const char* GetName() const override { return "rampbug"; }

    void ReadConfig(KeyValues* pConfig) override;
    bool Load(const FixModules& modules, char* error, size_t maxlen) override;
    void Unload() override;

    bool NeedsStartupServer() const override { return true; }
    void OnStartupServer(const GameSessionConfiguration_t& config, const char* pszMapName) override;

public: // Hooks
    KHook::Return<void> CCSPlayer_MovementServices_ProcessMovement(CCSPlayer_MovementServices* pThis, void* pMove);
    KHook::Return<void> CCSPlayer_MovementServices_ProcessMovementPost(CCSPlayer_MovementServices* pThis, void* pMove);
    KHook::Return<void> CCSPlayer_MovementServices_TryPlayerMove(CCSPlayer_MovementServices* pThis, CMoveData* pMove, Vector* pFirstDest, trace_t* pFirstTrace, bool* pIsSurfing);
    KHook::Return<void> CCSPlayer_MovementServices_TryPlayerMovePost(CCSPlayer_MovementServices* pThis, CMoveData* pMove, Vector* pFirstDest, trace_t* pFirstTrace, bool* pIsSurfing);
    KHook::Return<void> CCSPlayer_MovementServices_CategorizePosition(CCSPlayer_MovementServices* pThis, CMoveData* pMove, bool bStayOnGround);

    KHook::Member<CCSPlayer_MovementServices, void, void*>* m_hProcessMovement = nullptr;
    KHook::Member<CCSPlayer_MovementServices, void, CMoveData*, Vector*, trace_t*, bool*>* m_hTryPlayerMove = nullptr;
    KHook::Member<CCSPlayer_MovementServices, void, CMoveData*, bool>* m_hCategorizePosition = nullptr;

private:
    // What one player's movement pass left behind, from one call to the next.
    struct PlayerState
    {
        CEntityHandle owner;
        CMoveData* pMoveData = nullptr;       // the pass in flight, null outside ProcessMovement
        bool bProcessingMovement = false;
        bool bPreviousOnGround = false;
        int nGameCodeMoves = 0;               // m_nGameCodeHasMovedPlayerAfterCommand last seen
        bool bDidTPM = false;                 // TryPlayerMove ran during this pass
        bool bOverrideTPM = false;            // our own trace result should replace the game's
        Vector vecTPMVelocity;                // vec3_invalid until TryPlayerMove ran
        Vector vecTPMOrigin;
        Vector vecLastValidPlane;             // vec3_origin when there is none
        Vector vecLandingVelocity;

        void Reset();
        // Forgets what the player was on, keeping the pass in flight
        void ForgetSurface();
    };

    // "tryplayermove_override": put our own walk back when the game's moved the player elsewhere
    bool m_bOverrideTryPlayerMove = false;

    // The state of the pawn a movement service belongs to; null for anything that is not a player.
    PlayerState* GetState(CCSPlayer_MovementServices* pServices, CBasePlayerPawn** ppPawn);

    // The player's origin and velocity as the pass sees them: the move data while a
    // pass is in flight, the pawn otherwise.
    static void GetOrigin(const PlayerState& state, CBasePlayerPawn* pPawn, Vector& vecOut);
    static void GetVelocity(const PlayerState& state, CBasePlayerPawn* pPawn, Vector& vecOut);
    static void SetOrigin(PlayerState& state, CBasePlayerPawn* pPawn, const Vector& vecOrigin);
    static void SetVelocity(PlayerState& state, CBasePlayerPawn* pPawn, const Vector& vecVelocity);
    static void GetBounds(CCSPlayer_MovementServices* pServices, PlayerBounds_t& bounds);

    void RegisterLanding(PlayerState& state, const Vector& vecVelocity);
    void ApplySlopeFix(PlayerState& state, CBasePlayerPawn* pPawn, CCSPlayer_MovementServices* services);
    bool IsValidMovementTrace(trace_t& trace, const PlayerBounds_t& bounds, CTraceFilter* pFilter);

    // The engine's own TracePlayerBBox is gone; the player box is traced
    // through CNavPhysicsInterface::Nav_TraceShape, as cs2kz does.
    void TracePlayerBBox(const Vector& start, const Vector& end, const PlayerBounds_t& bounds, CTraceFilter* pFilter, trace_t& pm);
    void* m_pNavPhysicsVTable = nullptr;

    PlayerState m_states[ABSOLUTE_PLAYER_LIMIT];
};
