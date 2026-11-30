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
    ImGui::Begin("Control Tower");

    if (state.is_running) {
        if (ImGui::Button("PAUSE", ImVec2(80, 0)))
            state.is_running = false;
    } else {
        if (ImGui::Button("RUN", ImVec2(80, 0)))
            state.is_running = true;
    }

    ImGui::SameLine();
    if (ImGui::Button("STEP INST") && state.cpu_error_message == "")
        try {
            CaptureSnapshot(cpu, state);
            cpu.step();
            state.last_breakpoint_hit = ~static_cast<word_t>(0);
        } catch (const std::exception &e) {
            state.is_running = false;
            state.cpu_error_message = e.what();
        }

    ImGui::SameLine();
    if (ImGui::Button("STEP UOP") && state.cpu_error_message == "")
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
    if (ImGui::Button("STEP BACK") && state.history.step_back(cpu))
        after_time_travel();
    if (!can_step_back)
        ImGui::EndDisabled();

    ImGui::SameLine();
    if (ImGui::Button("RESET")) {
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
        ImGui::Text("Timeline: cycle %d", cycle);
        if (!live) {
            ImGui::SameLine();
            if (ImGui::SmallButton("Latest")) {
                state.history.seek(cpu, state.history.size() - 1);
                after_time_travel();
            }
        }
    }

    if (!state.cpu_error_message.empty()) {
        ImGui::Separator();
        ImGui::TextColored(ImVec4(1.0f, 0.2f, 0.2f, 1.0f), "HARDWARE FAULT:");
        ImGui::TextWrapped("%s", state.cpu_error_message.c_str());
    }

    ImGui::Separator();
    ImGui::Text("Execution mode:");
    if (ImGui::RadioButton("Instruction-by-Instruction", !state.run_by_uop)) {
        state.run_by_uop = false;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("Micro-op (Cycle-by-Cycle)", state.run_by_uop)) {
        state.run_by_uop = true;
    }

    ImGui::Separator();
    const char *speed_unit = state.run_by_uop ? "%.1f Hz (Clock Cycles)"
                                              : "%.1f IPS (Instructions/s)";
    float speed = state.clock_speed.load();
    if (ImGui::SliderFloat("Speed", &speed, 0.5f, 100.0f, speed_unit))
        state.clock_speed = speed;

    ImGui::Separator();
    ImGui::Text("Total Cycles: %d", cpu.get_executor().get_total_cycles());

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

    ImGui::Text("Pipeline State: ");
    ImGui::SameLine();
    ImGui::TextColored(ImVec4(0.4f, 0.7f, 1.0f, 1.0f), "%s", state_str);

    if (cpu.is_halted()) {
        ImGui::TextColored(ImVec4(1, 0, 0, 1), "CPU STATUS: HALTED");
    }
    if (state.last_watchpoint_hit != ~static_cast<word_t>(0)) {
        ImGui::TextColored(
            ImVec4(1, 0.7f, 0.2f, 1), "WATCHPOINT: %s at %s",
            state.last_watchpoint_write ? "WRITE" : "READ",
            FormatHexValue(state.last_watchpoint_hit,
                           cpu.get_config().addr_width)
                .c_str());
    }

    const auto &stats = cpu.get_executor().get_stats();
    ImGui::Text("Instructions: %llu | Micro-ops: %llu",
                static_cast<unsigned long long>(stats.instructions),
                static_cast<unsigned long long>(stats.micro_ops));
    if (stats.instructions > 0)
        ImGui::Text("CPI: %.2f | Fetched units: %llu",
                    static_cast<double>(cpu.get_executor().get_total_cycles()) /
                        stats.instructions,
                    static_cast<unsigned long long>(stats.instruction_fetches));
    ImGui::Text("Memory reads: %llu | writes: %llu",
                static_cast<unsigned long long>(stats.memory_reads),
                static_cast<unsigned long long>(stats.memory_writes));

    if (ImGui::TreeNode("Recent execution trace")) {
        const auto &trace = cpu.get_executor().get_trace();
        size_t shown = 0;
        for (auto it = trace.rbegin(); it != trace.rend() && shown < 12;
             ++it, ++shown) {
            ImGui::Text(
                "C%-5d %s PC=%s UOP=%zu", it->cycle,
                it->instruction.empty() ? "FETCH" : it->instruction.c_str(),
                FormatHexValue(it->pc, cpu.get_config().addr_width).c_str(),
                it->uop_index);
        }
        ImGui::TreePop();
    }

    ImGui::Separator();
    ImGui::Text("Configuration:");
    static std::string configurator_launch_message;
    if (config_path.empty())
        ImGui::BeginDisabled();
    if (ImGui::Button("Edit in Configurator")) {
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
    ImGui::TextWrapped("Loaded config: %s",
                       config_path.empty() ? "(none)" : config_path.c_str());

    ImGui::Separator();
    ImGui::Text("Register Visualization Options:");
    ImGui::Checkbox("Show Register Bits (Interactive)",
                    &state.show_register_bits);
    ImGui::Checkbox("Show Nesting Hierarchy", &state.show_subreg_hierarchy);

    ImGui::Separator();
    ImGui::Text("Appearance Setup:");
    const char *themes[] = {"Modern Dark", "Retro Amber", "Green Phosphor",
                            "Flat Classic Windows"};
    int current_theme_idx = static_cast<int>(state.active_theme);
    if (ImGui::Combo("GUI Theme", &current_theme_idx, themes,
                     IM_ARRAYSIZE(themes))) {
        state.active_theme = static_cast<UITheme>(current_theme_idx);
        ApplyTheme(state.active_theme);
    }

    ImGui::End();
}
