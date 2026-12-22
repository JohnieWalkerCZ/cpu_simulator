# Graphical configurator: processor workflow

This workflow builds on the [configurator guide](configurator-guide.md). To get started, open `configs/8bit.json` or use **Guided design** on the web home page to start from Mini8. Select **Build a processor step by step** to open the design guide. Work on a copy to preserve a preset. [Česky](configurator-workflow.cs.md)

The guide presents these seven stops: **System → Registers → Memory → ALU → Instructions → Peripherals → Problems**. Move through them at your own pace; navigating to the next step does not certify the current step is complete.

## 1. System, registers and memory

On **System**, set the name and data and address bus widths. On **Registers**, add registers and assign the appropriate program counter, stack pointer and flags roles. Sub-registers can select a contiguous range with an offset or individual bits with a mask. Check overlaps in the bit display.

On **Memory**, choose unified or separate instruction and data memory, byte order and segments. The address width limits the available address space; it does not allocate all those locations. Set the range and R, W and X permissions for each segment. See the [configuration reference](../CONFIGURATION.md) for field details and limits.

## 2. ALU and instructions

On **ALU**, define flags and operations. An operation can use an expression or a program; its latency sets its cycle count. Inputs `a`, `b` and `c` are supplied by the instruction's ALU micro-operation arguments. To add your own flag (for example parity), use **+ Add flag**, give it an Expression such as `(res & 1) == 0`, list it in the Flag rules of the operations that should update it (`P = x`) and test it in a `branch` micro-operation; see [Custom flags](configurator-guide.md#custom-flags).

On **Instructions**, add an instruction, set its opcode and encoding, and add micro-operations. The editor synchronizes the opcode with the first encoding element. After selecting an action, choose its arguments, registers and operands; literal and custom values have their own options. Changing an action removes arguments that do not belong to the new action.

The instruction preview shows assembly syntax, encoded bytes when the example can be assembled, operands, micro-operations and timing. Latency modes are `dynamic`, `strict`, `bottleneck` and `additive`. Without an instruction latency, `dynamic` is used. See the [micro-operation reference](../CONFIGURATION.md#53-microop) for exact fields and arguments.

## 3. Peripherals

On **Peripherals**, add a device and its registers. Ordinary memory segments must not overlap. If overlapping memory-mapped device ranges are intentional, each data access goes to the last registered matching device. The device handling the transfer, not every device using the address, should appear in the simulator. Parameters and internal state are edited as `key = value` lines. Edit `on_read`, `on_write` and `tick_behavior` in **Blocks** or **Text** mode.

In the block editor, insert `if`, `assign` or `call` from the palette; drag blocks or move them with buttons. A condition can contain then and else branches. Unknown node types are preserved and displayed in grey; edit them in text mode. Example buttons insert a sample peripheral or hook.

## 4. Validate and run

Open **Problems**, review errors and click each one to navigate to its field. After fixing errors, choose **Run simulator with configuration**. Use **Save** for a durable copy; running the model on the web merely transfers it and does not save the source. The tab can display warnings; an empty list is not required if the document is valid and you understand the warnings. In the simulator, try a short assembly program you can check by hand and inspect registers, memory, micro-operations and peripherals. See the [simulator guide](simulator-guide.md) and [UX verification checklist](ux-verification.md).
