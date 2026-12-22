#pragma once
#include "learning.hpp"
#include "ui_common.hpp"

inline void DrawMicrocodePipeline(CPU &cpu) {
    const auto &ex = cpu.get_executor();
    const auto &inst = ex.get_current_inst();
    const auto &cfg = cpu.get_config();
    const auto state = ex.get_state();
    ImGui::TextWrapped("%s", T("One instruction consists of smaller steps called micro-operations. "
                               "A clock cycle is one tick of the processor."));
    ImGui::Separator();
    if (state == ExecutionState::FETCH) {
        ImGui::TextWrapped("%s", Tf("Next: fetch a command at address {}.",
                                    word_to_dec_string(ex.instruction_address()))
                                     .c_str());
        return;
    }
    if (state == ExecutionState::DECODE) {
        ImGui::TextWrapped("%s",
                           T("Next: decode these bits to identify the command and its inputs."));
        ImGui::TextWrapped(T("Raw Bits: 0x%s"),
                           word_to_hex_string(inst.raw_bits, std::min(128, ex.get_units_fetched() *
                                                                               cfg.data_width))
                               .c_str());
        return;
    }
    const auto *def = Learning::Definition(cfg, inst.opcode);
    if (!def || !inst.is_valid)
        return;
    const auto done = ex.get_current_uop_index();
    const auto count = def->microcode.size();
    const auto fields = Learning::ResolveFields(cfg, inst);
    ImGui::TextWrapped("%s   %s", inst.name.c_str(),
                       Tf("{} steps completed out of {}", done, count).c_str());
    if (cpu.is_halted()) {
        ImGui::TextWrapped("%s", T("Program finished. Restart to run it again."));
    } else if (state == ExecutionState::DONE) {
        ImGui::TextWrapped("%s",
                           T("The steps are complete. The processor will finish the instruction."));
    } else if (ex.pending_stalls() > 0) {
        ImGui::TextWrapped(
            "%s", Tf("Waiting for the pipeline. Cycles left: {}.", ex.pending_stalls()).c_str());
    } else if (const int left = Learning::RemainingExecutionCycles(*def, ex); left > 0) {
        ImGui::TextWrapped("%s", Tf("Execution cycles left: {}", left).c_str());
    } else if (done < count && def->latency_mode != LatencyMode::STRICT &&
               ex.get_current_uop_latency() > 1) {
        ImGui::TextWrapped("%s", Tf("This step takes {} cycles. Completed: {}.",
                                    ex.get_current_uop_latency(), ex.get_current_uop_cycles())
                                     .c_str());
    }
    for (size_t i = 0; i < count; ++i) {
        const bool next = i == done && !cpu.is_halted() && state == ExecutionState::EXECUTE_UOPS;
        const auto label = i < done ? T("Completed step")
                           : next   ? T("Next step to execute")
                                    : T("Later step");
        if (next)
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, .82f, .35f, 1));
        ImGui::TextWrapped("%zu. %s   %s", i + 1, label,
                           Learning::Describe(cfg, def->microcode[i], fields).c_str());
        if (next)
            ImGui::PopStyleColor();
        if (const char *hint = Learning::ActionHint(def->microcode[i])) {
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::TreeNode(T("How this step works"))) {
                ImGui::TextWrapped("%s", hint);
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
    }
    if (ImGui::TreeNode(T("Timing and microcode"))) {
        ImGui::Text(T("Instruction: %s (0x%s)"), inst.name.c_str(),
                    word_to_hex_string(inst.opcode, cfg.opcode_width).c_str());
        ImGui::TextWrapped(T("Raw: 0x%s"),
                           word_to_hex_string(inst.raw_bits, std::min(128, ex.get_units_fetched() *
                                                                               cfg.data_width))
                               .c_str());
        switch (def->latency_mode) {
        case LatencyMode::STRICT:
            ImGui::TextWrapped("STRICT   %s",
                               T("Several steps can run in one cycle to meet the fixed duration."));
            break;
        case LatencyMode::ADDITIVE:
            ImGui::TextWrapped("ADDITIVE   %s",
                               T("The processor waits extra cycles after the last step."));
            break;
        case LatencyMode::BOTTLENECK:
            ImGui::TextWrapped(
                "BOTTLENECK   %s",
                T("The instruction must take at least the configured number of cycles."));
            break;
        default:
            ImGui::TextWrapped("DYNAMIC   %s",
                               T("Each step takes as many cycles as its operation requires."));
        }
        ImGui::Text("%s %d", T("Execution Phase: "), ex.get_current_execution_cycles());
        for (size_t i = 0; i < count; ++i) {
            const auto &op = def->microcode[i];
            std::string raw = op.action;
            for (const auto &[key, val] : op.args) {
                raw += "  " + key + "=" + val;
                if (fields.contains(val))
                    raw += " (" + fields.at(val) + ")";
            }
            ImGui::TextWrapped("%zu. %s", i + 1, raw.c_str());
        }
        ImGui::TreePop();
    }
}

inline void UI_MicrocodePipeline(CPU &cpu, bool focus = false) {
    if (focus)
        ImGui::SetNextWindowFocus();
    if (ImGui::Begin(I18n::Win("Micro-op Pipeline")))
        DrawMicrocodePipeline(cpu);
    ImGui::End();
}
