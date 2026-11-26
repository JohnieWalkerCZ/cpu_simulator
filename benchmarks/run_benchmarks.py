#!/usr/bin/env python3
"""Run the benchmark matrix (configuration x program x latency mode).

Every run goes through build/cpu_validate with an --expect check, so a wrong
result fails the script instead of producing a table. Expected values are
plain arithmetic (5*3, 1+..+20, F(10)), not read back from the simulator.

Writes build/benchmark-results/benchmarks.csv and benchmarks.md.
Usage: python3 benchmarks/run_benchmarks.py [--latency N]
"""
import argparse
import csv
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
VALIDATE = ROOT / "build" / ("cpu_validate.exe" if sys.platform == "win32" else "cpu_validate")
OUT = ROOT / "build" / "benchmark-results"

# 16bit_lab is left out on purpose: its watchdog peripheral interrupts any
# program that runs longer than 200 ticks without kicking it.
# tiny4 / *_realistic have no conditional jump, so no loop can run on them.
CONFIGS = {
    "8bit": "r",
    "8bit_harvard": "r",
    "16bit": "r",
    "mini8": "mini8",
}
PROGRAMS = {
    "r": {
        "mul_loop": "R0=15",
        "sum_n": "R0=210",
        "fib": "R0=55",
    },
    "mini8": {
        "mul_loop": "A=15",
        "sum_n": "A=210",
    },
}
EXTRA = [("16bit", "r", "mul_native", "R0=15")]  # MUL exists only in 16bit


def run(config, family, program, expect, mode, latency):
    cmd = [
        str(VALIDATE),
        str(ROOT / "configs" / f"{config}.json"),
        str(ROOT / "benchmarks" / "programs" / family / f"{program}.asm"),
        "--expect", expect,
    ]
    if mode != "dynamic":
        cmd += ["--latency", str(latency), "--latency-mode", mode]
    done = subprocess.run(cmd, capture_output=True, text=True)
    if done.returncode != 0:
        sys.exit(f"FAILED {config}/{program}/{mode}: {done.stderr.strip()}")
    stats = json.loads(done.stdout)["stats"]
    return {
        "config": config,
        "program": program,
        "mode": mode if mode == "dynamic" else f"{mode} (L={latency})",
        "instructions": stats["instructions"],
        "cycles": stats["cycles"],
        "cpi": round(stats["cpi"], 2),
        "micro_ops": stats["micro_ops"],
        "fetched_units": stats["instruction_fetches"],
    }


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--latency", type=int, default=4,
                        help="instruction latency for strict/bottleneck/additive (default 4)")
    args = parser.parse_args()
    if not VALIDATE.exists():
        sys.exit(f"{VALIDATE} not found; build the project first")

    cases = [(c, f, p, e) for c, f in CONFIGS.items() for p, e in PROGRAMS[f].items()]
    cases += EXTRA
    rows = [run(c, f, p, e, mode, args.latency)
            for c, f, p, e in cases
            for mode in ("dynamic", "strict", "bottleneck", "additive")]

    OUT.mkdir(parents=True, exist_ok=True)
    with open(OUT / "benchmarks.csv", "w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=rows[0].keys())
        writer.writeheader()
        writer.writerows(rows)
    with open(OUT / "benchmarks.md", "w") as f:
        f.write("| " + " | ".join(rows[0].keys()) + " |\n")
        f.write("|" + "---|" * len(rows[0]) + "\n")
        for row in rows:
            f.write("| " + " | ".join(str(v) for v in row.values()) + " |\n")
    print(f"{len(rows)} runs, all results correct. Tables in {OUT}")


if __name__ == "__main__":
    main()
