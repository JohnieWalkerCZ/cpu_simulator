#include "core/assembly/assembler.hpp"
#include "core/cpu.hpp"
#include <algorithm>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>

int main() {
    try {
        Config cfg = Config::from_file("../configs/8bit.json");
        CPU cpu(cfg);
        Assembler assembler(cfg);

        word_t watched_address = 0xFFFE;
        bool read_hit = false;
        bool write_hit = false;
        cpu.get_executor().set_watchpoint_callback(
            [&](word_t address, bool is_write) {
                if (address != watched_address)
                    return;
                (is_write ? write_hit : read_hit) = true;
            });

        auto code = assembler.assemble(
            "LDI R0, 0x2A\n"
            "PUSH R0\n"
            "POP R2\n"
            "HLT\n",
            0);
        cpu.load_program(code, 0);
        cpu.reset();

        cpu.step();
        const auto after_load = cpu.take_snapshot();
        cpu.step();
        assert(write_hit);
        cpu.step();
        assert(read_hit);
        cpu.step();

        const auto &stats = cpu.get_executor().get_stats();
        assert(stats.instructions == 4);
        assert(stats.micro_ops == 6);
        assert(stats.memory_reads == 1);
        assert(stats.memory_writes == 1);
        assert(stats.instruction_counts.at("PUSH") == 1);
        assert(stats.instruction_counts.at("POP") == 1);
        assert(!cpu.get_executor().get_trace().empty());

        // 8-bit config fetches one byte per unit and this program runs each
        // instruction exactly once, so fetched units == assembled size.
        assert(stats.instruction_fetches == code.size());
        const auto json = cpu.get_executor().stats_json();
        const int cycles = cpu.get_executor().get_total_cycles();
        assert(json["stats"]["cycles"] == cycles);
        assert(json["stats"]["cpi"].get<double>() == cycles / 4.0);
        assert(json["stats"]["instruction_counts"]["PUSH"] == 1);
        assert(json.contains("memory"));

        // Temp dir of the OS: /tmp does not exist on Windows.
        const std::string export_path =
            (std::filesystem::temp_directory_path() / "cpu-simulator-trace-test.json")
                .string();
        cpu.get_executor().export_diagnostics(export_path);
        std::ifstream exported(export_path);
        assert(exported.good());
        std::string export_text((std::istreambuf_iterator<char>(exported)),
                                std::istreambuf_iterator<char>());
        assert(export_text.find("\"stats\"") != std::string::npos);
        assert(export_text.find("\"trace\"") != std::string::npos);
        exported.close();

        cpu.restore_snapshot(after_load);
        const int viewed_cycle = cpu.get_executor().get_total_cycles();
        assert(viewed_cycle < cycles);
        cpu.get_executor().export_diagnostics(export_path);
        std::ifstream past_file(export_path);
        const auto past_export = nlohmann::json::parse(past_file);
        past_file.close();
        assert(past_export["trace"].size() == static_cast<size_t>(viewed_cycle));
        assert(past_export["trace"].back()["cycle"] == viewed_cycle);

        cpu.get_executor().export_diagnostics(export_path, "csv");
        std::ifstream past_csv(export_path);
        const std::string csv((std::istreambuf_iterator<char>(past_csv)),
                              std::istreambuf_iterator<char>());
        past_csv.close();
        assert(std::count(csv.begin(), csv.end(), '\n') == viewed_cycle + 1);
        std::filesystem::remove(export_path);

        std::cout << "Debug feature tests passed.\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "Debug feature test failed: " << e.what() << '\n';
        return 1;
    }
}
