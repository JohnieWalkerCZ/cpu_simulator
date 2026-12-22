# Simulator: follow an instruction

[Česky](simulator-guide.cs.md) · [Configurator guide](configurator-guide.md)

## First program

On the project home page, choose **Start the lesson** under **My first program**. The built-in **8-Bit** model loads a paused assembly program for 5 + 3. **Tour** reopens the tour for the current view; press Esc to leave it. The original demonstration has the following results:

| After running | What to look for |
| --- | --- |
| First instruction | `R0 = 5` |
| Second instruction | `R1 = 3` |
| Addition | `R0 = 8`, `R1 = 3` |
| Halt | Execution stops; both results remain visible. |

Use **Next instruction** and compare the highlighted source line, registers and **What just happened?**. Click a schematic component for its role or a register value for binary, hexadecimal and signed interpretations. The example is not a default program for every processor: a custom configuration can use different registers, instructions and source syntax. **Open the editor** starts the built-in model without preloading the addition.

## Execution and going back

| Control | Effect |
| --- | --- |
| **Prepare program** | Assemble the current editor contents, load the result and start a fresh run. Use it again after changing the source. |
| **Run program** / **Pause program** | Start or pause automatic execution. The initial built-in example can show **Run sample** instead. |
| **Next instruction** | Continue through one instruction. |
| **Next micro-op** | Advance one clock cycle. That cycle can fetch, decode, execute, wait, or include multiple micro-operations when the configured timing requires it. |
| **Step back** | Restore the previous captured CPU state and pause. This is one recorded step, not necessarily one entire instruction or one clock cycle. It cannot restore edits to the source file. |
| **Restart** | Return to the start of the loaded program and clear execution history; editor text stays. Not the same as preparing edited text. |

The **Basic / Advanced** switch changes the layout, not the configured CPU. In **Advanced** mode, open **Control Tower** for the execution timeline, **Register File** for registers, **Memory Explorer** for memory and watchpoints, **ALU Monitor** for flags and **I/O Peripherals** for mapped devices. The timeline only contains recorded states. When you resume from an earlier state, the later recorded states are discarded. Configure a breakpoint or watchpoint before running if you want to stop at a particular instruction or access.

Before choosing a different preset, copy or download the program. **Cancel** in the change confirmation keeps the current run. Confirming replaces the processor and clears its execution history; the new processor may not accept the previous assembly program. In the browser, clicking **Simulator** or **Configurator** in the navigation does not transfer a model. Use **Run simulator with configuration** in the editor to launch the current JSON instead. That launch may replace the simulator session already open, so preserve any source you want to keep first. See [validating and launching a configuration](configurator-workflow.md#4-validate-and-run).

A browser handoff is temporary. Keep the saved JSON rather than bookmarking a handoff URL. If its data is no longer available, return home or re-open the file in the configurator and launch it again. Without WebGL 2, the startup message provides a link to the desktop releases.

## Advanced concepts you may see

- **Interrupt.** A device can request the CPU's attention. In this model, pending interrupts are handled at the end of an instruction. Acceptance depends on the configured vectors, priorities and mask. On entry, the processor redirects the program counter to the handler and saves the return address if it has a stack-pointer register. Inspect the stack and PC before stepping further. See `features.interrupt_vectors` in [8-Bit Realistic](../configs/8bit_realistic.json).
- **Processor mode.** If the architecture enables privilege checks, a privileged instruction or register access may be rejected in user mode. This is a rule of the configured architecture, not a simulator UI restriction. A micro-operation does not freely grant privilege back to user-mode code.
- **Port I/O.** `port_read` and `port_write` use a separate port number space, not an ordinary memory address. Memory-mapped I/O (MMIO) uses program data reads and writes at addresses assigned to peripherals instead. Identical numbers do not make a port and a memory address the same destination.
- **Coprocessor registers.** `coproc_read` and `coproc_write` select a unit and a register within that unit. The configuration marks the register as a coprocessor register and provides both IDs; this does not model a separate physical chip's timing.
- **Timing.** Instruction cycle counts depend on the configured latency and modeled waits, not desktop or browser speed. A pipeline stall in the model does not imply a hardware-accurate multi-instruction pipeline.

See the [micro-operation reference](../CONFIGURATION.md#53-microop) and [peripheral reference](../CONFIGURATION.md#6-declarative-mmio-peripherals) for configuration fields.
