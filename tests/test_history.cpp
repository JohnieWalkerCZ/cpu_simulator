#include "core/assembly/assembler.hpp"
#include "core/cpu.hpp"
#include "core/history.hpp"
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

    std::cout << "Execution history tests passed.\n";
    return 0;
}
