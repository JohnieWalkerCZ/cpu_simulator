#include "core/assembly/assembler.hpp"
#include "core/cpu.hpp"
#include "core/history.hpp"
#include <algorithm>
#include <cassert>
#include <iostream>
#include <vector>

struct Observed {
    word_t pc, r0;
    int cycles;
    uint64_t instructions;
    uint8_t stored;
};

static Observed observe(CPU &cpu) {
    return {cpu.get_registers().get_pc(), cpu.get_registers().read("R0"),
            cpu.get_executor().get_total_cycles(),
            cpu.get_executor().get_stats().instructions,
            cpu.get_memory().peek(0x2000)};
}

static bool same(const Observed &a, const Observed &b) {
    return a.pc == b.pc && a.r0 == b.r0 && a.cycles == b.cycles &&
           a.instructions == b.instructions && a.stored == b.stored;
}

static void check_trace_prefix(const Executor &executor) {
    const auto &trace = executor.get_trace();
    assert(!trace.empty());
    int last_cycle = trace.begin()->cycle - 1;
    for (const auto &entry : trace)
        assert(entry.cycle == ++last_cycle);
    assert(last_cycle == executor.get_total_cycles());
}

static void check_mmio_replay(Config cfg) {
    // The bundled 8-bit template intentionally overlaps a text display and
    // declarative UART. Make this test's device a rewindable register rather
    // than a host print hook, whose effects cannot be undone.
    auto uart = std::find_if(cfg.peripherals.begin(), cfg.peripherals.end(),
                            [](const auto &p) { return p.name == "DeclarativeUART"; });
    assert(uart != cfg.peripherals.end());
    uart->registers.at(0).access = "rw";
    uart->registers.at(0).on_write = nullptr;

    auto store = std::find_if(cfg.instructions.begin(), cfg.instructions.end(),
                             [](const auto &i) { return i.name == "STOREI"; });
    assert(store != cfg.instructions.end());
    store->execution_latency = 4;
    store->latency_mode = LatencyMode::BOTTLENECK;
    cfg.mmu_enabled = true;
    cfg.tlb_enabled = true;
    cfg.page_bits = 8;
    cfg.tlb_entries = 1;
    cfg.page_mappings = {{0, 0, true, true, true}};
    cfg.cache.enabled = true;
    cfg.cache.line_count = 2;
    cfg.cache.line_size = 4;
    assert(cfg.validate());

    Assembler assembler(cfg);
    CPU cpu(cfg);
    cpu.load_program(assembler.assemble("LDI R0, 90\nSTOREI R0, 0xAA\nHLT\n", 0), 0);
    cpu.reset();
    cpu.step(); // Cache and TLB now warm, no device access yet.
    auto &executor = cpu.get_executor();
    auto &memory = cpu.get_memory();
    assert(memory.device_at(0xAA)->device_name == "DeclarativeUART");
    const int after_load = executor.get_total_cycles();
    ExecutionHistory history;
    history.record(cpu);

    cpu.step_uop(); // Fetch STOREI.
    const auto after_store_fetch = memory.get_statistics();
    cpu.step_uop(); // Decode (must not call or record a device write).
    assert(executor.last_device_access().cycle == 0);
    assert(memory.read(0xAA) == 0);
    history.record(cpu);
    cpu.step_uop(); // First of the four execution cycles performs the write.
    const auto access = executor.last_device_access();
    assert(access.cycle == executor.get_total_cycles());
    assert(access.device_name == "DeclarativeUART" && access.opcode == store->opcode);
    assert(access.transfer.address == 0xAA && access.transfer.value == 90 && access.transfer.write);
    assert(memory.read(0xAA) == 90);
    assert(executor.get_state() == ExecutionState::EXECUTE_UOPS);

    assert(history.step_back(cpu));
    assert(executor.last_device_access().cycle == 0 && memory.read(0xAA) == 0);
    check_trace_prefix(executor);
    history.record(cpu);
    cpu.step_uop();
    assert(executor.last_device_access().cycle == access.cycle);
    assert(executor.last_device_access().device_name == access.device_name);
    assert(memory.read(0xAA) == 90);

    for (int wait = 0; wait < 3; ++wait)
        cpu.step_uop();
    assert(executor.get_state() == ExecutionState::DONE);
    cpu.step_uop(); // Finish STOREI; FETCH + DECODE + 4 execute cycles + DONE.
    assert(executor.get_total_cycles() - after_load == 7);
    cpu.step(); // HLT.
    assert(cpu.is_halted());
    const auto first_pass = executor.stats_json();
    const int finished_cycle = executor.get_total_cycles();
    check_trace_prefix(executor);

    history.seek(cpu, 0); // Restore the warmed TLB and cache, not only counters.
    assert(executor.last_device_access().cycle == 0 && memory.read(0xAA) == 0);
    check_trace_prefix(executor); // Timeline must not expose future trace rows.
    history.seek(cpu, history.size() - 1);
    assert(executor.get_total_cycles() == finished_cycle && cpu.is_halted());
    check_trace_prefix(executor); // Merely seeking did not discard the trace.
    history.seek(cpu, 0);
    history.record(cpu);
    cpu.step_uop();
    assert(memory.get_statistics().tlb_hits == after_store_fetch.tlb_hits);
    assert(memory.get_statistics().tlb_misses == after_store_fetch.tlb_misses);
    cpu.run(10);
    assert(cpu.is_halted());
    assert(memory.read(0xAA) == 90);
    assert(executor.last_device_access().cycle == access.cycle);
    assert(executor.stats_json() == first_pass);
    check_trace_prefix(executor); // Replaying cannot append duplicate cycles.
}

int main() {
    Config cfg = Config::from_file("../configs/8bit.json");
    Assembler assembler(cfg);
    // 5 * 3, then store the result: exercises registers, flags, branches
    // and memory.
    const auto code = assembler.assemble("LDI R0, 0\nLDI R1, 5\nLDI R2, 3\n"
                                         "loop:\nADD R0, R1\nSUBI R2, 1\nJNZ loop\n"
                                         "STOREI R0, 0x2000\nHLT\n",
                                         0);
    CPU cpu(cfg);
    cpu.load_program(code, 0);
    cpu.reset();

    // Reference run: what the CPU looks like before each instruction.
    ExecutionHistory history;
    std::vector<Observed> before;
    while (!cpu.is_halted()) {
        before.push_back(observe(cpu));
        history.record(cpu);
        cpu.step();
    }
    const Observed final_state = observe(cpu);
    assert(final_state.r0 == 15 && final_state.stored == 15);
    assert(history.size() == before.size() && history.at_live());
    assert(history.cycle_at(0) == 0);

    // Step back one instruction at a time to the start.
    for (size_t i = before.size(); i-- > 0;) {
        assert(history.step_back(cpu));
        assert(same(observe(cpu), before[i]));
    }
    assert(!history.step_back(cpu));
    assert(cpu.get_memory().peek(0x2000) == 0); // store undone

    // Jump forward to the end: the live state was kept.
    history.seek(cpu, history.size() - 1);
    assert(same(observe(cpu), final_state) && cpu.is_halted());

    // Jump to the middle and run again: later states are dropped and the
    // re-run reaches the same result.
    const size_t middle = before.size() / 2;
    history.seek(cpu, middle);
    assert(same(observe(cpu), before[middle]));
    history.record(cpu);
    cpu.step();
    assert(history.size() == middle + 1 && history.at_live());
    while (!cpu.is_halted()) {
        history.record(cpu);
        cpu.step();
    }
    assert(same(observe(cpu), final_state));

    // Capacity: only the newest states are kept.
    cpu.reset();
    ExecutionHistory small(3);
    for (int i = 0; i < 5; ++i) {
        small.record(cpu);
        cpu.step();
    }
    assert(small.size() == 3);
    small.seek(cpu, 0);
    assert(same(observe(cpu), before[2]));
    assert(small.size() == 4); // live state kept on top of the 3
    small.seek(cpu, small.size() - 1);
    assert(same(observe(cpu), before[5]));
    small.record(cpu); // stepping from here trims back to capacity
    cpu.step();
    assert(small.size() == 3 && small.at_live());

    check_mmio_replay(cfg);

    std::cout << "Execution history tests passed.\n";
    return 0;
}
