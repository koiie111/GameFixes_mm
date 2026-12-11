# Linux LAN verification

Build GameFixes and install the generated `addons` tree in a dedicated local copy of CS2 with Metamod 2.0. Use the same game build, Metamod build, INI, map, bot quota and CPU affinity for each binary being compared.

For Docker, start `cs2 -dedicated -insecure +sv_lan 1 +sv_hibernate_when_empty 0 +map de_mirage` as PID 1 with a writable FIFO at `/fixture/console`. Keep the fixture on loopback or an isolated LAN. Use `meta version` and `meta list` to confirm the loader and plugin. Hash the installed binary and save the startup log before the run.

```sh
python3 tests/linux_lan_compare.py gamefixes-lan --variant candidate \
  --repeat 3 --warmup 60 --duration 180 --quotas 0 8 16 32 --results results.jsonl
```

Alternate package order across repetitions and use `--sourcetv` when running with GOTV enabled. This script samples Linux thread CPU time in one-second intervals. Use VProf to attribute work to specific handlers and to measure frame duration. CPU percentages from this script describe the whole game thread.

## ABI probe

Compile the probe with the same Metamod and SDK as the plugin.

```sh
sdk="$S2SDK/public"
c++ -std=c++20 -shared -fPIC -fvisibility=hidden \
  -DMETA_IS_SOURCE2 -DMETA_NO_HL2SDK -DCOMPILER_GCC -D_LINUX -DLINUX -DPOSIX \
  -D_GLIBCXX_USE_CXX11_ABI=0 -DPLATFORM_64BITS -DX64BITS \
  -I"$MMSOURCE_DEV/core" -I"$MMSOURCE_DEV/third_party/khook/include" \
  -I"$sdk" -I"$sdk/tier0" -I"$sdk/tier1" -I"$sdk/mathlib" -Ipublic \
  tests/api_probe.cpp tests/api_probe_legacy.cpp -o gamefixes-api-probe.so
```

Place the probe in the fixture's `game/csgo/addons` directory. After GameFixes and its `server_list_players` block load, run `meta load addons/gamefixes-api-probe`. Expect `GameFixes ABI probe passed` in the log. The legacy call is compiled separately against the original header to exercise the old virtual table layout.

## Rollback

Stop the fixture before replacing the plugin package. Restore its previous binary and VDF together, along with a saved INI if the test changed it. Confirm the restored binary and Metamod version after restart.
