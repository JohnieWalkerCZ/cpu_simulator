#pragma once
#include "ui_common.hpp"
#include <algorithm>

inline void UI_StackFrameExplorer(CPU &cpu, GUIState &gui) {
    ImGui::Begin(I18n::Win("Stack Frame Explorer"));

    auto &regs = cpu.get_registers();
    auto &mem = cpu.get_memory();
    auto &config = cpu.get_config();
    int addr_width = config.addr_width;

    ImGui::TextWrapped("%s", T("The stack holds values in reverse order of arrival. For example, put 5 on the stack, then 3. The first value you take back is 3."));
    int sp_idx = regs.find_by_role("stack_pointer");
    if (sp_idx == -1)
        sp_idx = regs.find_by_role("sp");

    if (sp_idx == -1) {
        ImGui::TextWrapped("%s", T("This architecture has no stack pointer register defined."));
        ImGui::End();
        return;
    }

    word_t sp = regs.read(sp_idx);
    auto &sf = gui.stack_frames;

    const auto &pointer = regs.get_defs().at(sp_idx);
    ImGui::TextWrapped("%s", Tf("Stack pointer {} = {}", pointer.name, word_to_dec_string(sp)).c_str());
    if (const auto *prev = gui.history.previous()) {
        const auto old = RegisterFile::read_from(pointer, prev->registers);
        if (old != sp)
            ImGui::TextWrapped("%s", Tf("Pointer changed from {} to {}.", word_to_dec_string(old),
                                        word_to_dec_string(sp)).c_str());
    }
    if (config.mmu_enabled)
        ImGui::TextWrapped("%s", T("The pointer uses a virtual address. The memory grid uses physical addresses."));
    ImGui::TextWrapped("%s", Tf("Estimated frames: {}. This estimate assumes the stack grows toward lower addresses.", sf.frame_boundaries.size()).c_str());

    const auto physical = InspectAddress(config, sp);
    if (!physical || *physical >= mem.size()) {
        ImGui::TextWrapped("%s", Tf("Cannot inspect address {}.", word_to_dec_string(sp)).c_str());
        ImGui::End();
        return;
    }
    const MemorySegmentDef *stack_seg = nullptr;
    for (const auto &seg : config.memory_segments) {
        if (*physical >= seg.start && *physical <= seg.end) {
            stack_seg = &seg;
            break;
        }
    }

    if (stack_seg) {
        ImGui::TextDisabled(
            T("Segment '%s': %s - %s"), stack_seg->name.c_str(),
            FormatHexValue(stack_seg->start, addr_width).c_str(),
            FormatHexValue(stack_seg->end, addr_width).c_str());
    } else {
        ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f),
                           "%s", T("The stack pointer is outside the configured memory regions."));
    }
    ImGui::Separator();

    const auto max_address = mask_for_width(addr_width);
    if (sp > max_address) {
        ImGui::TextWrapped("%s", Tf("Cannot inspect address {}.", word_to_dec_string(sp)).c_str());
        ImGui::End();
        return;
    }
    // A virtual stack may cross into a non-contiguous physical page.
    const word_t available = config.mmu_enabled ? max_address - sp :
        (stack_seg ? std::min(stack_seg->end, mem.size() - 1) - sp : std::min<word_t>(64, mem.size() - 1 - sp));
    const word_t range_end = sp + std::min<word_t>(available, 2047);

    // Boundaries closer to SP are visited first while walking down from SP.
    std::vector<word_t> boundaries;
    for (word_t b : sf.frame_boundaries) {
        if (b > sp && b - 1 <= range_end)
            boundaries.push_back(b);
    }
    std::sort(boundaries.begin(), boundaries.end());

    ImGui::BeginChild("StackScroll");

    size_t boundary_idx = 0;
    word_t frame_top = sp;

    for (word_t index = 0; index <= range_end - sp; ++index) {
        const word_t addr = sp + index;
        const auto mapped = InspectAddress(config, addr);
        if (!mapped || *mapped >= mem.size()) break;
        while (boundary_idx < boundaries.size() &&
               addr == boundaries[boundary_idx]) {
            ImGui::Separator();
            ImGui::TextDisabled(
                T("-- frame boundary @ %s --"),
                FormatHexValue(boundaries[boundary_idx], addr_width).c_str());
            frame_top = boundaries[boundary_idx];
            boundary_idx++;
        }

        uint8_t val = mem.peek(*mapped);
        word_t offset = addr - frame_top;
        bool is_sp = (addr == sp);

        ImGui::PushID((int)addr);
        if (is_sp)
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.2f, 1.0f, 0.2f, 1.0f));

        ImGui::Text("%s   +%s   %s", FormatHexValue(addr, addr_width).c_str(),
                   word_to_dec_string(offset).c_str(),
                   FormatHexValue(val, 8).c_str());

        if (is_sp) {
            ImGui::PopStyleColor();
            ImGui::SameLine();
            ImGui::TextDisabled("<- %s", pointer.name.c_str());
        }

        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip(T("Address: %s\nByte: %s (%u)\nFrame offset: +%s"),
                              FormatHexValue(addr, addr_width).c_str(),
                              FormatHexValue(val, 8).c_str(), val,
                              word_to_dec_string(offset).c_str());
        }
        ImGui::PopID();
    }

    ImGui::EndChild();
    ImGui::End();
}
