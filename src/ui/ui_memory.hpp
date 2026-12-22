#pragma once
#include "ui_common.hpp"
#include "learning.hpp"
#include "value_guide.hpp"
#include "ui_microcode_pipeline.hpp"

inline void UI_MemoryView(CPU &cpu, GUIState &gui) {
    ImGui::Begin(I18n::Win("Memory Explorer"));
    ImGui::TextWrapped("%s", T("An address tells you where a byte is stored. Each row starts with "
                               "an address. Click a byte to see its value."));
    auto &mem = cpu.get_memory();
    bool reset_scroll = false;
    auto jump = [&](word_t address) {
        gui.invalid_target = address >= mem.size();
        if (!gui.invalid_target) {
            reset_scroll = true;
            gui.memory_start = address - address % 8;
            gui.inspected_byte = address;
            ImGui::OpenPopup("##inspect-byte");
        }
    };
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9);
    const bool enter = ImGui::InputText("##address", gui.memory_target, sizeof(gui.memory_target),
                                        ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if (ImGui::Button(T("Go to address")) || enter) {
        try {
            jump(parse_word(gui.memory_target));
        } catch (const std::exception &) {
            gui.invalid_target = true;
        }
    }
    const auto &ex = cpu.get_executor();
    if (ex.get_stats().memory_reads || ex.get_stats().memory_writes) {
        const auto access = ex.last_access();
        if (mem.is_device_address(access.address) || cpu.get_config().mmu_enabled) {
            ImGui::TextWrapped("%s", Tf(access.write ? "Last write: {} to address {}."
                                                     : "Last read: {} from address {}.",
                                        word_to_dec_string(access.value),
                                        word_to_dec_string(access.address))
                                         .c_str());
            ImGui::TextWrapped("%s", T("The grid shows physical memory. Device and virtual "
                                       "addresses can refer to other locations."));
        } else if (ImGui::Button(T("Last data access"))) {
            jump(access.address);
        }
    }
    if (gui.invalid_target)
        ImGui::TextWrapped("%s", T("Enter a valid address in this memory."));
    reset_scroll |= ImGui::Checkbox(T("Show larger pages"), &gui.large_memory_page);
    if (ImGui::TreeNode(T("Watchpoints"))) {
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
        ImGui::TreePop();
    }
    ImGui::Separator();
    const word_t pc = cpu.get_registers().get_pc();
    const word_t page = gui.large_memory_page ? 4096 : 256;
    const auto old_start = gui.memory_start;
    ImGui::BeginDisabled(gui.memory_start == 0);
    if (ImGui::Button(T("Previous page")))
        gui.memory_start -= std::min(gui.memory_start, page);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(mem.size() - gui.memory_start <= page);
    if (ImGui::Button(T("Next page")))
        gui.memory_start += page;
    ImGui::EndDisabled();
    const auto count = std::min(mem.size() - gui.memory_start, page);
    bool show_byte = false;
    ImGui::BeginChild("MemScroll", ImVec2(0, 0), 0, ImGuiWindowFlags_HorizontalScrollbar);
    if (reset_scroll || old_start != gui.memory_start)
        ImGui::SetScrollY(0);
    const auto *before = gui.history.previous();
    for (word_t offset = 0; offset < count; offset += 8) {
        const word_t i = gui.memory_start + offset;
        ImGui::TextDisabled("%s: ", word_to_hex_string(i, cpu.get_config().addr_width).c_str());
        ImGui::SameLine();

        for (word_t j = 0; j < 8 && offset + j < count; j++) {
            word_t addr = i + j;
            uint8_t val = mem.peek(addr);

            const bool changed = before && before->memory.peek(addr) != val;
            const bool active = addr == pc && !mem.is_harvard() && !cpu.get_config().mmu_enabled;
            if (changed || active)
                ImGui::PushStyleColor(ImGuiCol_Text,
                                      changed ? ImVec4(1, .77f, .25f, 1) : ImVec4(0, 1, 0, 1));
            ImGui::Text("%02X", val);
            if (changed || active)
                ImGui::PopStyleColor();
            if (ImGui::IsItemClicked()) {
                gui.inspected_byte = addr;
                show_byte = true;
            }
            if (changed) {
                ImGui::GetWindowDrawList()->AddLine(
                    ImVec2(ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y),
                    ImGui::GetItemRectMax(), IM_COL32(255, 195, 64, 255));
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s",
                                      Tf("Previous value: {}", before->memory.peek(addr)).c_str());
            }

            ImGui::SameLine();
        }
        ImGui::NewLine();
    }
    ImGui::EndChild();
    if (show_byte) ImGui::OpenPopup("##inspect-byte");
    if (ValueGuide::BeginInspector("##inspect-byte")) {
        const auto addr = gui.inspected_byte;
        const auto val = mem.peek(addr);
        ImGui::TextWrapped("%s", Tf("Address {} contains the byte {}.", word_to_dec_string(addr), int(val)).c_str());
        if (before && before->memory.peek(addr) != val)
            ImGui::TextWrapped("%s", Tf("Previous value: {}", int(before->memory.peek(addr))).c_str());
        ValueGuide::Draw(val, 8);
        ImGui::EndPopup();
    }
    ImGui::End();
}

inline void DrawProgramExecution(CPU &cpu, GUIState &gui) {
    if (cpu.get_code().empty()) {
        ImGui::TextDisabled("%s", T("No program currently loaded."));
        return;
    }

    auto &config = cpu.get_config();
    auto &mem = cpu.get_memory();
    Decoder decoder(config);

    word_t pc = cpu.get_executor().instruction_address();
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
        const auto first = InspectInstructionUnit(config, mem, curr_addr);
        if (!first) {
            ImGui::TextDisabled("%s", Tf("Cannot inspect address {}.", word_to_dec_string(curr_addr)).c_str());
            curr_addr += unit_bytes;
            continue;
        }
        const int total_bits = decoder.get_total_bits(decoder.peek_opcode(*first));
        int units = std::max(1, (total_bits + unit_bits - 1) / unit_bits);
        word_t raw = *first;
        bool complete = units * unit_bits <= 128;
        for (int i = 1; complete && i < units; ++i) {
            const auto next = InspectInstructionUnit(config, mem, curr_addr + i * unit_bytes);
            complete = next.has_value();
            if (next) raw = (raw << unit_bits) | *next;
        }
        DecodedInstruction dec = complete ? decoder.decode(raw, units * unit_bits) : DecodedInstruction{};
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

        bool is_current_pc = !cpu.is_halted() && curr_addr == pc;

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
        ImGui::TextUnformatted(T("What just happened?"));
        if (!gui.cpu_error_message.empty()) {
            ImGui::TextWrapped("%s", Learning::FaultHint(gui.cpu_error_message));
            if (ImGui::TreeNode(T("Technical details"))) {
                ImGui::TextWrapped("%s", gui.cpu_error_message.c_str());
                ImGui::TreePop();
            }
        } else if (auto *before = gui.history.previous()) {
            ImGui::TextWrapped("%s", Learning::Explain(cpu, *before).c_str());
        } else {
            ImGui::TextWrapped("%s", gui.ready() ? T("Choose Next instruction to see what changes.") :
                T("No program loaded. Prepare the program first."));
        }
        ImGui::Separator();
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

    const auto old_start = gui.flash_start;
    ImGui::BeginDisabled(gui.flash_start == 0);
    if (ImGui::Button(T("Previous page"))) gui.flash_start -= 256;
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(mem.size() - gui.flash_start <= 256);
    if (ImGui::Button(T("Next page"))) gui.flash_start += 256;
    ImGui::EndDisabled();
    const auto pc = cpu.get_executor().instruction_address();
    if (!cpu.get_config().mmu_enabled && pc < mem.size() && ImGui::Button(T("Show instruction")))
        gui.flash_start = pc - pc % 256;
    ImGui::BeginChild("FlashScroll", ImVec2(0, 0), 0, ImGuiWindowFlags_HorizontalScrollbar);
    if (gui.flash_start != old_start) ImGui::SetScrollY(0);
    const auto count = std::min<word_t>(256, mem.size() - gui.flash_start);
    for (word_t offset = 0; offset < count; offset += 8) {
        const auto row = gui.flash_start + offset;
        ImGui::TextDisabled("%s: ", word_to_hex_string(row, cpu.get_config().addr_width).c_str());
        for (word_t j = 0; j < 8 && offset + j < count; ++j) {
            const auto addr = row + j;
            ImGui::SameLine();
            const bool active = addr == pc && !cpu.get_config().mmu_enabled;
            if (active) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(.2f, 1, .2f, 1));
            ImGui::Text("%02X", mem.peek_instruction(addr));
            if (active) ImGui::PopStyleColor();
        }
    }
    ImGui::EndChild();
    ImGui::End();
}
