#pragma once
#include "cpu.hpp"
#include <cstddef>
#include <deque>

// Execution timeline: CPU states recorded before each step, so the user can
// step back or jump to any recorded point and forward again.
//
// Positions 0..size()-1 are recorded states. While the CPU runs normally the
// cursor is "live" (== size()): the current state is not stored yet. Jumping
// away from live first stores the current state as the last entry, so it can
// be returned to. Stepping from an earlier position drops the states after
// it (like undo followed by a new edit).
class ExecutionHistory {
  public:
    explicit ExecutionHistory(size_t capacity = 1000) : capacity_(capacity) {}

    void clear() {
        states_.clear();
        cursor_ = 0;
    }

    // Call before stepping the CPU.
    void record(const CPU &cpu) {
        if (!at_live())
            states_.erase(states_.begin() + static_cast<long>(cursor_), states_.end());
        push(cpu.take_snapshot());
        cursor_ = states_.size();
    }

    // Restores recorded state `index` (clamped to the recorded range).
    void seek(CPU &cpu, size_t index) {
        if (states_.empty())
            return;
        // Keep the live state so the user can come back to it. It may exceed
        // the capacity by one; record() trims again.
        if (at_live())
            states_.push_back(cpu.take_snapshot());
        if (index >= states_.size())
            index = states_.size() - 1;
        cpu.restore_snapshot(states_[index]);
        cursor_ = index;
    }

    // One recorded state back; false when there is none.
    bool step_back(CPU &cpu) {
        const size_t position = at_live() ? states_.size() : cursor_;
        if (position == 0)
            return false;
        seek(cpu, position - 1);
        return true;
    }

    const CPU::Snapshot *previous() const {
        return cursor_ ? &states_[cursor_ - 1] : nullptr;
    }

    bool at_live() const { return cursor_ == states_.size(); }
    size_t size() const { return states_.size(); }
    size_t cursor() const { return cursor_; }
    // Total cycles of the CPU when state `index` was recorded.
    int cycle_at(size_t index) const { return states_.at(index).executor.cycles; }

  private:
    std::deque<CPU::Snapshot> states_;
    size_t cursor_ = 0;
    size_t capacity_;

    void push(CPU::Snapshot snapshot) {
        states_.push_back(std::move(snapshot));
        while (states_.size() > capacity_)
            states_.pop_front();
    }
};
