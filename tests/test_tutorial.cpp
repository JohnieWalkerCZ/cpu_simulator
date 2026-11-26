// Verifies docs/tutorial-first-cpu.md: configs/mini8.json is the tutorial's
// finished CPU, and the tutorial's programs must give the documented results.
// Uses explicit checks (not assert) so it still fails in Release builds.
#include "core/assembly/assembler.hpp"
#include "core/cpu.hpp"
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <string>

static int failures = 0;
#define CHECK(cond)                                                            \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::cerr << "FAILED: " #cond " (line " << __LINE__ << ")\n";      \
            ++failures;                                                        \
        }                                                                      \
    } while (0)

static void run(Config &cfg, const std::string &src, CPU *&out) {
    out = new CPU(cfg);
    Assembler as(cfg);
    out->load_program(as.assemble(src, 0), 0);
    out->reset();
    out->run(1000);
}

int main() {
    try {
        Config cfg = Config::from_file("../configs/mini8.json");
        CHECK(cfg.validate());

        // Tutorial step 7: 5 * 3 by repeated addition.
        CPU *cpu = nullptr;
        run(cfg,
            "LDI A, 0\nLDI B, 5\nLDI C, 3\nloop:\nADD A, B\nSUBI C, 1\n"
            "JNZ loop\nHLT\n",
            cpu);
        CHECK(cpu->is_halted());
        CHECK(cpu->get_registers().read("A") == 15);
        CHECK(cpu->get_registers().read("C") == 0);
        delete cpu;

        // Tutorial challenge 1: add a MUL instruction backed by "a * b".
        std::ifstream in("../configs/mini8.json");
        nlohmann::json j = nlohmann::json::parse(in);
        j["alu"]["operations"].push_back(
            {{"code", 2}, {"name", "MUL_OP"}, {"expression", "a * b"},
             {"latency", 1}, {"flag_rules", {{"Z", "result_zero"}}}});
        j["instruction_set"]["instructions"].push_back(
            {{"name", "MUL"}, {"opcode", 6}, {"encoding", {6, "dest", "src"}},
             {"microcode",
              {{{"action", "alu"}, {"op", "MUL_OP"}, {"a", "@dest"},
                {"b", "@src"}, {"out", "@dest"}, {"update_flags", "true"}}}}});
        Config mul_cfg = Config::from_json(j);
        CHECK(mul_cfg.validate());
        run(mul_cfg, "LDI A, 6\nLDI B, 7\nMUL A, B\nHLT\n", cpu);
        CHECK(cpu->is_halted());
        CHECK(cpu->get_registers().read("A") == 42);
        delete cpu;
    } catch (const std::exception &e) {
        std::cerr << "Exception: " << e.what() << "\n";
        return 1;
    }
    if (failures == 0)
        std::cout << "Tutorial tests passed.\n";
    return failures ? 1 : 0;
}
