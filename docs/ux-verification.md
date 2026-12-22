# UX verification checklist

[Česky](ux-verification.cs.md) · [Simulator guide](simulator-guide.md) · [Design workflow](configurator-workflow.md)

This checklist covers the seven follow-up areas reported with the four UX stages. The original prioritized audit is not included here; matching this checklist does not establish that it is fully closed. Use copies of configurations and programs. Record the commit, OS/browser, viewport and language; keep a result as **not run** if you cannot observe it.

## Automated baseline

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j2
ctest --test-dir build --output-on-failure
```

For focused regressions, start with `test_learning`, `test_i18n`, `test_history`, `test_memory`, `test_config_parser` and `test_config_diagnostics`. `test_configurator_recovery` checks that an invalid load preserves the current document. `test_web_shell` (requires Node.js) tests startup errors and handoffs without a live browser. These exercise small behavior cases, not the browser, translated screenshots or every supported architecture.

## Manual scenarios

| Area | Setup and action | Expected observation |
| --- | --- | --- |
| 1. First-use priorities | In a clean browser profile, open **Start the lesson**. Follow the guide and repeat it from **Tour**. Try **Open the editor** separately. | The lesson starts with the built-in addition; stepping gives `R0 = 8`, `R1 = 3`. The separate editor starts without the preloaded program. |
| 2. Custom models | Open **Guided design**; save a Mini8 copy. Try the processor with the [Mini8 tutorial program](tutorial-first-cpu.md#step-7-run-a-program). Then try a separate copy with a 9-bit data bus, a 9-bit ordinary register, a 12-bit address bus, and a memory range smaller than 4096 addresses. For timing and devices, also try separate 8-Bit Harvard and 16-Bit RISC Lab runs. | Mini8 finishes with `A = 15`, `C = 0`. In the 9-bit ordinary register the unsigned range is 0–511; a 12-bit bus shows 4096 possible addresses, not 4096 allocated bytes. Harvard shows separate instruction and data memory; a peripheral access is visible in the lab profile. |
| 3. Czech and English | Switch **Language** in Basic and Advanced, then visit the home page and every configurator tab, including the guide, Problems, file/confirmation prompts and covered device panels. Change language during a run. | Labels, tooltips, errors and next actions are understandable and consistent. Source code, JSON field names, register names and other identifiers are not translated. Stepping state is preserved across a language switch. |
| 4. Advanced explanations | In Advanced mode inspect privilege/interrupt detail and the micro-operation explanation for a configuration using a port or a coprocessor register. See [advanced concepts](simulator-guide.md#advanced-concepts-you-may-see). | Explanations identify which mode or address space is involved, separate pending from handled interrupts, and do not imply that peripheral ranges, ports and coprocessor IDs are interchangeable. |
| 5. State and errors | Step through the addition and **Step back**. Modify the source without preparing, then restart. Cancel a preset change, save a copy of the source and confirm a preset change. In the configurator, introduce an invalid opcode or overlapping memory segment and try to run. Check intentional MMIO overlaps separately. | Step back restores the preceding recorded state. Restart keeps editor text but clears history. Cancel keeps the run; confirming starts a new model with no old history. A malformed JSON edit or a non-object such as `[]` leaves the active document unchanged. Errors in an applied configuration prevent launch. At an intentional MMIO overlap, the trace names the handler that actually received the read/write. |
| 6. Readability | At e.g. 1280 × 800 and a narrower 1024 × 768 window, read long tooltips in both languages and resize panels. Have a first-time user try to get from the home page to the result without coaching. | Essential controls remain usable; information with a long explanation wraps and does not cover the main task permanently. Record success, time and hints separately from internal tests; a single try is not evidence of learning gain. |
| 7. Documentation | Follow the [simulator guide](simulator-guide.md), [configurator guide](configurator-guide.md) and [design workflow](configurator-workflow.md) once in each language. | Each named action exists in that workspace and examples give the stated results. If the graphics context fails in the browser, record that failure and run the desktop flow separately rather than recording a web pass. |

For the **web handoff**, use two clearly named valid configurations. Launch the first from the configurator, edit the simulator's assembly, then launch the second from the configurator. If the browser prompts before replacement, cancel and confirm the first CPU and run remain active. Refresh the old tab after preserving its source: the first CPU should still load from that URL, but the prior running state is not promised after a refresh. Then repeat and accept replacement; the second CPU should load. In a separate fresh profile without the transfer, the copied handoff URL should show a configuration error rather than silently loading 8-Bit. Check technical details/recovery on the WebGL startup message separately.

Block pop-ups and repeat from a modified source configuration: the source URL, document and unsaved indicator should stay unchanged. Try opening a document with only a name and a document whose ALU flags are an object instead of an array; both should stay open for diagnosis and JSON repair. Type an unapplied draft and try to replace or close the document, then cancel: keep the exact draft. On desktop, attempt to replace a simulator with an authored program or recorded steps. The first request should warn, not end the run. Only repeating the same request for the same receiving process confirms it.
