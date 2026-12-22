#pragma once
// System Schematic: a live block diagram of the configured CPU.
//
// Layout (left to right, like a textbook system diagram):
//
//   +--------------------------- CONTROL UNIT ---------------------------+
//   | FETCH > DECODE > EXECUTE > DONE      ADD R0, R1     uop 1/1: alu   |
//   +----------------------------------------------------------------------+
//        :control          :control         :control  ^instr  :control
//   [REGISTERS] --A/B--> [ ALU ] --+      [ MEMORY ]        [PERIPHERALS]
//    |  |  ^ <------ write-back ---+       |     |            |     |
//   =|==|==|========= ADDRESS BUS =========|=====|============|=====|====
//   =|=====|========= DATA BUS ==================|==================|====
//
// Every block reaches memory and peripherals only through the two system
// buses at the bottom, so no wire has to cross a block. Idle wires are drawn
// dim; the ones the current step uses light up with their value.
#include "ui_common.hpp"
#include "learning.hpp"
#include "ui_cpu_pointlist.hpp"
#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>

namespace Schematic {

inline ImU32 Mix(ImU32 a, ImU32 b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    auto ch = [&](int shift) {
        return static_cast<int>(((a >> shift) & 0xFF) * (1.0f - t) +
                                ((b >> shift) & 0xFF) * t);
    };
    return IM_COL32(ch(0), ch(8), ch(16), ch(24));
}

inline ImU32 Alpha(ImU32 c, float a) {
    return (c & 0x00FFFFFF) |
           (static_cast<ImU32>(std::clamp(a, 0.0f, 1.0f) * 255.0f) << 24);
}

struct Palette {
    ImU32 box = IM_COL32(28, 30, 36, 255);
    ImU32 box_header = IM_COL32(38, 41, 50, 255);
    ImU32 border = IM_COL32(70, 74, 86, 255);
    ImU32 text = IM_COL32(225, 227, 232, 255);
    ImU32 text_dim = IM_COL32(140, 145, 158, 255);
    ImU32 wire = IM_COL32(62, 66, 78, 255);
    ImU32 abus = IM_COL32(230, 180, 0, 255);
    ImU32 dbus = IM_COL32(0, 180, 230, 255);
    ImU32 ibus = IM_COL32(210, 60, 210, 255);
    ImU32 alu = IM_COL32(40, 210, 70, 255);
    ImU32 ctrl = IM_COL32(220, 220, 230, 255);
    ImU32 write = IM_COL32(255, 130, 20, 255);
    ImU32 halt = IM_COL32(255, 60, 60, 255);
};

inline Palette MakePalette(UITheme theme) {
    Palette p;
    if (theme == UITheme::RETRO_AMBER) {
        p.abus = IM_COL32(250, 100, 0, 255);
        p.dbus = IM_COL32(255, 160, 0, 255);
        p.ibus = IM_COL32(255, 210, 60, 255);
        p.alu = IM_COL32(210, 90, 0, 255);
    } else if (theme == UITheme::GREEN_PHOSPHOR) {
        p.abus = IM_COL32(0, 180, 50, 255);
        p.dbus = IM_COL32(0, 255, 120, 255);
        p.ibus = IM_COL32(120, 255, 120, 255);
        p.alu = IM_COL32(0, 140, 40, 255);
    }
    return p;
}

// World (zoom 1) coordinates -> screen.
struct View {
    ImVec2 origin;
    ImVec2 pan;
    float zoom;
    ImVec2 P(float x, float y) const {
        return ImVec2(origin.x + pan.x + x * zoom, origin.y + pan.y + y * zoom);
    }
    float S(float v) const { return v * zoom; }
};

inline float FontPx(const View &v, float scale = 1.0f) {
    return ImGui::GetFontSize() * v.zoom * scale;
}

// Text width in world units.
inline float TextW(const std::string &s, float scale = 1.0f) {
    return ImGui::CalcTextSize(s.c_str()).x * scale;
}

// Text with its top-left corner at world (x, y).
inline void Text(ImDrawList *dl, const View &v, float x, float y, ImU32 col,
                 const std::string &s, float scale = 1.0f) {
    ImVec2 p = v.P(x, y);
    dl->AddText(ImGui::GetFont(), FontPx(v, scale),
                ImVec2(std::floor(p.x), std::floor(p.y)), col, s.c_str());
}

// Rounded panel with a title strip.
inline void Panel(ImDrawList *dl, const View &v, float x, float y, float w,
                  float h, const char *title, ImU32 border, const struct Palette &pal,
                  float glow = 0.0f) {
    ImVec2 a = v.P(x, y), b = v.P(x + w, y + h);
    if (glow > 0.05f)
        dl->AddRect(ImVec2(a.x - v.S(3), a.y - v.S(3)),
                    ImVec2(b.x + v.S(3), b.y + v.S(3)), Alpha(border, 0.3f * glow),
                    v.S(8), 0, v.S(4));
    dl->AddRectFilled(a, b, pal.box, v.S(6));
    if (title) {
        dl->AddRectFilled(a, v.P(x + w, y + 20), pal.box_header, v.S(6),
                          ImDrawFlags_RoundCornersTop);
        Text(dl, v, x + 8, y + 3, pal.text_dim, title, 0.85f);
    }
    dl->AddRect(a, b, border, v.S(6), 0, v.S(1.5f));
}

inline void DashedLine(ImDrawList *dl, ImVec2 a, ImVec2 b, ImU32 col,
                       float thickness, float dash, float gap, float shift) {
    ImVec2 d(b.x - a.x, b.y - a.y);
    float len = std::sqrt(d.x * d.x + d.y * d.y);
    if (len < 1.0f)
        return;
    d.x /= len;
    d.y /= len;
    float period = dash + gap;
    for (float t = std::fmod(shift, period) - period; t < len; t += period) {
        float s0 = std::max(0.0f, t), s1 = std::min(len, t + dash);
        if (s1 > s0)
            dl->AddLine(ImVec2(a.x + d.x * s0, a.y + d.y * s0),
                        ImVec2(a.x + d.x * s1, a.y + d.y * s1), col, thickness);
    }
}

// Top-level register (row in the schematic) that owns definition `idx`:
// sub-registers are shown through their physical parent.
inline int TopLevel(int idx, const std::vector<RegisterDef> &defs) {
    if (idx < 0 || idx >= static_cast<int>(defs.size()))
        return -1;
    while (defs[idx].parent_index != -1)
        idx = defs[idx].parent_index;
    return idx;
}

// Register definition index a micro-op argument names, or -1 for an
// immediate / constant / unknown operand.
inline int ArgRegister(const std::string &arg, const DecodedInstruction &inst,
                       const RegisterFile &regs) {
    if (arg.empty())
        return -1;
    if (arg[0] == '@') {
        auto it = inst.regs.find(arg.substr(1));
        return it == inst.regs.end() ? -1 : it->second;
    }
    if (arg[0] == '$') {
        const std::string role = arg.substr(1);
        if (role == "PC") {
            int r = regs.find_by_role("program_counter");
            return r != -1 ? r : regs.find_by_role("pc");
        }
        if (role == "SP") {
            int r = regs.find_by_role("stack_pointer");
            return r != -1 ? r : regs.find_by_role("sp");
        }
        if (role == "FLAGS") {
            const int r = regs.find_by_role("status_flags");
            return r != -1 ? r : regs.find_by_role("flags");
        }
        for (size_t i = 0; i < regs.get_defs().size(); ++i)
            if (regs.get_defs()[i].name == role)
                return static_cast<int>(i);
        return regs.find_by_role(role);
    }
    return -1;
}

inline std::string ArgOf(const MicroOp *uop, const char *key) {
    if (!uop)
        return "";
    auto it = uop->args.find(key);
    return it == uop->args.end() ? "" : it->second;
}

// "ADD R0, R1" from the decoded fields (registers first, then immediates).
inline std::string InstructionText(const DecodedInstruction &inst,
                                   const RegisterFile &regs, int data_width,
                                   int addr_width) {
    if (!inst.is_valid)
        return "";
    const auto &defs = regs.get_defs();
    auto reg_name = [&](int idx) {
        return idx >= 0 && idx < static_cast<int>(defs.size()) ? defs[idx].name
                                                               : std::string("?");
    };
    std::vector<std::string> parts;
    for (const char *field : {"dest", "src", "addr_reg"}) {
        auto it = inst.regs.find(field);
        if (it != inst.regs.end())
            parts.push_back(reg_name(it->second));
    }
    for (const auto &[name, idx] : inst.regs)
        if (name != "dest" && name != "src" && name != "addr_reg")
            parts.push_back(reg_name(idx));
    for (const auto &[name, value] : inst.imms) {
        // Address fields print at address width; any field widens to fit
        // its value (an 8-bit CPU can still carry a 16-bit address).
        int width = name.find("addr") != std::string::npos ? addr_width : data_width;
        while (width < 128 && (value >> width) != 0)
            width += 4;
        parts.push_back(FormatHexValue(value, width));
    }
    std::string text = inst.name;
    for (size_t i = 0; i < parts.size(); ++i)
        text += (i == 0 ? " " : ", ") + parts[i];
    return text;
}

} // namespace Schematic

inline void UI_SystemSchematic(CPU &cpu, GUIState &gui, bool teaching = false) {
    using namespace Schematic;
    ImGui::Begin(I18n::Win("System Schematic", teaching ? "TeachingSchematic" : nullptr),
                 nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                              (teaching ? ImGuiWindowFlags_NoMove : ImGuiWindowFlags_None));
    if (gui.cpu_error_message.empty())
        ImGui::TextWrapped("%s", Learning::Transfer(cpu).c_str());
    // Scrollable canvas; the mouse wheel zooms instead of scrolling.
    ImGui::BeginChild("SchematicCanvas", ImVec2(0, 0), false,
                      ImGuiWindowFlags_HorizontalScrollbar |
                          ImGuiWindowFlags_NoScrollWithMouse);

    BusHighlighter &h = gui.highlighter;
    ImDrawList *dl = ImGui::GetWindowDrawList();
    const float bar_h = ImGui::GetFrameHeight() + 6.0f; // legend strip
    ImVec2 origin = ImGui::GetCursorScreenPos();
    origin.y += bar_h + 4.0f;

    // --- View navigation: right-drag pans, wheel zooms around the cursor.
    if (ImGui::IsWindowHovered()) {
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Right)) {
            gui.pan.x += ImGui::GetIO().MouseDelta.x;
            gui.pan.y += ImGui::GetIO().MouseDelta.y;
        }
        const float wheel = ImGui::GetIO().MouseWheel;
        if (wheel != 0.0f) {
            const float old_zoom = gui.zoom;
            const float new_zoom =
                std::clamp(old_zoom * (1.0f + wheel * 0.1f), 0.3f, 3.0f);
            const ImVec2 m = ImGui::GetIO().MousePos;
            const float wx = (m.x - origin.x - gui.pan.x) / old_zoom;
            const float wy = (m.y - origin.y - gui.pan.y) / old_zoom;
            gui.pan = ImVec2(m.x - origin.x - wx * new_zoom,
                             m.y - origin.y - wy * new_zoom);
            gui.zoom = new_zoom;
        }
    }
    static ImVec2 natural_size(0.0f, 0.0f); // diagram size at zoom 1
    static int autofit_frames = 2;
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    auto fit_to_view = [&](float max_zoom, float min_zoom) {
        if (natural_size.x <= 0.0f || natural_size.y <= 0.0f)
            return;
        const float z = std::min((avail.x - 10.0f) / natural_size.x,
                                 (avail.y - bar_h - 14.0f) / natural_size.y);
        gui.zoom = std::clamp(z, min_zoom, max_zoom);
        gui.pan = ImVec2(0.0f, 0.0f);
        ImGui::SetScrollX(0.0f);
        ImGui::SetScrollY(0.0f);
    };
    if (autofit_frames > 0 && --autofit_frames == 0)
        fit_to_view(1.5f, 0.75f); // first display: fit, but keep text readable

    const View v{origin, gui.pan, gui.zoom};
    const Palette pal = MakePalette(gui.active_theme);
    auto &exec = cpu.get_executor();
    auto &regs = cpu.get_registers();
    const auto &config = cpu.get_config();
    const auto &defs = regs.get_defs();
    const ExecutionState state = exec.get_state();
    const DecodedInstruction &inst = exec.get_current_inst();
    const float ticks = static_cast<float>(SDL_GetTicks()) / 1000.0f;
    const bool halted = cpu.is_halted();

    // Current micro-op (EXECUTE only).
    const MicroOp *uop = nullptr;
    size_t uop_count = 0;
    if (inst.is_valid) {
        for (const auto &def : config.instructions) {
            if (def.opcode == inst.opcode) {
                uop_count = def.microcode.size();
                if (state == ExecutionState::EXECUTE_UOPS &&
                    exec.get_current_uop_index() < def.microcode.size())
                    uop = &def.microcode[exec.get_current_uop_index()];
                break;
            }
        }
    }
    const std::string action = uop ? uop->action : "";

    // --- Registers shown: top-level (physical) ones; sub-registers map to them.
    std::vector<int> rows;               // definition indices
    std::unordered_map<int, int> row_of; // top-level def index -> row
    for (size_t i = 0; i < defs.size(); ++i) {
        if (defs[i].parent_index == -1) {
            row_of[static_cast<int>(i)] = static_cast<int>(rows.size());
            rows.push_back(static_cast<int>(i));
        }
    }
    auto row_for = [&](int def_idx) {
        auto it = row_of.find(TopLevel(def_idx, defs));
        return it == row_of.end() ? -1 : it->second;
    };
    int pc_def = regs.find_by_role("program_counter");
    if (pc_def == -1)
        pc_def = regs.find_by_role("pc");
    const int pc_row = row_for(pc_def);

    int max_bits = 8;
    for (int idx : rows)
        max_bits = std::max(max_bits, defs[idx].width);
    const float bit_w = max_bits > 32 ? 6.0f : (max_bits > 16 ? 9.0f : 12.0f);

    // --- Layout in world units.
    const float x_left = 16.0f;
    const float reg_x = x_left + 58.0f; // gutter for the bus risers
    const float cu_y = 6.0f, cu_h = 78.0f;
    const float blocks_y = cu_y + cu_h + 48.0f;
    const float row_h = 30.0f;
    const float reg_w =
        gui.show_register_bits ? 96.0f + max_bits * bit_w + 12.0f : 170.0f;
    const float reg_h = 22.0f + rows.size() * row_h;
    const float alu_w = 92.0f, alu_h = 128.0f;
    const float alu_x = reg_x + reg_w + 120.0f;
    const float alu_y =
        blocks_y + std::max(0.0f, (std::min(reg_h, 260.0f) - alu_h) / 2.0f);
    const float mem_x = alu_x + alu_w + 78.0f, mem_w = 200.0f;
    const bool harvard = cpu.get_memory().is_harvard();
    const float imem_h = harvard ? 46.0f : 0.0f;
    const float dmem_y = blocks_y + (harvard ? imem_h + 12.0f : 0.0f);
    const float dmem_h = std::max(150.0f, reg_h - (dmem_y - blocks_y));
    const float per_x = mem_x + mem_w + 64.0f, per_w = 190.0f;
    const size_t per_n = config.peripherals.size();
    const float per_h = 22.0f + std::max<size_t>(per_n, 1) * 24.0f;
    const float cu_x = x_left, cu_w = per_x + per_w - x_left;
    const float blocks_bottom = std::max(
        {blocks_y + reg_h, alu_y + alu_h, dmem_y + dmem_h, blocks_y + per_h});
    const float wb_y = std::max(blocks_y + reg_h, alu_y + alu_h) + 22.0f;
    const float abus_y = blocks_bottom + 52.0f;
    const float dbus_y = abus_y + 26.0f;
    const float lane_x0 = x_left, lane_x1 = per_x + per_w;
    const float addr_riser = reg_x - 16.0f, data_riser = reg_x - 32.0f,
                wb_riser = reg_x - 46.0f;
    const float opA_x = reg_x + reg_w + 20.0f, opB_x = reg_x + reg_w + 38.0f;
    const float aluA_y = alu_y + 32.0f, aluB_y = alu_y + alu_h - 32.0f,
                aluO_y = alu_y + alu_h / 2.0f;
    const float imm_drop_x = alu_x - 16.0f;        // immediate -> ALU
    const float cu_addr_x = alu_x + alu_w + 34.0f; // immediate address -> bus
    const float mem_atap = mem_x + 46.0f, mem_dtap = mem_x + 92.0f;
    const float per_atap = per_x + 46.0f, per_dtap = per_x + 92.0f;
    const float ibus_x = mem_x + mem_w - 36.0f;
    auto row_y = [&](int row) {
        return blocks_y + 22.0f + row * row_h + row_h / 2.0f;
    };

    // --- What the current step uses. Kept after the step ends so the lit
    // paths fade out together with the highlighter instead of vanishing.
    struct Route {
        bool fetch = false;
        int addr_row = -1;         // register that drives the address bus
        bool addr_from_cu = false; // immediate address from the instruction
        int data_row = -1;         // register on the data bus / written
        int copy_src_row = -1;     // register-to-register copy source
        int alu_a_row = -1, alu_b_row = -1, alu_out_row = -1;
        bool alu_a_imm = false, alu_b_imm = false;
        bool alu = false, branch = false, mem_write = false, copy = false;
    };
    static Route last_route;
    const bool fetching = state == ExecutionState::FETCH && !halted;
    if (fetching || uop) {
        Route r;
        r.fetch = fetching;
        if (fetching) {
            r.addr_row = pc_row;
        } else if (action == "mem_read" || action == "mem_write") {
            const int a = ArgRegister(ArgOf(uop, "addr"), inst, regs);
            r.addr_row = row_for(a);
            r.addr_from_cu = a == -1;
            r.mem_write = action == "mem_write";
            r.data_row = row_for(ArgRegister(
                ArgOf(uop, r.mem_write ? "data" : "out"), inst, regs));
        } else if (action == "copy") {
            r.copy = true;
            r.data_row = row_for(ArgRegister(ArgOf(uop, "dest"), inst, regs));
            r.copy_src_row = row_for(ArgRegister(ArgOf(uop, "source"), inst, regs));
        } else if (action == "alu") {
            r.alu = true;
            const int a = ArgRegister(ArgOf(uop, "a"), inst, regs);
            const int b = ArgRegister(ArgOf(uop, "b"), inst, regs);
            r.alu_a_row = row_for(a);
            r.alu_b_row = row_for(b);
            r.alu_a_imm = a == -1 && !ArgOf(uop, "a").empty();
            r.alu_b_imm = b == -1 && !ArgOf(uop, "b").empty();
            r.alu_out_row = row_for(ArgRegister(ArgOf(uop, "out"), inst, regs));
        } else if (action == "branch" && h.branch_taken) {
            r.branch = true;
            r.data_row = pc_row; // jump target written into PC
        }
        last_route = r;
    }
    const Route &route = last_route;
    const int addr_row = route.addr_row, data_row = route.data_row,
              copy_src_row = route.copy_src_row, alu_a_row = route.alu_a_row,
              alu_b_row = route.alu_b_row, alu_out_row = route.alu_out_row;
    const bool addr_from_cu = route.addr_from_cu, alu_a_imm = route.alu_a_imm,
               alu_b_imm = route.alu_b_imm;
    const bool to_peripheral =
        h.mmio_path > 0.1f && !h.active_peripheral_name.empty();
    int per_row = -1;
    for (size_t i = 0; i < per_n; ++i)
        if (config.peripherals[i].name == h.active_peripheral_name)
            per_row = static_cast<int>(i);

    // ===================== 1. Idle wiring (dim) =====================
    const float wire_w = v.S(1.5f);
    auto line = [&](float x0, float y0, float x1, float y1, ImU32 c, float w) {
        dl->AddLine(v.P(x0, y0), v.P(x1, y1), c, w);
    };
    line(lane_x0, abus_y, lane_x1, abus_y, Mix(pal.wire, pal.abus, 0.35f), v.S(3));
    line(lane_x0, dbus_y, lane_x1, dbus_y, Mix(pal.wire, pal.dbus, 0.35f), v.S(3));
    // Labels sit at the right end, clear of the register risers and capsules.
    const char *abus_label = T("ADDRESS BUS"), *dbus_label = T("DATA BUS");
    Text(dl, v, lane_x1 - 2 - TextW(abus_label, 0.75f), abus_y - 15,
         Mix(pal.text_dim, pal.abus, 0.5f), abus_label, 0.75f);
    Text(dl, v, lane_x1 - 2 - TextW(dbus_label, 0.75f), dbus_y + 4,
         Mix(pal.text_dim, pal.dbus, 0.5f), dbus_label, 0.75f);
    line(mem_atap, dmem_y + dmem_h, mem_atap, abus_y, pal.wire, wire_w);
    line(mem_dtap, dmem_y + dmem_h, mem_dtap, dbus_y, pal.wire, wire_w);
    if (per_n > 0) {
        line(per_atap, blocks_y + per_h, per_atap, abus_y, pal.wire, wire_w);
        line(per_dtap, blocks_y + per_h, per_dtap, dbus_y, pal.wire, wire_w);
    }
    // Register-side wires (operand ports, write-back, address/data risers)
    // are drawn only while a step uses them, see the active paths below.
    line(ibus_x, harvard ? blocks_y : dmem_y, ibus_x, cu_y + cu_h,
         Mix(pal.wire, pal.ibus, 0.3f), wire_w);
    const float iaddr_x = reg_x - 8.0f, iaddr_y = blocks_y - 16.0f,
                iaddr_tap = mem_x + 60.0f;
    // Control lines from the control unit to each block.
    const float ctrl_shift = ticks * 14.0f * v.zoom;
    struct Ctrl {
        float x, y_end, level;
    };
    const Ctrl ctrls[] = {{reg_x + reg_w / 2, blocks_y, h.ctrl_reg_bus},
                          {alu_x + 20, alu_y + 8, h.ctrl_alu_bus},
                          {mem_x + 24, blocks_y, h.ctrl_mem_bus},
                          {per_x + per_w / 2, blocks_y,
                           per_n ? h.ctrl_periph_bus : 0.0f}};
    for (const auto &c : ctrls) {
        const ImVec2 a = v.P(c.x, cu_y + cu_h), b = v.P(c.x, c.y_end);
        if (c.level > 0.05f)
            dl->AddLine(a, b, Alpha(pal.ctrl, 0.18f * c.level), v.S(5));
        DashedLine(dl, a, b, Mix(pal.wire, pal.ctrl, 0.25f + 0.75f * c.level),
                   v.S(c.level > 0.05f ? 1.8f : 1.2f), v.S(5), v.S(4),
                   c.level > 0.05f ? ctrl_shift : 0.0f);
    }

    // ===================== 2. Blocks =====================
    // Control unit: phase pipeline, current instruction, current micro-op.
    {
        Panel(dl, v, cu_x, cu_y, cu_w, cu_h, T("CONTROL UNIT"),
              halted ? pal.halt : Mix(pal.border, pal.ibus, h.ir_bus * 0.6f), pal,
              halted ? 0.6f + 0.4f * std::sin(ticks * 5.0f) : 0.0f);
        const char *phases[] = {"FETCH", "DECODE", "EXECUTE", "DONE"};
        const ExecutionState phase_state[] = {
            ExecutionState::FETCH, ExecutionState::DECODE,
            ExecutionState::EXECUTE_UOPS, ExecutionState::DONE};
        const ImU32 phase_col[] = {pal.ibus, pal.dbus, pal.alu, pal.write};
        float px = cu_x + 10;
        for (int i = 0; i < 4; ++i) {
            const bool on = !halted && state == phase_state[i];
            const float w = TextW(phases[i], 0.85f) + 16.0f;
            dl->AddRectFilled(v.P(px, cu_y + 30), v.P(px + w, cu_y + 50),
                              on ? Alpha(phase_col[i], 0.9f) : pal.box_header,
                              v.S(10));
            Text(dl, v, px + 8, cu_y + 33,
                 on ? IM_COL32(15, 15, 20, 255) : pal.text_dim, phases[i], 0.85f);
            px += w;
            if (i < 3) {
                Text(dl, v, px + 4, cu_y + 33, pal.text_dim, ">", 0.85f);
                px += 16;
            }
        }
        const float info_x = px + 28;
        std::string instr;
        if (halted)
            instr = T("HALTED");
        else if (state == ExecutionState::DECODE)
            instr = Tf("decode @ {}", FormatHexValue(regs.get_pc(), config.addr_width));
        else if (fetching || !inst.is_valid)
            instr = Tf("fetch @ {}", FormatHexValue(regs.get_pc(), config.addr_width));
        else
            instr = InstructionText(inst, regs, config.data_width, config.addr_width);
        Text(dl, v, info_x, cu_y + 26, halted ? pal.halt : pal.text, instr, 1.15f);
        std::string sub;
        if (uop) {
            sub = Tf("uop {}/{}: {}", exec.get_current_uop_index() + 1, uop_count,
                     uop->action);
            if (uop->args.count("op"))
                sub += " " + uop->args.at("op");
            if (action == "branch")
                sub += h.branch_taken ? T(" (taken)") : T(" (not taken)");
        } else if (halted) {
            sub = inst.name;
        } else if (state == ExecutionState::DECODE) {
            sub = T("decoding the instruction word");
        } else if (state == ExecutionState::DONE) {
            sub = T("updating PC");
        } else if (fetching) {
            sub = T("reading the instruction from memory");
        }
        Text(dl, v, info_x, cu_y + 52, pal.text_dim, sub, 0.85f);
        const std::string cycle = Tf("cycle {}", exec.get_total_cycles());
        Text(dl, v, cu_x + cu_w - 10 - TextW(cycle, 0.85f), cu_y + 3, pal.text_dim,
             cycle, 0.85f);
    }

    // Register file: top-level registers, highlighted by their role.
    {
        Panel(dl, v, reg_x, blocks_y, reg_w, reg_h, T("REGISTERS"),
              Mix(pal.border, pal.text, h.reg_file_path * 0.3f), pal);
        const float pulse = 0.6f + 0.25f * std::sin(ticks * 7.0f);
        for (size_t r = 0; r < rows.size(); ++r) {
            const RegisterDef &def = defs[rows[r]];
            const int ri = static_cast<int>(r);
            const float y0 = blocks_y + 22 + r * row_h;
            ImU32 role_col = 0;
            if (route.fetch && ri == pc_row)
                role_col = pal.ibus;
            else if (ri == alu_out_row)
                role_col = pal.write;
            else if (ri == data_row)
                role_col = route.mem_write ? pal.dbus : pal.write;
            else if (ri == addr_row)
                role_col = pal.abus;
            else if (ri == alu_a_row || ri == alu_b_row || ri == copy_src_row)
                role_col = route.copy ? pal.dbus : pal.alu;
            if (role_col && h.reg_file_path > 0.05f) {
                dl->AddRectFilled(v.P(reg_x + 2, y0 + 1),
                                  v.P(reg_x + reg_w - 2, y0 + row_h - 1),
                                  Alpha(role_col, 0.32f * pulse * h.reg_file_path),
                                  v.S(3));
                dl->AddRectFilled(v.P(reg_x + 2, y0 + 3), v.P(reg_x + 5, y0 + row_h - 3),
                                  role_col);
            }
            if (r > 0)
                line(reg_x + 6, y0, reg_x + reg_w - 6, y0, Alpha(pal.border, 0.6f),
                     v.S(1));
            const word_t val = regs.read(static_cast<size_t>(rows[r]));
            const bool addr_role = def.role == "program_counter" || def.role == "pc" ||
                                   def.role == "stack_pointer" || def.role == "sp";
            const std::string value =
                FormatHexValue(val, addr_role ? config.addr_width : def.width);
            Text(dl, v, reg_x + 12, y0 + 8, pal.text_dim, def.name);
            if (gui.show_register_bits) {
                for (int b = 0; b < def.width; ++b) {
                    const float bx = reg_x + reg_w - 10 - (b + 1) * bit_w;
                    const bool set = (val >> b) & 1;
                    dl->AddRectFilled(v.P(bx + 1, y0 + 8), v.P(bx + bit_w - 1, y0 + row_h - 8),
                                      set ? pal.alu : IM_COL32(52, 55, 64, 255), v.S(1.5f));
                }
            } else {
                Text(dl, v, reg_x + reg_w - 12 - TextW(value), y0 + 8, pal.text, value);
            }
        }
    }

    // ALU: notched trapezoid, inputs A/B on the left, result on the right.
    {
        const float notch = 14.0f;
        const ImVec2 poly[7] = {v.P(alu_x, alu_y),
                                v.P(alu_x + alu_w, alu_y + alu_h * 0.3f),
                                v.P(alu_x + alu_w, alu_y + alu_h * 0.7f),
                                v.P(alu_x, alu_y + alu_h),
                                v.P(alu_x, aluO_y + notch),
                                v.P(alu_x + notch, aluO_y),
                                v.P(alu_x, aluO_y - notch)};
        // The notch makes the outline concave: fill it as two convex halves.
        const ImVec2 mid_r = v.P(alu_x + alu_w, aluO_y);
        const ImVec2 top[5] = {poly[0], poly[1], mid_r, poly[5], poly[6]};
        const ImVec2 bottom[5] = {poly[5], mid_r, poly[2], poly[3], poly[4]};
        dl->AddConvexPolyFilled(top, 5, pal.box);
        dl->AddConvexPolyFilled(bottom, 5, pal.box);
        if (h.alu_path > 0.05f)
            dl->AddPolyline(poly, 7, Alpha(pal.alu, 0.25f * h.alu_path),
                            ImDrawFlags_Closed, v.S(7));
        dl->AddPolyline(poly, 7, Mix(pal.border, pal.alu, h.alu_path),
                        ImDrawFlags_Closed, v.S(1.8f));
        std::string op = "ALU";
        if (action == "alu" && uop->args.count("op"))
            op = uop->args.at("op");
        Text(dl, v, alu_x + alu_w / 2 + 6 - TextW(op) / 2, aluO_y - 8,
             h.alu_path > 0.05f ? pal.text : pal.text_dim, op);
        Text(dl, v, alu_x + 4, aluA_y - 7, pal.text_dim, "A", 0.75f);
        Text(dl, v, alu_x + 4, aluB_y - 7, pal.text_dim, "B", 0.75f);
    }

    // Memory: one panel (Von Neumann) or instruction + data panels (Harvard),
    // with the segments, their permissions and a pointer at the accessed address.
    auto segments = config.memory_segments;
    std::sort(segments.begin(), segments.end(),
              [](const MemorySegmentDef &a, const MemorySegmentDef &b) {
                  return a.start < b.start;
              });
    const bool data_access = !route.fetch && !to_peripheral && h.address_bus > 0.05f &&
                             (route.addr_row >= 0 || route.addr_from_cu);
    {
        if (harvard) {
            Panel(dl, v, mem_x, blocks_y, mem_w, imem_h, T("INSTRUCTION MEMORY"),
                  Mix(pal.border, pal.ibus, route.fetch ? h.ir_bus : 0.0f), pal);
            Text(dl, v, mem_x + 10, blocks_y + 25, pal.text_dim,
                 T("program, read by fetch"), 0.8f);
        }
        const bool panel_lit = data_access || (route.fetch && !harvard && h.ir_bus > 0.05f);
        Panel(dl, v, mem_x, dmem_y, mem_w, dmem_h, harvard ? T("DATA MEMORY") : T("MEMORY"),
              Mix(pal.border, route.fetch ? pal.ibus : pal.dbus,
                  panel_lit ? std::max(h.address_bus, h.ir_bus) : 0.0f),
              pal);
        const word_t accessed = route.fetch ? regs.get_pc() : exec.get_last_addr_val();
        const float body_y = dmem_y + 22, body_h = dmem_h - 24;
        const size_t n = segments.size();
        float marker_y = -1.0f;
        if (n == 0) {
            Text(dl, v, mem_x + 10, body_y + 6, pal.text_dim, T("no segments defined"), 0.8f);
        } else {
            const float min_band = 34.0f;
            const float spare = std::max(0.0f, body_h - min_band * n);
            long double total = 0;
            for (const auto &s : segments)
                total += static_cast<long double>(s.end - s.start + 1);
            float y = body_y;
            for (size_t i = 0; i < n; ++i) {
                const auto &s = segments[i];
                const long double size = static_cast<long double>(s.end - s.start + 1);
                const float band = (i + 1 == n)
                                       ? body_y + body_h - y
                                       : min_band + spare * static_cast<float>(size / total);
                if (panel_lit && accessed >= s.start && accessed <= s.end) {
                    dl->AddRectFilled(v.P(mem_x + 3, y + 1), v.P(mem_x + mem_w - 3, y + band - 1),
                                      Alpha(route.fetch ? pal.ibus : pal.dbus, 0.16f), v.S(3));
                    const float frac = static_cast<float>(
                        static_cast<long double>(accessed - s.start) / size);
                    marker_y = y + 4 + frac * std::max(band - 8, 1.0f);
                }
                if (i > 0)
                    line(mem_x + 6, y, mem_x + mem_w - 6, y, Alpha(pal.border, 0.7f), v.S(1));
                Text(dl, v, mem_x + 12, y + 4, pal.text, s.name, 0.9f);
                const std::string perms = std::string(s.r ? "R" : "-") +
                                          (s.w ? "W" : "-") + (s.x ? "X" : "-");
                Text(dl, v, mem_x + mem_w - 10 - TextW(perms, 0.75f), y + 5,
                     pal.text_dim, perms, 0.75f);
                if (band >= 30.0f)
                    Text(dl, v, mem_x + 12, y + 18, pal.text_dim,
                         FormatHexValue(s.start, config.addr_width) + " - " +
                             FormatHexValue(s.end, config.addr_width),
                         0.72f);
                y += band;
            }
        }
        if (marker_y > 0.0f) {
            const ImVec2 tip = v.P(mem_x + 1, marker_y);
            dl->AddTriangleFilled(ImVec2(tip.x - v.S(10), tip.y - v.S(6)),
                                  ImVec2(tip.x - v.S(10), tip.y + v.S(6)), tip,
                                  route.fetch ? pal.ibus : pal.abus);
        }
    }

    // Peripherals: one row per memory-mapped device.
    {
        Panel(dl, v, per_x, blocks_y, per_w, per_h, T("PERIPHERALS (MMIO)"),
              Mix(pal.border, pal.abus, to_peripheral ? h.mmio_path : 0.0f), pal);
        if (per_n == 0)
            Text(dl, v, per_x + 12, blocks_y + 29, pal.text_dim, T("none configured"), 0.85f);
        for (size_t i = 0; i < per_n; ++i) {
            const auto &p = config.peripherals[i];
            const float y0 = blocks_y + 22 + i * 24.0f;
            if (static_cast<int>(i) == per_row && h.mmio_path > 0.05f)
                dl->AddRectFilled(v.P(per_x + 3, y0 + 1), v.P(per_x + per_w - 3, y0 + 23),
                                  Alpha(pal.abus, 0.3f * h.mmio_path), v.S(3));
            Text(dl, v, per_x + 12, y0 + 5, pal.text, p.name, 0.85f);
            const std::string range = FormatHexValue(p.address_start, config.addr_width);
            Text(dl, v, per_x + per_w - 10 - TextW(range, 0.7f), y0 + 7, pal.text_dim,
                 range, 0.7f);
        }
    }

    // ===================== 3. Active paths =====================
    // Lit path in the direction the value travels (the flow animation
    // follows the point order); the capsule sits on segment `capsule_segment`.
    auto lit = [&](std::vector<ImVec2> world_pts, ImU32 col, float level,
                   const std::string &value, int capsule_segment) {
        if (level <= 0.05f)
            return;
        PointList path;
        for (ImVec2 p : world_pts)
            path.add(v.P(p.x, p.y));
        path.draw(dl, Mix(pal.wire, col, level), level);
        path.draw_flow(dl, level, col);
        if (!value.empty() && capsule_segment >= 0 &&
            capsule_segment + 1 < static_cast<int>(path.points.size()))
            DrawDataCapsule(dl, path.points[capsule_segment],
                            path.points[capsule_segment + 1], value, col, level, v.zoom);
    };
    const float tap_a = to_peripheral ? per_atap : mem_atap;
    const float tap_d = to_peripheral ? per_dtap : mem_dtap;
    const float tap_top = to_peripheral ? blocks_y + per_h : dmem_y + dmem_h;

    // Address bus: register (or the instruction's address field) -> target.
    // A Harvard fetch uses the instruction-address path instead.
    if (harvard && route.fetch && addr_row >= 0)
        lit({ImVec2(reg_x, row_y(addr_row)), ImVec2(iaddr_x, row_y(addr_row)),
             ImVec2(iaddr_x, iaddr_y), ImVec2(iaddr_tap, iaddr_y), ImVec2(iaddr_tap, blocks_y)},
            pal.abus, h.address_bus, h.address_val, 2);
    else if (addr_row >= 0)
        lit({ImVec2(reg_x, row_y(addr_row)), ImVec2(addr_riser, row_y(addr_row)),
             ImVec2(addr_riser, abus_y), ImVec2(tap_a, abus_y), ImVec2(tap_a, tap_top)},
            pal.abus, h.address_bus, h.address_val, 2);
    else if (addr_from_cu)
        lit({ImVec2(cu_addr_x, cu_y + cu_h), ImVec2(cu_addr_x, abus_y),
             ImVec2(tap_a, abus_y), ImVec2(tap_a, tap_top)},
            pal.abus, h.address_bus, h.address_val, 0);
    // Instruction bus during fetch: memory -> control unit.
    if (route.fetch)
        lit({ImVec2(ibus_x, harvard ? blocks_y : dmem_y), ImVec2(ibus_x, cu_y + cu_h)},
            pal.ibus, h.ir_bus, h.data_val, 0);
    // Data bus.
    if (!route.fetch && h.data_bus > 0.05f && data_row >= 0) {
        switch (h.data_bus_route) {
        case DataBusRoute::MEM_TO_REG:
        case DataBusRoute::REG_TO_MEM: {
            std::vector<ImVec2> pts = {ImVec2(tap_d, tap_top), ImVec2(tap_d, dbus_y),
                                       ImVec2(data_riser, dbus_y),
                                       ImVec2(data_riser, row_y(data_row)),
                                       ImVec2(reg_x, row_y(data_row))};
            const bool write = h.data_bus_route == DataBusRoute::REG_TO_MEM;
            if (write)
                std::reverse(pts.begin(), pts.end()); // register -> memory
            lit(pts, pal.dbus, h.data_bus, h.data_val, write ? 2 : 1); // on the bus
            break;
        }
        case DataBusRoute::REG_TO_REG:
            if (copy_src_row >= 0)
                lit({ImVec2(reg_x, row_y(copy_src_row)), ImVec2(data_riser, row_y(copy_src_row)),
                     ImVec2(data_riser, row_y(data_row)), ImVec2(reg_x, row_y(data_row))},
                    pal.dbus, h.data_bus, h.data_val, 1);
            break;
        case DataBusRoute::DECODER_TO_REG:
            lit({ImVec2(data_riser, cu_y + cu_h), ImVec2(data_riser, row_y(data_row)),
                 ImVec2(reg_x, row_y(data_row))},
                pal.dbus, h.data_bus, h.data_val, 0);
            break;
        default:
            break;
        }
    }
    // Taken branch: the jump target goes into PC.
    if (route.branch && pc_row >= 0)
        lit({ImVec2(data_riser, cu_y + cu_h), ImVec2(data_riser, row_y(pc_row)),
             ImVec2(reg_x, row_y(pc_row))},
            pal.ibus, h.address_bus, h.address_val, 0);
    // ALU operands and write-back.
    if (route.alu) {
        const float lvl = h.alu_path;
        if (alu_a_row >= 0)
            lit({ImVec2(reg_x + reg_w, row_y(alu_a_row)), ImVec2(opA_x, row_y(alu_a_row)),
                 ImVec2(opA_x, aluA_y),
                 ImVec2(alu_x - 76, aluA_y), ImVec2(alu_x, aluA_y)},
                pal.alu, lvl, h.alu_a_val, 3); // capsule next to the ALU
        else if (alu_a_imm)
            lit({ImVec2(imm_drop_x, cu_y + cu_h), ImVec2(imm_drop_x, aluA_y),
                 ImVec2(alu_x, aluA_y)},
                pal.alu, lvl, h.alu_a_val, 0);
        if (alu_b_row >= 0)
            lit({ImVec2(reg_x + reg_w, row_y(alu_b_row)), ImVec2(opB_x, row_y(alu_b_row)),
                 ImVec2(opB_x, aluB_y),
                 ImVec2(alu_x - 76, aluB_y), ImVec2(alu_x, aluB_y)},
                pal.alu, lvl, h.alu_b_val, 3); // capsule next to the ALU
        else if (alu_b_imm)
            lit({ImVec2(imm_drop_x, cu_y + cu_h), ImVec2(imm_drop_x, aluB_y),
                 ImVec2(alu_x, aluB_y)},
                pal.alu, lvl, h.alu_b_val, 0);
        if (alu_out_row >= 0)
            lit({ImVec2(alu_x + alu_w, aluO_y), ImVec2(alu_x + alu_w + 16, aluO_y),
                 ImVec2(alu_x + alu_w + 16, wb_y), ImVec2(wb_riser, wb_y),
                 ImVec2(wb_riser, row_y(alu_out_row)), ImVec2(reg_x, row_y(alu_out_row))},
                pal.write, lvl, h.alu_out_val, 2);
    }

    // ===================== 4. Click targets =====================
    auto block = [&](const char *id, float x, float y, float w, float hgt,
                     const char *panel, const char *basic_panel, const char *tip) {
        ImGui::PushID(id);
        ImGui::SetCursorScreenPos(v.P(x, y));
        if (ImGui::InvisibleButton("##block", ImVec2(std::max(v.S(w), 1.0f),
                                                     std::max(v.S(hgt), 1.0f))))
            ImGui::OpenPopup("##explain");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
        ImGui::SetNextWindowSize(ImVec2(std::min(ImGui::GetFontSize()*30.f,
            ImGui::GetMainViewport()->WorkSize.x * .9f), 0));
        if (ImGui::BeginPopup("##explain")) {
            ImGui::TextWrapped("%s", tip);
            const auto target = teaching ? basic_panel : panel;
            if (target && ImGui::Button(T("Open related panel"))) {
                ImGui::CloseCurrentPopup();
                ImGui::SetWindowFocus(I18n::WinId(target));
                if (teaching && std::string_view(target) == "TeachingProgramExecution")
                    gui.execution_focus = GUIState::ExecutionFocus::Microcode;
            } else if (!target && panel) {
                ImGui::TextWrapped("%s", Tf("For more detail, open {} in Advanced mode.", T(panel)).c_str());
            }
            ImGui::EndPopup();
        }
        ImGui::PopID();
    };
    block("##cu", cu_x, cu_y, cu_w, cu_h, "Micro-op Pipeline", "TeachingProgramExecution",
          T("The control unit reads the instruction and tells the other blocks which steps to perform."));
    block("##regs", reg_x, blocks_y, reg_w, reg_h, "Register File", "TeachingRegisters",
          T("Registers hold values the processor is using. A change to part of a register also changes the whole register."));
    block("##alu", alu_x, alu_y, alu_w, alu_h, "ALU Monitor", nullptr,
          T("The ALU calculates results from its inputs. The processor design defines which calculations are available."));
    block("##mem", mem_x, blocks_y, mem_w, dmem_y + dmem_h - blocks_y, "Memory Explorer", nullptr,
          harvard ? T("This processor keeps commands and data in separate memories.") :
                    T("This processor stores commands and data in the same memory."));
    const bool devices = !config.peripherals.empty();
    block("##per", per_x, blocks_y, per_w, per_h, devices ? "I/O Peripherals" : nullptr,
          devices ? "TeachingPeripherals" : nullptr,
          devices ? T("Devices exchange values with the processor at assigned addresses.") :
                    T("No devices are connected to this processor."));

    // Canvas extent (without pan) so the scrollbars cover the diagram.
    natural_size = ImVec2(lane_x1 + 24.0f, dbus_y + 30.0f);
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(natural_size.x * v.zoom, natural_size.y * v.zoom));

    // ===================== 5. Legend + view controls =====================
    {
        const ImVec2 win = ImGui::GetWindowPos();
        const float win_w = ImGui::GetWindowWidth();
        ImDrawList *overlay = ImGui::GetWindowDrawList();
        overlay->AddRectFilled(win, ImVec2(win.x + win_w, win.y + bar_h),
                               IM_COL32(20, 22, 28, 235));

        char zoom_text[16];
        snprintf(zoom_text, sizeof(zoom_text), "%d%%",
                 static_cast<int>(gui.zoom * 100.0f + 0.5f));
        const ImGuiStyle &style = ImGui::GetStyle();
        const float fit_w = ImGui::CalcTextSize(T("Fit")).x + style.FramePadding.x * 2;
        const float one_w = ImGui::CalcTextSize("1:1").x + style.FramePadding.x * 2;
        const float zoom_w = ImGui::CalcTextSize("000%").x;
        const float controls_x =
            win.x + win_w - fit_w - one_w - zoom_w - style.ItemSpacing.x - 30.0f;
        const float y = win.y + bar_h / 2.0f;
        overlay->AddText(ImVec2(controls_x, y - ImGui::GetFontSize() / 2.0f),
                         IM_COL32(160, 160, 160, 255), zoom_text);
        ImGui::SetCursorScreenPos(ImVec2(controls_x + zoom_w + 8.0f, win.y + 3.0f));
        if (ImGui::SmallButton(T("Fit")))
            fit_to_view(3.0f, 0.3f);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", T("Fit the whole diagram into the window.\n"
                              "Mouse wheel zooms, right-drag pans."));
        ImGui::SameLine();
        if (ImGui::SmallButton("1:1")) {
            gui.zoom = 1.0f;
            gui.pan = ImVec2(0.0f, 0.0f);
        }

        struct Item {
            const char *name;
            ImU32 color;
            bool dashed;
            const char *meaning;
        };
        const Item items[] = {
            {T("Address"), pal.abus, false, T("Selects where to read or write.")},
            {T("Data"), pal.dbus, false, T("Carries the value being read or written.")},
            {T("Instruction"), pal.ibus, false, T("Carries the command from memory to the processor.")},
            {"ALU", pal.alu, false, T("Carries the inputs of a calculation.")},
            {T("Write-back"), pal.write, false, T("Carries the result back to a register.")},
            {T("Control"), pal.ctrl, true, T("Tells a block what to do next.")}
        };
        float x = win.x + 8.0f;
        for (const auto &item : items) {
            const float item_w = 23.0f + ImGui::CalcTextSize(item.name).x;
            if (x + item_w > controls_x - 8.0f)
                break; // narrow window: only the items that fit
            if (item.dashed)
                for (int d = 0; d < 3; ++d)
                    overlay->AddLine(ImVec2(x + d * 7.0f, y),
                                     ImVec2(x + d * 7.0f + 4.0f, y), item.color, 2.0f);
            else
                overlay->AddLine(ImVec2(x, y), ImVec2(x + 18.0f, y), item.color, 3.0f);
            overlay->AddText(ImVec2(x + 23.0f, y - ImGui::GetFontSize() / 2.0f),
                             IM_COL32(200, 200, 200, 255), item.name);
            if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(
                    ImVec2(x, win.y), ImVec2(x + item_w, win.y + bar_h)))
                ImGui::SetTooltip("%s", item.meaning);
            x += item_w + 14.0f;
        }
    }

    ImGui::EndChild();
    ImGui::End();
}
