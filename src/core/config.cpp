#include "config.hpp"
#include "alu/alu.hpp"
#include "peripherals/pixel_format.hpp"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <unordered_set>

// nlohmann::json's get<T>() has no __int128 overload, and JSON numbers lose
// precision above 64 bits anyway -- values that need the full word_t range
// must be supplied as a quoted hex/dec/binary string in the config.
static word_t json_to_word(const nlohmann::json &val) {
    if (val.is_string())
        return parse_word(val.get<std::string>());
    return static_cast<word_t>(val.get<uint64_t>());
}

static bool valid_flag_expression(const std::string &expression) {
    std::string normalized;
    for (size_t i = 0; i < expression.size();) {
        if (std::isalpha(static_cast<unsigned char>(expression[i])) || expression[i] == '_') {
            size_t end = i + 1;
            while (end < expression.size() &&
                   (std::isalnum(static_cast<unsigned char>(expression[end])) || expression[end] == '_'))
                ++end;
            const std::string name = expression.substr(i, end - i);
            if (name != "a" && name != "b" && name != "c" && name != "res" && name != "max_val")
                return false;
            normalized += '1';
            i = end;
        } else {
            normalized += expression[i++];
        }
    }
    return ALU::is_valid_expression(normalized);
}

static void parse_mask_pattern(const nlohmann::json &val, word_t &pattern,
                               int &pattern_len, int reg_width) {
    if (val.is_number()) {
        pattern = json_to_word(val);
        pattern_len = reg_width;
        return;
    }
    std::string str = val.get<std::string>();
    if (str.compare(0, 2, "0b") == 0 || str.compare(0, 2, "0B") == 0) {
        std::string pat_str = str.substr(2);
        pattern_len = static_cast<int>(pat_str.size());
        pattern = parse_word("0b" + pat_str);
    } else if (str.compare(0, 2, "0x") == 0 || str.compare(0, 2, "0X") == 0) {
        pattern_len = static_cast<int>((str.size() - 2) * 4);
        pattern = parse_word(str);
    } else {
        pattern_len = 8;
        pattern = parse_word(str);
    }

    if (pattern_len > reg_width) {
        pattern_len = reg_width;
        pattern &= mask_for_width(pattern_len);
    }
}

// A range-for over JSON also accepts objects and scalars. Require the declared
// container first: the editors index lists by position, not by object key.
static const nlohmann::json &collection(const nlohmann::json &parent, const char *key,
                                        bool object = false) {
    const auto &v = parent.at(key);
    if (object ? !v.is_object() : !v.is_array())
        throw std::invalid_argument(std::string(key) + (object ? ": expected an object" : ": expected an array"));
    return v;
}

static void check_hook(const nlohmann::json &parent, const char *key) {
    if (!parent.contains(key) || parent.at(key).is_null()) return;
    for (const auto &node : collection(parent, key)) {
        const auto type = node.at("type").get<std::string>();
        if (type == "if") {
            (void)node.value("condition", "0");
            check_hook(node, "then");
            check_hook(node, "else");
        } else if (type == "assign") {
            (void)node.at("target").get_ref<const std::string &>();
            (void)node.value("expr", "0");
        } else if (type == "call") {
            (void)node.at("func").get_ref<const std::string &>();
            if (node.contains("args"))
                for (const auto &arg : collection(node, "args"))
                    (void)arg.get_ref<const std::string &>();
        }
    }
}

static void parse_register_recursive(const nlohmann::json &j_reg, Config &cfg,
                                     int &next_phys_idx, int parent_phys_idx,
                                     int parent_reg_idx,
                                     const std::string &parent_role,
                                     const std::vector<int> &parent_mapping) {
    RegisterDef reg;
    reg.name = j_reg.at("name").get<std::string>();
    reg.width = j_reg.at("width").get<int>();
    if (reg.width < 1 || reg.width > 128)
        throw std::runtime_error("Register '" + reg.name + "' has invalid width");
    reg.is_coproc = j_reg.value("coproc", false);
    reg.coproc_id = j_reg.value("coproc_id", -1);
    reg.coproc_reg_id = j_reg.value("coproc_reg_id", -1);
    reg.parent_index = parent_reg_idx;

    if (j_reg.contains("initial")) {
        reg.initial = json_to_word(j_reg["initial"]);
    } else {
        reg.initial = 0;
    }

    reg.role = j_reg.value("role", "");

    if (parent_phys_idx == -1) {
        reg.is_alias = false;
        reg.physical_index = next_phys_idx++;
        reg.bit_mapping.resize(reg.width);
        for (int i = 0; i < reg.width; ++i) {
            reg.bit_mapping[i] = i;
        }
    } else {
        reg.is_alias = true;
        reg.physical_index = parent_phys_idx;
        if (reg.role.empty()) {
            reg.role = parent_role;
        }

        if (j_reg.contains("mask")) {
            word_t pattern = 0;
            int pattern_len = 0;
            parse_mask_pattern(j_reg["mask"], pattern, pattern_len, reg.width);

            int parent_width = static_cast<int>(parent_mapping.size());
            std::vector<int> active_indices;
            for (int i = 0; i < parent_width; ++i) {
                int bit_idx = i % pattern_len;
                if ((pattern >> bit_idx) & 1) {
                    active_indices.push_back(i);
                }
            }

            // positions
            reg.bit_mapping.resize(reg.width);
            for (int i = 0; i < reg.width; ++i) {
                if (i < static_cast<int>(active_indices.size())) {
                    reg.bit_mapping[i] = parent_mapping[active_indices[i]];
                } else {
                    reg.bit_mapping[i] = -1;
                }
            }
        } else {
            int offset = j_reg.value("offset", 0);
            if (offset < 0)
                throw std::runtime_error("Register '" + reg.name + "' has a negative offset");
            reg.bit_mapping.resize(reg.width);
            for (int i = 0; i < reg.width; ++i) {
                if (offset < static_cast<int>(parent_mapping.size()) - i) {
                    reg.bit_mapping[i] = parent_mapping[offset + i];
                } else {
                    reg.bit_mapping[i] = -1;
                }
            }
        }
    }

    cfg.registers.push_back(reg);
    int current_reg_idx = static_cast<int>(cfg.registers.size()) - 1;

    if (j_reg.contains("sub_registers")) {
        for (const auto &child : collection(j_reg, "sub_registers")) {
            parse_register_recursive(child, cfg, next_phys_idx,
                                     reg.physical_index, current_reg_idx,
                                     reg.role, reg.bit_mapping);
        }
    }
}

Config Config::from_json(const nlohmann::json &j) {
    Config cfg;

    cfg.name = j.at("name").get<std::string>();
    cfg.data_width = j.at("data_bus").at("width").get<int>();
    cfg.addr_width = j.at("address_bus").at("width").get<int>();
    cfg.opcode_width = j.value("instruction_set", nlohmann::json::object())
                           .value("opcode_width", cfg.data_width >= 8 ? 8 : cfg.data_width);
    cfg.memory_size = json_to_word(j.at("memory").at("size"));
    cfg.endianness = j.at("memory").value("endianness", "little");
    cfg.memory_architecture = j.at("memory").value("architecture", "von_neumann");
    cfg.enforce_alignment = j.value("features", nlohmann::json::object())
                                .value("alignment_check", false);
    const auto features = j.value("features", nlohmann::json::object());
    cfg.exceptions_enabled = features.value("exceptions", true);
    cfg.mmu_enabled = features.value("mmu", false);
    cfg.tlb_enabled = features.value("tlb", true);
    cfg.page_bits = features.value("page_bits", 12);
    cfg.tlb_entries = features.value("tlb_entries", 16);
    cfg.interrupts_enabled = features.value("interrupts", true);
    cfg.interrupts_masked = features.value("interrupts_masked", false);
    cfg.atomics_enabled = features.value("atomics", false);
    cfg.dma_enabled = features.value("dma", false);

    if (features.contains("privilege")) {
        const auto privilege = features["privilege"];
        cfg.privilege.enabled = privilege.value("enabled", false);
        cfg.privilege.initial_mode =
            privilege.value("initial_mode", "privileged");
    }

    if (features.contains("export")) {
        const auto export_config = features["export"];
        cfg.export_config.enabled = export_config.value("enabled", false);
        cfg.export_config.path = export_config.value("path", "execution-trace.json");
        cfg.export_config.format = export_config.value("format", "json");
    }

    if (features.contains("pipeline")) {
        const auto pipeline = features["pipeline"];
        cfg.pipeline.enabled = pipeline.value("enabled", false);
        cfg.pipeline.forwarding = pipeline.value("forwarding", false);
        cfg.pipeline.branch_prediction =
            pipeline.value("branch_prediction", false);
        cfg.pipeline.predictor = pipeline.value("predictor", "not-taken");
        cfg.pipeline.data_hazard_stall =
            pipeline.value("data_hazard_stall", 1);
        cfg.pipeline.branch_flush_cycles =
            pipeline.value("branch_flush_cycles", 2);
    }

    if (features.contains("interrupt_vectors")) {
        for (const auto &vector : collection(features, "interrupt_vectors")) {
            InterruptVectorDef def;
            def.id = vector.at("id").get<int>();
            def.address = json_to_word(vector.at("address"));
            def.priority = vector.value("priority", def.id);
            def.maskable = vector.value("maskable", true);
            cfg.interrupt_vectors.push_back(def);
        }
    }

    if (features.contains("page_table")) {
        for (const auto &mapping : collection(features, "page_table")) {
            PageMappingDef page;
            page.virtual_start = json_to_word(mapping.at("virtual"));
            page.physical_start = json_to_word(mapping.at("physical"));
            std::string permissions = mapping.value("permissions", "RWX");
            page.r = permissions.find('R') != std::string::npos;
            page.w = permissions.find('W') != std::string::npos;
            page.x = permissions.find('X') != std::string::npos;
            cfg.page_mappings.push_back(page);
        }
    }

    if (features.contains("cache")) {
        const auto cache = features["cache"];
        cfg.cache.enabled = cache.value("enabled", false);
        cfg.cache.line_size = cache.value("line_size", 16);
        cfg.cache.line_count = cache.value("line_count", 64);
        cfg.cache.hit_latency = cache.value("hit_latency", 1);
        cfg.cache.miss_latency = cache.value("miss_latency", 10);
    }

    if (j.at("memory").contains("segments")) {
        for (const auto &seg : collection(j.at("memory"), "segments")) {
            MemorySegmentDef def;
            def.name = seg.at("name").get<std::string>();
            def.start = json_to_word(seg.at("start"));
            def.end = json_to_word(seg.at("end"));
            def.r = seg.value("R", true);
            def.w = seg.value("W", true);
            def.x = seg.value("X", true);
            cfg.memory_segments.push_back(def);
        }
    }
    // No segments (key absent or empty array): one flat RWX segment, as
    // documented in CONFIGURATION.md. Previously only a missing key got it,
    // so "segments": [] (e.g. configs/tiny4.json) left all memory unmapped.
    if (cfg.memory_segments.empty()) {
        cfg.memory_segments.push_back(
            {"FLAT_RAM", 0, cfg.memory_size - 1, true, true, true});
    }

    int next_phys_idx = 0;
    if (j.contains("registers")) {
        const auto &regs = collection(j, "registers", true);
        if (regs.contains("general_purpose")) {
            for (const auto &r : collection(regs, "general_purpose")) {
                parse_register_recursive(r, cfg, next_phys_idx, -1, -1, "", {});
            }
        }
        if (regs.contains("special")) {
            for (const auto &r : collection(regs, "special")) {
                parse_register_recursive(r, cfg, next_phys_idx, -1, -1,
                                         r.value("role", ""), {});
            }
        }
    }

    if (j.contains("alu")) {
        const auto &alu_json = collection(j, "alu", true);

        if (alu_json.contains("flags")) {
            for (const auto &f : collection(alu_json, "flags")) {
                FlagDef flag;
                flag.name = f.at("name").get<std::string>();
                flag.bit = f.at("bit").get<int>();
                flag.type = f.value("type", "");
                flag.expression = f.value("expression", "");
                cfg.alu_flags.push_back(flag);
            }
        }

        if (alu_json.contains("operations")) {
            for (const auto &op : collection(alu_json, "operations")) {
                ALUOp alu_op;
                alu_op.name = op.at("name").get<std::string>();
                alu_op.code = op.value("code", (uint8_t)0);
                alu_op.expression = op.value("expression", "");
                alu_op.latency = op.value("latency", 1);

                // `program` is either a single string or an array of lines.
                if (op.contains("program")) {
                    const auto &pj = op["program"];
                    if (pj.is_string()) {
                        alu_op.program.push_back(pj.get<std::string>());
                    } else if (pj.is_array()) {
                        for (const auto &line : pj)
                            alu_op.program.push_back(line.get<std::string>());
                    } else {
                        throw std::invalid_argument("program: expected a string or an array of lines");
                    }
                }

                if (op.contains("flag_rules")) {
                    for (auto &[flag_name, logic_type] :
                         collection(op, "flag_rules", true).items()) {
                        alu_op.flag_rules[flag_name] =
                            logic_type.get<std::string>();
                    }
                }
                cfg.alu_ops.push_back(alu_op);
            }
        }
    }

    if (j.contains("instruction_set") &&
        j["instruction_set"].contains("instructions")) {
        for (const auto &inst : collection(j.at("instruction_set"), "instructions")) {
            Instruction ins;
            ins.name = inst.at("name").get<std::string>();
            ins.opcode = inst.at("opcode").get<uint16_t>();
            ins.execution_latency = inst.value("latency", -1);

            std::string mode_str = inst.value("latency_mode", "dynamic");
            if (ins.execution_latency > 0) {
                if (mode_str == "strict" || mode_str == "fixed") {
                    ins.latency_mode = LatencyMode::STRICT;
                } else if (mode_str == "bottleneck" || mode_str == "max") {
                    ins.latency_mode = LatencyMode::BOTTLENECK;
                } else if (mode_str == "additive") {
                    ins.latency_mode = LatencyMode::ADDITIVE;
                } else {
                    ins.latency_mode = LatencyMode::BOTTLENECK;
                }
            } else {
                ins.latency_mode = LatencyMode::DYNAMIC;
            }

            if (inst.contains("encoding")) {
                for (const auto &enc : collection(inst, "encoding")) {
                    if (enc.is_number())
                        ins.encoding.push_back(enc.get<int>());
                    else if (enc.is_string()) {
                        std::string token = enc.get<std::string>();
                        if (token == "dest")
                            ins.encoding.push_back(-1);
                        else if (token == "src")
                            ins.encoding.push_back(-2);
                        else if (token == "addr_reg")
                            ins.encoding.push_back(-3);
                        else if (token == "offset")
                            ins.encoding.push_back(-4);
                        else if (token == "imm8")
                            ins.encoding.push_back(-5);
                        else if (token == "imm16")
                            ins.encoding.push_back(-6);
                        else if (token == "address")
                            ins.encoding.push_back(-7);
                        else if (token == "imm")
                            ins.encoding.push_back(-5);
                        else
                            ins.encoding.push_back(-10);
                    } else {
                        throw std::invalid_argument("encoding: expected a number or string token");
                    }
                }
            }

            if (inst.contains("microcode")) {
                for (const auto &uop_json : collection(inst, "microcode")) {
                    MicroOp uop;
                    uop.action = uop_json.at("action").get<std::string>();

                    for (auto it = uop_json.begin(); it != uop_json.end();
                         ++it) {
                        if (it.key() != "action") {
                            if (it.value().is_string()) {
                                uop.args[it.key()] =
                                    it.value().get<std::string>();
                            } else if (it.value().is_number()) {
                                uop.args[it.key()] =
                                    std::to_string(it.value().get<int>());
                            } else if (it.value().is_boolean()) {
                                uop.args[it.key()] =
                                    it.value().get<bool>() ? "true" : "false";
                            }
                        }
                    }
                    ins.microcode.push_back(uop);
                }
            }
            cfg.instructions.push_back(ins);
        }
    }

    if (j.contains("peripherals")) {
        for (const auto &p : collection(j, "peripherals")) {
            PeripheralDef def;
            def.name = p.at("name").get<std::string>();
            def.type = p.at("type").get<std::string>();

            if (p.contains("address")) {
                def.address_start = json_to_word(p.at("address"));
                def.address_end = def.address_start;
            } else {
                def.address_start = json_to_word(p.at("address_start"));
                def.address_end = json_to_word(p.at("address_end"));
            }

            if (p.contains("parameters")) {
                for (auto &[key, val] : collection(p, "parameters", true).items()) {
                    if (val.is_string())
                        def.parameters[key] = val.get<std::string>();
                    else if (val.is_number_integer() || val.is_number_unsigned())
                        def.parameters[key] = word_to_dec_string(json_to_word(val));
                    else
                        throw std::runtime_error("Peripheral parameter must be a string or integer");
                }
            }

            if (p.contains("internal_state")) {
                for (auto &[key, val] : collection(p, "internal_state", true).items()) {
                    def.internal_state[key] =
                        (val.is_number() || val.is_string())
                            ? json_to_word(val)
                            : 0;
                }
            }

            if (p.contains("registers")) {
                for (const auto &r : collection(p, "registers")) {
                    PeripheralRegisterDef rdef;
                    rdef.name = r.at("name").get<std::string>();
                    rdef.offset = r.at("offset").get<int>();
                    rdef.size_bytes = r.value("size_bytes", 1);
                    rdef.access = r.value("access", "rw");
                    rdef.initial = r.contains("initial")
                                      ? json_to_word(r["initial"])
                                      : 0;

                    check_hook(r, "on_read");
                    check_hook(r, "on_write");
                    if (r.contains("on_read"))
                        rdef.on_read = r["on_read"];
                    if (r.contains("on_write"))
                        rdef.on_write = r["on_write"];
                    def.registers.push_back(rdef);
                }
            }

            if (p.contains("tick_behavior")) {
                check_hook(p, "tick_behavior");
                def.tick_behavior = p["tick_behavior"];
            }

            cfg.peripherals.push_back(def);
        }
    }

    return cfg;
}

Config Config::from_file(const std::string &path) {
    std::ifstream f(path);
    if (!f.is_open())
        throw std::runtime_error("Cannot open: " + path);
    // parse() rejects trailing content; `f >> j` would silently ignore it.
    return from_json(nlohmann::json::parse(f));
}

bool Config::validate() const {
    std::unordered_set<std::string> names;
    std::unordered_set<uint16_t> opcodes;
    std::unordered_set<uint8_t> alu_codes;

    auto role_count = [&](const std::string &a, const std::string &b) {
        int count = 0;
        for (const auto &reg : registers)
            count += reg.role == a || reg.role == b;
        return count;
    };
    auto has_arg = [](const MicroOp &uop, const char *name) {
        return uop.args.contains(name) && !uop.args.at(name).empty();
    };
    auto is_known_register = [&](const std::string &name) {
        return std::any_of(registers.begin(), registers.end(), [&](const RegisterDef &reg) {
            return reg.name == name;
        });
    };

    if (data_width < 4 || data_width > 128 || (data_width % 4) != 0) {
        return false;
    }

    if (addr_width < 4 || addr_width > 128 || (addr_width % 4) != 0) {
        return false;
    }

    if (page_bits < 1 || page_bits >= 128 || tlb_entries < 0)
        return false;
    if (mmu_enabled && page_bits > addr_width)
        return false;
    if (mmu_enabled && page_mappings.empty())
        return false;
    for (const auto &mapping : page_mappings) {
        word_t page_mask = mask_for_width(page_bits);
        if ((mapping.virtual_start & page_mask) != 0 ||
            (mapping.physical_start & page_mask) != 0 ||
            mapping.physical_start >= memory_size)
            return false;
    }
    if (cache.enabled && (cache.line_size < 1 || cache.line_count < 1 ||
                          cache.hit_latency < 1 || cache.miss_latency < 1))
        return false;
    std::unordered_set<int> interrupt_ids;
    for (const auto &vector : interrupt_vectors) {
        if (vector.id < 0 || vector.priority < 0 ||
            !interrupt_ids.insert(vector.id).second ||
            vector.address >= memory_size)
            return false;
    }
    if (pipeline.predictor != "taken" && pipeline.predictor != "not-taken")
        return false;
    if (pipeline.data_hazard_stall < 0 || pipeline.branch_flush_cycles < 0)
        return false;
    if (export_config.format != "json" && export_config.format != "csv")
        return false;
    if (export_config.enabled && export_config.path.empty())
        return false;
    if (privilege.initial_mode != "user" &&
        privilege.initial_mode != "privileged")
        return false;
    if (opcode_width < 1 || opcode_width > 16 || opcode_width > data_width)
        return false;

    word_t max_adressable = (addr_width >= 128)
                                ? ~static_cast<word_t>(0)
                                : (static_cast<word_t>(1) << addr_width);
    if (memory_size == 0 || memory_size > max_adressable) {
        return false;
    }
    if (endianness != "little" && endianness != "big")
        return false;
    if (memory_architecture != "von_neumann" && memory_architecture != "harvard")
        return false;

    for (const RegisterDef &reg : registers) {
        if (names.count(reg.name))
            return false;

        names.insert(reg.name);

        if (reg.width < 1 || reg.width > 128)
            return false;

        word_t max_val = mask_for_width(reg.width);
        if (reg.initial > max_val)
            return false;

        if (!reg.role.empty()) {
            if (reg.role != "pc" && reg.role != "sp" && reg.role != "flags" &&
                reg.role != "ir" && reg.role != "accumulator" &&
                reg.role != "program_counter" && reg.role != "stack_pointer" &&
                reg.role != "status_flags")
                return false;
        }
        if (reg.physical_index < 0)
            return false;
        for (int bit : reg.bit_mapping) {
            if (bit < 0 || bit >= 128)
                return false;
        }
    }

    if (role_count("pc", "program_counter") != 1 ||
        role_count("sp", "stack_pointer") > 1 ||
        role_count("flags", "status_flags") > 1)
        return false;

    int flags_width = 0;
    for (const auto &reg : registers)
        if (reg.role == "flags" || reg.role == "status_flags")
            flags_width = reg.width;
    std::unordered_set<std::string> flag_names;
    std::unordered_set<int> flag_bits;
    for (const auto &flag : alu_flags) {
        if (flag.bit < 0 || flag.bit >= flags_width || !flag_names.insert(flag.name).second ||
            !flag_bits.insert(flag.bit).second ||
            (!flag.expression.empty() && !valid_flag_expression(flag.expression)))
            return false;
    }

    std::unordered_set<std::string> alu_names;
    for (const ALUOp &op : alu_ops) {
        if (alu_codes.count(op.code) || !alu_names.insert(op.name).second || op.name.empty())
            return false;
        alu_codes.insert(op.code);

        if (op.latency < 1)
            return false;
        if (!op.program.empty()) {
            if (!ALU::is_valid_program(op.program))
                return false;
        } else if (op.expression.empty() ||
                   !ALU::is_valid_expression(op.expression)) {
            return false;
        }
    }

    int reg_bits = registers.size() <= 1 ? 1 : 0;
    while ((static_cast<size_t>(1) << reg_bits) < registers.size())
        ++reg_bits;
    const int opcode_bits = opcode_width;
    std::unordered_set<std::string> instruction_names;
    for (const auto &inst : instructions) {
        if (!instruction_names.insert(inst.name).second || opcodes.count(inst.opcode) ||
            inst.encoding.empty() || inst.microcode.empty() ||
            inst.opcode > mask_for_width(opcode_bits))
            return false;
        opcodes.insert(inst.opcode);
        if (inst.encoding.front() != inst.opcode)
            return false;
        int total_bits = 0;
        for (size_t i = 0; i < inst.encoding.size(); ++i) {
            const int field = inst.encoding[i];
            if (field >= 0) {
                if (field > static_cast<int>(mask_for_width(i == 0 ? opcode_bits : 4)))
                    return false;
                total_bits += i == 0 ? opcode_bits : 4;
            } else if (field >= -3) {
                total_bits += reg_bits;
            } else if (field == -4 || field == -5 || field == -10) {
                if (field == -10)
                    return false;
                total_bits += 8;
            } else if (field == -6) {
                total_bits += 16;
            } else if (field == -7) {
                total_bits += addr_width;
            } else {
                return false;
            }
        }
        const int fetched_bits = ((total_bits + data_width - 1) / data_width) * data_width;
        if (fetched_bits > 128)
            return false;
        std::unordered_set<std::string> decoded_operands;
        for (int field : inst.encoding) {
            if (field == -1) decoded_operands.insert("dest");
            else if (field == -2) decoded_operands.insert("src");
            else if (field == -3) decoded_operands.insert("addr_reg");
            else if (field == -4) decoded_operands.insert("offset");
            else if (field == -5) decoded_operands.insert("imm8");
            else if (field == -6) decoded_operands.insert("imm16");
            else if (field == -7) decoded_operands.insert("address");
        }
        auto valid_operand = [&](const std::string &arg, bool writable) {
            if (arg.empty()) return false;
            if (arg[0] == '@') {
                const std::string token = arg.substr(1);
                if (!decoded_operands.contains(token)) return false;
                return !writable || token == "dest" || token == "src" || token == "addr_reg";
            }
            if (arg[0] == '$') {
                const std::string name = arg.substr(1);
                return name == "PC" || name == "SP" || name == "FLAGS" ||
                       (!writable && name == "NEXT_PC") || is_known_register(name);
            }
            if (writable) return false;
            if (arg[0] != '#') return false;
            const std::string value = arg.substr(1);
            if (value == "WORD_SIZE" || value == "ADDR_SIZE") return true;
            try { parse_word(value); return true; } catch (...) { return false; }
        };
        for (const auto &uop : inst.microcode) {
            if (uop.action == "copy") {
                if (!has_arg(uop, "source") || !has_arg(uop, "dest")) return false;
            } else if (uop.action == "alu") {
                if (!has_arg(uop, "op") || !has_arg(uop, "a") || !has_arg(uop, "out") ||
                    !alu_names.contains(uop.args.at("op"))) return false;
            } else if (uop.action == "mem_read") {
                if (!has_arg(uop, "addr") || !has_arg(uop, "out")) return false;
            } else if (uop.action == "mem_write") {
                if (!has_arg(uop, "addr") || !has_arg(uop, "data")) return false;
            } else if (uop.action == "atomic_cas") {
                if (!has_arg(uop, "addr") || !has_arg(uop, "expected") ||
                    !has_arg(uop, "desired") || !has_arg(uop, "out")) return false;
            } else if (uop.action == "set_mode") {
                if (!has_arg(uop, "mode") ||
                    (uop.args.at("mode") != "user" &&
                     uop.args.at("mode") != "privileged")) return false;
            } else if (uop.action == "port_read") {
                if (!has_arg(uop, "port") || !has_arg(uop, "out")) return false;
            } else if (uop.action == "port_write") {
                if (!has_arg(uop, "port") || !has_arg(uop, "data")) return false;
            } else if (uop.action == "coproc_read") {
                if (!has_arg(uop, "cp") || !has_arg(uop, "reg") || !has_arg(uop, "out")) return false;
            } else if (uop.action == "coproc_write") {
                if (!has_arg(uop, "cp") || !has_arg(uop, "reg") || !has_arg(uop, "data")) return false;
            } else if (uop.action == "branch") {
                if (!has_arg(uop, "target")) return false;
            } else if (uop.action != "halt") {
                return false;
            }
            for (const auto &[key, value] : uop.args) {
                const bool writable = key == "dest" || key == "out";
                if ((key == "source" || key == "dest" || key == "out" || key == "a" ||
                     key == "b" || key == "c" || key == "addr" || key == "data" ||
                     key == "expected" || key == "desired" ||
                     key == "port" || key == "cp" || key == "reg" || key == "target") &&
                    !valid_operand(value, writable)) return false;
            }
            if (uop.action == "branch" && uop.args.contains("condition")) {
                std::string condition = uop.args.at("condition");
                if (!condition.empty() && condition[0] == '!') condition.erase(0, 1);
                if (condition.empty() || std::none_of(alu_flags.begin(), alu_flags.end(),
                    [&](const FlagDef &flag) { return flag.name == condition || flag.type == condition; }))
                    return false;
            }
        }
    }

    for (size_t i = 0; i < memory_segments.size(); ++i) {
        const auto &segment = memory_segments[i];
        if (segment.start > segment.end || segment.end >= memory_size)
            return false;
        for (size_t k = 0; k < i; ++k)
            if (!(segment.end < memory_segments[k].start || segment.start > memory_segments[k].end))
                return false;
    }
    std::unordered_set<std::string> peripheral_names;
    for (const auto &peripheral : peripherals) {
        if (peripheral.name.empty() || !peripheral_names.insert(peripheral.name).second ||
            peripheral.address_start > peripheral.address_end || peripheral.address_end >= memory_size ||
            (peripheral.type != "text_display" && peripheral.type != "grid_display" &&
             peripheral.type != "color_display" && peripheral.type != "input" &&
             peripheral.type != "declarative"))
            return false;
        if (peripheral.type == "grid_display" && peripheral.parameters.contains("color")) {
            uint32_t unused;
            if (!parse_hex_color(peripheral.parameters.at("color"), unused)) return false;
        }
        if (peripheral.type == "color_display") {
            auto dimension = [&](const char *key, int &out) {
                out = 8;
                if (!peripheral.parameters.contains(key)) return true;
                try { out = std::stoi(peripheral.parameters.at(key)); } catch (...) { return false; }
                return out >= 1 && out <= 256;
            };
            int w = 0, h = 0;
            if (!dimension("width", w) || !dimension("height", h)) return false;
            PixelFormat fmt;
            if (!parse_pixel_format(peripheral.parameters.contains("format")
                                        ? peripheral.parameters.at("format") : "RGB565", fmt))
                return false;
            const std::string mode = peripheral.parameters.contains("mode")
                                         ? peripheral.parameters.at("mode") : "pixels";
            const word_t region = peripheral.address_end - peripheral.address_start + 1;
            if (mode == "pixels") {
                // One data word per pixel: the format must fit in a word and
                // the region must hold width*height pixels.
                if (fmt.bits() > data_width || region < static_cast<word_t>(w) * static_cast<word_t>(h))
                    return false;
            } else if (mode == "registers") {
                if (region < 5) return false; // X, Y, COLOR, COLOR_HI, CMD
            } else {
                return false;
            }
        }
        if (peripheral.type == "grid_display" && peripheral.parameters.contains("width")) {
            try {
                if (std::stoi(peripheral.parameters.at("width")) <= 0) return false;
            } catch (...) { return false; }
        }
        std::unordered_set<std::string> peripheral_reg_names;
        for (const auto &reg : peripheral.registers) {
            if (reg.offset < 0 || reg.size_bytes < 1 || reg.size_bytes > 16 ||
                !peripheral_reg_names.insert(reg.name).second ||
                static_cast<word_t>(reg.offset) + static_cast<word_t>(reg.size_bytes) - 1 >
                    peripheral.address_end - peripheral.address_start ||
                (reg.access != "r" && reg.access != "w" && reg.access != "rw"))
                return false;
        }
    }

    for (size_t i = 0; i < peripherals.size(); ++i) {
        for (size_t j = 0; j < i; ++j) {
            const auto &a = peripherals[i];
            const auto &b = peripherals[j];
            if (a.address_end < b.address_start || a.address_start > b.address_end)
                continue;
            const bool layered_terminal = (a.type == "text_display" && b.type == "declarative") ||
                                          (a.type == "declarative" && b.type == "text_display");
            if (!layered_terminal) return false;
        }
    }

    return true;
}

std::string Config::get_error() const {
    return validate() ? "" : "Invalid CPU configuration";
}
