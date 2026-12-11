"""Compare dedicated-server main-thread CPU with identical Linux LAN fixtures."""
import argparse
import json
from pathlib import Path
import re
import statistics
import subprocess
import time


def docker(*args, commands=None, timeout=120):
    return subprocess.check_output(
        ("docker", *map(str, args)), input=commands, stderr=subprocess.STDOUT,
        text=True, encoding="utf-8", errors="replace", timeout=timeout,
    )


def send(name, *commands):
    docker("exec", "-i", name, "bash", "-c", "tr -d '\\r' >/fixture/console",
           commands="\n".join(commands) + "\n")


def sample(name, quota, warmup, duration, sourcetv=False):
    send(name, "sv_hibernate_when_empty 0", "bot_join_after_player 0",
         "bot_quota_mode normal", f"bot_quota {quota}", "mp_warmuptime 7200", "mp_restartgame 1")
    time.sleep(warmup)
    send(name, "status")
    time.sleep(1)
    output = docker("logs", "--tail", "150", name)
    players = re.findall(r"players\s*:\s*\d+ humans, (\d+) bots", output)
    reported = int(players[-1]) if players else -1
    # CS2 can include its SourceTV client in the bot count.
    expected = {quota, quota + 1} if sourcetv else {quota}
    if reported not in expected:
        raise RuntimeError(f"expected bots {sorted(expected)}, status reported {reported}")
    data = docker("exec", name, "bash", "-c",
                  'for ((i=0;i<=$1;i++)); do read -r cpu _ </proc/1/task/1/schedstat; '
                  'read -r up _ </proc/uptime; printf "%s %s\\n" "$cpu" "$up"; '
                  'if ((i<$1)); then sleep 1; fi; done', "sample", duration, timeout=duration + 30)
    points = [(int(cpu), float(up)) for cpu, up in map(str.split, data.splitlines())]
    cpu_pct = [(b[0] - a[0]) / (b[1] - a[1]) / 1e7 for a, b in zip(points, points[1:])]
    return {"bots": quota, "seconds": points[-1][1] - points[0][1],
            "main_thread_cpu_pct": sum(cpu_pct) / len(cpu_pct),
            "median_sample_cpu_pct": statistics.median(cpu_pct),
            "peak_sample_cpu_pct": max(cpu_pct)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("container", help="dedicated CS2 as PID 1 with /fixture/console")
    parser.add_argument("--variant", required=True, help="binary or control label")
    parser.add_argument("--quotas", type=int, nargs="+", default=[0, 8, 16, 32])
    parser.add_argument("--repeat", type=int, default=3)
    parser.add_argument("--warmup", type=int, default=60)
    parser.add_argument("--duration", type=int, default=180)
    parser.add_argument("--sourcetv", action="store_true")
    parser.add_argument("--results", type=Path, required=True)
    args = parser.parse_args()
    for repeat in range(args.repeat):
        for quota in args.quotas:
            result = sample(args.container, quota, args.warmup, args.duration, args.sourcetv)
            result.update(variant=args.variant, repeat=repeat + 1)
            line = json.dumps(result)
            with args.results.open("a", encoding="utf-8") as file:
                file.write(line + "\n")
            print(line, flush=True)


if __name__ == "__main__":
    main()
