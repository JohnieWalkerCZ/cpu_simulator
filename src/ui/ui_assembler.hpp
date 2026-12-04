#pragma once
#include "core/assembly/assembler.hpp"
#include "ui_common.hpp"
#include "web_platform.hpp"
#include <cstring>
#include <fstream>
#include <sstream>

inline void UI_Assembler(CPU &cpu, GUIState &gui, PeripheralsState &p_state) {
    ImGui::Begin(I18n::Win("Live Assembler"));

    if (ImGui::BeginTable("AssemblerLayout", 2,
                          ImGuiTableFlags_BordersInnerV |
                              ImGuiTableFlags_Resizable)) {

        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);

        ImGui::TextDisabled("%s", T("Write custom ISA assembly here:"));
        ImGui::InputTextMultiline(
            "##source", gui.asm_source, sizeof(gui.asm_source),
            ImVec2(-1.0f, ImGui::GetTextLineHeight() * 40),
            ImGuiInputTextFlags_AllowTabInput);

#ifdef __EMSCRIPTEN__
        // Browser: pick an .asm from the user's computer into the editor.
        if (ImGui::Button(T("Upload .asm...")))
            WebPlatform::StartUpload(".asm,.s,.txt,text/plain");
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

        if (ImGui::Button(T("Assemble & Load Program"), ImVec2(-1.0f, 30))) {
            try {
                Assembler assembler(cpu.get_config());
                auto machine_code =
                    assembler.assemble(std::string(gui.asm_source), 0);
                cpu.load_program(machine_code, 0);
                cpu.reset();
                // Old states hold the previous program's memory.
                gui.history.clear();
                gui.stack_frames = StackFrameState();
                ResetPeripheralsState(cpu.get_config(), p_state);

                gui.asm_status = Tf("Success! Compiled {} memory units.",
                                   machine_code.size());
                gui.asm_error = false;
            } catch (const std::exception &e) {
                gui.asm_status = Tf("Error: {}", e.what());
                gui.asm_error = true;
            }
        }

        if (!gui.asm_status.empty()) {
            ImGui::Separator();
            ImVec4 color = gui.asm_error ? ImVec4(1.0f, 0.4f, 0.4f, 1.0f)
                                         : ImVec4(0.4f, 1.0f, 0.4f, 1.0f);
            ImGui::TextColored(color, "%s", gui.asm_status.c_str());
        }

        ImGui::TableSetColumnIndex(1);
        ImGui::Text("%s", T("Architecture Reference Guide"));
        ImGui::Separator();

        ImGui::TextDisabled("%s", T("Assembler Directives:"));
        ImGui::BulletText("%s", T(".equ NAME, VALUE   - define a named constant"));
        ImGui::BulletText("%s", T(".db v1, v2, ...    - emit raw bytes"));
        ImGui::BulletText("%s", T(".dw v1, v2, ...    - emit 16-bit words"));
        ImGui::BulletText("%s", T(".ascii \"text\"      - emit ASCII bytes (no "
                          "terminator)"));
        ImGui::Separator();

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
