#pragma once
#include "../alu/alu.hpp"
#include "../config.hpp"
#include "../memory/memory.hpp"
#include "../registers/register_file.hpp"
#include "../wide_int.hpp"
#include "decoder.hpp"
#include <deque>
#include <functional>
#include <iterator>
#include <unordered_map>
#include <vector>

enum class ExecutionState { FETCH, DECODE, EXECUTE_UOPS, DONE };

struct ExecutionTraceEntry {
    int cycle;
    word_t pc;
    ExecutionState state;
    size_t uop_index;
    std::string instruction;
};

struct ExecutionStats {
    uint64_t instructions = 0;
    uint64_t micro_ops = 0;
    uint64_t instruction_fetches = 0; // memory units read while fetching
    uint64_t memory_reads = 0;
    uint64_t memory_writes = 0;
    std::unordered_map<std::string, uint64_t> instruction_counts;
    uint64_t pipeline_stalls = 0;
    uint64_t pipeline_flushes = 0;
    uint64_t branch_predictions = 0;
    uint64_t branch_prediction_hits = 0;
};

class Executor {
  public:
    using WatchpointCallback = std::function<void(word_t, bool)>;

    Executor(Config &config, RegisterFile &regs, Memory &mem, ALU &alu);

    void step_uop();
    void reset();

    ExecutionState get_state() const { return state_; }
    const DecodedInstruction &get_current_inst() const { return current_inst_; }
    size_t get_current_uop_index() const { return uop_index_; }
    bool is_halted() const { return halted_; }
    int get_total_cycles() const { return cycles_; }
    int get_current_uop_cycles() const { return current_uop_cycles_; }
    int get_current_uop_latency() const;
    bool privileged_mode() const { return privileged_mode_; }
    int pending_interrupt_id() const { return interrupt_pending_ ? pending_interrupt_id_ : -1; }
    int pending_stalls() const { return stall_cycles_; }
    void trigger_interrupt(int interrupt_id);
    int get_current_execution_cycles() const {
        return current_execution_cycles_;
    }
    word_t instruction_address() const {
        return state_ == ExecutionState::FETCH ? regs_.get_pc() : fetch_pc_;
    }
    int get_units_fetched() const { return units_fetched_; }
    const ExecutionStats &get_stats() const { return stats_; }
    struct TraceView {
        using Iterator = std::deque<ExecutionTraceEntry>::const_iterator;
        Iterator first, past_last;
        Iterator begin() const { return first; }
        Iterator end() const { return past_last; }
        auto rbegin() const { return std::make_reverse_iterator(past_last); }
        auto rend() const { return std::make_reverse_iterator(first); }
        bool empty() const { return first == past_last; }
        std::size_t size() const { return static_cast<std::size_t>(past_last - first); }
    };
    // Keep the bounded log while seeking; report only the current prefix.
    TraceView get_trace() const;
    void clear_trace() { trace_.clear(); }
    // Counters plus derived CPI and memory-subsystem statistics, shared by
    // export_diagnostics() and cpu_validate.
    nlohmann::json stats_json() const;
    void export_diagnostics(const std::string &path,
                            const std::string &format = "json") const;
    void set_watchpoint_callback(WatchpointCallback callback) {
        watchpoint_callback_ = std::move(callback);
    }

    struct DataAccess {
        word_t address = 0;
        word_t value = 0;
        bool write = false;
    };
    struct DeviceAccess {
        DataAccess transfer{};
        std::string device_name;
        uint16_t opcode = 0;
        int cycle = 0; // zero until the first completed memory-mapped access
    };
    const DeviceAccess &last_device_access() const { return last_device_access_; }
    bool branch_taken() const { return current_branch_taken_; }
    DataAccess last_access() const { return last_access_; }

    struct ExecutorSnapshot {
        ExecutionState state;
        DecodedInstruction current_inst;
        size_t uop_index;
        int units_fetched;
        bool halted;
        int cycles;
        word_t fetch_pc;
        uint64_t fetched_bits;
        word_t raw_inst_bits;
        int total_bits_to_decode;
        int current_uop_cycles;
        bool interrupt_pending;
        int pending_interrupt_id;
        bool pc_modified;
        int stall_cycles;
        bool current_is_branch;
        bool current_branch_taken;
        std::vector<int> previous_dest_registers;
        bool privileged_mode;
        int current_execution_cycles;
        word_t last_data_val;
        word_t last_addr_val;
        word_t last_alu_a;
        word_t last_alu_b;
        word_t last_alu_out;
        ExecutionStats stats;
        DataAccess last_access;
        DeviceAccess last_device_access;
    };

    ExecutorSnapshot take_snapshot() const {
        return {state_,
                current_inst_,
                uop_index_,
                units_fetched_,
                halted_,
                cycles_,
                fetch_pc_,
                fetched_bits_,
                raw_inst_bits_,
                total_bits_to_decode_,
                current_uop_cycles_,
                interrupt_pending_,
                pending_interrupt_id_,
                pc_modified_,
                stall_cycles_,
                current_is_branch_,
                current_branch_taken_,
                previous_dest_registers_,
                privileged_mode_,
                current_execution_cycles_,
                last_data_val_,
                last_addr_val_,
                last_alu_a_,
                last_alu_b_,
                last_alu_out_,
                stats_, last_access_, last_device_access_};
    }

    void restore_snapshot(const ExecutorSnapshot &snap) {
        state_ = snap.state;
        current_inst_ = snap.current_inst;
        uop_index_ = snap.uop_index;
        units_fetched_ = snap.units_fetched;
        halted_ = snap.halted;
        cycles_ = snap.cycles;
        fetch_pc_ = snap.fetch_pc;
        fetched_bits_ = snap.fetched_bits;
        raw_inst_bits_ = snap.raw_inst_bits;
        total_bits_to_decode_ = snap.total_bits_to_decode;
        current_uop_cycles_ = snap.current_uop_cycles;
        interrupt_pending_ = snap.interrupt_pending;
        pending_interrupt_id_ = snap.pending_interrupt_id;
        pc_modified_ = snap.pc_modified;
        stall_cycles_ = snap.stall_cycles;
        current_is_branch_ = snap.current_is_branch;
        current_branch_taken_ = snap.current_branch_taken;
        previous_dest_registers_ = snap.previous_dest_registers;
        privileged_mode_ = snap.privileged_mode;
        current_execution_cycles_ = snap.current_execution_cycles;
        last_data_val_ = snap.last_data_val;
        last_addr_val_ = snap.last_addr_val;
        last_alu_a_ = snap.last_alu_a;
        last_alu_b_ = snap.last_alu_b;
        last_alu_out_ = snap.last_alu_out;
        stats_ = snap.stats;
        last_access_ = snap.last_access;
        last_device_access_ = snap.last_device_access;
    }

    word_t get_last_data_val() const { return last_data_val_; }
    word_t get_last_addr_val() const { return last_addr_val_; }
    word_t get_last_alu_a() const { return last_alu_a_; }
    word_t get_last_alu_b() const { return last_alu_b_; }
    word_t get_last_alu_out() const { return last_alu_out_; }

  private:
    Config &config_;
    RegisterFile &regs_;
    Memory &mem_;
    ALU &alu_;
    Decoder decoder_;

    ExecutionState state_ = ExecutionState::FETCH;
    DecodedInstruction current_inst_;
    size_t uop_index_ = 0;
    int units_fetched_ = 0;
    bool halted_ = false;
    int cycles_ = 0;
    word_t fetch_pc_ = 0;
    uint64_t fetched_bits_ = 0;
    int pc_idx_ = -1;
    int sp_idx_ = -1;
    int flags_idx_ = -1;
    word_t raw_inst_bits_ = 0;
    int total_bits_to_decode_ = 0;
    int current_uop_cycles_ = 0;
    bool interrupt_pending_ = false;
    int pending_interrupt_id_ = -1;
    bool pc_modified_ = false;
    int stall_cycles_ = 0;
    bool current_is_branch_ = false;
    bool current_branch_taken_ = false;
    std::vector<int> previous_dest_registers_;
    bool privileged_mode_ = true;
    int current_execution_cycles_ = 0;

    // Captured diagnostics registers
    word_t last_data_val_ = 0;
    word_t last_addr_val_ = 0;
    word_t last_alu_a_ = 0;
    word_t last_alu_b_ = 0;
    word_t last_alu_out_ = 0;

    DataAccess last_access_;
    DeviceAccess last_device_access_;
    ExecutionStats stats_;
    std::deque<ExecutionTraceEntry> trace_;
    WatchpointCallback watchpoint_callback_;

    std::unordered_map<uint16_t, std::vector<MicroOp>> microcode_map_;

    void perform_uop(const MicroOp &uop);
    void pre_resolve_diagnostics();
    word_t resolve_operand(const std::string &arg);
    void write_operand(const std::string &arg, word_t value);
    int get_operand_width(const std::string &arg);

    void notify_watchpoint(word_t address, bool is_write) {
        if (watchpoint_callback_)
            watchpoint_callback_(address, is_write);
    }
    int interrupt_priority(int interrupt_id) const;
    word_t interrupt_target(int interrupt_id) const;
};
