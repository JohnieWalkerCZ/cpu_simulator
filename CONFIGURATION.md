# Configuration Options for the CPU Sandbox Simulator

This document details the structure and meaning of the JSON configuration files used to define custom CPU architectures for the Modular CPU Sandbox simulator. By modifying these JSON files, you can define everything from the fundamental bus widths and register sets to complex instruction formats and even the behavior of memory-mapped I/O peripherals.

---

## 1. Top-Level Structure

The root of each configuration file is a JSON object containing the primary architectural parameters.

```json
{
  "name": "ExampleISA",
  "data_bus": { ... },
  "address_bus": { ... },
  "memory": { ... },
  "registers": { ... },
  "alu": { ... },
  "instruction_set": { ... },
  "peripherals": [ ... ]
}
```

### 1.1. `name`
*   **Type:** `string`
*   **Description:** A human-readable identifier for the simulated CPU architecture. This name is primarily for informational purposes.

### 1.2. `data_bus`
*   **Type:** `object`
*   **Description:** Defines the primary data bus width for the architecture.
    *   **`width`** (`integer`): The native data width in bits. Must be a multiple of `4` between `4` and `128` (no longer restricted to powers of two).
        *   *Impact:* This is a fundamental setting that influences many other parts of the CPU:
            *   The default width for ALU operations.
            *   The size of individual memory words fetched by default.
            *   The width of immediate operands that are not explicitly sized (e.g., `imm8`, `imm16`).
            *   The default width for general register reads/writes if not otherwise specified by the register definition.

### 1.3. `address_bus`
*   **Type:** `object`
*   **Description:** Defines the width of the CPU's address bus.
    *   **`width`** (`integer`): The address bus width in bits. Must be a multiple of `4` between `4` and `128`.
        *   *Impact:* This determines the maximum amount of physical memory the CPU can address. For example, a 16-bit address bus allows for `2^16 = 65,536` unique addresses. It also dictates the size of fields specified as `"address"` in instruction encodings.

---

## 2. Memory Architecture & Segmenting

The `memory` object defines the memory map, size, and access policies.

### 2.1. `memory`
*   **Type:** `object`
*   **Description:** Defines the memory subsystem parameters.
    *   **`size`** (`integer`): The total size of the primary data memory in bytes. This defines the upper bound of the addressable memory space (e.g., `2^address_bus_width`).
    *   **`architecture`** (`string: `"von_neumann"` | `"harvard"`):
        *   `"von_neumann"` (Default): A single memory space is used for both instructions and data.
        *   `"harvard"`: A separate instruction memory space (ROM) is maintained alongside the data memory. Writes to instruction memory are disallowed in Harvard mode, and reads from instruction memory use a dedicated path if available.
    *   **`endianness`** (`string: `"little"` | `"big"`):
        *   `"little"` (Default): The least significant byte is stored at the lowest memory address.
        *   `"big"`: The most significant byte is stored at the lowest memory address.
        *   *Impact:* Affects how multi-byte values (e.g., 16-bit registers or immediate values) are laid out in memory.
    *   **`segments`** (`array` of `MemorySegmentDef` objects):
        *   *Description:* Defines specific regions within the total memory space with distinct access permissions. If this array is empty, a single default segment spanning the entire memory size is created with read, write, and execute permissions.
        *   *See `MemorySegmentDef` below.*

### 2.2. `MemorySegmentDef`
*   **Type:** `object`
*   **Description:** Defines a contiguous block of memory with specific access rules.
    *   **`name`** (`string`): A human-readable name for the segment (e.g., `"ROM"`, `"RAM"`, `"STACK"`).
    *   **`start`** (`string` or `integer`): The starting memory address of the segment. Can be specified in decimal or hexadecimal (e.g., `"0x0000"`). Supports the configured address width, up to 128 bits.
    *   **`end`** (`string` or `integer`): The ending memory address of the segment. Can be specified in decimal or hexadecimal. Supports the configured address width, up to 128 bits.
    *   **`R`** (`boolean`): If `true`, read access is permitted within this segment.
    *   **`W`** (`boolean`): If `true`, write access is permitted within this segment.
    *   **`X`** (`boolean`): If `true`, execute access is permitted within this segment.
        *   *Impact:* The simulator checks these permissions on every memory read, write, or instruction fetch. Violations will halt the CPU and generate a specific error message.

---

## 3. Registers

The `registers` object defines all the registers accessible to the CPU, categorized into general-purpose and special-purpose registers.

### 3.1. `registers`
*   **Type:** `object`
*   **Description:** Container for all register definitions.
    *   **`general_purpose`** (`array` of `RegisterDef` objects): Registers typically used for data manipulation.
    *   **`special`** (`array` of `RegisterDef` objects): Registers with specific roles tied to CPU control or functionality (e.g., PC, SP, Flags).

### 3.2. `RegisterDef`
*   **Type:** `object`
*   **Description:** Defines a single register.
    *   **`name`** (`string`): The unique identifier for this register. This is used in assembly code and internally by the simulator.
    *   **`width`** (`integer`): The bit-width of this register.
    *   **`initial`** (`integer`): The value the register should be initialized to upon CPU reset. Supports values up to the register width (128 bits).
    *   **`role`** (`string`, optional): Assigns a special role to the register. Supported roles include:
        *   `"program_counter"` or `"pc"`: The instruction pointer.
        *   `"stack_pointer"` or `"sp"`: Points to the current top of the stack.
        *   `"status_flags"` or `"flags"`: Holds condition flags (Zero, Carry, Overflow, etc.).
        *   *Impact:* Registers with specific roles are used by the Executor for automatic stack operations, PC incrementing, and flag checking in conditional branches.
    *   **`is_coproc`** (`boolean`, optional, default: `false`): Marks this register as belonging to a coprocessor.
    *   **`coproc_id`** (`integer`, optional): Identifies the coprocessor unit if `is_coproc` is true.
    *   **`coproc_reg_id`** (`integer`, optional): Identifies the specific register within the coprocessor unit.
    *   **`sub_registers`** (`array` of `RegisterDef` objects, optional): Allows defining aliases or slices of the parent register. These are hierarchical. See below for detailed sub-register configuration.

### 3.3. `RegisterDef` (for `sub_registers`)
When defining sub-registers, the following properties are particularly important:
*   **`name`** (`string`): The name of the alias/slice.
*   **`width`** (`integer`): The bit-width of this alias.
*   **`offset`** (`integer`, optional): If specified, this sub-register represents a contiguous slice starting at the given bit offset from the parent's beginning. The `width` determines how many bits are taken from this offset.
*   **`mask`** (`string` or `integer`, optional): If specified, this sub-register represents a set of disjoint bits within the parent register. The `mask` defines which physical bits are included in the alias. The `width` of the sub-register must be equal to the number of set bits in the `mask`. When writing to a masked sub-register, only the bits specified by the mask in the parent register are affected.

---

## 4. ALU & Status Flags

The `alu` object configures the Arithmetic Logic Unit's operations and how status flags are managed.

### 4.1. `alu`
*   **Type:** `object`
*   **Description:** Contains definitions for ALU operations and status flags.
    *   **`flags`** (`array` of `FlagDef` objects): Defines the bits within the `$FLAGS` register.
    *   **`operations`** (`array` of `ALUOp` objects): Defines the available ALU operations.

### 4.2. `FlagDef`
*   **Type:** `object`
*   **Description:** Defines a single status flag.
    *   **`name`** (`string`): The short name for the flag (e.g., `"Z"`, `"C"`, `"N"`). This is used in assembly mnemonics like `JZ` (Jump if Zero).
    *   **`bit`** (`integer`): The bit position (0-indexed) within the `$FLAGS` register where this flag resides.
    *   **`type`** (`string`, optional): A semantic label for the flag (e.g., `"zero"`, `"carry"`, `"overflow"`, `"negative"`, or your own such as `"parity"`). A `branch` micro-op can name a flag by `name` or by `type` in its `condition`.
    *   **`expression`** (`string`, optional): A custom one-line expression that gives the flag's value; the flag is set when it is non-zero. It may use `a`, `b`, `c` (the ALU inputs), `res` (the result) and `max_val` (all ones in the operand width), and the same operators as ALU expressions (arithmetic, bitwise, shifts, comparisons, `&&`, `||`, `!`). Example: `"(res & 1) == 0"` (parity), `"res > a"`, `"((a & 15) + (b & 15)) > 15"` (half carry). The expression replaces the built-in rule, but a flag is only ever changed by an operation that lists it in its `flag_rules` (the value of that rule is then ignored, e.g. `"P": "x"`). Unknown names in the expression make the configuration invalid.

### 4.3. `ALUOp`
*   **Type:** `object`
*   **Description:** Defines a single ALU operation.
    *   **`name`** (`string`): The identifier for this ALU operation (e.g., `"ADD"`, `"SUB"`, `"AND"`). This name is used in microcode `"alu"` actions.
    *   **`code`** (`integer`, optional): A numeric code. Currently unused by the simulator but could be used for future instruction encoding schemes.
    *   **`expression`** (`string`): The core arithmetic or logical calculation for this operation. It takes operands `a`, `b`, and `c` (where `c` is typically unused) and produces a result. Examples: `"a + b"`, `"a - b"`, `"a & b"`, `"~a"`. Required unless `program` is given. Besides the arithmetic, bitwise and shift operators, expressions also support comparisons (`==`, `!=`, `<`, `<=`, `>`, `>=`) and logical operators (`&&`, `||`), which evaluate to `1` (true) or `0` (false).
    *   **`program`** (`array` of `string` or `string`, optional): An alternative to `expression` for operations that need more than a single expression, e.g. loops. The program is written in a tiny C-like mini-language (see 4.4 below) and executes atomically: from the programmer's point of view the whole program behaves as one ALU operation. May be given either as an array of source lines or as a single string with newlines. When `program` is present, `expression` may be omitted.
    *   **`flag_rules`** (`object`, optional): Maps flag names to their evaluation logic for this specific operation.
        *   Keys are flag names (must match names defined in `alu.flags`).
        *   Values can be:
            *   A semantic type string corresponding to built-in evaluation logic:
                *   `"result_zero"`: Evaluates to `true` if the final operation output is equal to 0.
                *   `"result_negative"`: Evaluates to `true` if the operation output's sign bit is active.
                *   `"carry_add"`: Sets if an unsigned carry-out occurs during addition.
                *   `"carry_sub"`: Sets if an unsigned borrow occurs during subtraction.
                *   `"overflow_add"`: Sets if a signed overflow occurs during addition.
                *   `"overflow_sub"`: Sets if a signed overflow occurs during subtraction.
            *   An empty string (`""`) or absent value: Indicates the flag is not affected by this operation.
            *   A custom expression string (e.g., `"!(res & 1)"`): A boolean expression evaluated to determine the flag's state for this operation, with the variables `a`, `b`, `c`, `res` and `max_val` (see `expression` above). A flag with its own `expression` ignores this value.
    *   **`latency`** (`integer`, optional, default: `1`): The number of clock cycles this operation takes to complete. Used to introduce stalls in the microcode pipeline.

### 4.4. ALU mini-language (`program`)

When a single expression is not enough, an `ALUOp` may define `program`: a short program that can use local variables, conditionals and loops. The program runs to completion inside one ALU invocation, so the operation still appears atomic to the simulated program (its visible `latency` is governed by the op's `latency` field as usual).

**Statements:**
*   `name = expr;` — assignment (variables are created on first assignment).
*   `if (expr) { ... } else { ... }` — conditional (`else` is optional).
*   `while (expr) { ... }` — loop while the condition is non-zero.
*   `for name in expr..expr { ... }` — loop with `name` counting from the first expression (inclusive) to the second (exclusive).
*   `return expr;` — ends the program and sets the operation result.
*   `// comment` — line comment.

**Expressions** use the same syntax as `expression` (Section 4.3), extended with multi-character variable names. In addition to the operands `a`, `b`, `c`, programs can read `width` (the operation width in bits). A program without `return` yields `0`. To protect against infinite loops, execution is capped at 1,000,000 steps and aborts with a diagnostic error when exceeded. Intermediate values are computed at full precision; only the final result is masked to the operation width.

**Example** — shift-and-add multiplication (the algorithm used by hardware multipliers):
```json
{
  "name": "MUL", "code": 20,
  "program": [
    "acc = 0;",
    "for i in 0..width {",
    "  if ((b >> i) & 1) { acc = acc + (a << i); }",
    "}",
    "return acc;"
  ],
  "flag_rules": { "Z": "result_zero" },
  "latency": 1
}
```

---

## 5. Instruction Set Architecture & Microcode

The `instruction_set` object defines the machine code and execution flow for the CPU.

### 5.1. `instruction_set`
*   **Type:** `object`
*   **Description:** Container for all instruction definitions.
    *   **`instructions`** (`array` of `Instruction` objects): Defines each individual instruction.
    *   **`opcode_width`** (`integer`, optional): Number of leading opcode bits in every instruction. Defaults to 8 bits (or the data-bus width for buses below 8 bits). It must be between 1 and 16 and no wider than the data bus.

### 5.2. `Instruction`
*   **Type:** `object`
*   **Description:** Defines a single machine instruction.
    *   **`name`** (`string`): The mnemonic used for this instruction in assembly code (e.g., `"MOV"`, `"ADD"`, `"HLT"`).
    *   **`opcode`** (`integer`): The primary numeric opcode for this instruction.
    *   **`latency`** (`integer`, optional, default: `-1`): Sets the baseline clock cycle budget for the `EXECUTE_UOPS` phase. Used in tandem with `latency_mode`.
    *   **`latency_mode`** (`string`, optional, default: `"dynamic"`): Governs how instruction-level latency interacts with internal micro-operations and multi-cycle ALU functional units. Supported behaviors:
        *   `"dynamic"`: Standard sequential mode. The instruction execution phase runs micro-operations sequentially, respecting ALU operation latency and ignoring instruction-level `latency`.
        *   `"strict"` (or `"fixed"`): Enforces a rigid execution window of exactly `latency` cycles. If there are too many micro-ops, multiple operations are compressed and executed simultaneously in single clock cycles to fit the budget. If there are too few, execution stretches and padding cycles are automatically inserted.
        *   `"bottleneck"` (or `"max"`): Emulates a realistic variable-latency pipeline. The execution phase takes the maximum of either the instruction `latency` threshold or the cumulative cycle durations of the underlying micro-operations and stalled ALU units.
        *   `"additive"`: Appends the instruction-level `latency` value as static structural or write-back overhead cycles that run directly after the dynamic micro-operation sequence has fully completed.
    *   **`encoding`** (`array`): Defines how the instruction is laid out in binary. It is a sequence of tokens representing different parts of the instruction's bitstream.
        *   `integer` (>= 0): Represents a literal field. The value is directly encoded. The first literal token typically represents the instruction's opcode. Subsequent literals are often fixed bit fields.
        *   `string` representing a register token:
            *   `"dest"`: A destination register operand.
            *   `"src"`: A source register operand.
            *   `"addr_reg"`: A register used as a memory address.
        *   `string` representing an immediate token:
            *   `"imm8"`: An 8-bit immediate value.
            *   `"imm16"`: A 16-bit immediate value.
            *   `"address"`: An immediate value whose width is determined by the `address_bus.width`.
            *   `"offset"`: Typically an 8-bit signed offset.
            *   `"imm"`: A generic immediate value, defaulting to 8 bits.
        *   *Impact:* The sequence and type of tokens determine the instruction's binary format and how operands are extracted by the decoder. The assembler uses this to match assembly mnemonics and operands to the correct binary encoding. The leading opcode uses `instruction_set.opcode_width`; later literal fields are fixed at 4 bits, and a packed instruction cannot exceed 128 bits; an `address` field must leave room for its opcode.
    *   **`microcode`** (`array` of `MicroOp` objects): A sequence of low-level operations that constitute the execution of this instruction. The executor processes these operations one by one.
        *   *See `MicroOp` below.*

### 5.3. `MicroOp`
*   **Type:** `object`
*   **Description:** Defines a single microcode operation.
    *   **`action`** (`string`): The type of action to perform. Supported actions:
        *   `"copy"`: Copy data from a source to a destination.
        *   `"alu"`: Perform an ALU operation.
        *   `"mem_read"`: Read data from memory.
        *   `"mem_write"`: Write data to memory.
        *   `"port_read"`: Read from an I/O port.
        *   `"port_write"`: Write to an I/O port.
        *   `"coproc_read"`: Read from a coprocessor register.
        *   `"coproc_write"`: Write to a coprocessor register.
        *   `"branch"`: Perform a conditional or unconditional jump.
        *   `"halt"`: Stop CPU execution.
    *   **`args`** (`object`): A map of key-value pairs providing arguments specific to the `action`. Argument names and meanings depend on the `action` type:
        *   **General arguments:**
            *   `"source"` / `"dest"` / `"out"`: The operand to read from/write to. Can be register names (e.g., `"$R0"`, `"$PC"`, `"$SP"`, `"$FLAGS"`), memory access via register (`"@dest"` where `dest` is a register token from the instruction encoding), or literal values (`"#42"`).
            *   `"a"`, `"b"`, `"c"`: Operands for ALU operations.
            *   `"addr"`: Memory address for memory access operations.
            *   `"data"`: Data value for memory/port/coproc writes.
            *   `"op"`: Name of the ALU operation to execute (must match an `ALUOp.name`).
            *   `"update_flags"` (`"true"`/`"false"`): If `"true"`, the ALU operation's flag results will be written to the `$FLAGS` register.
            *   `"condition"`: For `"branch"` actions, specifies the flag condition (e.g., `"Z"`, `"!Z"`, `"C"`, `"O"`).
            *   `"target"`: The address for branch operations.
            *   `"relative"` (`"true"`/`"false"`): If `"true"` for branches, the target is relative to the current PC.
            *   `"cp"`: Coprocessor ID for coproc operations.
            *   `"reg"`: Coprocessor register ID for coproc operations.
            *   `"port"`: I/O port number.
        *   **Operand Resolution:** Values in `args` can refer to:
            *   Literal constants: Prefixed with `#` (e.g., `"#42"`, `"#1"`). Special literals like `"#WORD_SIZE"` and `"#ADDR_SIZE"` are supported.
            *   Special registers: Prefixed with `$` (e.g., `"$PC"`, `"$SP"`, `"$FLAGS"`, `"$NEXT_PC"`).
            *   Instruction operands: Prefixed with `@` (e.g., `"@dest"`, `"@imm8"`). These refer to operands decoded from the instruction bitstream based on the `encoding` field.
        *   *Impact:* The microcode defines the step-by-step behavior of each instruction, enabling complex instruction logic and efficient pipeline utilization.

---

## 6. Declarative MMIO Peripherals

The `peripherals` array allows defining custom hardware components that interact with the CPU via memory-mapped I/O (MMIO).

### 6.1. `PeripheralDef`
*   **Type:** `object`
*   **Description:** Defines a single peripheral device.
    *   **`name`** (`string`): A unique name for this peripheral.
    *   **`type`** (`string`): The type of peripheral. Supported types include:
        *   `"text_display"`: Simulates a simple serial console output.
        *   `"grid_display"`: A single-colour LED matrix (see 6.1.1).
        *   `"color_display"`: A pixel display with a selectable colour format (see 6.1.1).
        *   `"input"`: Renders a host key-press input widget in the UI.
        *   `"declarative"`: A highly flexible peripheral whose behavior is defined by AST logic.
        *   **Note:** `"text_display"`, `"grid_display"`, `"color_display"` and `"declarative"` are wired into the memory-mapped I/O bus (via `Memory::map_io_region`), so a running program reads/writes them at `address_start`-`address_end`. `"input"` currently exists only as a UI widget in the I/O Peripherals panel (backed by local UI state) and is not yet connected to CPU memory reads/writes.
    *   **`address_start`** (`string` or `integer`): The starting MMIO address for this peripheral. Supports the configured address width.
    *   **`address_end`** (`string` or `integer`): The ending MMIO address for this peripheral. Supports the configured address width.
    *   **`parameters`** (`object`, optional): A key-value map of configuration parameters for certain peripheral types (e.g., `"width"` for a `"grid_display"`; see 6.1.1).
    *   **`registers`** (`array` of `PeripheralRegisterDef` objects, optional): Defines memory-mapped registers within the peripheral.
    *   **`internal_state`** (`object` of key-value pairs, optional): Defines internal hardware state variables for `"declarative"` peripherals.
    *   **`tick_behavior`** (`json` array, optional): AST logic executed on each CPU clock cycle (for `"declarative"` peripherals).

### 6.1.1. Display peripherals (`grid_display`, `color_display`)
A store to the mapped address draws; a load returns what was stored. Parameters are strings or integers.

**`grid_display`** - one LED per address, address = `address_start + y*width + x`; any non-zero value lights the LED.

| Parameter | Default | Meaning |
|---|---|---|
| `width` | `8` | LEDs per row (the number of rows follows from the address range) |
| `color` | `"#32FF32"` | colour of a lit LED as `#RRGGBB`; an unlit LED is the same colour at 12 % brightness |

**`color_display`** - a pixel display.

| Parameter | Default | Meaning |
|---|---|---|
| `width`, `height` | `8`, `8` | size in pixels, 1-256 each |
| `format` | `"RGB565"` | pixel format, see below |
| `mode` | `"pixels"` | `"pixels"` or `"registers"`, see below |
| `scale` | automatic | screen pixels per display pixel (UI only) |

*Pixel formats.* `RGB332`, `RGB444`, `RGB565`, `RGB888` (digits = bits of R, G, B), `GRAY<n>` (an n-bit grey level), or any list of channels written most significant first, such as `"R5G6B5"` or `"B8G8R8"` (the order is free; `R`, `G`, `B`, or a lone `Y` for grey; 1-8 bits each, at most 32 bits in total; case-insensitive). Each channel is scaled to 8 bits for display.

*`"pixels"` mode.* One data word per pixel, `address_start + y*width + x`; the low bits of the stored word are the pixel value. The format must fit in one data word (`RGB888` does not on a 16-bit machine) and the address range must hold `width*height` addresses.

*`"registers"` mode.* Five registers, so any size and format works (needs only `address_start`-`address_start + 4`):

| Offset | Register | Meaning |
|---|---|---|
| 0 | `X` | column |
| 1 | `Y` | row |
| 2 | `COLOR` | colour bits 15..0 |
| 3 | `COLOR_HI` | colour bits 31..16 |
| 4 | `CMD` (write) | `1` plot pixel (X, Y), `2` fill with the colour, `3` clear |

A plot outside the display is ignored. Hovering a pixel in the UI shows its coordinates and raw value. Reset clears the display. Examples: `examples/grid_display_16bit_lab.asm`, `examples/color_display_16bit_lab.asm` (pixels, RGB565) and `examples/color_canvas_16bit_lab.asm` (registers, RGB888), all for `configs/16bit_lab.json`.

### 6.2. `PeripheralRegisterDef`
*   **Type:** `object`
*   **Description:** Defines a single MMIO register within a peripheral.
    *   **`name`** (`string`): The name of the register (used in AST logic).
    *   **`offset`** (`integer`): The offset from the peripheral's `address_start` to this register. Parsed as an integer offset.
    *   **`size_bytes`** (`integer`, optional, default: `1`): The size of the register in bytes.
    *   **`access`** (`string`, optional, default: `"rw"`): Defines read/write permissions (e.g., `"r"`, `"w"`, `"rw"`).
    *   **`initial`** (`integer`): The reset value of the register.
    *   **`on_read`** (`json` array, optional): AST logic executed when this register is read. The current register value is available as `value` in the AST context.
    *   **`on_write`** (`json` array, optional): AST logic executed when this register is written to. The written value is available as `value` in the AST context.

### 6.3. AST Logic Structure (for `on_read`, `on_write`, `tick_behavior`)
The AST (Abstract Syntax Tree) logic is represented as a JSON array of nodes. Each node is an object with a `"type"` field. Supported node types:

*   **`"if"`**: Conditional execution.
    *   `"condition"` (`string`): An expression to evaluate.
    *   `"then"` (`array`): AST nodes to execute if the condition is true.
    *   `"else"` (`array`, optional): AST nodes to execute if the condition is false.
*   **`"assign"`**: Assigns a value to a variable.
    *   `"target"` (`string`): The name of the variable (register, internal state, or `value` from context) to assign to.
    *   `"expr"` (`string`): The expression to evaluate for the new value.
*   **`"call"`**: Calls a built-in function or method.
    *   `"func"` (`string`): The name of the function to call (e.g., `"trigger_interrupt"`, `"sys_write"`, `"host_print"`).
    *   `"args"` (`array` of `string`, optional): Arguments for the function, each being an expression.

#### Expression Syntax
The expressions used in `"condition"`, `"expr"`, and function arguments follow a C-like syntax:
*   **Operators:** `+`, `-`, `*`, `/`, `%`, `&`, `|`, `^`, `<<`, `>>`, `==`, `!=`, `>=`, `<=`, `>`, `<`, `&&`, `||`, `!`, `~` (unary).
*   **Primary Expressions:**
    *   Literals (decimal, hex `0x...`, binary `0b...`)
    *   Function calls usable anywhere inside an expression, returning a value: `sys_read(addr)` (reads a byte from CPU memory) and `host_pop_char()` (pops one buffered host input character via the peripheral's `host_pop_` hook). These are distinct from the `"call"` AST node type above, which invokes side-effecting functions (`trigger_interrupt`, `sys_write`, `host_print`) and discards any return value.
    *   Identifiers (register names, internal state names, `value` context)
    *   Parenthesized expressions `(...)`

---

## 7. Graphical Configurator

The `cpu_configurator` binary (`cmake --build build --target cpu_configurator`) is a graphical editor for these JSON files. It edits the JSON document directly in forms, so values that the loader would otherwise normalize (hex strings such as `"0x2000"`, nested `sub_registers`, raw peripheral AST JSON) are preserved as written.

*   Start it with no argument for a blank, valid template, or pass a configuration file to open it: `./cpu_configurator ../configs/8bit.json`.
*   Preset buttons load the shipped configurations from `configs/`.
*   Tabs cover System, Registers, Memory, ALU, Instructions, Peripherals, and a raw JSON view (edit the text, press Apply to replace the document).
*   The document is validated live with the same rules as the simulator (`Config::from_json()` + `validate()`). Export JSON and Launch Simulator are blocked while the configuration is invalid.
*   ALU inputs are automatic: an ALU operation's `a`, `b`, `c` are bound at run time by the microcode `alu` action of the instruction that uses it (its `a`/`b`/`c` arguments; the result width comes from its `out`). The latency *type* (mode) is likewise not an ALU property: an ALU operation only has a `latency` in cycles, while each instruction has a `latency` and a `latency_mode`. With no instruction latency set the mode is ignored and the loader forces dynamic mode; the Instructions tab explains the selected mode in plain words and warns when it is ignored.
*   The Instructions tab shows a preview of the selected instruction: its assembly form, encoding, a per-micro-op input/output table with cycle counts, the effective latency under the selected mode, and only the two latency warnings (no latency set, so the mode is ignored; the loader mapping a written mode to a different applied mode). Anything else wrong with the instruction is reported exactly once, with a fix, in the Problems list below the preview -- never twice.
*   Micro-ops are edited with a guided form, not free text: pick the Action and the editor shows exactly the arguments that action needs, each as its own field. ALU `op` is a combo of the operations defined in `alu.operations`; operand values (`a`, `b`, `out`, ...) are picked from a select listing only the valid references for that slot (the instruction's encoding operands and the registers), with a `# (literal...)` entry for literals and a `Custom...` entry that falls back to a free-text field. Writable slots (`out`, `dest`) offer only writable targets -- never `$NEXT_PC` and never an immediate operand such as `@imm8`. Changing the Action drops arguments that do not belong to the new action and prefills any missing required argument with its first valid option. The raw JSON tab remains the escape hatch for anything else. Each field's label sits above its combo (never clipped at the window edge), and an unset optional argument (e.g. `b`, `c`) shows `(not set)` with no empty box underneath; the free-text box appears only when a literal or a custom value is actually chosen, labeled `Literal value` / `Custom value`.
*   The microcode panes size to their content: the micro-op list grows with the number of micro-ops and the editor grows with the selected micro-op's fields, so the outer instruction editor scrolls instead of the inner boxes.
*   Registers with sub-registers show a bit bar under the sub-register list: bit 0 on the right, one coloured block per used parent bit, grey where nothing is covered, red where two sub-registers overlap, with a legend naming each sub-register's bit range (`bits 7..4` for an offset slice, `bits {0, 2, 4, 6} (mask)` for a mask slice). A new sub-register starts at the first free bit instead of always offset 0.
*   Peripherals are edited as text: parameters and internal state as `key = value` lines, registers in a list + editor form. The graphical blocks live on the `on_read`, `on_write` and `tick_behavior` hooks instead: each hook has its own Blocks/Text toggle (default Blocks). Blocks view is a Scratch-style block editor: every node is a coloured, rounded block -- orange `if`, blue `assign`, green `call` -- with its type in the header and its fields inline. `if` blocks are C-shaped: their then/else node lists render indented inside the parent block, with an "else:" divider. Drag a block by its header to move it -- reorder within its list, or drop it into another list (top level, a then-list, an else-list); a yellow insertion line shows where it will land. A palette at the top of each hook editor holds the three node types: drag one onto any list to create a node there, or click it to append one. Every block also has move-up / move-down / remove buttons, every list has a "+ Add node" button and a trailing drop zone, and changing a node's type drops fields that do not belong to the new type and prefills the required ones. The drag-and-drop model (node paths, moves, inserts) is pure logic in `src/ui/hook_editor.hpp` and unit-tested (`tests/test_hook_editor.cpp`). Text view is the pretty-printed JSON box; both views edit the same JSON, so switching translates both ways, and a node with an unknown type is preserved and shown greyed-out with a hint to use Text mode. Inside expressions the context variable `value` is available (on_read: the current register value, on_write: the written value; tick has no context value). Multiline text boxes throughout the configurator are taller than before (parameters/state ~180px, raw JSON ~240px, ALU programs ~240px). (Fixed Nov 8, 2026: opening a peripheral with all three hooks used to pop up Dear ImGui's "conflicting ID" error -- each hook editor and each nested node list now scopes its widgets by its own id, so no two visible widgets share an ID.)
*   **Problems:** under the selected instruction's preview, a Problems list shows everything wrong with that instruction, each as a problem line followed by a concrete fix naming the field and value to change (e.g. `encoding[0] is 6, but the opcode is 5` -- `Set "encoding": [5, ...] so the first element equals "opcode"`). A Problems tab lists all problems in the document grouped by area (System / Registers / ALU / Instructions / Memory / Peripherals) in the same problem + fix format, and the top status line summarizes the count and the first problem (`3 problems: ...`). The checks mirror the loader's validation rules (`src/ui/config_diagnostics.hpp`), so a problem the loader would reject is named here with what to change.
*   Adding a new ALU operation or instruction assigns it the first free code/opcode automatically (the smallest non-negative number not already used; 0-255 for ALU operations, 0-65535 for instructions). A new instruction's encoding starts with that opcode as its leading literal, and the two stay in sync afterwards: editing the opcode rewrites the first encoding element, and editing the first encoding element renumbers the opcode. The Problems list warns if a loaded file has them out of sync.
*   **Launch Simulator** saves the current file and starts `cpu_sim` with it. In the simulator, the Control Tower's **Edit in Configurator** button does the reverse: it opens the loaded configuration in the configurator. There is at most one window of each program: a launch ends the previous instance of the app it starts (desktop; if that is a configurator with unsaved changes, the first click only warns) or reuses its named tab (browser).
*   **Custom flags:** the ALU tab's flag editor has an Expression field (variables `a`, `b`, `c`, `res`, `max_val`); an operation updates the flag when its Flag rules list it (`P = x`). **+ Add flag** assigns the first free bit and an unused name (F, F2, F3...), like new operations and instructions get the first free code. See section 4.2.
*   **Language and tour:** a Language box (English / Czech) switches the whole UI; a guided tour explains the windows and tabs on the first visit and can be replayed with the Tour button.
*   Saving writes the document with 2-space indentation. Key order and line breaks are normalized by the serializer, but the content (all values) is unchanged.
*   **Safety (undo/redo, delete confirmation, unsaved-changes warnings):** every edit is undoable: the configurator keeps up to 50 snapshots of the whole document, one per user action -- a text field commits one step when the edit is finished, a combo / number / add / remove / move commits one step right away, and a compound change (opcode + encoding sync, micro-op action rebuild) commits exactly one step for the whole change. Undo is Ctrl+Z (or the top-bar button), redo is Ctrl+Shift+Z / Ctrl+Y. Undoing back to the saved state clears the "(unsaved changes)" marker. Every Remove button asks first ("Delete <name>? You can undo with Ctrl+Z.") and the delete only happens on confirmation. Opening a file, a preset, or a blank template with unsaved changes asks first (Discard / Cancel), and closing the window with unsaved changes asks first too ("Quit without saving?"). Pure logic in `src/ui/undo_history.hpp`, tested in `tests/test_undo_history.cpp`.
*   **Navigation (clickable Problems, filters, list summaries):** every problem in the Problems tab and in the per-instruction Problems list is a clickable row: it switches to the tab the problem belongs to and selects the item (instruction, register, ALU operation or flag, memory segment, peripheral and its register). The instruction, register, ALU-operation and peripheral lists have a filter box (name substring, case-insensitive) with an "N of M" count. Instruction rows show "NAME (opcode N, M uops)". Navigation targets are part of the diagnostics (`src/ui/config_diagnostics.hpp`, `nav_tab` / `nav_index` / `nav_name`), tested in `tests/test_config_diagnostics.cpp`.
*   **Speed (duplicate, shortcuts, recent files):** a Duplicate button next to Remove copies the selected instruction, register, ALU operation or peripheral ("NAME copy", then "NAME copy 2", ...); instructions and ALU operations get the first free opcode/code, with the encoding synced. Keyboard shortcuts: Ctrl+S save, Ctrl+Z undo, Ctrl+Shift+Z / Ctrl+Y redo, Ctrl+D duplicate the selected item in the active tab; they never fire while a text field is being edited. The last 8 opened or saved files are listed as clickable buttons under Open, persisted in `~/.config/cpu_configurator/settings.txt` (never in the repo). Pure logic in `src/ui/duplicate.hpp` and `src/ui/app_settings.hpp`, tested in `tests/test_duplicate.cpp` and `tests/test_app_settings.cpp`.
*   **Clarity (tooltips, examples):** the trickiest fields have a grey "(?)" after them -- opcode width, slice by offset/mask, memory architecture, endianness, flag expression, ALU expression vs program, latency mode, encoding format -- each with a one-sentence plain-words explanation on hover. The Peripherals tab has an "Insert example peripheral" button (a small declarative timer, ExampleTimer, with a tick_behavior and one register with on_write; the address range shifts forward if it would overlap an existing peripheral), and each hook editor has an "Insert example hook" button (the MathCoProcessor-style if/assign sample). Pure logic in `src/ui/example_items.hpp`, tested in `tests/test_example_items.cpp`.
*   **Window and readability:** the default window is 1600x1000 (still resizable), and a UI scale combo in the top bar (0.9x / 1.0x / 1.25x / 1.5x) scales the whole UI live, persisted in the same settings file as the recent list. Single-line fields have a fixed, compact width.
