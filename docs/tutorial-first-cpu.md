# Tutorial: your first CPU in 30 minutes

You will start from the tiny 4-bit `tiny4` preset, widen it to 8 bits, add a register and four instructions, and run a real program (5 × 3 by repeated addition) on it. No prior knowledge of microcode is needed; the idea of a register and an instruction is enough. [Česky](tutorial-first-cpu.cs.md)

The finished CPU is shipped as [`configs/mini8.json`](../configs/mini8.json). If you get stuck, open it and compare. A test (`tests/test_tutorial.cpp`) runs exactly the programs below, so the results in this tutorial are checked.

## What you need

- A built `cpu_configurator` and `cpu_sim` (see the [README](../README.md#setup--prerequisites)) or the binaries from a release.
- 30 minutes.

```bash
./build/cpu_configurator
```

## The big picture

A CPU here is a JSON file with five parts. The configurator edits it for you.

| Part | Question it answers | Configurator tab |
| --- | --- | --- |
| Buses and memory | How wide are data and addresses? What is writable? | System, Memory |
| Registers | Where does the CPU keep values? | Registers |
| ALU | Which calculations exist, and which flags do they set? | ALU |
| Instructions | What does each instruction look like in memory, and what does it do? | Instructions |
| Peripherals | What is attached to memory? (not needed today) | Peripherals |

An instruction is defined by an **encoding** (which bits mean what) and **microcode** (a short list of steps such as "copy", "alu", "branch").

## Step 1: start from `tiny4`

1. In the top bar click the **tiny4** preset.
2. Enter `my_cpu.json` in the **File:** field and choose **Save As** to keep a separate copy.

`tiny4` has two 4-bit registers `A` and `B`, a program counter `PC`, a `FLAGS` register and three instructions: `MOV`, `ADD`, `HLT`. Open the **Instructions** tab and select `ADD`. Its encoding is `1, dest, src`: opcode 1, then two register fields. Its single micro-operation is an `alu` step: compute `ADD_OP` on `@dest` and `@src` and store the result in `@dest`, updating the flags. `@dest` and `@src` mean "whatever register the instruction names".

## Step 2: widen to 8 bits

1. **System** tab: set the name to `Mini8`, data bus width `8`, address bus width `8`.
2. **Memory** tab: set the memory size to `256`. Leave the segment list empty: that gives one flat region that can be read, written and executed.
3. **Registers** tab: set the width of `A`, `B`, `PC` and `FLAGS` to `8`.

## Step 3: add register C

On the **Registers** tab click **+ Add register** and create a general-purpose register `C`, width `8`, initial value `0`.

Why `C`? The program below counts down in `C` while it adds `B` into `A`.

## Step 4: look at the ALU

Open the **ALU** tab. There are two operations and two flags:

- `ADD_OP` (`a + b`) and `SUB_OP` (`a - b`).
- Flag `Z` (zero) and `C` (carry), set by rules such as `result_zero`.

You do not change anything here. Notice that `SUB_OP` sets `Z` when the result is zero: we will use that to end a loop.

## Step 5: add four instructions

On the **Instructions** tab click **+ Add instruction** four times. The editor gives each one the first free opcode (2, 3, 4, 5). Set them up like this. Use **+ Add micro-op** for the steps.

| Name | Encoding | Micro-operations |
| --- | --- | --- |
| `SUB` | `2, dest, src` | `alu`: op `SUB_OP`, a `@dest`, b `@src`, out `@dest`, update flags |
| `LDI` | `3, dest, imm8` | `copy`: source `@imm8`, dest `@dest` |
| `SUBI` | `4, dest, imm8` | `alu`: op `SUB_OP`, a `@dest`, b `@imm8`, out `@dest`, update flags |
| `JNZ` | `5, address` | `branch`: condition `!Z`, target `@address` |

In words: `LDI` loads a constant into a register; `SUBI` subtracts a constant and sets `Z`; `JNZ` jumps when the last result was not zero.

The preview under each instruction shows its assembly form, for example `LDI dest, imm8`.

## Step 6: check and launch

Open **Problems** and fix any errors; click a problem to jump to its field. Review any warnings and choose **Run simulator with configuration** (it saves first).

## Step 7: run a program

In the simulator open **Live Assembler**, paste this program and click **Prepare program**:

```asm
LDI A, 0        ; A = 0 (the sum)
LDI B, 5        ; B = 5
LDI C, 3        ; C = 3 (loop counter)
loop:
ADD A, B        ; A = A + B
SUBI C, 1       ; C = C - 1, sets Z when C reaches 0
JNZ loop        ; repeat while C is not 0
HLT
```

Use **Next instruction** for one instruction, **Next micro-op** for one clock cycle, or **Run program** for continuous execution. Watch the registers: `A` goes 0, 5, 10, 15 and `C` goes 3, 2, 1, 0. The program finishes after 13 instructions (3 setup, 3 loop iterations of 3 instructions, 1 halt) with `A = 15`.

Things worth noticing:

- The assembler turned `loop` into the address 9: three 3-byte `LDI` instructions come before it. Open **Memory Explorer** to see the bytes.
- `LDI` takes 3 bytes and `ADD` 2. The register field is as wide as needed for 5 registers (3 bits), so `8 + 3 + 8 = 19` bits for `LDI`.
- After `HLT`, `FLAGS` holds `1`: bit 0 is `Z`, set by the final `SUBI`.

## Challenges

1. **Multiplier.** On the **ALU** tab add an operation `MUL_OP`, expression `a * b`, code `2`. Add an instruction `MUL` (`6, dest, src`) whose `alu` step uses it. `LDI A, 6` / `LDI B, 7` / `MUL A, B` / `HLT` leaves `42` in `A`. (Checked by the test.)
2. **Count the cost.** Give `MUL_OP` latency `3` and compare the **Total Cycles** counter in the Control Tower for the multiplier against the loop version. Try the latency modes in the [configuration reference](../CONFIGURATION.md#53-microop).
3. **A smaller bug hunt.** Change `JNZ`'s condition to `Z`. Predict what the program does, then run it.
4. **Protect memory.** Add segments: a read-only ROM at `0x00-0x7F` (`R`, `X`) and RAM at `0x80-0xFF` (`R`, `W`). What happens when a program writes into ROM? (You need a store instruction first: look at `STORE` in `configs/8bit.json`.)
5. **Go further.** Open `configs/8bit.json` and read how `CALL`, `RET`, stack and the UART peripheral are defined.

## If something goes wrong

- **Unknown instruction** in the assembler: the instruction name or the operand kinds (register versus number) do not match any definition. `LDI A, B` fails because `LDI` expects a number last.
- **Memory Protection Fault** while running: a segment forbids that read, write or execute, or the address belongs to no segment. An address beyond the memory size gives a *Memory Access Violation* instead.
- **The simulator won't launch**: the Problems tab lists what is invalid. See also the [simulator guide](simulator-guide.md).
