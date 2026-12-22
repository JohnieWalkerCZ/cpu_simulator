#pragma once
#include "core/assembly/assembler.hpp"
#include "ui_common.hpp"
#include "learning.hpp"
#include "imgui_internal.h"
#include "web_platform.hpp"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <sstream>

inline constexpr char kAdditionSample[] = "LDI R0, 5\nLDI R1, 3\nADD R0, R1\nHLT\n";
// Prefer an immediate load followed by a stop. Never assume instruction names
// or append a guessed instruction after a custom program.
inline std::string TeachingExample(const Config &cfg) {
    std::string load, stop;
    for (const auto &inst : cfg.instructions) {
        if (inst.microcode.size() != 1) continue;
        const auto &op = inst.microcode.front();
        if (op.action == "halt") stop = Learning::Example(cfg, inst);
        if (op.action == "copy" && op.args.contains("dest") && op.args.at("dest") == "@dest" &&
            op.args.contains("source") && op.args.at("source").starts_with("@imm"))
            load = Learning::Example(cfg, inst);
    }
    if (stop.empty()) return {};
    if (!load.empty()) load += "\n";
    return load + stop;
}

// Called before the worker starts or with the CPU mutex held.
inline bool AssembleAndLoad(CPU &cpu, GUIState &gui, PeripheralsState &p_state,
                            const char *source, bool sample = false) {
    Assembler assembler(cpu.get_config());
    gui.is_running = false;
    gui.asm_error_line = 0;
    gui.asm_detail.clear();
    try {
        if (sample && std::strlen(source) >= sizeof(gui.asm_source)) {
            gui.asm_error = true;
            gui.asm_status = Tf("Error: file is too large ({} bytes, max {}).",
                                std::strlen(source), sizeof(gui.asm_source) - 1);
            return false;
        }
        auto machine_code = assembler.assemble(source, 0);
        if (machine_code.empty()) {
            gui.asm_error = true;
            gui.asm_status = T("The program contains no data or instructions.");
            return false;
        }
        cpu.load_program(machine_code, 0);
        cpu.reset();
        gui.history.clear();
        gui.stack_frames = StackFrameState();
        gui.highlighter = BusHighlighter();
        gui.cpu_error_message.clear();
        gui.last_breakpoint_hit = ~static_cast<word_t>(0);
        gui.last_watchpoint_hit = ~static_cast<word_t>(0);
        cpu.get_executor().clear_trace();
        ResetPeripheralsState(cpu.get_config(), p_state);
        if (sample)
            std::memmove(gui.asm_source, source, std::strlen(source) + 1);
        gui.loaded_source = source;
        gui.source_lines = assembler.source_lines();
        gui.sample_loaded = sample && gui.loaded_source == kAdditionSample;
        gui.asm_status = sample ? T("Sample loaded")
                               : Tf("Success! Compiled {} memory units.", machine_code.size());
        gui.asm_error = false;
        return true;
    } catch (const std::exception &e) {
        gui.asm_error_line = assembler.error_line();
        const std::string_view error(e.what());
        const char *hint = "Check the program size and memory settings.";
        if (gui.asm_error_line) {
            hint = "Check the directive and its arguments.";
            if (error.starts_with("Unknown instruction")) hint = "Check the command and its inputs against the examples.";
            if (error.starts_with("Invalid operand") || error.starts_with("Unknown register"))
                hint = "Check the number, register name or label.";
            if (error.starts_with("Duplicate symbol")) hint = "Use a different name for the duplicate symbol.";
            if (error.starts_with("Unterminated")) hint = "Close the text with a quotation mark.";
        }
        gui.asm_status = gui.asm_error_line ? Tf("Line {}: {}", gui.asm_error_line, T(hint)) : T(hint);
        gui.asm_detail = e.what();
        gui.asm_error = true;
        return false;
    }
}

inline void UI_Assembler(CPU &cpu, GUIState &gui, PeripheralsState &p_state,
                         bool teaching = false) {
    ImGui::Begin(I18n::Win("Live Assembler", teaching ? "TeachingAssembler" : nullptr),
                 nullptr, teaching ? ImGuiWindowFlags_NoMove : ImGuiWindowFlags_None);

    if (ImGui::BeginTable("AssemblerLayout", 2,
                          ImGuiTableFlags_BordersInnerV |
                              ImGuiTableFlags_Resizable)) {
        if (teaching) {
            ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch, 1.4f);
            ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        }
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);

#ifdef __EMSCRIPTEN__
        if (const std::string up = WebPlatform::TakeUpload(); !up.empty()) {
            std::ifstream in(up);
            std::stringstream ss;
            ss << in.rdbuf();
            const std::string text = ss.str();
            if (text.size() >= sizeof(gui.asm_source)) {
                gui.source_edited();
                gui.asm_status = Tf("Error: file is too large ({} bytes, max {}).",
                                    text.size(), sizeof(gui.asm_source) - 1);
                gui.asm_error = true;
            } else {
                std::memcpy(gui.asm_source, text.c_str(), text.size() + 1);
                gui.source_edited();
            }
        }
#endif

        const auto &ex = cpu.get_executor();
        size_t line = gui.asm_error_line;
        if (gui.ready() && !cpu.is_halted()) {
            auto it = gui.source_lines.find(ex.instruction_address());
            if (it != gui.source_lines.end()) line = it->second;
        }
        if (line && !gui.asm_error) {
            ImGui::TextUnformatted(Tf(ex.get_state() == ExecutionState::FETCH ?
                "Next line {}: {}" : "Current line {}: {}", line,
                FormatHexValue(ex.instruction_address(), cpu.get_config().addr_width)).c_str());
        } else {
            ImGui::TextUnformatted(T("Program code"));
        }
        const ImGuiStyle &style = ImGui::GetStyle();
        const float button_h = teaching ? ImGui::GetFrameHeight() : 30.0f;
        const float width = ImGui::GetContentRegionAvail().x;
        const char *sample_hint = teaching && gui.sample_loaded
                                      ? T("After ADD, look for 8 in the destination register.") : nullptr;
        float footer_h = button_h + style.ItemSpacing.y;
        if (gui.source_changed() && !gui.asm_error)
            footer_h += ImGui::CalcTextSize(T("Code changed. Prepare it before running."), nullptr, false, width).y + style.ItemSpacing.y;
        if (!gui.asm_status.empty()) {
            if (gui.asm_error && !gui.asm_detail.empty()) footer_h += ImGui::GetFrameHeightWithSpacing();
            footer_h += ImGui::CalcTextSize(gui.asm_status.c_str(), nullptr, false, width).y
                        + 1.0f + 2.0f * style.ItemSpacing.y;
        }
        if (sample_hint)
            footer_h += ImGui::CalcTextSize(sample_hint, nullptr, false, width).y + style.ItemSpacing.y;
        const float editor_h = std::max(ImGui::GetTextLineHeight() * 5.0f,
                                        ImGui::GetContentRegionAvail().y - footer_h);
        if (ImGui::InputTextMultiline("##source", gui.asm_source, sizeof(gui.asm_source),
                                      ImVec2(-1.0f, editor_h), ImGuiInputTextFlags_AllowTabInput)) {
            gui.source_edited();
            line = 0;
            sample_hint = nullptr;
        }
        // The multiline editor owns a scrolling child. Overlay only its visible text area.
        const auto &children = ImGui::GetCurrentWindow()->DC.ChildWindows;
        if (line && !children.empty() && children.back()->ChildId == ImGui::GetID("##source")) {
            auto *editor = children.back();
            const auto clip = editor->InnerClipRect;
            const float h = ImGui::GetTextLineHeight();
            const float y = editor->Pos.y + style.FramePadding.y + (line - 1) * h - editor->Scroll.y;
            if (line != gui.highlighted_line && (y < clip.Min.y || y + h > clip.Max.y))
                ImGui::SetScrollY(editor, std::max(0.f, (line - 1) * h - clip.GetHeight() / 2));
            editor->DrawList->PushClipRect(clip.Min, clip.Max);
            editor->DrawList->AddRectFilled({clip.Min.x, y}, {clip.Max.x, y + h},
                gui.asm_error ? IM_COL32(255, 60, 55, 85) : IM_COL32(70, 210, 145, 66));
            editor->DrawList->PopClipRect();
        }
        gui.highlighted_line = line;

#ifdef __EMSCRIPTEN__
        const float upload_w = std::max(1.0f, (width - style.ItemSpacing.x) / 3.0f);
        if (ImGui::Button(T("Upload .asm..."), ImVec2(upload_w, button_h)))
            WebPlatform::StartUpload(".asm,.s,.txt,text/plain");
        ImGui::SameLine();
#endif
        if (ImGui::Button(T("Prepare program"), ImVec2(-1.0f, button_h)))
            AssembleAndLoad(cpu, gui, p_state, gui.asm_source);

        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", T("Translate the code and load it into memory. This restarts the processor."));
        if (gui.source_changed() && !gui.asm_error)
            ImGui::TextWrapped("%s", T("Code changed. Prepare it before running."));
        if (!gui.asm_status.empty()) {
            ImGui::Separator();
            ImVec4 color = gui.asm_error ? ImVec4(1.0f, 0.4f, 0.4f, 1.0f)
                                         : ImVec4(0.4f, 1.0f, 0.4f, 1.0f);
            ImGui::PushStyleColor(ImGuiCol_Text, color);
            ImGui::TextWrapped("%s", gui.asm_status.c_str());
            ImGui::PopStyleColor();
            if (gui.asm_error && !gui.asm_detail.empty() && ImGui::TreeNode(T("Technical details"))) {
                ImGui::TextWrapped("%s", gui.asm_detail.c_str());
                ImGui::TreePop();
            }
        }

        if (sample_hint)
            ImGui::TextWrapped("%s", sample_hint);

        ImGui::TableSetColumnIndex(1);
        ImGui::TextUnformatted(teaching ? T("Instructions") : T("Architecture Reference Guide"));
        ImGui::Separator();

        if (!teaching) {
            ImGui::TextDisabled("%s", T("Assembler Directives:"));
            ImGui::BulletText("%s", T(".equ NAME, VALUE   - define a named constant"));
            ImGui::BulletText("%s", T(".db v1, v2, ...    - emit raw bytes"));
            ImGui::BulletText("%s", T(".dw v1, v2, ...    - emit 16-bit words"));
            ImGui::BulletText("%s", T(".ascii \"text\"      - emit ASCII bytes (no "
                              "terminator)"));
            ImGui::Separator();
        }

        ImGui::BeginChild("InstGuideScroll", ImVec2(0, 0), false,
                          ImGuiWindowFlags_HorizontalScrollbar);

        if (ImGui::BeginTable("InstTable", 2,
                              ImGuiTableFlags_Borders |
                                  ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn(T("Example"), ImGuiTableColumnFlags_WidthStretch, 1.f);
            ImGui::TableSetupColumn(T("What it does"), ImGuiTableColumnFlags_WidthStretch, 1.f);
            ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
            ImGui::TableNextColumn();
            ImGui::TextWrapped("%s", T("Example"));
            ImGui::TableNextColumn();
            ImGui::TextWrapped("%s", T("What it does"));
            for (const auto &inst : cpu.get_config().instructions) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                Learning::Operands fields;
                const auto example = Learning::Example(cpu.get_config(), inst, &fields);
                ImGui::TextWrapped("%s", example.empty() ? inst.name.c_str() : example.c_str());
                ImGui::TableNextColumn();
                if (inst.microcode.empty()) ImGui::TextWrapped("%s", T("No operations"));
                for (const auto &op : inst.microcode)
                    ImGui::TextWrapped("%s", Learning::Describe(cpu.get_config(), op, fields).c_str());
            }
            ImGui::EndTable();
        }
        ImGui::EndChild();

        ImGui::EndTable();
    }
    ImGui::End();
}
