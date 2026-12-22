#pragma once
#include "core/cpu.hpp"
#include "i18n.hpp"
#include <algorithm>

namespace Learning {
using Operands = std::unordered_map<std::string, std::string>;

// Use the actual expression, never infer arithmetic from the command name.
inline std::string BinarySymbol(const Config &cfg, const std::string &name) {
    for (const auto &alu : cfg.alu_ops) {
        if (alu.name != name || !alu.program.empty())
            continue;
        auto expr = alu.expression;
        std::erase(expr, ' ');
        if (expr.size() == 3 && expr[0] == 'a' && expr[2] == 'b' &&
            std::string_view("+-*/%&|^").find(expr[1]) != std::string_view::npos)
            return expr.substr(1, 1);
    }
    return {};
}

inline Operands ResolveFields(const Config &cfg, const DecodedInstruction &inst) {
    Operands fields;
    for (const auto &[key, index] : inst.regs)
        if (index >= 0 && static_cast<size_t>(index) < cfg.registers.size())
            fields["@" + key] = cfg.registers[index].name;
    for (const auto &[key, value] : inst.imms)
        fields["@" + key] = word_to_dec_string(value);
    for (const auto &reg : cfg.registers) {
        if (reg.role == "program_counter" || reg.role == "pc")
            fields["$PC"] = reg.name;
        if (reg.role == "stack_pointer" || reg.role == "sp")
            fields["$SP"] = reg.name;
        if (reg.role == "status_flags" || reg.role == "flags")
            fields["$FLAGS"] = reg.name;
    }
    fields["$NEXT_PC"] = T("the return address");
    fields["#WORD_SIZE"] = std::to_string((cfg.data_width + 7) / 8);
    fields["#ADDR_SIZE"] = std::to_string((cfg.addr_width + 7) / 8);
    return fields;
}

inline std::string Describe(const Config &cfg, const MicroOp &op, const Operands &fields) {
    auto arg = [&](const char *key) {
        auto i = op.args.find(key);
        if (i == op.args.end())
            return std::string("?");
        const auto &token = i->second;
        if (fields.contains(token))
            return fields.at(token);
        return token.starts_with("$") || token.starts_with("#") ? token.substr(1) : token;
    };
    if (op.action == "copy")
        return Tf("Copy {} to {}", arg("source"), arg("dest"));
    if (op.action == "alu") {
        const auto symbol = BinarySymbol(cfg, arg("op"));
        if (!symbol.empty() && op.args.contains("b"))
            return arg("out") + " = " + arg("a") + " " + symbol + " " + arg("b");
        return Tf("Calculate {}", arg("op"));
    }
    if (op.action == "halt")
        return T("Stop the processor");
    if (op.action == "branch")
        return op.args.contains("condition") ? T("Conditional jump") : T("Jump");
    if (op.action == "mem_read")
        return Tf("Read address {} into {}", arg("addr"), arg("out"));
    if (op.action == "mem_write")
        return Tf("Write {} to address {}", arg("data"), arg("addr"));
    if (op.action == "atomic_cas")
        return T("Compare and swap");
    if (op.action == "set_mode")
        return arg("mode") == "privileged" ? T("Switch to privileged mode") : T("Switch to user mode");
    if (op.action == "port_read")
        return Tf("Read port {} into {}", arg("port"), arg("out"));
    if (op.action == "port_write")
        return Tf("Write {} to port {}", arg("data"), arg("port"));
    if (op.action == "coproc_read")
        return Tf("Read coprocessor {}, register {} into {}", arg("cp"), arg("reg"), arg("out"));
    if (op.action == "coproc_write")
        return Tf("Write {} to coprocessor {}, register {}", arg("data"), arg("cp"), arg("reg"));
    return op.action;
}

// Keep protocol details one click away; ordinary instruction stepping stays compact.
inline const char *ActionHint(const MicroOp &op) {
    if (op.action == "port_read" || op.action == "port_write")
        return T("Port numbers are separate from memory addresses. An unconnected port reads as zero and ignores writes.");
    if (op.action == "coproc_read" || op.action == "coproc_write")
        return T("The two IDs select a coprocessor and one of its registers. If no register matches, reads return zero and writes have no effect.");
    if (op.action == "set_mode")
        return T("When protection is enabled, user code cannot switch itself to privileged mode.");
    return nullptr;
}

inline std::string InterruptStatus(const Config &cfg, const Executor &ex) {
    if (!cfg.interrupts_enabled)
        return T("Interrupts are disabled.");
    const int id = ex.pending_interrupt_id();
    if (id < 0)
        return T("No interrupt is pending.");
    for (const auto &v : cfg.interrupt_vectors)
        if (v.id == id)
            return Tf("Pending interrupt {}: handler address {}.", id, word_to_dec_string(v.address));
    return Tf("Pending interrupt {}: handler address {}.", id, id);
}

inline const Instruction *Definition(const Config &cfg, uint16_t opcode) {
    for (const auto &def : cfg.instructions)
        if (def.opcode == opcode)
            return &def;
    return nullptr;
}

inline std::string DeviceEvent(const Config &cfg, const Executor::DeviceAccess &event) {
    if (!event.cycle)
        return {};
    const auto &access = event.transfer;
    for (const auto &device : cfg.peripherals) {
        if (device.name != event.device_name)
            continue;
        if (access.address < device.address_start || access.address > device.address_end)
            continue;
        std::string name = device.name;
        const auto offset = access.address - device.address_start;
        for (const auto &reg : device.registers) {
            if (reg.offset >= 0 && reg.size_bytes > 0 && offset >= word_t(reg.offset) &&
                offset - reg.offset < word_t(reg.size_bytes)) {
                name += "." + reg.name;
                break;
            }
        }
        const auto *inst = Definition(cfg, event.opcode);
        const auto title = Tf("Cycle {} / {}", event.cycle, inst ? inst->name : "?");
        return title + "   " +
               Tf(access.write ? "Sent {} to {} at address {}."
                               : "Received {} from {} at address {}.",
                  word_to_dec_string(access.value), name, word_to_dec_string(access.address));
    }
    return {};
}

// Use only completed operations. Decode may already have populated the
// executor's diagnostic buses with a preview of the first operation.
inline std::string Transfer(const CPU &cpu) {
    const auto &ex = cpu.get_executor();
    const auto &inst = ex.get_current_inst();
    const auto &cfg = cpu.get_config();
    if (ex.get_state() == ExecutionState::DECODE)
        return Tf("Fetched the command from address {}.",
                  word_to_dec_string(ex.instruction_address()));
    if (!inst.is_valid)
        return T("Choose a block to see its role in the processor.");
    const auto *def = Definition(cfg, inst.opcode);
    const auto done = ex.get_current_uop_index();
    if (!def || !done || done > def->microcode.size())
        return Tf("Decoded {}. The processor now knows which steps to perform.", inst.name);
    const auto &op = def->microcode[done - 1];
    const auto fields = ResolveFields(cfg, inst);
    std::string text = inst.name + "   ";
    if (op.action == "mem_read" || op.action == "mem_write") {
        const auto access = ex.last_access();
        return text +
               Tf(access.write ? "Last write: {} to address {}." : "Last read: {} from address {}.",
                  word_to_dec_string(access.value), word_to_dec_string(access.address));
    }
    if (op.action == "halt")
        return text + T("Program finished");
    if (op.action == "branch")
        return text + Tf("Program counter: {}", word_to_dec_string(cpu.get_registers().get_pc()));
    text += Describe(cfg, op, fields);
    if (op.action == "copy" || op.action == "alu" || op.action == "port_read" ||
        op.action == "port_write" || op.action == "coproc_read" || op.action == "coproc_write")
        text +=
            "   " + Tf("Value on the data path: {}", word_to_dec_string(ex.get_last_data_val()));
    return text;
}

inline int RemainingExecutionCycles(const Instruction &inst, const Executor &ex) {
    if (ex.get_state() != ExecutionState::EXECUTE_UOPS || ex.is_halted())
        return 0;
    if (inst.latency_mode == LatencyMode::STRICT)
        return std::max(0, inst.execution_latency - ex.get_current_execution_cycles());
    if (ex.get_current_uop_index() < inst.microcode.size())
        return -1;
    if (inst.latency_mode == LatencyMode::ADDITIVE)
        return std::max(0, inst.execution_latency - ex.get_current_uop_cycles());
    if (inst.latency_mode == LatencyMode::BOTTLENECK)
        return std::max(0, inst.execution_latency - ex.get_current_execution_cycles());
    return 0;
}

inline const char *FaultHint(std::string_view error) {
    if (error.starts_with("Decode Error"))
        return T("Check the jump target and make sure the program ends with a stop command.");
    if (error.starts_with("Memory Alignment"))
        return T("Align the address to the size of the value being transferred.");
    if (error.starts_with("Memory") || error.starts_with("Page"))
        return T(
            "Check the address and the read, write and execute permissions of its memory region.");
    if (error.starts_with("Privilege"))
        return T("Check whether this command requires privileged mode.");
    return T("Check the current command and its inputs. Go back one step to inspect the values.");
}

inline std::string Explain(const CPU &cpu, const CPU::Snapshot &before) {
    const auto &ex = cpu.get_executor();
    const auto &inst = ex.get_current_inst();
    const auto &prev = before.executor;
    const auto &stats = ex.get_stats();
    if (ex.get_state() == ExecutionState::DECODE)
        return T("The processor fetched the instruction from memory.");
    std::string text = inst.name;
    auto append = [&](const std::string &part) {
        if (!text.empty())
            text += "   ";
        text += part;
    };
    if (stats.micro_ops > prev.stats.micro_ops) {
        const auto fields = ResolveFields(cpu.get_config(), inst);
        for (const auto &def : cpu.get_config().instructions) {
            if (def.opcode != inst.opcode)
                continue;
            const size_t end = std::min(ex.get_current_uop_index(), def.microcode.size());
            const size_t count = std::min<size_t>(end, stats.micro_ops - prev.stats.micro_ops);
            for (size_t i = end - count; i < end; ++i) {
                const auto &op = def.microcode[i];
                if (op.action == "alu" && op.args.contains("op") && count == 1) {
                    std::string inputs = word_to_dec_string(ex.get_last_alu_a());
                    if (op.args.contains("b"))
                        inputs += ", " + word_to_dec_string(ex.get_last_alu_b());
                    const auto name = op.args.at("op");
                    const auto symbol = BinarySymbol(cpu.get_config(), name);
                    const auto result = word_to_dec_string(ex.get_last_alu_out());
                    if (!symbol.empty() && op.args.contains("b")) {
                        append(word_to_dec_string(ex.get_last_alu_a()) + " " + symbol + " " +
                               word_to_dec_string(ex.get_last_alu_b()) + " = " + result);
                    } else {
                        append(Tf("Result of {}: {}",
                                  op.args.contains("c") ? name : name + "(" + inputs + ")",
                                  result));
                    }
                } else if (op.action == "branch") {
                    append(ex.branch_taken() ? T("Branch taken.") : T("Branch not taken."));
                } else {
                    append(Describe(cpu.get_config(), op, fields));
                }
            }
            break;
        }
    } else if (prev.state == ExecutionState::DECODE) {
        append(T("The processor decoded the instruction."));
    } else if (ex.get_state() == ExecutionState::FETCH || ex.get_state() == ExecutionState::DONE) {
        append(T("Instruction complete."));
    } else {
        append(T("The processor is waiting for the operation to finish."));
    }
    if (prev.interrupt_pending && ex.pending_interrupt_id() < 0 &&
        ex.get_state() == ExecutionState::FETCH)
        append(Tf("Interrupt accepted. Next instruction address: {}.",
                  word_to_dec_string(cpu.get_registers().get_pc())));
    if (stats.memory_reads > prev.stats.memory_reads ||
        stats.memory_writes > prev.stats.memory_writes) {
        const auto access = ex.last_access();
        append(Tf(access.write ? "Last write: {} to address {}." : "Last read: {} from address {}.",
                  word_to_dec_string(access.value), word_to_dec_string(access.address)));
    }
    const auto &regs = cpu.get_registers();
    for (const auto &def : regs.get_defs()) {
        if (def.is_alias || def.parent_index >= 0)
            continue;
        const auto old = RegisterFile::read_from(def, before.registers);
        const auto now = regs.read(def.name);
        if (old != now)
            append(def.name + " " + word_to_dec_string(old) + " -> " + word_to_dec_string(now));
    }
    if (cpu.is_halted())
        append(T("Program finished. Restart to run it again."));
    return text;
}

inline std::string Example(const Config &cfg, const Instruction &inst, Operands *fields = nullptr) {
    std::vector<std::string> names;
    for (const auto &r : cfg.registers)
        if (r.role.empty() && !r.is_alias && r.parent_index < 0)
            names.push_back(r.name);
    if (names.empty() && !cfg.registers.empty())
        names.push_back(cfg.registers.front().name);
    std::string line = inst.name;
    bool first = true;
    for (int enc : inst.encoding) {
        if (enc >= 0)
            continue;
        line += first ? " " : ", ";
        first = false;
        std::string value;
        if (enc >= -3) {
            if (names.empty())
                return {};
            value = names[enc == -2 && names.size() > 1 ? 1 : 0];
        } else {
            value = enc == -7 || enc == -4 ? "0" : "1";
        }
        line += value;
        if (fields) {
            static constexpr const char *tokens[] = {"@imm",    "@dest", "@src",   "@addr_reg",
                                                     "@offset", "@imm8", "@imm16", "@address"};
            (*fields)[tokens[enc >= -7 ? -enc : 0]] = value;
        }
    }
    return line;
}
} // namespace Learning
