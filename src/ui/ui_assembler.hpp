#pragma once
#include "core/assembly/assembler.hpp"
#include "ui_common.hpp"
#include "web_platform.hpp"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <sstream>

inline constexpr char kAdditionSample[] = "LDI R0, 5\nLDI R1, 3\nADD R0, R1\nHLT\n";
inline constexpr char kAdditionSampleAB[] = "LDI A, 5\nLDI B, 3\nADD A, B\nHLT\n";

// Called before the worker starts or with the CPU mutex held.
inline bool AssembleAndLoad(CPU &cpu, GUIState &gui, PeripheralsState &p_state,
                            const char *source, bool sample = false) {
    try {
        Assembler assembler(cpu.get_config());
        auto machine_code = assembler.assemble(source, 0);
        cpu.load_program(machine_code, 0);
        gui.is_running = false;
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
            std::strcpy(gui.asm_source, source);
        gui.sample_loaded = sample;
        gui.asm_status = sample ? T("Sample loaded")
                               : Tf("Success! Compiled {} memory units.", machine_code.size());
        gui.asm_error = false;
        return true;
    } catch (const std::exception &e) {
        gui.asm_status = Tf("Error: {}", e.what());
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
                gui.asm_status = Tf("Error: file is too large ({} bytes, max {}).",
                                    text.size(), sizeof(gui.asm_source) - 1);
                gui.asm_error = true;
            } else {
                std::memcpy(gui.asm_source, text.c_str(), text.size() + 1);
                gui.asm_status = Tf("Loaded {} bytes. Press \"Assemble & Load Program\".",
                                    text.size());
                gui.asm_error = false;
            }
        }
#endif

        ImGui::TextDisabled("%s", teaching && gui.sample_loaded
                                     ? T("Sample program: 5 + 3")
                                     : T("Write custom ISA assembly here:"));
        const ImGuiStyle &style = ImGui::GetStyle();
        const float button_h = teaching ? ImGui::GetFrameHeight() : 30.0f;
        const float width = ImGui::GetContentRegionAvail().x;
        const char *sample_hint = teaching && gui.sample_loaded
                                      ? T("After ADD, look for 8 in the destination register.") : nullptr;
        float footer_h = button_h + style.ItemSpacing.y;
        if (!gui.asm_status.empty()) {
            footer_h += ImGui::CalcTextSize(gui.asm_status.c_str(), nullptr, false, width).y
                        + 1.0f + 2.0f * style.ItemSpacing.y;
        }
        if (sample_hint)
            footer_h += ImGui::CalcTextSize(sample_hint, nullptr, false, width).y + style.ItemSpacing.y;
        const float editor_h = std::max(ImGui::GetTextLineHeight() * 5.0f,
                                        ImGui::GetContentRegionAvail().y - footer_h);
        ImGui::InputTextMultiline("##source", gui.asm_source, sizeof(gui.asm_source),
                                  ImVec2(-1.0f, editor_h), ImGuiInputTextFlags_AllowTabInput);

#ifdef __EMSCRIPTEN__
        const float upload_w = std::max(1.0f, (width - style.ItemSpacing.x) / 3.0f);
        if (ImGui::Button(T("Upload .asm..."), ImVec2(upload_w, button_h)))
            WebPlatform::StartUpload(".asm,.s,.txt,text/plain");
        ImGui::SameLine();
#endif
        if (ImGui::Button(T("Assemble & Load Program"), ImVec2(-1.0f, button_h)))
            AssembleAndLoad(cpu, gui, p_state, gui.asm_source);

        if (!gui.asm_status.empty()) {
            ImGui::Separator();
            ImVec4 color = gui.asm_error ? ImVec4(1.0f, 0.4f, 0.4f, 1.0f)
                                         : ImVec4(0.4f, 1.0f, 0.4f, 1.0f);
            ImGui::PushStyleColor(ImGuiCol_Text, color);
            ImGui::TextWrapped("%s", gui.asm_status.c_str());
            ImGui::PopStyleColor();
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
            ImGui::TableSetupColumn(T("Mnemonic"),
                                    ImGuiTableColumnFlags_WidthFixed, 60.0f);
            ImGui::TableSetupColumn(T("Operands"));
            ImGui::TableHeadersRow();

            for (const auto &inst : cpu.get_config().instructions) {
                ImGui::TableNextRow();

                ImGui::TableSetColumnIndex(0);
                ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "%s",
                                   inst.name.c_str());

                ImGui::TableSetColumnIndex(1);

                std::string operands = "";
                bool first_op = true;

                for (int enc : inst.encoding) {
                    if (enc >= 0)
                        continue;

                    if (!first_op)
                        operands += ", ";

                    if (enc == -1)
                        operands += "dest";
                    else if (enc == -2)
                        operands += "src";
                    else if (enc == -3)
                        operands += "addr_reg";
                    else if (enc == -4)
                        operands += "offset";
                    else if (enc == -5)
                        operands += "imm8";
                    else if (enc == -6)
                        operands += "imm16";
                    else if (enc == -7)
                        operands += "address";
                    else
                        operands += "?";

                    first_op = false;
                }

                if (operands.empty()) {
                    ImGui::TextDisabled("-");
                } else {
                    ImGui::Text("%s", operands.c_str());
                }
            }
            ImGui::EndTable();
        }
        ImGui::EndChild();

        ImGui::EndTable();
    }
    ImGui::End();
}
