# Customizable Microcoded CPU Simulator & Sandbox

A data-driven C++ simulation environment and GUI for custom processor architectures. This system allows you to define bus widths, register layouts (with hierarchical bit-slicing and masking), memory segment protections, ALU expression math, microcode execution flows, and active memory-mapped I/O peripherals using JSON configuration files.

The simulator includes a dynamic multi-pass assembler, a microcoded instruction execution engine, and an interactive ImGui-based visual dashboard.

---

## Key Features

### 1. Parametric Architecture Widths
* Configure native data and address buses to any multiple of 4 bits between 4-bit and 128-bit.
* Evaluates instruction fetches, register boundaries, sign-extension, and wrap-around arithmetic dynamically according to the configured system parameters.
* Scaled byte-level memory addressing ensures multi-byte system instruction widths and PC increments align accurately without memory gaps or bit truncation.

### 2. Hierarchical Register Aliasing & Slicing
* Define physical registers and slice them recursively using bitwise offsets or binary masks.
* Virtual sub-registers automatically synchronize writes to and reads from their physical parent registers.
* Native lookup support for special registers like Program Counter (`PC`), Stack Pointer (`SP`), Status Flags (`FLAGS`), or custom Coprocessor registers.

### 3. Flexible Memory & Protection Subsystem
* Toggleable memory architecture topologies supporting either **Von Neumann** (unified) or **Harvard** (isolated code and data spaces).
* Addresses and segment boundaries use the configured address width, up to 128 bits; memory pages are allocated lazily.
* Byte ordering configurable as Big-Endian or Little-Endian.
* Strict segment-level memory access checks for Read (`R`), Write (`W`), and Execute (`X`) privileges, throwing diagnostic hardware faults on illegal memory access.

### 4. Expression-Based ALU Engine
* Custom ALU operations can use expressions or small programs with variables, branches and loops in JSON.
* A hand-rolled tokenizer and Shunting-Yard compiler parses infix mathematical expressions into Reverse Polish Notation (RPN) for high-performance evaluation.
* Flag rules update the `$FLAGS` register using built-in rules (zero, negative, carry addition/subtraction, signed overflow) or your own one-line expressions over `a`, `b`, `c`, `res` and `max_val` (e.g. parity: `(res & 1) == 0`); a branch can test any flag by name or type. See [Custom flags](docs/configurator-guide.md#custom-flags).

### 5. Microcode Control Unit
* CPU execution runs through discrete states: `FETCH`, `DECODE`, `EXECUTE_UOPS`, and `DONE`.
* Instructs the execution engine via a micro-operation list including `copy`, `alu`, `mem_read`, `mem_write`, `port_read`, `port_write`, `coproc_read`, `coproc_write`, `branch`, and `halt`.
* Supports dynamic, strict, bottleneck and additive execution latency modes, including multi-cycle ALU operations.
* Latency overrides mathematically distribute micro-operation execution: compressing multiple side effects into fewer clock cycles (down to a single-cycle execution phase) or padding execution with pipeline stalls to match exact hardware timing specifications.
* Implements vectored hardware interrupts: on trigger, the executor pushes the return PC when an SP register exists and sets PC to the interrupt ID; the handler returns via a normal `RET` instruction, the same as any subroutine call.

### 6. Declarative MMIO Peripherals
* Define functional hardware devices directly in the JSON file.
* Includes state variables, internal registers, and Abstract Syntax Tree (AST) triggers evaluated during system clock ticks or memory read/write events.
* Integrated system hooks for virtual UART terminals, input streams, timer ticks, and co-processor devices.

### 7. Execution Timeline
* The Control Tower records the full machine state (registers, memory, executor, peripherals) before each step, up to the last 1000 steps.
* **STEP BACK** goes one recorded step back; the timeline slider jumps to any recorded point and forward again, and **Latest** returns to the newest state.
* Stepping or running from an earlier point continues from there and drops the later states. Loading a new program clears the timeline.

---

## Project Structure

```text
configs/               Example JSON architectures
diagrams/              Mermaid source diagrams and PNG generator
src/core/              CPU, configuration, assembler, memory and execution engine
src/ui/                Simulator panels, graphical configurator, guided tour,
                       i18n (src/ui/i18n/cs_*.hpp = Czech translations)
src/main.cpp           Simulator entry point (cpu_sim)
src/configurator_main.cpp  Configurator entry point (cpu_configurator)
src/validation_runner.cpp  Headless runner and trace compare (cpu_validate)
src/grader.cpp         Autograder (cpu_grade)
tests/                 Core, configurator, i18n and launcher tests
validation/            Programs and configs used by the CTest validation
benchmarks/            Benchmark programs and run_benchmarks.py (README.cs.md: Czech)
examples/              Example assignment for the autograder, sample programs
web/                   Start page and HTML shell of the browser build
.github/workflows/     build.yml (Linux/Windows/macOS CI), pages.yml (GitHub Pages)
docs/                  Tutorial, configurator guide, workflow, autograder, comparison
README.cs.md           Czech overview
CONFIGURATION.md       Configuration reference (CONFIGURATION.cs.md: Czech overview)
VALIDATION.md          Reproducible simulator validation (VALIDATION.cs.md: Czech)
PROCESSOR_FEATURES.md  Implemented and planned simulator features (Czech)
run_tests.sh, run_validation.sh, run_demo.sh   Shortcuts for ctest, validation, one traced run
```
---

## Reproducible Validation

The `cpu_validate` executable runs a JSON-defined architecture headlessly,
assembles a supplied program, checks expected register values, and can export a
deterministic JSON execution trace. The checked matrix covers 4-bit, 8-bit,
16-bit, Von Neumann, and Harvard configurations.

```bash
./run_validation.sh
```

For a single trace-producing run:

```bash
./run_demo.sh
```

See [VALIDATION.md](VALIDATION.md) ([česky](VALIDATION.cs.md)) for the methodology, observed results,
scope comparison, and model limitations.

Also headless:

* `cpu_validate --compare a.json b.json [--instructions]` finds the first
  difference between two execution traces (see VALIDATION.md).
* `python3 benchmarks/run_benchmarks.py` runs the same programs on several
  configurations and latency modes and writes cycle/CPI tables
  ([benchmarks/README.md](benchmarks/README.md), [česky](benchmarks/README.cs.md)).
* `cpu_grade assignment.json submissions/` grades student programs against
  an assignment's tests ([docs/autograder.md](docs/autograder.md)).

---

## System Diagrams & Visualization

The architecture is documented visually using [Mermaid](https://mermaid.js.org/) (`.mmd`) specifications located inside the `diagrams/` directory. English overviews:
* **`complete.mmd`**: The whole system: configuration, CPU, memory (MMU, TLB, cache, MMIO), ALU, executor, statistics, history, GUI, configurator, language and tour, and the headless tools.
* **`classes.mmd`**: Object relationships and class structure interfaces.
* **`executor.mmd`**: The internal control unit state machine transitions, including trace, pipeline stalls and branch flush.
* **`microop.mmd`**: Micro-operation actions and their effects.

Czech diagrams of single topics: `cpu-architecture`, `cpu-datapath`, `instruction-cycle`, `microoperation-path`, `interrupt-lifecycle`, `mmio-flow`, `memory-topology`, `memory-access` (alignment, MMU/TLB, segments, cache), `assembler-decoder`, `configuration-lifecycle`, `gui-system` (threads, windows, language, tour), `tooling` (`cpu_validate`, trace compare, benchmarks, autograder, assignment mode) and `web-handoff` (browser build: tabs, localStorage, Pages).

### Generating PNG Diagrams
`.png` images are compiled from the `.mmd` sources with the Mermaid CLI (`mmdc`); the PNGs are not kept in the repository.

```bash
npm install -g @mermaid-js/mermaid-cli
./diagrams/generate_images.sh      # renders every diagrams/*.mmd to a PNG next to it
```

---

## Setup & Prerequisites

### Requirements
To compile the project, ensure your development environment has:
* A compiler and CMake toolchain supporting the configured C++26 standard.
* CMake (3.20+).
* SDL2 development libraries.
* OpenGL drivers.
* Network access for CMake FetchContent to obtain nlohmann/json and Dear ImGui on the first build.

### Compilation Steps
1. Clone the repository and navigate to its root directory.
2. Initialize and compile the project using CMake:
   ```bash
   mkdir build
   cd build
   cmake -DCMAKE_BUILD_TYPE=Release ..
   make
   ```
3. This generates the primary binaries inside the build output:
   * `cpu_sim`: The graphic visual sandbox environment.
   * `cpu_configurator`: The graphical CPU configurator (see below).
   * `cpu_validate`: Headless runner and trace comparison (see Reproducible Validation).
   * `cpu_grade`: Autograder for student programs ([docs/autograder.md](docs/autograder.md)).
   * `test_*`: Verification binaries mapping to each core engine component.

### Browser Build (WebAssembly)
`cpu_sim` and `cpu_configurator` also build for the browser with
[Emscripten](https://emscripten.org/) (no SDL2/OpenGL install needed;
Emscripten supplies SDL2 and WebGL2):

```bash
emcmake cmake -S . -B build-web -DCMAKE_BUILD_TYPE=Release
cmake --build build-web --target cpu_sim cpu_configurator
python3 -m http.server 8000 --directory build-web
```

Open `http://localhost:8000/` for a start page linking both apps. The
shipped `configs/` are built into each page; `?config=16bit` picks one.
**Launch Simulator** in the configurator and **Edit in Configurator** in the
simulator hand the current CPU to the other page (through the browser's
localStorage, `?config=@shared`). Each page names its tab, so the hand-off
reuses the tab that already shows the other app (it reloads with the new
CPU) instead of opening a new one every time; a new tab is opened only when
none exists. The configurator asks the browser to confirm before its tab is
replaced or closed with unsaved changes. In the browser the configurator's
**Save**/**Export JSON** also download the file and **Upload JSON...** opens
one from your computer.

The output is static files (`index.html` plus `.html`, `.js`, `.wasm`,
`.data` per app) that any static web host can serve.
`.github/workflows/pages.yml` builds them on every push to `main` and
publishes them on GitHub Pages (`https://<owner>.github.io/<repo>/`). It
needs a one-time switch in the repository: **Settings → Pages → Source:
GitHub Actions**; until then the deploy step fails and nothing is published.

In the browser the CPU steps once per rendered frame instead of on a worker
thread, and window layouts and recent files are not kept between visits.

---

## Language and Guided Tour

The whole UI is available in English and Czech. Pick the language in the **Language**
box (Control Tower in the simulator, top bar in the configurator); the first start
follows the browser or system locale and the choice is remembered. Texts are written
in English in the code and looked up in the Czech tables in `src/ui/i18n/cs_*.hpp`
(`T("English text")`, `Tf("... {} ...", value)`); `tests/test_i18n.cpp` checks that a
translation keeps its placeholders and ImGui IDs. Window titles keep a language-
independent ID (`Title###Name`), so docking does not depend on the language; an
`imgui.ini` written before that is rebuilt once at start-up.

A guided tour (also Czech/English, switchable in its bubble) walks through the
simulator windows and the configurator tabs on the first visit. Skipping or finishing
is remembered (browser localStorage, or `~/.config/cpu_sandbox/tour.txt`); the **Tour**
button (Control Tower, configurator top bar) or `?tour=1` in the browser replays it.
The simulator tour can load a sample program for you; on a processor it does not fit
it says so.

---

## Graphical Configurator

New here? Build your first CPU in 30 minutes with the [tutorial](docs/tutorial-first-cpu.md). See also the [configurator guide](docs/configurator-guide.md) and [processor configuration workflow](docs/configurator-workflow.md). For running and debugging programs, see the [simulator guide](docs/simulator-guide.md); for a manual QA pass, see the [UX verification checklist](docs/ux-verification.md).

`cpu_configurator` is a graphical editor for CPU configurations. Instead of
hand-editing JSON, you fill in forms and it writes the configuration file
for you:

```bash
./cpu_configurator                  # start with a blank valid template
./cpu_configurator ../configs/8bit.json   # open an existing configuration
```

* **Top bar:** file path with Open / Save / Save As, Undo / Redo, New and the
  **Tour** button, preset buttons for the shipped configurations (`tiny4`,
  `8bit`, `8bit_harvard`, `16bit`, `16bit_lab`), Export JSON,
  **Launch Simulator**, and the theme, **Language** and UI-scale boxes.
* **Tabs:** System, Registers (including recursive sub-registers with
  offset or mask slicing), Memory, ALU (flags and operations, including the
  `program` mini-language), Instructions (encoding and microcode),
  Problems, Peripherals (including graphical AST hook blocks), and a raw JSON
  view/edit tab.
* **Validation:** the edited document is validated live with the same
  `Config::from_json()` + `validate()` rules the simulator uses. The
  status line shows whether the configuration is valid; Export and Launch
  are blocked while it is invalid.
* **ALU inputs are automatic:** an ALU operation's `a`, `b`, `c` are
  bound at run time by the microcode `alu` action of the instruction
  that uses the operation (its `a`/`b`/`c` arguments; the result width
  comes from its `out`). They are not declared in the ALU tab.
* **Latency mode lives on the instruction, not on the ALU operation:**
  an ALU operation only has a `latency` in cycles. Each instruction has
  a `latency` and a `latency_mode` (`dynamic` / `strict` / `bottleneck` /
  `additive`); with no latency set the mode is ignored and the loader
  forces dynamic. The Instructions tab explains the selected mode in
  plain words and warns when it is ignored.
* **Instruction preview:** the Instructions tab shows the selected
  instruction as assembly (`ADD dest, src`), its encoding, a table of
  its micro-ops with inputs, outputs and cycle counts, the effective
  latency under the selected mode, and only the two latency warnings.
  Anything else wrong with the instruction is reported exactly once,
  with a fix, in the Problems list below the preview.
* **Guided micro-op editor:** pick a micro-op's Action and the editor
  shows exactly the arguments that action needs, each as its own
  field. The ALU `op` is a combo of the defined ALU operations and
  operand values are picked from a select of the valid references for
  that slot (encoding operands, registers, literals via a
  `# (literal...)` entry, `Custom...` for free text). Writable slots
  offer only writable targets. Changing the Action drops arguments
  that do not belong to the new action and prefills missing required
  ones with their first valid option. Field labels sit above their
  combos; an unset optional argument shows `(not set)` with no empty
  box underneath. The microcode panes size to their content, so the
  outer instruction editor scrolls instead of the inner boxes.
* **Custom flags:** on the ALU tab a flag can have an `Expression` (a one-line
  expression over `a`, `b`, `c`, `res`, `max_val`, e.g. `(res & 1) == 0` for
  parity); an operation updates the flag when it lists it in its flag rules
  (`P = x`), and a branch micro-op can test it by name or type. **+ Add flag**
  gives the new flag the first free bit and an unused name. Details and an
  example: [configurator guide](docs/configurator-guide.md#custom-flags).
* **Sub-register bit bar:** a register with sub-registers shows where
  they sit inside it (bit 0 on the right, grey where nothing is
  covered, red where two sub-registers overlap), and a new
  sub-register starts at the first free bit.
* **Peripheral hook blocks:** each `on_read`, `on_write` and
  `tick_behavior` hook has a Blocks/Text toggle (default Blocks).
  Blocks view is a Scratch-style editor: coloured, rounded blocks
  (orange `if`, blue `assign`, green `call`) with their fields
  inline; `if` blocks are C-shaped, with their then/else lists
  nested inside. Drag a block by its header to move it between
  lists (a yellow insertion line shows the drop position), or drag
  a type in from the palette at the top of the hook editor; click a
  palette button to append a node. Move, remove and "+ Add node"
  controls stay as fallbacks. Text view is the pretty-printed JSON
  box; both edit the same JSON. Parameters, internal state and
  registers stay as text forms. Multiline text boxes are taller
  throughout.
* **Problems:** under the selected instruction's preview, a Problems
  list shows everything wrong with that instruction, each as a problem
  line followed by a concrete fix naming the field and value to change
  (e.g. `encoding[0] is 6, but the opcode is 5` -- `Set "encoding":
  [5, ...] so the first element equals "opcode"`). A Problems tab
  lists all problems in the document grouped by area (System /
  Registers / ALU / Instructions / Memory / Peripherals), and the top
  status line summarizes the count and the first problem. The checks
  mirror the loader's validation rules (`src/ui/config_diagnostics.hpp`).
* **Undo / redo and confirmations:** every edit is undoable (up to 50
  steps): Ctrl+Z to undo, Ctrl+Shift+Z / Ctrl+Y to redo, with Undo /
  Redo buttons in the top bar. Every Remove button asks first, and
  opening a file or closing the window with unsaved changes asks first
  too.
* **Clickable Problems and filters:** each problem row jumps to the tab
  and item it belongs to. The instruction, register, ALU-operation and
  peripheral lists have a name filter with an "N of M" count, and
  instruction rows show "NAME (opcode N, M uops)".
* **Duplicate, shortcuts, recent files:** Duplicate next to Remove
  copies the selected item (fresh opcode/code for instructions and ALU
  operations). Ctrl+S saves, Ctrl+D duplicates the selected item in the
  active tab. The last 8 files are clickable buttons under Open.
* **Tooltips and examples:** a grey "(?)" after the trickiest fields
  explains it in one sentence. "Insert example peripheral" adds a small
  declarative timer; "Insert example hook" adds the MathCoProcessor-style
  sample to a hook.
* **Window and readability:** default window 1600x1000, with a UI scale
  combo (0.9x / 1.0x / 1.25x / 1.5x) in the top bar, persisted with the
  recent files in `~/.config/cpu_configurator/settings.txt`. Single-line
  fields have a fixed, compact width instead of stretching across the window.
* **Round-trip:** the configurator edits the JSON document itself, so a
  loaded file saved untouched keeps its content (values, hex strings such
  as `"0x2000"`, nested sub-registers and raw peripheral JSON). Saving
  re-serializes with 2-space indentation, which normalizes key order and
  line breaks.

Two-way launch: **Launch Simulator** in the configurator saves the current
configuration and starts `cpu_sim` with it; **Edit in Configurator** in the
simulator's Control Tower starts `cpu_configurator` with the configuration
the simulator loaded. Both buttons look for the sibling binary next to the
running executable and report a clear message when it has not been built
yet.

There is at most one simulator window and one configurator window: each app
records its process id in `~/.config/cpu_sandbox/<program>.pid`, and a launch
first ends the previous instance of the app it starts (only when the process
behind the recorded id really is that program). If that window is a
configurator with unsaved changes, the first click only warns and a second
click replaces it anyway. (The browser build reuses the named tab instead; see
above.)

---

## Operating the Simulator

### Loading an Architecture Configuration
Start the GUI executable by passing the relative path to an architecture configuration file:
```bash
./cpu_sim ../configs/8bit.json
```

### Visual Interface Guide
Once loaded, the graphical workspace organizes execution monitoring into specialized windows:

* **Control Tower:** Run, pause, step by instruction or micro-op, step back, reset, the timeline slider, execution mode and speed, plus execution statistics (cycles, instructions, micro-ops, CPI, memory reads/writes) and the recent execution trace. It also shows the loaded configuration file, an **Edit in Configurator** button, the **Tour** button, and the theme and **Language** selectors.
* **System Schematic:** A block diagram of the whole machine (control unit, registers, ALU, memory, peripherals) with the address, data and instruction buses. The active path lights up and fades slowly; clicking a block focuses its panel. Mouse wheel zooms, right-drag pans, **Fit** recentres.
* **Micro-op Pipeline:** Highlights the current microcode step in the control unit pipeline. Visualizes active register arguments, instruction bit layouts, the active execution latency mode (Strict, Bottleneck, Additive, or Dynamic), and provides a visual progress bar indicating elapsed execution clock cycles against structural targets.
* **Live Assembler:** Allows you to write and modify custom assembly programs on the fly. The built-in reference table displays mnemonic formats and expected parameter types derived from the loaded schema. Live Assembler, Program Execution and Micro-op Pipeline share one tabbed area (in this order) in the default layout.
* **Program Execution:** The loaded program as instructions, with breakpoints.
* **Register File:** Monitors runtime values in hexadecimal, decimal, and bitwise forms across all physical registers and virtual sub-registers.
* **Memory & Flash ROM Explorers:** Visualizes active code memory and data memory addresses. Addresses pointing to the current Program Counter (PC) are highlighted automatically. The memory explorer also sets read/write watchpoints.
* **Stack Frame Explorer:** The stack from the stack pointer with call depth.
* **I/O Peripherals:** Features interactive hardware displays, terminal output panels for mapped console UARTs, and live register state tables for declaratively modeled hardware coprocessors.

---

## Verification & Testing

Each primary module has a dedicated verification suite under the testing pipeline. You can run individual tests to observe isolation logs and verify behaviors:

* **Config Parser Suite (`test_config_parser`):** Ensures correct recursive decoding of custom JSON configuration schemas.
* **Register Alias Suite (`test_register_file`):** Validates bitwise read/write integrity across complex masked sub-register slices.
* **Segment Isolation Suite (`test_memory`):** Confirms that segment violation faults are triggered when unauthorized reads, writes, or execution sweeps are performed.
* **Assembler Validation (`test_assembler`):** Tests multi-pass compilation, variable instruction layouts, and symbolic label resolution.
* **Decoder Pipeline Suite (`test_decoder`):** Verifies binary parsing, bitfield extraction, and safety handling of invalid register indices.
* **Integrated CPU Suite (`test_cpu_integration`):** Simulates complex multi-cycle program execution, declarative peripheral handshakes, and hardware stack-saving ISR cycles.

The suite also covers configurator previews, diagnostics, editors, undo history and settings, the execution statistics and history (`test_debug_features`, `test_history`), the assignment lock (`test_assignment_lock`), the Czech translation tables (`test_i18n`), the tour progress file (`test_tour_progress`), the single-instance launcher (`test_app_launcher`), the validation programs and trace comparison, the benchmarks, and the autograder examples. To execute all registered tests, run the following command within your build directory:
```bash
ctest --output-on-failure
```
