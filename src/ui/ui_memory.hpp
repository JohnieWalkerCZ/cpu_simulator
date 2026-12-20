#pragma once
#include "ui_common.hpp"
#include "ui_microcode_pipeline.hpp"

inline void UI_MemoryView(CPU &cpu, GUIState &gui) {
    ImGui::Begin(I18n::Win("Memory Explorer"));
    ImGui::Checkbox(T("Show Full Address Space"), &gui.show_full_memory);
    ImGui::InputText(T("Watchpoint address"), gui.watchpoint_address,
                     sizeof(gui.watchpoint_address));
    ImGui::Checkbox(T("Read"), &gui.watchpoint_on_read);
    ImGui::SameLine();
    ImGui::Checkbox(T("Write"), &gui.watchpoint_on_write);
    if (ImGui::Button(T("Toggle Watchpoint"))) {
        try {
            word_t address = parse_word(gui.watchpoint_address);
            auto toggle = [address](auto &watchpoints) {
                if (!watchpoints.erase(address))
                    watchpoints.insert(address);
            };
            if (gui.watchpoint_on_read)
                toggle(gui.read_watchpoints);
            if (gui.watchpoint_on_write)
                toggle(gui.write_watchpoints);
            gui.watchpoint_status = T("Watchpoint updated.");
        } catch (const std::exception &) {
            gui.watchpoint_status = T("Invalid address.");
        }
    }
    if (!gui.watchpoint_status.empty())
        ImGui::TextDisabled("%s", gui.watchpoint_status.c_str());
    ImGui::Separator();

    auto &mem = cpu.get_memory();
    word_t pc = cpu.get_registers().get_pc();

    ImGui::BeginChild("MemScroll");

    word_t display_limit = mem.size();
    if (!gui.show_full_memory && display_limit > 256) {
        display_limit = 256;
    }

    for (word_t i = 0; i < display_limit; i += 8) {
        ImGui::TextDisabled("%s: ", word_to_hex_string(i, cpu.get_config().addr_width).c_str());
        ImGui::SameLine();

        for (word_t j = 0; j < 8 && (i + j) < display_limit; j++) {
            word_t addr = i + j;
            uint8_t val = mem.peek(addr);

            if (addr == pc && !mem.is_harvard())
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0, 1, 0, 1));
            ImGui::Text("%02X", val);
            if (addr == pc && !mem.is_harvard())
                ImGui::PopStyleColor();

            ImGui::SameLine();
        }
        ImGui::NewLine();
    }

    if (!gui.show_full_memory && mem.size() > 256) {
        ImGui::TextDisabled(
            T("... (Use checkbox to see all %s bytes) ..."),
            word_to_dec_string(mem.size()).c_str());
    }

    ImGui::EndChild();
    ImGui::End();
}

inline void DrawProgramExecution(CPU &cpu, GUIState &gui) {
    if (cpu.get_code().empty()) {
        ImGui::TextDisabled("%s", T("No program currently loaded."));
        return;
    }

    auto &config = cpu.get_config();
    auto &mem = cpu.get_memory();
    auto &regs = cpu.get_registers();
    Decoder decoder(config);

    word_t pc = regs.get_pc();
    word_t curr_addr = cpu.get_load_address();
    word_t end_addr = curr_addr + cpu.get_code().size();
    int unit_bits = config.data_width;
    int unit_bytes = (config.data_width + 7) / 8;

    auto get_reg_name = [&](int idx) -> std::string {
        if (idx >= 0 && idx < config.registers.size())
            return config.registers[idx].name;
        return "?";
    };

    while (curr_addr < end_addr) {
        word_t first_unit = 0;
        try {
            first_unit = mem.read(curr_addr, true) & mask_for_width(unit_bits);
        } catch (const std::exception &) {
            try {
                first_unit =
                    mem.read(curr_addr, false) & mask_for_width(unit_bits);
            } catch (const std::exception &) {
                curr_addr += unit_bytes;
                continue;
            }
        }

        uint16_t opcode = decoder.peek_opcode(first_unit);
        int total_bits = decoder.get_total_bits(opcode);
        int units = (total_bits + unit_bits - 1) / unit_bits;

        if (units <= 0)
            units = 1;

        word_t raw = first_unit;
        for (int i = 1; i < units && (curr_addr + i * unit_bytes) < mem.size();
             ++i) {
            word_t next_unit = 0;
            word_t unit_addr = curr_addr + static_cast<word_t>(i * unit_bytes);
            try {
                next_unit =
                    mem.read(unit_addr, true) & mask_for_width(unit_bits);
            } catch (const std::exception &) {
                try {
                    next_unit =
                        mem.read(unit_addr, false) & mask_for_width(unit_bits);
                } catch (const std::exception &) {
                    next_unit = 0;
                }
            }
            raw = (raw << unit_bits) | next_unit;
        }

        DecodedInstruction dec = decoder.decode(raw, units * unit_bits);
        std::string asm_line;

        if (!dec.is_valid) {
            asm_line = T("??? (Data)");
            units = 1;
        } else {
            asm_line = dec.name;

            const Instruction *inst_def = nullptr;
            for (const auto &ins : config.instructions) {
                if (ins.opcode == dec.opcode) {
                    inst_def = &ins;
                    break;
                }
            }

            if (inst_def) {
                bool first_op = true;
                for (int enc : inst_def->encoding) {
                    if (enc >= 0)
                        continue;

                    if (first_op) {
                        asm_line += " ";
                        first_op = false;
                    } else {
                        asm_line += ", ";
                    }

                    if (enc == -1 && dec.regs.count("dest"))
                        asm_line += get_reg_name(dec.regs.at("dest"));
                    else if (enc == -2 && dec.regs.count("src"))
                        asm_line += get_reg_name(dec.regs.at("src"));
                    else if (enc == -3 && dec.regs.count("addr_reg"))
                        asm_line += get_reg_name(dec.regs.at("addr_reg"));
                    else if (enc == -4 && dec.imms.count("offset"))
                        asm_line +=
                            std::to_string((int8_t)dec.imms.at("offset"));
                    else if (enc == -5 && dec.imms.count("imm8"))
                        asm_line += word_to_dec_string(dec.imms.at("imm8"));
                    else if (enc == -6 && dec.imms.count("imm16"))
                        asm_line += word_to_dec_string(dec.imms.at("imm16"));
                    else if (enc == -7 && dec.imms.count("address")) {
                        asm_line += FormatHexValue(dec.imms.at("address"),
                                                   config.addr_width);
                    }
                }
            }
        }

        bool is_current_pc = (curr_addr == pc);

        const std::string address_id = FormatHexValue(curr_addr, config.addr_width);
        ImGui::PushID(address_id.c_str());
        bool is_bp = gui.breakpoints.count(curr_addr);
        if (is_bp)
            ImGui::TextColored(ImVec4(1.0f, 0.2f, 0.2f, 1.0f), " (O) ");
        else
            ImGui::TextDisabled("  -  ");

        if (ImGui::IsItemClicked()) {
            if (is_bp)
                gui.breakpoints.erase(curr_addr);
            else
                gui.breakpoints.insert(curr_addr);
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", T("Toggle Breakpoint"));
        ImGui::PopID();
        ImGui::SameLine();

        if (is_current_pc) {
            ImGui::PushStyleColor(ImGuiCol_Text,
                                  ImVec4(0.2f, 1.0f, 0.2f, 1.0f));
            ImGui::Text("-> %s: %s", FormatHexValue(curr_addr, config.addr_width).c_str(),
                       asm_line.c_str());
            ImGui::PopStyleColor();

            if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY())
                ImGui::SetScrollHereY(0.5f);
        } else {
            ImGui::Text("   %s: %s", FormatHexValue(curr_addr, config.addr_width).c_str(),
                       asm_line.c_str());
        }

        curr_addr += units * unit_bytes;
    }

}

inline void UI_ProgramView(CPU &cpu, GUIState &gui, bool teaching = false) {
    const bool focus_instructions = gui.execution_focus == GUIState::ExecutionFocus::Instructions;
    if (!teaching && focus_instructions)
        ImGui::SetNextWindowFocus();
    if (ImGui::Begin(I18n::Win("Program Execution", teaching ? "TeachingProgramExecution" : nullptr),
                     nullptr, teaching ? ImGuiWindowFlags_NoMove : ImGuiWindowFlags_None)) {
        if (!teaching) {
            DrawProgramExecution(cpu, gui);
        } else if (ImGui::BeginTabBar("ExecutionTabs")) {
            const auto select_instructions = focus_instructions ? ImGuiTabItemFlags_SetSelected
                                                                : ImGuiTabItemFlags_None;
            if (ImGui::BeginTabItem(I18n::Win("Program Execution", "InstructionsTab"), nullptr,
                                    select_instructions)) {
                if (ImGui::BeginChild("InstructionList"))
                    DrawProgramExecution(cpu, gui);
                ImGui::EndChild();
                ImGui::EndTabItem();
            }
            const auto select_microcode = gui.execution_focus == GUIState::ExecutionFocus::Microcode
                                              ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
            if (ImGui::BeginTabItem(I18n::Win("Micro-op Pipeline", "MicrocodeTab"), nullptr,
                                    select_microcode)) {
                if (ImGui::BeginChild("MicrocodeList"))
                    DrawMicrocodePipeline(cpu);
                ImGui::EndChild();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
    ImGui::End();
}

inline void UI_FlashROMView(CPU &cpu, GUIState &gui) {
    ImGui::Begin(I18n::Win("Instruction ROM (Flash)"));

    auto &mem = cpu.get_memory();
    if (!mem.is_harvard()) {
        ImGui::TextWrapped("%s", T("Von Neumann Architecture is Active."));
        ImGui::TextDisabled("%s", T("Instruction Memory is unified with Data RAM. "
                            "Check the 'Memory Explorer' window."));
        ImGui::End();
        return;
    }

    ImGui::Checkbox(T("Show Full Address Space##flash"), &gui.show_full_memory);
    ImGui::Separator();

    word_t pc = cpu.get_registers().get_pc();

    ImGui::BeginChild("FlashScroll");

    word_t display_limit = mem.size();
    if (!gui.show_full_memory && display_limit > 256) {
        display_limit = 256;
    }

    for (word_t i = 0; i < display_limit; i += 8) {
        ImGui::TextDisabled("%s: ", word_to_hex_string(i, cpu.get_config().addr_width).c_str());
        ImGui::SameLine();

        for (word_t j = 0; j < 8 && (i + j) < display_limit; j++) {
            word_t addr = i + j;
            uint8_t val = mem.peek_instruction(addr);

            if (addr == pc)
                ImGui::PushStyleColor(ImGuiCol_Text,
                                      ImVec4(0.2f, 1.0f, 0.2f, 1.0f));
            ImGui::Text("%02X", val);
            if (addr == pc)
                ImGui::PopStyleColor();

            ImGui::SameLine();
        }
        ImGui::NewLine();
    }

    if (!gui.show_full_memory && mem.size() > 256) {
        ImGui::TextDisabled(
            T("... (Use checkbox to see all %s bytes) ..."),
            word_to_dec_string(mem.size()).c_str());
    }

    ImGui::EndChild();
    ImGui::End();
}
