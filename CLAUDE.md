# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this is

A data-driven C++ CPU simulator: the entire processor architecture (bus widths, registers, memory segments, ALU operations, instruction set, microcode, MMIO peripherals) is defined in a JSON config file (see `configs/*.json`) and loaded at runtime — there is no hardcoded ISA. `src/core` is the headless simulation engine; `src/main.cpp` + `src/ui/*.hpp` is an ImGui/SDL2/OpenGL desktop dashboard that visualizes it live. `CONFIGURATION.md` is the authoritative reference for the JSON schema (registers, ALU expressions, microcode actions, peripheral AST) — consult it instead of re-deriving schema details from `config.hpp`.

## Build

```bash
mkdir -p build && cd build
cmake -DCMAKE_BUILD_TYPE=Release ..
make
```

Requires a C++26 compiler, CMake 3.20+, SDL2 dev libraries, and OpenGL. `nlohmann/json` and `imgui` (v1.92.8-docking) are fetched automatically via CMake `FetchContent`.

Run the GUI against an architecture config (paths are relative to the build dir):
```bash
./cpu_sim ../configs/8bit.json
```

## Tests

Tests are registered with CTest, one executable per module (`test_config_parser`, `test_alu_operations`, `test_register_file`, `test_memory`, `test_decoder`, `test_assembler`, `test_cpu_integration`).

```bash
cd build && ctest --output-on-failure        # all tests
ctest --output-on-failure -R test_decoder    # single suite, by name
./build/test_cpu_integration                  # run a binary directly
```

`run_tests.sh` (from repo root) builds nothing itself — it just runs each `./build/test_*` binary in sequence and prints a pass/fail summary; requires `build/` to already exist with binaries compiled.

Some test executables (`test_alu_operations`, `test_decoder`, `test_assembler`, `test_cpu_integration`) have `WORKING_DIRECTORY` set to `tests/` in CMake — they expect to be run from there or via `ctest`, not via a bare relative path from `build/`.

## Architecture

### Config → Engine wiring

`Config::from_file` (src/core/config.cpp) parses and validates a JSON architecture spec into the structs in `config.hpp` (`RegisterDef`, `ALUOp`, `Instruction`/`MicroOp`, `FlagDef`, `PeripheralDef`, `MemorySegmentDef`). `CPU` (src/core/cpu.hpp/.cpp) owns one instance each of `RegisterFile`, `Memory`, `ALU`, and `Executor`, all constructed from the same `Config&`, plus a vector of `DeclarativePeripheral`. Peripherals register their read/write callbacks into `Memory` via `map_io_region`/`map_port_region` at CPU construction time — this is the only place core modules reach into each other.

### Execution pipeline (the core loop)

`Executor` (src/core/execution/executor.hpp/.cpp) is a state machine — `FETCH → DECODE → EXECUTE_UOPS → DONE → FETCH` — driven one micro-op at a time by `step_uop()`. `CPU::step()` repeatedly calls `step_uop()` until the state cycles back to `FETCH` (i.e. one full instruction), and ticks all peripherals after every micro-op. `CPU::step_uop()` is the finer-grained single-microcycle entry point used by the GUI's "run by uop" mode.

- `Decoder` (execution/decoder.hpp/.cpp) builds a `layout_map_` per opcode from each `Instruction`'s `encoding` field templates, then extracts register indices and immediates from raw instruction bits into a `DecodedInstruction`.
- `Executor::perform_uop` interprets each `MicroOp` (`copy`, `alu`, `mem_read`, `mem_write`, `port_read`, `port_write`, `coproc_read`, `coproc_write`, `branch`, `halt`) against the decoded instruction's resolved operands. Operand strings use a sigil convention resolved by `resolve_operand`/`write_operand`: `@token` = decoded register/immediate by name, `#N` = literal, `$ROLE` = register looked up by role (e.g. `$PC`, `$SP`).
- Per-instruction `execution_latency` + `latency_mode` (`DYNAMIC`, `BOTTLENECK`, `STRICT`, `ADDITIVE`) control how micro-ops are distributed across clock cycles — this is what the "Strict/Bottleneck/Additive/Dynamic" latency modes in the UI reflect.
- Interrupts (`CPU::trigger_interrupt` → `Executor::trigger_interrupt`) are vectored and handled with automatic hardware stack save/restore inside the executor's micro-op loop, not as a separate code path.

### Registers, memory, ALU

- `RegisterFile` supports physical registers plus aliased sub-registers defined via bit offsets or masks (`RegisterDef::is_alias`, `bit_mapping`, `parent_index`); writes to a sub-register read-modify-write the physical parent. Special roles (`PC`, `SP`, `FLAGS`, coprocessor registers) are resolved via `find_by_role` rather than fixed indices.
- `Memory` supports Von Neumann or Harvard topologies (`is_harvard()`), configurable endianness, a 64-bit address space, and segment-level R/W/X permission checks (`check_access`) that throw on violation — this is how illegal-access "hardware faults" surface to callers. MMIO regions and port regions are separate mapping tables (`io_regions_` vs `port_regions_`), used by `mem_read`/`mem_write` vs `port_read`/`port_write` micro-ops respectively.
- `ALU` compiles each `ALUOp::expression` (infix math, parsed once at construction in `compile_expressions`) into RPN via a hand-rolled tokenizer + Shunting-Yard implementation, then evaluates it per-call against operands `a`/`b`/`c`. Flag updates after an ALU op follow `FlagDef::expression` (custom) or built-in `type`s (`zero`, `carry`, `overflow`, `negative`, etc.).

### Declarative peripherals

`DeclarativePeripheral` (src/core/peripherals/declarative_peripheral.hpp/.cpp) evaluates a JSON AST (`on_read`, `on_write`, `tick_behavior`) against peripheral-local registers/state on each memory access or clock tick — see CONFIGURATION.md §6.3 for the AST expression syntax. `ExprParser` is a friend class used internally for expression evaluation. Peripherals get host hooks (`host_print_`, `host_pop_`) wired up in `src/ui/ui_peripherals.hpp` for things like virtual UART terminals.

### Assembler

`Assembler` (src/core/assembly/assembler.cpp) is a multi-pass assembler: tokenizes source lines, resolves labels in a pre-pass, infers expected operand signatures per instruction from its `encoding` field templates (shared logic with `Decoder`), and emits raw machine code bytes. Used live by the GUI's assembler panel and by `test_assembler`/`test_cpu_integration`.

### UI layer

`src/main.cpp` owns the SDL2/OpenGL/ImGui boilerplate and the main loop, which steps the `CPU` in real time gated by `gui.clock_speed` (or single-microcycle steps if `run_by_uop`), then calls one `UI_*` function per dashboard panel (`ui_control_tower`, `ui_register_file`, `ui_alu_monitor`, `ui_memory`, `ui_microcode_pipeline`, `ui_assembler`, `ui_peripherals`, `ui_system_schematic`, etc.). All panels take the `CPU&` plus a shared `GUIState&` (src/ui/ui_common.hpp) carrying run state, breakpoints, snapshot history (for rewind/scrubbing — `CaptureSnapshot`/`CPUSnapshot`), and the active UI theme. `BusHighlighter` + `UpdateHighlights` in `ui_common.hpp` derive bus/datapath animation state each frame by inspecting the executor's current micro-op and operand types — this is what drives the animated data/address/ALU bus lines in `ui_system_schematic.hpp`.

Architecture diagrams (`.mmd` sources under `diagrams/`, rendered via `mmdc`) document the same relationships visually: `complete.mmd` (full hardware loop), `classes.mmd` (class relationships), `executor.mmd` (control unit state machine), `microop.mmd` (micro-op/latency flow).

## graphify

This project has a knowledge graph at graphify-out/ with god nodes, community structure, and cross-file relationships.

Rules:
- For codebase questions, first run `graphify query "<question>"` when graphify-out/graph.json exists. Use `graphify path "<A>" "<B>"` for relationships and `graphify explain "<concept>"` for focused concepts. These return a scoped subgraph, usually much smaller than GRAPH_REPORT.md or raw grep output.
- If graphify-out/wiki/index.md exists, use it for broad navigation instead of raw source browsing.
- Read graphify-out/GRAPH_REPORT.md only for broad architecture review or when query/path/explain do not surface enough context.
- After modifying code, run `graphify update .` to keep the graph current (AST-only, no API cost).
