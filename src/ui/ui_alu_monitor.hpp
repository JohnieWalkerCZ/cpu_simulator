#pragma once
#include "learning.hpp"
#include "ui_common.hpp"

inline std::string FlagRule(const FlagDef &flag, const std::string &rule) {
    // Match ALU::execute: a flag expression overrides each operation's rule.
    if (!flag.expression.empty())
        return Tf("Set when {} is nonzero.", flag.expression);
    if (rule == "result_zero")
        return T("The result is zero.");
    if (rule == "result_negative")
        return T("The highest bit of the result is 1.");
    if (rule == "carry_add")
        return T("Addition produced a carry.");
    if (rule == "carry_sub")
        return T("Subtraction required a borrow.");
    if (rule == "overflow_add" || rule == "overflow_sub")
        return T("The signed result is outside the available range.");
    return rule.empty() ? T("Always clear.") : Tf("Set when {} is nonzero.", rule);
}

inline void UI_ALUMonitor(CPU &cpu, const GUIState &gui) {
    if (!ImGui::Begin(I18n::Win("ALU Monitor"))) {
        ImGui::End();
        return;
    }
    const auto &cfg = cpu.get_config();
    const auto &regs = cpu.get_registers();
    int idx = regs.find_by_role("status_flags");
    if (idx == -1)
        idx = regs.find_by_role("flags");
    ImGui::TextWrapped("%s", T("The ALU performs calculations. Its flag rules apply when the "
                               "instruction requests a flag update."));
    const auto *before = gui.history.previous();
    if (before && gui.cpu_error_message.empty())
        ImGui::TextWrapped("%s", Learning::Explain(cpu, *before).c_str());
    ImGui::Separator();
    if (idx < 0) {
        ImGui::TextWrapped("%s", T("No register has the status flags role."));
    } else {
        const auto &reg = regs.get_defs().at(idx);
        ImGui::TextWrapped("%s", Tf("Flags in {}", reg.name).c_str());
        ImGui::TextWrapped(
            "%s", T("Flags describe results. A program can use them to decide where to continue."));
        const auto flags = regs.read(idx);
        const auto prev = before ? RegisterFile::read_from(reg, before->registers) : flags;
        if (cfg.alu_flags.empty())
            ImGui::TextWrapped("%s", T("This processor defines no flags."));
        for (const auto &f : cfg.alu_flags) {
            if (f.bit < 0 || f.bit >= 128)
                continue;
            const int active = (flags >> f.bit) & 1;
            const int old = (prev >> f.bit) & 1;
            ImGui::PushID(f.name.c_str());
            DrawFlagLED(f.name.c_str(), active);
            ImGui::SameLine();
            if (old != active)
                ImGui::Text("%d -> %d", old, active);
            else
                ImGui::Text("%d", active);
            if (ImGui::TreeNode(T("Rules by operation"))) {
                bool found = false;
                for (const auto &op : cfg.alu_ops) {
                    auto rule = op.flag_rules.find(f.name);
                    if (rule == op.flag_rules.end())
                        continue;
                    ImGui::TextWrapped("%s: %s", op.name.c_str(),
                                       FlagRule(f, rule->second).c_str());
                    found = true;
                }
                if (!found)
                    ImGui::TextWrapped("%s", T("No calculation updates this flag."));
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
    }
    ImGui::Separator();
    ImGui::Text(T("ALU Operations Configured: %zu"), cfg.alu_ops.size());
    ImGui::End();
}
