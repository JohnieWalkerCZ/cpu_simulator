#pragma once
#include "../config.hpp"
#include "../wide_int.hpp"
#include <cstdint>
#include <deque>
#include <functional>
#include <nlohmann/json.hpp>
#include <string>
#include <unordered_map>
#include <vector>

class CPU;
class ExprParser;

class DeclarativePeripheral {
    friend class ExprParser;

  public:
    struct Snapshot {
        std::unordered_map<std::string, word_t> registers;
        std::unordered_map<std::string, word_t> internal_vars;
        std::deque<char> rx_fifo;
        std::deque<char> tx_fifo;
    };

    DeclarativePeripheral(CPU &cpu, const PeripheralDef &def);

    void reset();
    void tick();
    word_t read(word_t offset);
    void write(word_t offset, word_t value);

    void set_host_print_hook(std::function<void(char)> hook) {
        host_print_ = hook;
    }
    void set_host_pop_hook(std::function<char()> hook) { host_pop_ = hook; }

    word_t evaluate_expr(const std::string &expr, word_t context_value);
    std::string get_name() { return def_.name; };
    const std::unordered_map<std::string, word_t> &get_registers() const {
        return registers_;
    }
    const std::unordered_map<std::string, word_t> &get_internal_vars() const {
        return internal_vars_;
    }

    word_t get_start_address() const { return def_.address_start; }
    word_t get_end_address() const { return def_.address_end; }
    Snapshot capture_snapshot() const {
        return {registers_, internal_vars_, rx_fifo_, tx_fifo_};
    }
    void restore_snapshot(const Snapshot &snapshot) {
        registers_ = snapshot.registers;
        internal_vars_ = snapshot.internal_vars;
        rx_fifo_ = snapshot.rx_fifo;
        tx_fifo_ = snapshot.tx_fifo;
    }

  private:
    CPU &cpu_;
    PeripheralDef def_;

    std::unordered_map<std::string, word_t> registers_;
    std::unordered_map<std::string, word_t> internal_vars_;
    std::function<void(char)> host_print_;
    std::function<char()> host_pop_;
    std::deque<char> rx_fifo_;
    std::deque<char> tx_fifo_;
    size_t rx_fifo_size_ = 0;
    size_t tx_fifo_size_ = 0;

    void execute_ast(const nlohmann::json &ast, word_t context_value);
    word_t get_var(const std::string &name, word_t ctx);
};
