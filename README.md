# GameFixes_mm

This fork runs on Metamod:Source 2.0. It ports compatible changes from
[GameFixes_s2m](https://github.com/SlynxCZ/GameFixes_s2m).
The original [GameFixes_mm repo](https://github.com/SlynxCZ/GameFixes_mm) is archived.

**One Metamod:Source plugin for the CS2 server fixes that used to be four separate ones (BeamCrashFix, DemoRecordFix, HammerIdFix, SlowAnimationFix), the GC-ban whitelist that used to live in FUNPLAY Core, and a few more (team limit, input activator crash, sv_cheats noclip, server list players).** Every fix is toggled in `game_fixes.ini`.

---

## Fixes

| Block | What it fixes |
|---|---|
| `abstract_entity` | Prevents creation of classes the engine cannot construct. |
| `cstv_bot_quota` | Excludes the SourceTV client from bot quota removal. |
| `block_peerlist` | Optional. Disables P2P voice setup, including proximity and party voice. Relayed team voice remains available. |
| `beam_crash` | `CBeam::SetBeamOrigin` / `SetBeamEndPos` loop forever on a beam without a parent, crashing the server. The unparented path is reimplemented. |
| `demo_record` | With `tv_enable 1`, requests an extra GOTV slot up to 64 clients (the engine can still enforce a lower launch cap) and holds back GOTV kicks while a human is connected. Normal shutdown and kicks on an empty server go through. |
| `hammer_id` | `SetSchemaHammerUniqueId` skips `m_sUniqueHammerID` behind a `jnz`; patched to `jmp` so every entity gets its id. |
| `slow_animation` | `curtime` is a 32-bit float and loses precision after a day or two on one map (sluggish animations, movement, lag compensation). While the server is empty at a check, the map is reloaded; the remaining `mp_timelimit` is carried over. `reload_interval` sets the check period in seconds. |
| `steam_ban` | The engine's per-frame GC ban / competitive cooldown kick pass (`GameSystem_Think_CheckSteamBan`, hooked by signature). Accounts in `whitelist` (SteamID64s) are stripped out before it runs, so are competitive cooldowns while `sv_kick_players_with_cooldown` is below 2, and with `clear_after_pass` whatever it leaves behind is cleared so a stale entry can't hit the next player to join. Other plugins allow accounts at runtime through `IGameFixes` (below); an account nobody allowed yet is held for `hold_seconds` before the pass may kick it. |
| `team_limit` | `CCSGameRules`' max T/CT counts and enabled spawn point counts are kept at maxplayers every frame, so a join is never refused because a team is "full", also on maps with few spawns. |
| `input_activator_crash` | `CBaseFilter::InputTestActivator` dereferences the input's activator unchecked; a `TestActivator` fired with none crashes the server. Those calls are dropped. |
| `sv_cheats` | Turning `sv_cheats` off leaves anyone in noclip flying. Pawns put in noclip through the engine command return to walking when the cvar turns off. Noclip and fly from other plugins remain available. |
| `rampbug` | Surf ramps: a movement trace that stops short of a ramp or lands on its edge feeds `TryPlayerMove` a plane the player never hit, and they are flung off. The traces are redone from a small offset along the last valid plane and, with `tryplayermove_override` (off by default, the game has its own mitigation now), a bad result is put back (CS2KZ's fix, via CS2Fixes-RampbugFix). What a player was on is forgotten on a teleport. Lessens rampbugs, does not end them. |
| `water_jump` | Touching the bottom of a body of water, the `CategorizePosition` after `WaterMove` counts the player as standing on it and a jump out of the water no longer takes. That one call is skipped. |
| `voice_flood` | Malformed (`clc_VoiceData` with no audio, a sender other than the client, an unknown format, packets with no data) or oversized voice messages -- over 16 KiB or 64 packets -- are dropped in `CServerSideClient::ProcessVoiceData` before the engine handles them, and every client is held to 192 messages, 256 KiB and 1024 packets per second. `queue_limit` caps the additional mirrored queue at 1000 by default. Nobody is kicked. |
| `server_list_players` | Pushes every connected player's SteamID, name and score to the Steam game server API every `update_interval` seconds, so the server browser lists the players. Use the optional `hide` subsection to omit selected SteamID64 accounts from updates. Port of [Source2ZE/ServerListPlayersFix](https://github.com/Source2ZE/ServerListPlayersFix). |

A fix that fails to find what it needs (a signature, a vtable) is logged and left off; the rest of the plugin still loads.

## Configuration

`addons/game_fixes/game_fixes.ini` -- one block per fix, `"enable" "1"` turns it on, a missing block counts as off. Existing INI files stay in place during an upgrade.
The package enables `cstv_bot_quota` and ships `block_peerlist` disabled.
Set `voice_flood.queue_limit` to `0` to disable the supplemental queue limit
while preserving the existing validation and rate limits. Extra options live in the same block:

```
"slow_animation"
{
	"enable"			"1"
	"reload_interval"	"1800"
}

"steam_ban"
{
	"enable"	"1"
	"clear_after_pass"	"1"
	"hold_seconds"	"15"
	"whitelist"
	{
		"Slynx"	"76561198000000000"
	}
}
```

## Interface for other plugins

`public/IGameFixes.h` (`IGameFixes001`), through metamod:

```cpp
IGameFixes* pGameFixes = static_cast<IGameFixes*>(g_SMAPI->MetaFactory(GAMEFIXES_INTERFACE_VERSION, nullptr, nullptr));
pGameFixes->SteamBanAllowAccount(steamId64);    // steam_ban leaves the account alone
pGameFixes->SteamBanDisallowAccount(steamId64);
```

Use `GAMEFIXES_INTERFACE_VERSION_002` to query `IGameFixes002` for the additional
`ServerListPlayersHide(uint64_t)` and `ServerListPlayersShow(uint64_t)` methods.
Configuration entries in `hide` take precedence. Hide an account before its first
update to Steam, which can retain its previous entry until the client disconnects.
A call to a fix that is off or failed to load returns false.

## Layout

```
public/
  IGameFixes.h      what other plugins can call
src/
  plugin.*          Metamod interfaces, INI and shared hooks for interested fixes
  scheduler.*       timers + next-frame queue, ticked from GameFrame
  utils.hpp         WIN_LINUX and WriteCode, the one code-byte patch (on DynLibUtils)
  vprof.hpp         GF_VPROF, the profiler scope every hook handler and timer callback opens
  fixes/fix.h       the CFix interface every fix implements
  fixes/<name>.*    one fix per file pair
  sdk/              schema field access and the few SDK classes the fixes touch
```

Hooks go through KHook, metamod's own detour library (`third_party/khook` in metamod-source, handed to the plugin by `PLUGIN_SAVEVARS()`), so they share one detour backend with every other plugin. Signature scanning and vtable lookup use `vendor/dynlibutils`.

Every handler shows up in the engine's profiler as `GameFixes::<fix>::<function>`, under the `GameFixes` budget group: `vprof_on`, let it run, `vprof_generate_report`, `vprof_off` (the commands are development-only, so something has to unlock them first).

## Building

Requires `S2SDK` (or `HL2SDKCS2`) and `MMSOURCE_DEV` in the environment (see `scripts/sdk-revisions.env` for the CI revisions). The build generates the game protobufs from the SDK.

CMake, for local development (CLion):

```
git clone --recursive https://github.com/SlynxCZ/GameFixes_mm
cmake -S GameFixes_mm -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

`build/addons/` is the complete install tree (binary, `game_fixes.ini`, metamod `.vdf`); copy it into `game/csgo/`.

AMBuild, what CI uses (`docker/` on Linux, MSVC on Windows), same as the other `*_mm` plugins:

```
mkdir build && cd build
python ../configure.py --enable-optimize --sdks cs2 --mms_path=$MMSOURCE_DEV --s2sdk-manifests=/path/to/s2sdk-manifests
ambuild
```

The package in `build/package/cs2/` includes the binary, Metamod VDF and INI.

## Verification

Run the scheduler regression test from the source directory.

```sh
c++ -std=c++20 -DGAMEFIXES_NO_VPROF tests/scheduler_test.cpp src/scheduler.cpp -o scheduler-test
./scheduler-test
```

See [the Linux LAN test procedure](tests/README.md) for profiling and API verification.

## Requirements

* Metamod:Source (CS2)

## Author

Slynx (˙·٠● S l y n x ●٠·˙)
[https://slynxdev.cz](https://slynxdev.cz)
