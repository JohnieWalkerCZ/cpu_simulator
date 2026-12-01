# Benchmarks

[Česky](README.cs.md)

Same algorithms on several shipped configurations and in every latency mode.

```bash
python3 benchmarks/run_benchmarks.py            # latency L = 4
python3 benchmarks/run_benchmarks.py --latency 8
```

Needs a built `build/cpu_validate` and Python 3 (standard library only).
Writes `build/benchmark-results/benchmarks.csv` and `benchmarks.md`.

## What runs

| Program | Computes | Expected |
| --- | --- | --- |
| `mul_loop` | 5 × 3 by repeated addition | 15 |
| `sum_n` | 1 + 2 + … + 20 | 210 |
| `fib` | Fibonacci F(10), iteratively (needs 4 registers, not on mini8) | 55 |
| `mul_native` | 5 × 3 with `MUL` (16-bit only) | 15 |

Configurations: `8bit`, `8bit_harvard`, `16bit` (programs in `programs/r/`)
and `mini8` (`programs/mini8/`). Left out: `16bit_lab`, whose watchdog
peripheral interrupts any program running longer than 200 ticks without
kicking it; `tiny4` and the `*_realistic` configs, which have no conditional
jump.

Modes: `dynamic` is the configuration as shipped (no instruction sets a
latency). `strict`, `bottleneck` and `additive` give every instruction the
same latency L through `cpu_validate --latency L --latency-mode MODE`.

Every run checks its result with `--expect`, and the expected values are plain
arithmetic, so a wrong result stops the script. CTest runs the same checks
(`bench_*`) plus one timing check: in strict mode each instruction takes
fetch + decode + L + done cycles and `HLT` stops after 3, so `sum_n`
(63 instructions) must take 62 × (3 + 4) + 3 = 437 cycles.

## Reading the results (L = 4)

- **Same program, different ISA width.** `sum_n` takes 291 cycles on `8bit`
  and 251 on `16bit` in dynamic mode. The difference is the ALU: `8bit` gives
  `SUB` (used by `SUBI`) a latency of 3 cycles.
- **Von Neumann vs Harvard.** Identical cycle counts. The model does not
  simulate contention for a shared memory port, so the topology changes
  isolation and protection, not timing.
- **Fetched units.** `sum_n` fetches 167 bytes on `8bit` but 105 words on
  `16bit`. Fetch costs one cycle however many units it reads, so wider
  instructions do not cost time here; this is a model simplification.
- **Latency modes.** `strict` and `bottleneck` coincide while every ALU
  latency is at most L; `additive` is always slowest because it adds L after
  the micro-operations.
- **Native instruction vs loop.** On `16bit`, 5 × 3 takes 18 cycles with
  `MUL` and 51 with the loop.

Cycle counts describe this simulator's executor, not a physical processor.
