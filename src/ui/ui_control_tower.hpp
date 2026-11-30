#pragma once
#include "app_launcher.hpp"
#include "ui_common.hpp"
#include "ui_tour.hpp"
#include <cstdint>
#include <exception>

inline void UI_ControlTower(CPU &cpu, GUIState &state,
                            PeripheralsState &p_state,
                            const std::string &config_path = "",
                            const char *argv0 = nullptr) {
    ImGui::Begin(I18n::Win("Control Tower"));

    if (state.is_running) {
        if (ImGui::Button(T("PAUSE"), ImVec2(80, 0)))
            state.is_running = false;
    } else {
        if (ImGui::Button(T("RUN"), ImVec2(80, 0)))
            state.is_running = true;
    }

    ImGui::SameLine();
    if (ImGui::Button(T("STEP INST")) && state.cpu_error_message == "")
        try {
            CaptureSnapshot(cpu, state);
            cpu.step();
            state.last_breakpoint_hit = ~static_cast<word_t>(0);
        } catch (const std::exception &e) {
            state.is_running = false;
            state.cpu_error_message = e.what();
        }

    ImGui::SameLine();
    if (ImGui::Button(T("STEP UOP")) && state.cpu_error_message == "")
        try {
            CaptureSnapshot(cpu, state);
            cpu.step_uop();
            state.last_breakpoint_hit = ~static_cast<word_t>(0);
        } catch (const std::exception &e) {
            state.is_running = false;
            state.cpu_error_message = e.what();
        }

    // After moving in time: stop, clear a fault from the abandoned future.
    auto after_time_travel = [&] {
        state.is_running = false;
        state.cpu_error_message = "";
        state.last_breakpoint_hit = ~static_cast<word_t>(0);
        state.highlighter = BusHighlighter();
    };

    ImGui::SameLine();
    const bool can_step_back = state.history.size() > 0 &&
                               (state.history.at_live() || state.history.cursor() > 0);
    if (!can_step_back)
        ImGui::BeginDisabled();
    if (ImGui::Button(T("STEP BACK")) && state.history.step_back(cpu))
        after_time_travel();
    if (!can_step_back)
        ImGui::EndDisabled();

    ImGui::SameLine();
    if (ImGui::Button(T("RESET"))) {
        cpu.reset();
        state.stack_frames = StackFrameState();
        ResetPeripheralsState(cpu.get_config(), p_state);
        state.cpu_error_message = "";
        state.history.clear();
        state.last_breakpoint_hit = ~static_cast<word_t>(0);
        state.last_watchpoint_hit = ~static_cast<word_t>(0);
        cpu.get_executor().clear_trace();
    }

    // Timeline: every recorded state; the right end is the newest. While
    // looking at the past, stepping continues from there and drops the rest.
    if (state.history.size() > 0) {
        const bool live = state.history.at_live();
        const int last = static_cast<int>(live ? state.history.size()
                                               : state.history.size() - 1);
        int position = live ? last : static_cast<int>(state.history.cursor());
        const int cycle = position < static_cast<int>(state.history.size())
                              ? state.history.cycle_at(static_cast<size_t>(position))
                              : cpu.get_executor().get_total_cycles();
        ImGui::SetNextItemWidth(-160.0f);
        if (ImGui::SliderInt("##timeline", &position, 0, last, "") &&
            !(live && position == last)) {
            state.history.seek(cpu, static_cast<size_t>(position));
            after_time_travel();
        }
        ImGui::SameLine();
        ImGui::Text(T("Timeline: cycle %d"), cycle);
        if (!live) {
            ImGui::SameLine();
            if (ImGui::SmallButton(T("Latest"))) {
                state.history.seek(cpu, state.history.size() - 1);
                after_time_travel();
            }
        }
    }

    if (!state.cpu_error_message.empty()) {
        ImGui::Separator();
        ImGui::TextColored(ImVec4(1.0f, 0.2f, 0.2f, 1.0f), "%s", T("HARDWARE FAULT:"));
        ImGui::TextWrapped("%s", state.cpu_error_message.c_str());
    }

    ImGui::Separator();
    ImGui::Text("%s", T("Execution mode:"));
    if (ImGui::RadioButton(T("Instruction-by-Instruction"), !state.run_by_uop)) {
        state.run_by_uop = false;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton(T("Micro-op (Cycle-by-Cycle)"), state.run_by_uop)) {
        state.run_by_uop = true;
    }

    ImGui::Separator();
    const char *speed_unit = state.run_by_uop ? T("%.1f Hz (Clock Cycles)")
                                              : T("%.1f IPS (Instructions/s)");
    float speed = state.clock_speed.load();
    if (ImGui::SliderFloat(T("Speed"), &speed, 0.5f, 100.0f, speed_unit))
        state.clock_speed = speed;

    ImGui::Separator();
    ImGui::Text(T("Total Cycles: %d"), cpu.get_executor().get_total_cycles());

    auto exec_state = cpu.get_executor().get_state();
    const char *state_str = "UNKNOWN";
    if (exec_state == ExecutionState::FETCH)
        state_str = "FETCH";
    else if (exec_state == ExecutionState::DECODE)
        state_str = "DECODE";
    else if (exec_state == ExecutionState::EXECUTE_UOPS)
        state_str = "EXECUTE_UOPS";
    else if (exec_state == ExecutionState::DONE)
        state_str = "DONE";

    ImGui::Text("%s", T("Pipeline State: "));
    ImGui::SameLine();
    ImGui::TextColored(ImVec4(0.4f, 0.7f, 1.0f, 1.0f), "%s", state_str);

    if (cpu.is_halted()) {
        ImGui::TextColored(ImVec4(1, 0, 0, 1), "%s", T("CPU STATUS: HALTED"));
    }
    if (state.last_watchpoint_hit != ~static_cast<word_t>(0)) {
        ImGui::TextColored(
            ImVec4(1, 0.7f, 0.2f, 1), T("WATCHPOINT: %s at %s"),
            state.last_watchpoint_write ? T("WRITE") : T("READ"),
            FormatHexValue(state.last_watchpoint_hit,
                           cpu.get_config().addr_width)
                .c_str());
    }

    const auto &stats = cpu.get_executor().get_stats();
    ImGui::Text(T("Instructions: %llu | Micro-ops: %llu"),
                static_cast<unsigned long long>(stats.instructions),
                static_cast<unsigned long long>(stats.micro_ops));
    if (stats.instructions > 0)
        ImGui::Text(T("CPI: %.2f | Fetched units: %llu"),
                    static_cast<double>(cpu.get_executor().get_total_cycles()) /
                        stats.instructions,
                    static_cast<unsigned long long>(stats.instruction_fetches));
    ImGui::Text(T("Memory reads: %llu | writes: %llu"),
                static_cast<unsigned long long>(stats.memory_reads),
                static_cast<unsigned long long>(stats.memory_writes));

    if (ImGui::TreeNode(T("Recent execution trace"))) {
        const auto &trace = cpu.get_executor().get_trace();
        size_t shown = 0;
        for (auto it = trace.rbegin(); it != trace.rend() && shown < 12;
             ++it, ++shown) {
            ImGui::Text(
                T("C%-5d %s PC=%s UOP=%zu"), it->cycle,
                it->instruction.empty() ? "FETCH" : it->instruction.c_str(),
                FormatHexValue(it->pc, cpu.get_config().addr_width).c_str(),
                it->uop_index);
        }
        ImGui::TreePop();
    }

    ImGui::Separator();
    ImGui::Text("%s", T("Configuration:"));
    static std::string configurator_launch_message;
    if (config_path.empty())
        ImGui::BeginDisabled();
    if (ImGui::Button(T("Edit in Configurator"))) {
        AppLauncher::LaunchSiblingApp(argv0, "cpu_configurator", config_path,
                                      configurator_launch_message);
    }
    if (config_path.empty())
        ImGui::EndDisabled();
    ImGui::SameLine();
    Tour::DrawReplayButton();
    if (!configurator_launch_message.empty()) {
        ImGui::SameLine();
        ImGui::TextWrapped("%s", configurator_launch_message.c_str());
    }
    ImGui::TextWrapped(T("Loaded config: %s"),
                       config_path.empty() ? T("(none)") : config_path.c_str());

    ImGui::Separator();
    ImGui::Text("%s", T("Register Visualization Options:"));
    ImGui::Checkbox(T("Show Register Bits (Interactive)"),
                    &state.show_register_bits);
    ImGui::Checkbox(T("Show Nesting Hierarchy"), &state.show_subreg_hierarchy);

    ImGui::Separator();
    ImGui::Text("%s", T("Appearance Setup:"));
    const char *themes[] = {T("Modern Dark"), T("Retro Amber"),
                            T("Green Phosphor"), T("Flat Classic Windows")};
    int current_theme_idx = static_cast<int>(state.active_theme);
    if (ImGui::Combo(T("GUI Theme"), &current_theme_idx, themes,
                     IM_ARRAYSIZE(themes))) {
        state.active_theme = static_cast<UITheme>(current_theme_idx);
        ApplyTheme(state.active_theme);
    }
    I18n::DrawLanguageCombo();

    ImGui::End();
}
