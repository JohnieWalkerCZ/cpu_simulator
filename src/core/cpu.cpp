#include "cpu.hpp"
#include "execution/executor.hpp"
#include <cstdint>
#include <fstream>
#include <nlohmann/json.hpp>
#include <vector>

CPU::CPU(Config &cfg)
    : cfg_(cfg), regs_(cfg), mem_(cfg), alu_(cfg),
      executor_(cfg, regs_, mem_, alu_), code_(std::vector<uint8_t>()),
      load_address_(0) {

    for (const auto &p_def : cfg.peripherals) {
        if (p_def.type == "declarative") {
            dec_peripherals_.emplace_back(*this, p_def);
        }
    }

    for (auto &dp : dec_peripherals_) {
        mem_.map_io_region(
            dp.get_start_address(), dp.get_end_address(),
            [&dp, start = dp.get_start_address()](word_t addr) {
                return dp.read(addr - start);
            },
            [&dp, start = dp.get_start_address()](word_t addr, word_t val) {
                dp.write(addr - start, val);
            }, dp.get_name());
    }

    reset();
}

void CPU::load_program(const std::vector<uint8_t> &code, word_t address) {
    code_ = code;
    load_address_ = address;

    mem_.load_program(code, address);
}

void CPU::step() {
    do {
        step_uop();
    } while (executor_.get_state() != ExecutionState::FETCH && !is_halted());
}

void CPU::step_uop() {
    executor_.step_uop();
    for (auto &p : dec_peripherals_) {
        p.tick();
    }
}

void CPU::run(int max_cycles) {
    int count = 0;
    while (!executor_.is_halted() && count < max_cycles) {
        step();
        count++;
    }
    if (executor_.is_halted() && cfg_.export_config.enabled)
        executor_.export_diagnostics(cfg_.export_config.path,
                                     cfg_.export_config.format);
}

void CPU::reset() {
    regs_.reset();
    mem_.reset();

    executor_.reset();

    for (auto &p : dec_peripherals_) {
        p.reset();
    }

    if (!code_.empty()) {
        mem_.load_program(code_, load_address_);
        regs_.set_pc(load_address_);
    }
}

void CPU::trigger_interrupt(int interrupt_id) {
    executor_.trigger_interrupt(interrupt_id);
}

CPU::Snapshot CPU::take_snapshot() const {
    Snapshot snapshot{regs_.get_physical_registers(), mem_.capture_snapshot(),
                      executor_.take_snapshot(), {}};
    for (const auto &peripheral : dec_peripherals_)
        snapshot.peripherals.push_back(peripheral.capture_snapshot());
    return snapshot;
}

void CPU::restore_snapshot(const Snapshot &snapshot) {
    regs_.set_physical_registers(snapshot.registers);
    mem_.restore_snapshot(snapshot.memory);
    executor_.restore_snapshot(snapshot.executor);
    for (size_t i = 0; i < dec_peripherals_.size() && i < snapshot.peripherals.size(); ++i)
        dec_peripherals_[i].restore_snapshot(snapshot.peripherals[i]);
}
