#include "core/config.hpp"
#include <cassert>
#include <iostream>
#include <filesystem>
#include <string>
#include <nlohmann/json.hpp>

int main() {
    try {
        // Parse a mock JSON configuration with memory segments and nested
        // registers
        nlohmann::json j = nlohmann::json::parse(R"({
            "name": "TestISA",
            "data_bus": { "width": 8 },
            "address_bus": { "width": 16 },
            "memory": {
                "size": 1024,
                "segments": [
                    {"name": "ROM", "start": "0x0000", "end": "0x00FF", "R": true, "W": false, "X": true},
                    {"name": "RAM", "start": "0x0100", "end": "0x03FF", "R": true, "W": true, "X": false}
                ]
            },
            "registers": {
                "general_purpose": [
                    {
                        "name": "R0", "width": 8, "initial": 0,
                        "sub_registers": [
                            {
                                "name": "R0H", "width": 4, "offset": 4,
                                "sub_registers": [
                                    {"name": "R0H_even", "width": 2, "mask": "0b01"}
                                ]
                            }
                        ]
                    }
                ],
                "special": [
                    {"name": "PC", "width": 16, "initial": 0, "role": "program_counter"}
                ]
            }
        })");

        Config cfg = Config::from_json(j);
        assert(cfg.name == "TestISA");
        assert(cfg.memory_segments.size() == 2);
        assert(cfg.memory_segments[0].name == "ROM");
        assert(!cfg.memory_segments[0].w); // ROM is write-protected

        // Empty or missing "segments" => one flat RWX segment over all memory.
        for (const char *segs : {"\"segments\": [],", ""}) {
            nlohmann::json flat = nlohmann::json::parse(std::string(R"({
                "name": "Flat", "data_bus": {"width": 8}, "address_bus": {"width": 8},
                "memory": { )") + segs + R"( "size": 256 },
                "registers": { "special": [
                    {"name": "PC", "width": 8, "initial": 0, "role": "program_counter"} ] }
            })");
            Config flat_cfg = Config::from_json(flat);
            assert(flat_cfg.memory_segments.size() == 1);
            assert(flat_cfg.memory_segments[0].end == 255);
            assert(flat_cfg.memory_segments[0].r && flat_cfg.memory_segments[0].w &&
                   flat_cfg.memory_segments[0].x);
        }

        // A missing required object must throw (even in assertion-enabled
        // builds). Object iteration is not a substitute for an array.
        auto rejects = [](const nlohmann::json &candidate, const std::string &key) {
            try { (void)Config::from_json(candidate); }
            catch (const std::exception &e) {
                return std::string(e.what()).find(key) != std::string::npos;
            }
            return false;
        };
        assert(rejects({{"name", "example"}}, "data_bus"));
        for (const auto *key : {"data_bus", "address_bus", "memory"}) {
            auto incomplete = j;
            incomplete.erase(key);
            assert(rejects(incomplete, key));
        }
        using Pointer = nlohmann::json::json_pointer;
        for (const auto *pointer : {"/alu/flags", "/alu/operations", "/memory/segments",
                "/registers/general_purpose", "/registers/special",
                "/registers/general_purpose/0/sub_registers", "/features/interrupt_vectors",
                "/features/page_table", "/peripherals", "/instruction_set/instructions"}) {
            auto malformed = j;
            const Pointer location(pointer);
            malformed[location] = nlohmann::json::object();
            assert(rejects(malformed, location.back()));
        }
        auto rich = j;
        rich["instruction_set"]["instructions"] = {{{"name", "HALT"}, {"opcode", 0}}};
        rich["alu"]["operations"] = {{{"name", "op"}, {"expression", "a"}}};
        rich["peripherals"] = {{{"name", "device"}, {"type", "declarative"}, {"address", 12},
                               {"registers", {{{"name", "reg"}, {"offset", 0}}}}}};
        for (const auto *pointer : {"/instruction_set/instructions/0/encoding",
                "/instruction_set/instructions/0/microcode", "/peripherals/0/registers",
                "/peripherals/0/tick_behavior", "/peripherals/0/registers/0/on_write"}) {
            auto malformed = rich;
            const Pointer location(pointer);
            malformed[location] = nlohmann::json::object();
            assert(rejects(malformed, location.back()));
        }
        for (const auto *pointer : {"/alu/operations/0/flag_rules", "/peripherals/0/parameters",
                                    "/peripherals/0/internal_state"}) {
            auto malformed = rich;
            const Pointer location(pointer);
            malformed[location] = nlohmann::json::array();
            assert(rejects(malformed, location.back()));
        }
        for (const auto &entry : std::filesystem::directory_iterator("../configs")) {
            if (entry.path().extension() == ".json")
                assert(Config::from_file(entry.path().string()).validate());
        }

        // Verify registers flattening
        assert(cfg.registers.size() == 4); // R0, R0H, R0H_even, PC

        // R0 (Physical register)
        assert(cfg.registers[0].name == "R0");
        assert(!cfg.registers[0].is_alias);
        assert(cfg.registers[0].physical_index == 0);

        // R0H (Sub-register offset slice)
        assert(cfg.registers[1].name == "R0H");
        assert(cfg.registers[1].is_alias);
        assert(cfg.registers[1].physical_index == 0);
        assert(cfg.registers[1].bit_mapping.size() == 4);
        assert(cfg.registers[1].bit_mapping[0] == 4); // Offset 4

        // R0H_even (Nested mask)
        assert(cfg.registers[2].name == "R0H_even");
        assert(cfg.registers[2].is_alias);
        assert(cfg.registers[2].physical_index == 0);
        assert(cfg.registers[2].bit_mapping.size() == 2);
        assert(cfg.registers[2].bit_mapping[0] == 4);
        assert(cfg.registers[2].bit_mapping[1] == 6);

        // Non-power-of-two, >64-bit widths: data_width=12, addr_width=96,
        // and a register wider than 64 bits with an initial value supplied
        // as a hex string (JSON numbers can't carry full word_t precision).
        {
            nlohmann::json wide_j = nlohmann::json::parse(R"({
                "name": "WideISA",
                "data_bus": { "width": 12 },
                "address_bus": { "width": 96 },
                "memory": { "size": 4096 },
                "registers": {
                    "general_purpose": [
                        {"name": "W0", "width": 100,
                         "initial": "0xFFFFFFFFFFFFFFFFFFFFFFFF"}
                    ],
                    "special": [
                        {"name": "PC", "width": 96, "initial": 0,
                         "role": "program_counter"}
                    ]
                }
            })");

            Config wide_cfg = Config::from_json(wide_j);
            assert(wide_cfg.data_width == 12);
            assert(wide_cfg.addr_width == 96);
            assert(wide_cfg.registers[0].width == 100);
            assert(wide_cfg.registers[0].initial ==
                  parse_word("0xFFFFFFFFFFFFFFFFFFFFFFFF"));
            assert(wide_cfg.validate());
        }

        // validate() must still reject widths that aren't a multiple of 4,
        // and widths beyond the 128-bit ceiling.
        {
            Config bad_cfg = Config::from_json(nlohmann::json::parse(R"({
                "name": "BadWidth",
                "data_bus": { "width": 10 },
                "address_bus": { "width": 16 },
                "memory": { "size": 1024 },
                "registers": {
                    "special": [
                        {"name": "PC", "width": 16, "initial": 0,
                         "role": "program_counter"}
                    ]
                }
            })"));
            assert(!bad_cfg.validate());

            Config too_wide_cfg = Config::from_json(nlohmann::json::parse(R"({
                "name": "TooWide",
                "data_bus": { "width": 8 },
                "address_bus": { "width": 132 },
                "memory": { "size": 1024 },
                "registers": {
                    "special": [
                        {"name": "PC", "width": 16, "initial": 0,
                         "role": "program_counter"}
                    ]
                }
            })"));
            assert(!too_wide_cfg.validate());
        }

        // Numeric addresses are documented input forms, and malformed runtime
        // expressions/references must now be rejected by validation.
        {
            Config numeric_addresses = Config::from_json(nlohmann::json::parse(R"({
                "name":"NumericAddresses", "data_bus":{"width":8},
                "address_bus":{"width":8}, "memory":{"size":256,
                "segments":[{"name":"ALL","start":0,"end":255}]},
                "registers":{"special":[{"name":"PC","width":8,"role":"pc"}]},
                "peripherals":[{"name":"TTY","type":"text_display","address":128}]
            })"));
            assert(numeric_addresses.validate());

            Config bad_expression = numeric_addresses;
            bad_expression.alu_ops.push_back({"BAD", 1, "a +", {}, 1});
            assert(!bad_expression.validate());

            Config oversized_mmio_register = numeric_addresses;
            oversized_mmio_register.peripherals[0].type = "declarative";
            oversized_mmio_register.peripherals[0].registers.push_back(
                {"TOO_WIDE", 0, 17, "rw", 0, {}, {}});
            assert(!oversized_mmio_register.validate());
        }

        {
            Config opcode_width_cfg = Config::from_json(nlohmann::json::parse(R"({
                "name":"OpcodeWidth", "data_bus":{"width":16},
                "address_bus":{"width":16}, "memory":{"size":256},
                "registers":{"special":[{"name":"PC","width":16,"role":"pc"}]},
                "instruction_set":{"opcode_width":12,"instructions":[{
                    "name":"HALT","opcode":2748,"encoding":[2748],
                    "microcode":[{"action":"halt"}]
                }]}
            })"));
            assert(opcode_width_cfg.opcode_width == 12);
            assert(opcode_width_cfg.validate());
            opcode_width_cfg.opcode_width = 17;
            assert(!opcode_width_cfg.validate());
        }

        // Inclusive memory-segment endpoints must not overlap. Intentional
        // UI display/declarative layering is valid, but two declarative
        // devices occupying the same address are not.
        {
            Config overlap = cfg;
            overlap.memory_segments[1].start = overlap.memory_segments[0].end;
            assert(!overlap.validate());

            Config terminal = Config::from_file("../configs/8bit.json");
            assert(terminal.validate());
            const auto replace_display = [](auto &candidate) {
                for (auto &device : candidate.peripherals)
                    if (device.name == "SerialTerminal")
                        device.type = "declarative";
            };
            replace_display(terminal);
            assert(!terminal.validate());

            auto malformed = j;
            malformed["memory"]["segments"][1]["start"] = "0x?";
            bool rejected = false;
            try {
                (void)Config::from_json(malformed);
            } catch (const std::exception &) {
                rejected = true;
            }
            assert(rejected);
        }

        // Bundled realistic starter configurations remain valid and expose
        // their architecture width and optional alignment feature.
        {
            Config cfg4 = Config::from_file("../configs/4bit_realistic.json");
            Config cfg8 = Config::from_file("../configs/8bit_realistic.json");
    assert(cfg4.validate() && cfg4.data_width == 4);
    assert(cfg8.validate() && cfg8.data_width == 8);
    assert(cfg8.mmu_enabled && cfg8.tlb_enabled && cfg8.cache.enabled);
    assert(cfg8.interrupt_vectors.size() == 2);
    assert(cfg8.pipeline.enabled && cfg8.pipeline.branch_prediction);
    assert(cfg8.privilege.enabled && cfg8.atomics_enabled && cfg8.dma_enabled);
            assert(!cfg4.enforce_alignment);
            assert(cfg8.enforce_alignment);
        }

        std::cout << "Config parser unit tests passed successfully!\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "Test failed: " << e.what() << "\n";
        return 1;
    }
}
