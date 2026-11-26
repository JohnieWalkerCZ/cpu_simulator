#include "core/assignment_lock.hpp"
#include <cassert>
#include <fstream>
#include <iostream>

using nlohmann::json;
using AssignmentLock::locked_changes;

int main() {
    std::ifstream file("../examples/autograder/mul_instruction/cpu_template.json");
    const json base = json::parse(file);

    // Unchanged and allowed edits pass.
    assert(locked_changes(base, base).empty());
    json edited = base;
    edited["alu"]["operations"][2]["expression"] = "a * b";
    for (auto &inst : edited["instruction_set"]["instructions"])
        if (inst["name"] == "MUL")
            inst["microcode"] = json::array({{{"action", "alu"}, {"op", "MUL_OP"}}});
    assert(locked_changes(base, edited).empty());

    // Name-scoped: only MUL's microcode is editable, not its opcode.
    json opcode = edited;
    for (auto &inst : opcode["instruction_set"]["instructions"])
        if (inst["name"] == "MUL")
            inst["opcode"] = 7;
    const auto opcode_changes = locked_changes(base, opcode);
    assert(opcode_changes.size() == 1 &&
           opcode_changes[0].find("/instruction_set/instructions/") == 0 &&
           opcode_changes[0].ends_with("/opcode"));

    // Removing the lock, or adding an instruction, is a locked change.
    json unlocked = edited;
    unlocked.erase("assignment_lock");
    assert(!locked_changes(base, unlocked).empty());
    json added = edited;
    added["instruction_set"]["instructions"].push_back({{"name", "EXTRA"}});
    assert(!locked_changes(base, added).empty());

    // Plain JSON pointers work too, and allow everything below them.
    json open = base;
    open["assignment_lock"]["editable"] = json::array({"/instruction_set"});
    json anything = open;
    anything["instruction_set"]["instructions"].push_back({{"name", "EXTRA"}});
    assert(locked_changes(open, anything).empty());
    // A pointer unlocks only its own subtree: "/alu/operations/1" leaves
    // operation 0 locked.
    json boundary = base;
    boundary["assignment_lock"]["editable"] = json::array({"/alu/operations/1"});
    json ten = boundary;
    ten["alu"]["operations"][1]["latency"] = 3;
    assert(locked_changes(boundary, ten).empty());
    ten["alu"]["operations"][0]["latency"] = 3;
    assert(locked_changes(boundary, ten).size() == 1);

    // No lock in the baseline: nothing is locked.
    json free_cpu = base;
    free_cpu.erase("assignment_lock");
    json changed = free_cpu;
    changed["name"] = "x";
    assert(locked_changes(free_cpu, changed).empty());

    std::cout << "Assignment lock tests passed.\n";
    return 0;
}
