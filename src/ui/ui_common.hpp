#pragma once
#include "i18n.hpp"
#include "core/cpu.hpp"
#include "core/history.hpp"
#include "core/peripherals/pixel_format.hpp"
#include "imgui.h"
#include <SDL.h>
#include <atomic>
#include <chrono>
#include <cmath>
#include <iostream>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// Forward Declarations of Peripherals management functions (defined in
// ui_peripherals.hpp)
struct Config;
struct PeripheralsState;
class CPU;
void ResetPeripheralsState(const Config &config, PeripheralsState &p_state);
void InitializePeripherals(CPU &cpu, PeripheralsState &p_state);

enum class UITheme { MODERN_DARK, RETRO_AMBER, GREEN_PHOSPHOR, FLAT_CLASSIC };

enum class DataBusRoute {
    MEM_TO_REG,
    REG_TO_MEM,
    DECODER_TO_REG,
    REG_TO_REG,
    INACTIVE
};

struct BusHighlighter {
    float data_bus = 0.0f;
    float address_bus = 0.0f;
    float alu_path = 0.0f;
    float reg_file_path = 0.0f;
    float mmio_path = 0.0f;
    float ir_bus = 0.0f;
    float ctrl_alu_bus = 0.0f;
    float ctrl_reg_bus = 0.0f;
    float ctrl_mem_bus = 0.0f;
    float ctrl_periph_bus = 0.0f;

    std::string data_val = "";
    std::string address_val = "";
    std::string alu_a_val = "";
    std::string alu_b_val = "";
    std::string alu_out_val = "";
    std::string active_peripheral_name = "";

    bool alu_a_is_reg = true;
    bool alu_b_is_reg = true;
    int alu_a_reg_row = 2;
    int alu_b_reg_row = 3;
    bool branch_taken = true;
    DataBusRoute data_bus_route = DataBusRoute::INACTIVE;

    void decay(float delta_time, float decay_rate = 3.0f) {
        auto step = [&](float &val) {
            val -= delta_time * decay_rate;
            if (val < 0.0f)
                val = 0.0f;
        };
        step(data_bus);
        step(address_bus);
        step(alu_path);
        step(reg_file_path);
        step(mmio_path);
        step(ir_bus);
        step(ctrl_alu_bus);
        step(ctrl_reg_bus);
        step(ctrl_mem_bus);
        step(ctrl_periph_bus);
    }
};

struct StackFrameState {
    bool initialized = false;
    word_t last_sp = 0;
    std::vector<word_t> frame_boundaries; // assumes a descending stack
};

// Frame buffer of a "color_display": raw pixel values (format.bits() wide),
// row-major, plus the registers of its "registers" mode.
struct PixelBuffer {
    int width = 8, height = 8;
    PixelFormat format;
    std::vector<uint32_t> raw;
    uint32_t x = 0, y = 0, color = 0, color_hi = 0;
};

struct PeripheralsState {
    std::unordered_map<std::string, std::string> console_buffers;
    std::unordered_map<std::string, std::vector<bool>> led_matrices;
    std::unordered_map<std::string, PixelBuffer> pixel_buffers;
    std::unordered_map<std::string, uint64_t> key_states;
};

struct GUIState {
    // Shared with the background CPU worker thread (see RunCPUWorkerLoop) --
    // accessed from both the UI thread and the worker, so these are atomic
    // rather than plain fields. cpu_mutex additionally guards the CPU
    // instance itself plus `history`/`breakpoints`/`cpu_error_message`/
    // `last_breakpoint_hit`, which the worker mutates while stepping.
    std::atomic<bool> is_running{false};
    std::atomic<float> clock_speed{2.0f};
    std::atomic<bool> run_by_uop{false};
    std::atomic<bool> stop_worker{false};
    std::mutex cpu_mutex;

    bool large_memory_page = false;
    word_t flash_start = 0;
    word_t inspected_byte = 0;
    word_t memory_start = 0;
    char memory_target[48] = "0";
    bool invalid_target = false;
    const char *pending_preset = nullptr; // points into the static preset table
    bool show_register_bits = false;
    bool show_subreg_hierarchy = true;

    float zoom = 1.0f;
    ImVec2 pan = ImVec2(0.0f, 0.0f);

    ExecutionHistory<PeripheralsState> history; // timeline for STEP BACK and the slider
    std::unordered_set<word_t, WordHash> breakpoints;
    std::unordered_set<word_t, WordHash> read_watchpoints;
    std::unordered_set<word_t, WordHash> write_watchpoints;
    word_t last_breakpoint_hit = ~static_cast<word_t>(0);
    word_t last_watchpoint_hit = ~static_cast<word_t>(0);
    bool last_watchpoint_write = false;
    char watchpoint_address[64] = "";
    bool watchpoint_on_read = true;
    bool watchpoint_on_write = true;
    std::string watchpoint_status;

    char asm_source[8 * 1000] = "";
    size_t asm_error_line = 0;
    size_t highlighted_line = 0;
    std::string loaded_source;
    std::unordered_map<word_t, size_t, WordHash> source_lines;
    bool source_changed() const { return loaded_source != asm_source; }
    bool has_unsaved_session() const {
        return history.size() != 0 || (asm_source[0] && !sample_loaded);
    }
    bool ready() const { return !loaded_source.empty() && !source_changed() && !asm_error; }
    void source_edited() {
        is_running = false;
        sample_loaded = false;
        asm_error_line = 0;
        asm_detail.clear();
        asm_status.clear();
        asm_error = false;
    }
    std::string asm_detail;
    std::string asm_status = "";
    bool asm_error = false;
    bool sample_loaded = false;
    enum class ExecutionFocus { None, Instructions, Microcode };
    ExecutionFocus execution_focus = ExecutionFocus::None;

    std::string cpu_error_message = "";

    UITheme active_theme = UITheme::MODERN_DARK;
    BusHighlighter highlighter;
    StackFrameState stack_frames;
};

inline std::string FormatHexValue(word_t val, int width) {
    return "0x" + word_to_hex_string(val, width);
}

inline int MapRegToRow(int reg_idx, const RegisterFile &regs) {
    if (reg_idx < 0 || reg_idx >= static_cast<int>(regs.get_defs().size()))
        return 0;
    return reg_idx;
}

// Inspect backing bytes without executing a read, filling the cache or
// invoking an MMIO callback. As in the executor, translate each byte separately.
inline std::optional<word_t> InspectAddress(const Config &cfg, word_t address) {
    if (!cfg.mmu_enabled) return address;
    const auto mask = mask_for_width(cfg.page_bits);
    for (const auto &mapping : cfg.page_mappings)
        if ((address & ~mask) == (mapping.virtual_start & ~mask))
            return (mapping.physical_start & ~mask) | (address & mask);
    return std::nullopt;
}

inline std::optional<word_t> InspectInstructionUnit(const Config &cfg, const Memory &mem,
                                                   word_t address) {
    const int bytes = (cfg.data_width + 7) / 8;
    word_t value = 0;
    for (int i = 0; i < bytes; ++i) {
        if (address + i < address) return std::nullopt;
        const auto physical = InspectAddress(cfg, address + i);
        if (!physical || *physical >= mem.size()) return std::nullopt;
        const word_t byte = mem.is_harvard() ? mem.peek_instruction(*physical) : mem.peek(*physical);
        value |= byte << (8 * (cfg.endianness == "big" ? bytes - 1 - i : i));
    }
    return value & mask_for_width(cfg.data_width);
}

inline void UpdateHighlights(CPU &cpu, BusHighlighter &h, float delta_time) {
    h.decay(delta_time);

    auto &exec = cpu.get_executor();
    auto &config = cpu.get_config();
    auto &regs = cpu.get_registers();
    auto &mem = cpu.get_memory();

    if (exec.get_state() == ExecutionState::EXECUTE_UOPS ||
        exec.get_state() == ExecutionState::FETCH) {
        const bool fetch = exec.get_state() == ExecutionState::FETCH;
        if (fetch) {
            const word_t pc = regs.get_pc();
            auto raw = InspectInstructionUnit(config, mem, pc);
            int bits = config.data_width;
            if (raw) {
                Decoder decoder(config);
                const int total = decoder.get_total_bits(decoder.peek_opcode(*raw));
                const int bytes = (config.data_width + 7) / 8;
                for (int i = 1; bits < total; ++i) {
                    const auto next = InspectInstructionUnit(config, mem, pc + i * bytes);
                    if (!next || bits + config.data_width > 128) {
                        raw.reset();
                        break;
                    }
                    *raw = (*raw << config.data_width) | *next;
                    bits += config.data_width;
                }
            }
            h.data_val = raw ? FormatHexValue(*raw, bits) : "?";
        } else {
            h.data_val = FormatHexValue(exec.get_last_data_val(), config.data_width);
        }
        h.address_val = FormatHexValue(fetch ? regs.get_pc() : exec.get_last_addr_val(), config.addr_width);
        h.alu_a_val = FormatHexValue(exec.get_last_alu_a(), config.data_width);
        h.alu_b_val = FormatHexValue(exec.get_last_alu_b(), config.data_width);
        h.alu_out_val =
            FormatHexValue(exec.get_last_alu_out(), config.data_width);

        if (exec.get_state() == ExecutionState::FETCH) {
            h.address_bus = 1.0f;
            h.ir_bus = 1.0f;
            h.reg_file_path = 1.0f;
            h.data_bus_route = DataBusRoute::INACTIVE;

            // Trigger Fetch phase control signals
            h.ctrl_reg_bus = 1.0f; // Accessing Program Counter register
            h.ctrl_mem_bus = 1.0f; // Executing rom instruction fetch
        } else {
            const MicroOp *uop = nullptr;
            const auto &current_inst = exec.get_current_inst();
            for (const auto &inst : config.instructions) {
                if (inst.opcode == current_inst.opcode) {
                    size_t idx = exec.get_current_uop_index();
                    if (idx < inst.microcode.size()) {
                        uop = &inst.microcode[idx];
                    }
                    break;
                }
            }

            if (uop) {
                h.alu_a_is_reg = true;
                h.alu_b_is_reg = true;
                h.alu_a_reg_row = 2;
                h.alu_b_reg_row = 3;
                h.branch_taken = true;

                // Inspect active operand types (Registers vs Immediates) for
                // line routing
                if (uop->action == "copy" || uop->action == "alu") {
                    h.reg_file_path = 1.0f;
                    h.ctrl_reg_bus =
                        1.0f; // Highlight Register Select/Write path

                    if (uop->action == "copy") {
                        h.data_bus = 1.0f;
                        h.alu_path = 0.0f;
                        bool src_is_reg = true;
                        std::string src_arg = uop->args.at("source");
                        if (src_arg[0] == '@') {
                            std::string token = src_arg.substr(1);
                            if (current_inst.imms.count(token))
                                src_is_reg = false;
                        } else if (src_arg[0] == '#') {
                            src_is_reg = false;
                        }
                        h.data_bus_route = src_is_reg
                                               ? DataBusRoute::REG_TO_REG
                                               : DataBusRoute::DECODER_TO_REG;
                    } else if (uop->action == "alu") {
                        h.alu_path = 1.0f;
                        h.ctrl_alu_bus = 1.0f; // Command the ALU operation
                        h.data_bus =
                            0.0f; // Keep data bus inactive during ALU steps
                        h.data_bus_route = DataBusRoute::INACTIVE;
                        if (uop->args.count("a")) {
                            std::string arg = uop->args.at("a");
                            if (arg[0] == '@') {
                                std::string token = arg.substr(1);
                                if (current_inst.imms.count(token))
                                    h.alu_a_is_reg = false;
                                else if (current_inst.regs.count(token)) {
                                    h.alu_a_is_reg = true;
                                    h.alu_a_reg_row = MapRegToRow(
                                        current_inst.regs.at(token), regs);
                                }
                            } else if (arg[0] == '#') {
                                h.alu_a_is_reg = false;
                            } else if (arg[0] == '$') {
                                h.alu_a_is_reg = true;
                                std::string role_name = arg.substr(1);
                                int found_row = -1;
                                if (role_name == "SP") {
                                    found_row =
                                        regs.find_by_role("stack_pointer");
                                    if (found_row == -1)
                                        found_row = regs.find_by_role("sp");
                                } else if (role_name == "PC") {
                                    found_row =
                                        regs.find_by_role("program_counter");
                                    if (found_row == -1)
                                        found_row = regs.find_by_role("pc");
                                } else {
                                    found_row = regs.find_by_role(role_name);
                                }
                                h.alu_a_reg_row = MapRegToRow(found_row, regs);
                            }
                        }
                        if (uop->args.count("b")) {
                            std::string arg = uop->args.at("b");
                            if (arg[0] == '@') {
                                std::string token = arg.substr(1);
                                if (current_inst.imms.count(token))
                                    h.alu_b_is_reg = false;
                                else if (current_inst.regs.count(token)) {
                                    h.alu_b_is_reg = true;
                                    h.alu_b_reg_row = MapRegToRow(
                                        current_inst.regs.at(token), regs);
                                }
                            } else if (arg[0] == '#') {
                                h.alu_b_is_reg = false;
                            } else if (arg[0] == '$') {
                                h.alu_b_is_reg = true;
                                std::string role_name = arg.substr(1);
                                int found_row = -1;
                                if (role_name == "SP") {
                                    found_row =
                                        regs.find_by_role("stack_pointer");
                                    if (found_row == -1)
                                        found_row = regs.find_by_role("sp");
                                } else if (role_name == "PC") {
                                    found_row =
                                        regs.find_by_role("program_counter");
                                    if (found_row == -1)
                                        found_row = regs.find_by_role("pc");
                                } else {
                                    found_row = regs.find_by_role(role_name);
                                }
                                h.alu_b_reg_row = MapRegToRow(found_row, regs);
                            }
                        }
                    }
                } else if (uop->action == "mem_read" ||
                           uop->action == "mem_write") {
                    h.address_bus = 1.0f;
                    h.data_bus = 1.0f;
                    h.reg_file_path = 1.0f;
                    h.ctrl_reg_bus =
                        1.0f; // Accessing address pointer/destination registers

                    h.data_bus_route = (uop->action == "mem_read")
                                           ? DataBusRoute::MEM_TO_REG
                                           : DataBusRoute::REG_TO_MEM;
                    word_t addr = exec.get_last_addr_val();
                    const auto *device = mem.device_at(addr);
                    h.active_peripheral_name = device ? device->device_name : "";
                    if (device) {
                        h.mmio_path = 1.0f;
                        h.ctrl_periph_bus =
                            1.0f; // Target Peripheral Control Select
                    } else {
                        h.ctrl_mem_bus = 1.0f; // Target Memory Control Select
                    }
                } else if (uop->action == "port_read" ||
                           uop->action == "port_write") {
                    // Ports use Memory::port_regions_, a namespace separate
                    // from peripherals' memory-mapped ranges, so we can't
                    // attribute this to a specific peripheral by address.
                    h.reg_file_path = 1.0f;
                    h.ctrl_reg_bus = 1.0f;
                    h.mmio_path = 1.0f;
                    h.ctrl_periph_bus = 1.0f;
                    h.active_peripheral_name.clear();
                } else if (uop->action == "coproc_read" ||
                           uop->action == "coproc_write") {
                    // Coprocessor registers live inside RegisterFile itself
                    // (read_coproc/write_coproc) -- never touches memory or
                    // peripherals.
                    h.reg_file_path = 1.0f;
                    h.ctrl_reg_bus = 1.0f;
                    h.data_bus = 1.0f;
                    h.data_bus_route = DataBusRoute::REG_TO_REG;
                } else if (uop->action == "branch") {
                    bool taken = true;
                    if (uop->args.count("condition")) {
                        std::string c_str = uop->args.at("condition");
                        bool invert = (!c_str.empty() && c_str[0] == '!');
                        std::string search_type =
                            invert ? c_str.substr(1) : c_str;

                        int bit_pos = -1;
                        for (const auto &f_def : config.alu_flags) {
                            if (f_def.type == search_type) {
                                bit_pos = f_def.bit;
                                break;
                            }
                        }
                        if (bit_pos == -1) {
                            for (const auto &f_def : config.alu_flags) {
                                if (f_def.name == search_type) {
                                    bit_pos = f_def.bit;
                                    break;
                                }
                            }
                        }

                        if (bit_pos != -1) {
                            int flags_idx = regs.find_by_role("status_flags");
                            if (flags_idx < 0) flags_idx = regs.find_by_role("flags");
                            word_t f_register =
                                (flags_idx != -1) ? regs.read(flags_idx) : 0;
                            bool is_set = (f_register >> bit_pos) & 1;
                            taken = invert ? !is_set : is_set;
                        }
                    }
                    h.branch_taken = taken;
                    h.ctrl_reg_bus = 1.0f; // Directly modifying PC Register
                    h.data_bus_route = DataBusRoute::INACTIVE;
                    if (taken)
                        h.address_bus = 1.0f;
                }
            }
        }
    }
}

// Derives call-frame boundaries purely from $SP's movement between frames, with
// no dependency on instruction names -- a config can name its call/return
// instructions anything (or have none at all, see tiny4.json). Assumes a
// descending stack (SP decreases on push), true of every shipped config and
// the overwhelming majority of real ISAs.
inline void UpdateStackFrameTracking(CPU &cpu, GUIState &gui) {
    auto &regs = cpu.get_registers();
    int sp_idx = regs.find_by_role("stack_pointer");
    if (sp_idx == -1)
        sp_idx = regs.find_by_role("sp");

    auto &sf = gui.stack_frames;
    if (sp_idx == -1) {
        sf.initialized = false;
        return;
    }

    word_t sp = regs.read(sp_idx);
    if (!sf.initialized) {
        sf.last_sp = sp;
        sf.frame_boundaries.clear();
        sf.initialized = true;
        return;
    }

    if (sp < sf.last_sp) {
        sf.frame_boundaries.push_back(sf.last_sp);
    } else if (sp > sf.last_sp) {
        while (!sf.frame_boundaries.empty() && sp >= sf.frame_boundaries.back())
            sf.frame_boundaries.pop_back();
    }
    sf.last_sp = sp;
}

inline void ApplyTheme(UITheme theme) {
    ImGuiStyle &style = ImGui::GetStyle();
    style.WindowRounding = 4.0f;
    style.FrameRounding = 3.0f;
    style.WindowBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;

    switch (theme) {
    case UITheme::MODERN_DARK: {
        ImGui::StyleColorsDark();
        style.Colors[ImGuiCol_Text] = ImVec4(0.85f, 0.87f, 0.91f, 1.00f);
        style.Colors[ImGuiCol_TextDisabled] =
            ImVec4(0.40f, 0.44f, 0.52f, 1.00f);
        style.Colors[ImGuiCol_WindowBg] = ImVec4(0.12f, 0.14f, 0.18f, 1.00f);
        style.Colors[ImGuiCol_ChildBg] = ImVec4(0.09f, 0.10f, 0.14f, 1.00f);
        style.Colors[ImGuiCol_PopupBg] = ImVec4(0.15f, 0.17f, 0.22f, 1.00f);
        style.Colors[ImGuiCol_Border] = ImVec4(0.18f, 0.20f, 0.25f, 1.00f);
        style.Colors[ImGuiCol_BorderShadow] =
            ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
        style.Colors[ImGuiCol_FrameBg] = ImVec4(0.15f, 0.17f, 0.22f, 1.00f);
        style.Colors[ImGuiCol_FrameBgHovered] =
            ImVec4(0.20f, 0.23f, 0.29f, 1.00f);
        style.Colors[ImGuiCol_FrameBgActive] =
            ImVec4(0.25f, 0.28f, 0.36f, 1.00f);
        style.Colors[ImGuiCol_TitleBg] = ImVec4(0.15f, 0.17f, 0.22f, 1.00f);
        style.Colors[ImGuiCol_TitleBgActive] =
            ImVec4(0.18f, 0.20f, 0.25f, 1.00f);
        style.Colors[ImGuiCol_TitleBgCollapsed] =
            ImVec4(0.12f, 0.14f, 0.18f, 0.80f);
        style.Colors[ImGuiCol_MenuBarBg] = ImVec4(0.15f, 0.17f, 0.22f, 1.00f);
        style.Colors[ImGuiCol_ScrollbarBg] = ImVec4(0.12f, 0.14f, 0.18f, 1.00f);
        style.Colors[ImGuiCol_ScrollbarGrab] =
            ImVec4(0.20f, 0.23f, 0.29f, 1.00f);
        style.Colors[ImGuiCol_ScrollbarGrabHovered] =
            ImVec4(0.25f, 0.28f, 0.36f, 1.00f);
        style.Colors[ImGuiCol_ScrollbarGrabActive] =
            ImVec4(0.30f, 0.34f, 0.44f, 1.00f);
        style.Colors[ImGuiCol_CheckMark] = ImVec4(0.27f, 0.73f, 1.00f, 1.00f);
        style.Colors[ImGuiCol_SliderGrab] = ImVec4(0.27f, 0.73f, 1.00f, 1.00f);
        style.Colors[ImGuiCol_SliderGrabActive] =
            ImVec4(0.40f, 0.80f, 1.00f, 1.00f);
        style.Colors[ImGuiCol_Button] = ImVec4(0.20f, 0.23f, 0.29f, 1.00f);
        style.Colors[ImGuiCol_ButtonHovered] =
            ImVec4(0.27f, 0.73f, 1.00f, 1.00f);
        style.Colors[ImGuiCol_ButtonActive] =
            ImVec4(0.20f, 0.60f, 0.90f, 1.00f);
        style.Colors[ImGuiCol_Header] = ImVec4(0.20f, 0.23f, 0.29f, 1.00f);
        style.Colors[ImGuiCol_HeaderHovered] =
            ImVec4(0.25f, 0.28f, 0.36f, 1.00f);
        style.Colors[ImGuiCol_HeaderActive] =
            ImVec4(0.27f, 0.73f, 1.00f, 1.00f);
        style.Colors[ImGuiCol_Tab] = ImVec4(0.15f, 0.17f, 0.22f, 1.00f);
        style.Colors[ImGuiCol_TabHovered] = ImVec4(0.25f, 0.28f, 0.36f, 1.00f);
        style.Colors[ImGuiCol_TabActive] = ImVec4(0.18f, 0.20f, 0.25f, 1.00f);
        style.Colors[ImGuiCol_DockingPreview] =
            ImVec4(0.27f, 0.73f, 1.00f, 0.40f);
        style.Colors[ImGuiCol_DockingEmptyBg] =
            ImVec4(0.12f, 0.14f, 0.18f, 1.00f);
        break;
    }
    case UITheme::RETRO_AMBER: {
        ImGui::StyleColorsDark();
        style.WindowRounding = 0.0f;
        style.FrameRounding = 0.0f;
        style.ScrollbarRounding = 0.0f;
        style.GrabRounding = 0.0f;
        style.TabRounding = 0.0f;
        style.FrameBorderSize = 1.0f;

        style.Colors[ImGuiCol_Text] = ImVec4(1.00f, 0.65f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_TextDisabled] =
            ImVec4(0.50f, 0.30f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_WindowBg] = ImVec4(0.03f, 0.015f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_ChildBg] = ImVec4(0.015f, 0.008f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_PopupBg] = ImVec4(0.04f, 0.02f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_Border] = ImVec4(0.80f, 0.45f, 0.00f, 0.50f);
        style.Colors[ImGuiCol_BorderShadow] =
            ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
        style.Colors[ImGuiCol_FrameBg] = ImVec4(0.05f, 0.025f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_FrameBgHovered] =
            ImVec4(0.10f, 0.05f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_FrameBgActive] =
            ImVec4(0.15f, 0.08f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_TitleBg] = ImVec4(0.04f, 0.02f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_TitleBgActive] =
            ImVec4(0.20f, 0.10f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_TitleBgCollapsed] =
            ImVec4(0.03f, 0.015f, 0.00f, 0.80f);
        style.Colors[ImGuiCol_MenuBarBg] = ImVec4(0.04f, 0.02f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_ScrollbarBg] =
            ImVec4(0.03f, 0.015f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_ScrollbarGrab] =
            ImVec4(0.15f, 0.08f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_ScrollbarGrabHovered] =
            ImVec4(0.25f, 0.12f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_ScrollbarGrabActive] =
            ImVec4(0.40f, 0.20f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_CheckMark] = ImVec4(1.00f, 0.65f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_SliderGrab] = ImVec4(0.80f, 0.45f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_SliderGrabActive] =
            ImVec4(1.00f, 0.65f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_Button] = ImVec4(0.10f, 0.05f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_ButtonHovered] =
            ImVec4(0.25f, 0.12f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_ButtonActive] =
            ImVec4(0.45f, 0.22f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_Header] = ImVec4(0.10f, 0.05f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_HeaderHovered] =
            ImVec4(0.20f, 0.10f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_HeaderActive] =
            ImVec4(0.35f, 0.18f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_Tab] = ImVec4(0.04f, 0.02f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_TabHovered] = ImVec4(0.15f, 0.08f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_TabActive] = ImVec4(0.20f, 0.10f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_DockingPreview] =
            ImVec4(1.00f, 0.65f, 0.00f, 0.30f);
        style.Colors[ImGuiCol_DockingEmptyBg] =
            ImVec4(0.03f, 0.015f, 0.00f, 1.00f);
        break;
    }
    case UITheme::GREEN_PHOSPHOR: {
        ImGui::StyleColorsDark();
        style.WindowRounding = 0.0f;
        style.FrameRounding = 0.0f;
        style.ScrollbarRounding = 0.0f;
        style.GrabRounding = 0.0f;
        style.TabRounding = 0.0f;
        style.FrameBorderSize = 1.0f;

        style.Colors[ImGuiCol_Text] = ImVec4(0.00f, 1.00f, 0.25f, 1.00f);
        style.Colors[ImGuiCol_TextDisabled] =
            ImVec4(0.00f, 0.45f, 0.10f, 1.00f);
        style.Colors[ImGuiCol_WindowBg] = ImVec4(0.00f, 0.03f, 0.005f, 1.00f);
        style.Colors[ImGuiCol_ChildBg] = ImVec4(0.00f, 0.015f, 0.002f, 1.00f);
        style.Colors[ImGuiCol_PopupBg] = ImVec4(0.00f, 0.04f, 0.005f, 1.00f);
        style.Colors[ImGuiCol_Border] = ImVec4(0.00f, 0.80f, 0.20f, 0.50f);
        style.Colors[ImGuiCol_BorderShadow] =
            ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
        style.Colors[ImGuiCol_FrameBg] = ImVec4(0.00f, 0.05f, 0.01f, 1.00f);
        style.Colors[ImGuiCol_FrameBgHovered] =
            ImVec4(0.00f, 0.10f, 0.02f, 1.00f);
        style.Colors[ImGuiCol_FrameBgActive] =
            ImVec4(0.00f, 0.15f, 0.03f, 1.00f);
        style.Colors[ImGuiCol_TitleBg] = ImVec4(0.00f, 0.04f, 0.005f, 1.00f);
        style.Colors[ImGuiCol_TitleBgActive] =
            ImVec4(0.00f, 0.20f, 0.05f, 1.00f);
        style.Colors[ImGuiCol_TitleBgCollapsed] =
            ImVec4(0.00f, 0.03f, 0.005f, 0.80f);
        style.Colors[ImGuiCol_MenuBarBg] = ImVec4(0.00f, 0.04f, 0.005f, 1.00f);
        style.Colors[ImGuiCol_ScrollbarBg] =
            ImVec4(0.00f, 0.03f, 0.005f, 1.00f);
        style.Colors[ImGuiCol_ScrollbarGrab] =
            ImVec4(0.00f, 0.15f, 0.03f, 1.00f);
        style.Colors[ImGuiCol_ScrollbarGrabHovered] =
            ImVec4(0.00f, 0.25f, 0.05f, 1.00f);
        style.Colors[ImGuiCol_ScrollbarGrabActive] =
            ImVec4(0.00f, 0.40f, 0.08f, 1.00f);
        style.Colors[ImGuiCol_CheckMark] = ImVec4(0.00f, 1.00f, 0.25f, 1.00f);
        style.Colors[ImGuiCol_SliderGrab] = ImVec4(0.00f, 0.80f, 0.20f, 1.00f);
        style.Colors[ImGuiCol_SliderGrabActive] =
            ImVec4(0.00f, 1.00f, 0.25f, 1.00f);
        style.Colors[ImGuiCol_Button] = ImVec4(0.00f, 0.10f, 0.02f, 1.00f);
        style.Colors[ImGuiCol_ButtonHovered] =
            ImVec4(0.00f, 0.25f, 0.05f, 1.00f);
        style.Colors[ImGuiCol_ButtonActive] =
            ImVec4(0.00f, 0.45f, 0.09f, 1.00f);
        style.Colors[ImGuiCol_Header] = ImVec4(0.00f, 0.10f, 0.02f, 1.00f);
        style.Colors[ImGuiCol_HeaderHovered] =
            ImVec4(0.00f, 0.20f, 0.04f, 1.00f);
        style.Colors[ImGuiCol_HeaderActive] =
            ImVec4(0.00f, 0.35f, 0.07f, 1.00f);
        style.Colors[ImGuiCol_Tab] = ImVec4(0.00f, 0.04f, 0.005f, 1.00f);
        style.Colors[ImGuiCol_TabHovered] = ImVec4(0.00f, 0.15f, 0.03f, 1.00f);
        style.Colors[ImGuiCol_TabActive] = ImVec4(0.00f, 0.20f, 0.05f, 1.00f);
        style.Colors[ImGuiCol_DockingPreview] =
            ImVec4(0.00f, 1.00f, 0.25f, 0.30f);
        style.Colors[ImGuiCol_DockingEmptyBg] =
            ImVec4(0.00f, 0.03f, 0.005f, 1.00f);
        break;
    }
    case UITheme::FLAT_CLASSIC: {
        ImGui::StyleColorsLight();
        style.WindowRounding = 0.0f;
        style.FrameRounding = 0.0f;
        style.ScrollbarRounding = 0.0f;
        style.GrabRounding = 0.0f;
        style.TabRounding = 0.0f;
        style.FrameBorderSize = 1.0f;

        style.Colors[ImGuiCol_Text] = ImVec4(0.00f, 0.00f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_TextDisabled] =
            ImVec4(0.50f, 0.50f, 0.50f, 1.00f);
        style.Colors[ImGuiCol_WindowBg] = ImVec4(0.75f, 0.75f, 0.75f, 1.00f);
        style.Colors[ImGuiCol_ChildBg] = ImVec4(0.75f, 0.75f, 0.75f, 1.00f);
        style.Colors[ImGuiCol_PopupBg] = ImVec4(0.75f, 0.75f, 0.75f, 1.00f);
        style.Colors[ImGuiCol_Border] = ImVec4(0.50f, 0.50f, 0.50f, 1.00f);
        style.Colors[ImGuiCol_BorderShadow] =
            ImVec4(1.00f, 1.00f, 1.00f, 1.00f);
        style.Colors[ImGuiCol_FrameBg] = ImVec4(1.00f, 1.00f, 1.00f, 1.00f);
        style.Colors[ImGuiCol_FrameBgHovered] =
            ImVec4(0.95f, 0.95f, 0.95f, 1.00f);
        style.Colors[ImGuiCol_FrameBgActive] =
            ImVec4(0.90f, 0.90f, 0.90f, 1.00f);
        style.Colors[ImGuiCol_TitleBg] = ImVec4(0.50f, 0.50f, 0.50f, 1.00f);
        style.Colors[ImGuiCol_TitleBgActive] =
            ImVec4(0.00f, 0.00f, 0.50f, 1.00f);
        style.Colors[ImGuiCol_TitleBgCollapsed] =
            ImVec4(0.50f, 0.50f, 0.50f, 0.80f);
        style.Colors[ImGuiCol_MenuBarBg] = ImVec4(0.75f, 0.75f, 0.75f, 1.00f);
        style.Colors[ImGuiCol_ScrollbarBg] = ImVec4(0.88f, 0.88f, 0.85f, 1.00f);
        style.Colors[ImGuiCol_ScrollbarGrab] =
            ImVec4(0.75f, 0.75f, 0.75f, 1.00f);
        style.Colors[ImGuiCol_ScrollbarGrabHovered] =
            ImVec4(0.80f, 0.80f, 0.80f, 1.00f);
        style.Colors[ImGuiCol_ScrollbarGrabActive] =
            ImVec4(0.60f, 0.60f, 0.60f, 1.00f);
        style.Colors[ImGuiCol_CheckMark] = ImVec4(0.00f, 0.00f, 0.00f, 1.00f);
        style.Colors[ImGuiCol_SliderGrab] = ImVec4(0.75f, 0.75f, 0.75f, 1.00f);
        style.Colors[ImGuiCol_SliderGrabActive] =
            ImVec4(0.60f, 0.60f, 0.60f, 1.00f);
        style.Colors[ImGuiCol_Button] = ImVec4(0.75f, 0.75f, 0.75f, 1.00f);
        style.Colors[ImGuiCol_ButtonHovered] =
            ImVec4(0.85f, 0.85f, 0.85f, 1.00f);
        style.Colors[ImGuiCol_ButtonActive] =
            ImVec4(0.60f, 0.60f, 0.60f, 1.00f);
        style.Colors[ImGuiCol_Header] = ImVec4(0.00f, 0.00f, 0.50f, 1.00f);
        style.Colors[ImGuiCol_HeaderHovered] =
            ImVec4(0.10f, 0.10f, 0.60f, 1.00f);
        style.Colors[ImGuiCol_HeaderActive] =
            ImVec4(0.20f, 0.20f, 0.70f, 1.00f);
        style.Colors[ImGuiCol_Tab] = ImVec4(0.75f, 0.75f, 0.75f, 1.00f);
        style.Colors[ImGuiCol_TabHovered] = ImVec4(0.85f, 0.85f, 0.85f, 1.00f);
        style.Colors[ImGuiCol_TabActive] = ImVec4(0.75f, 0.75f, 0.75f, 1.00f);
        style.Colors[ImGuiCol_DockingPreview] =
            ImVec4(0.00f, 0.00f, 0.50f, 0.30f);
        style.Colors[ImGuiCol_DockingEmptyBg] =
            ImVec4(0.75f, 0.75f, 0.75f, 1.00f);
        break;
    }
    }
}

inline void DrawFlagLED(const char *label, bool active) {
    ImGui::BeginGroup();
    ImDrawList *draw_list = ImGui::GetWindowDrawList();
    ImVec2 pos = ImGui::GetCursorScreenPos();
    float size = 10.0f;
    float radius = size * 0.5f;
    ImVec2 center = ImVec2(pos.x + radius, pos.y + radius + 5);

    ImU32 color = active ? IM_COL32(0, 255, 0, 255) : IM_COL32(50, 50, 50, 255);
    ImU32 outline =
        active ? IM_COL32(100, 255, 100, 255) : IM_COL32(30, 30, 30, 255);

    draw_list->AddCircleFilled(center, radius, color);
    draw_list->AddCircle(center, radius, outline, 12, 2.0f);

    ImGui::Dummy(ImVec2(size + 5, size + 10));
    ImGui::SameLine();
    ImGui::Text("%s", label);
    ImGui::EndGroup();
}

inline void DrawDataCapsule(ImDrawList *draw_list, ImVec2 start, ImVec2 end,
                            const std::string &text, ImU32 text_color,
                            float intensity, float zoom = 1.0f) {
    if (text.empty() || intensity <= 0.1f)
        return;

    ImVec2 midpoint =
        ImVec2((start.x + end.x) / 2.0f, (start.y + end.y) / 2.0f);

    // Scale text bounds
    ImVec2 text_size = ImGui::CalcTextSize(text.c_str());
    text_size.x *= zoom;
    text_size.y *= zoom;

    float padding_x = 8.0f * zoom;
    float padding_y = 4.0f * zoom;
    ImVec2 rect_min = ImVec2(midpoint.x - text_size.x / 2.0f - padding_x,
                             midpoint.y - text_size.y / 2.0f - padding_y);
    ImVec2 rect_max = ImVec2(midpoint.x + text_size.x / 2.0f + padding_x,
                             midpoint.y + text_size.y / 2.0f + padding_y);

    int alpha = static_cast<int>(240 * intensity);

    ImVec2 shadow_offset(2.0f * zoom, 2.0f * zoom);
    draw_list->AddRectFilled(
        ImVec2(rect_min.x + shadow_offset.x, rect_min.y + shadow_offset.y),
        ImVec2(rect_max.x + shadow_offset.x, rect_max.y + shadow_offset.y),
        IM_COL32(0, 0, 0, static_cast<int>(120 * intensity)), 4.0f * zoom);

    ImU32 bg_col = IM_COL32(10, 12, 16, alpha);

    ImU32 border_col = IM_COL32(
        static_cast<int>(((text_color >> 0) & 0xFF) * intensity),
        static_cast<int>(((text_color >> 8) & 0xFF) * intensity),
        static_cast<int>(((text_color >> 16) & 0xFF) * intensity), alpha);

    draw_list->AddRectFilled(rect_min, rect_max, bg_col, 4.0f * zoom);
    draw_list->AddRect(rect_min, rect_max, border_col, 4.0f * zoom, 0,
                       1.5f * zoom);

    ImU32 drawn_text_col =
        IM_COL32((text_color >> 0) & 0xFF, (text_color >> 8) & 0xFF,
                 (text_color >> 16) & 0xFF, static_cast<int>(255 * intensity));

    // Explicitly pass scaled font properties
    draw_list->AddText(ImGui::GetFont(), ImGui::GetFontSize() * zoom,
                       ImVec2(midpoint.x - text_size.x / 2.0f,
                              midpoint.y - text_size.y / 2.0f),
                       drawn_text_col, text.c_str());
}

inline void DrawFlowArrow(ImDrawList *draw_list, ImVec2 start, ImVec2 end,
                          float intensity) {
    if (intensity <= 0.1f)
        return;

    float t = static_cast<float>(SDL_GetTicks() % 1000) / 1000.0f;

    ImVec2 dir = ImVec2(end.x - start.x, end.y - start.y);
    float len = sqrt(dir.x * dir.x + dir.y * dir.y);
    if (len == 0)
        return;
    dir.x /= len;
    dir.y /= len;

    for (int i = 0; i < 3; ++i) {
        float offset = (t + static_cast<float>(i) / 3.0f);
        if (offset > 1.0f)
            offset -= 1.0f;

        ImVec2 p = ImVec2(start.x + dir.x * len * offset,
                          start.y + dir.y * len * offset);
        draw_list->AddCircleFilled(
            p, 4.0f,
            IM_COL32(255, 255, 255, static_cast<int>(255 * intensity)));
    }
}

inline int GetRegisterGridWidth(const RegisterDef &def,
                                const std::vector<RegisterDef> &defs) {
    int curr_idx = def.parent_index;
    int ancestor_idx = -1;
    while (curr_idx != -1) {
        ancestor_idx = curr_idx;
        curr_idx = defs[curr_idx].parent_index;
    }
    if (ancestor_idx != -1) {
        return defs[ancestor_idx].width;
    }
    return def.width;
}

inline void CaptureSnapshot(CPU &cpu, GUIState &gui) { gui.history.record(cpu); }

// One RUN step (instruction or micro-op): stops at breakpoints, records the
// timeline and turns exceptions into a hardware fault. Returns false when
// the CPU is not (or no longer) running. Caller holds gui.cpu_mutex.
inline bool RunOneStep(CPU &cpu, GUIState &gui) {
    if (!gui.is_running.load())
        return false;
    if (cpu.is_halted() || !gui.cpu_error_message.empty()) {
        gui.is_running = false;
        return false;
    }

    if (cpu.get_executor().get_state() == ExecutionState::FETCH) {
        word_t pc = cpu.get_registers().get_pc();
        if (gui.breakpoints.count(pc) && gui.last_breakpoint_hit != pc) {
            gui.is_running = false;
            gui.last_breakpoint_hit = pc;
            return false;
        }
        if (gui.last_breakpoint_hit != pc)
            gui.last_breakpoint_hit = ~static_cast<word_t>(0);
        CaptureSnapshot(cpu, gui);
    }

    try {
        if (gui.run_by_uop.load())
            cpu.step_uop();
        else
            cpu.step();
    } catch (const std::exception &e) {
        gui.is_running = false;
        gui.cpu_error_message = e.what();
        return false;
    }
    if (cpu.is_halted())
        gui.is_running = false;
    return true;
}

// Runs on a dedicated background thread so that high clock_speed settings
// can step the CPU as fast as requested without starving the SDL/ImGui
// render loop. Every access to `cpu` or to the shared GUIState fields it
// mutates (history, breakpoints, cpu_error_message, last_breakpoint_hit)
// happens under gui.cpu_mutex; the UI thread takes the same lock once per
// frame around its own CPU-touching work (see main.cpp), so the two never
// observe each other mid-step.
inline void RunCPUWorkerLoop(CPU &cpu, GUIState &gui) {
    using clock = std::chrono::steady_clock;
    auto last_step = clock::now();

    while (!gui.stop_worker.load()) {
        if (!gui.is_running.load()) {
            last_step = clock::now();
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            continue;
        }

        double interval = 1.0 / static_cast<double>(gui.clock_speed.load());
        auto now = clock::now();
        if (std::chrono::duration<double>(now - last_step).count() < interval) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            continue;
        }
        last_step = now;

        std::lock_guard<std::mutex> lock(gui.cpu_mutex);
        RunOneStep(cpu, gui);
    }
}

// Steps for one rendered frame where there is no worker thread (browser
// build): as many steps as clock_speed allows for `delta_time` seconds,
// capped so a huge speed cannot freeze the page. Caller holds cpu_mutex.
inline void RunStepsForFrame(CPU &cpu, GUIState &gui, float delta_time) {
    static double budget = 0.0;
    if (!gui.is_running.load()) {
        budget = 0.0;
        return;
    }
    budget += static_cast<double>(delta_time) * gui.clock_speed.load();
    for (int steps = 0; budget >= 1.0 && steps < 20000; ++steps) {
        budget -= 1.0;
        if (!RunOneStep(cpu, gui))
            break;
    }
    if (budget > 1.0)
        budget = 1.0; // do not pile up steps skipped by the cap
}
