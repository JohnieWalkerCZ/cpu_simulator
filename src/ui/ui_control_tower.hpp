#pragma once
#include "app_launcher.hpp"
#include "ui_common.hpp"
#include "ui_navigation.hpp"
#include "ui_tour.hpp"
#include <cstdint>
#include <exception>

inline void DrawStepControl(CPU &cpu, GUIState &state, const char *label, bool micro_op) {
    ImGui::BeginDisabled(state.is_running || cpu.is_halted() ||
                         !state.cpu_error_message.empty());
    if (ImGui::Button(label)) {
        state.execution_focus = micro_op ? GUIState::ExecutionFocus::Microcode
                                         : GUIState::ExecutionFocus::Instructions;
        try {
            CaptureSnapshot(cpu, state);
            if (micro_op)
                cpu.step_uop();
            else
                cpu.step();
            state.last_breakpoint_hit = ~static_cast<word_t>(0);
        } catch (const std::exception &e) {
            state.is_running = false;
            state.cpu_error_message = e.what();
        }
    }
    ImGui::EndDisabled();
}

inline void DrawInstructionControls(CPU &cpu, GUIState &state, bool teaching = false) {
    if (state.is_running) {
        if (ImGui::Button(T("PAUSE"), ImVec2(80, 0)))
            state.is_running = false;
    } else {
        const char *label = teaching && state.sample_loaded &&
                                    cpu.get_executor().get_total_cycles() == 0
                                ? T("Run sample") : T("RUN");
        ImGui::BeginDisabled(cpu.is_halted() || !state.cpu_error_message.empty());
        if (ImGui::Button(label))
            state.is_running = true;
        ImGui::EndDisabled();
    }

    ImGui::SameLine();
    DrawStepControl(cpu, state, teaching ? T("Step instruction") : T("STEP INST"), false);
}

inline void DrawResetControl(CPU &cpu, GUIState &state, PeripheralsState &p_state) {
    if (ImGui::Button(T("RESET"))) {
        state.is_running = false;
        cpu.reset();
        state.highlighter = BusHighlighter();
        state.stack_frames = StackFrameState();
        ResetPeripheralsState(cpu.get_config(), p_state);
        state.cpu_error_message = "";
        state.history.clear();
        state.last_breakpoint_hit = ~static_cast<word_t>(0);
        state.last_watchpoint_hit = ~static_cast<word_t>(0);
        cpu.get_executor().clear_trace();
    }
}

inline const char *DrawSimulationToolbar(CPU &cpu, GUIState &gui, PeripheralsState &peripherals,
                                         bool &teaching, const std::string &navigation_message,
                                         const std::string &active_preset) {
    const char *selected_preset = nullptr;
    if (BeginWorkspaceToolbar("##SimulationToolbar")) {
        const bool touring = Tour::S().active;
        ImGui::BeginDisabled(touring);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(T("Simplified"));
        ImGui::SameLine();
        const float height = ImGui::GetFrameHeight();
        const float width = height * 1.8f;
        if (ImGui::InvisibleButton("##display-mode", ImVec2(width, height),
                                   ImGuiButtonFlags_EnableNav))
            teaching = !teaching;
        const ImVec2 min = ImGui::GetItemRectMin();
        const ImVec2 max = ImGui::GetItemRectMax();
        const float radius = height * 0.5f;
        ImDrawList *draw = ImGui::GetWindowDrawList();
        const ImGuiCol track = ImGui::IsItemHovered() ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg;
        draw->AddRectFilled(min, max, ImGui::GetColorU32(track), radius);
        draw->AddCircleFilled(ImVec2(teaching ? min.x + radius : max.x - radius, min.y + radius),
                              radius - 3.0f, ImGui::GetColorU32(ImGuiCol_Text));
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(T("Advanced"));
        ImGui::EndDisabled();
        ImGui::SameLine();
        Tour::DrawReplayButton();
        ImGui::SameLine();

        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12.0f);
        ImGui::BeginDisabled(touring);
        if (ImGui::BeginCombo("##simulator-preset", cpu.get_config().name.c_str())) {
            static constexpr const char *presets[] = {
                "tiny4.json", "4bit_realistic.json", "mini8.json", "8bit.json",
                "8bit_harvard.json", "8bit_realistic.json", "16bit.json", "16bit_lab.json",
            };
            for (const char *preset : presets) {
                const bool active = active_preset == preset;
                if (ImGui::Selectable(preset, active) && !active)
                    selected_preset = preset;
                if (active)
                    ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", T("Select a processor preset"));
        ImGui::SameLine();

        if (teaching) {
            const ImVec2 controls_start = ImGui::GetCursorScreenPos();
            DrawInstructionControls(cpu, gui, true);
            ImGui::SameLine();
            DrawStepControl(cpu, gui, T("Step micro-op"), true);
            ImGui::SameLine();
            DrawResetControl(cpu, gui, peripherals);
            Tour::AnchorRect("#simplified-controls", controls_start, ImGui::GetItemRectMax());
            ImGui::SameLine();
            if (!gui.cpu_error_message.empty()) {
                ImGui::TextColored(ImVec4(1, 0.45f, 0.45f, 1), "%s", T("HARDWARE FAULT:"));
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s", gui.cpu_error_message.c_str());
            } else if (cpu.is_halted()) {
                ImGui::TextUnformatted(T("CPU STATUS: HALTED"));
            }
            if (!gui.cpu_error_message.empty() || cpu.is_halted())
                ImGui::SameLine();
        }

        I18n::DrawLanguageCombo();
        if (!navigation_message.empty()) {
            ImGui::SameLine();
            ImGui::TextUnformatted(navigation_message.c_str());
        }
    }
    ImGui::End();
    return selected_preset;
}

inline void UI_ControlTower(CPU &cpu, GUIState &state,
                            PeripheralsState &p_state,
                            const std::string &config_path = "",
                            const char *argv0 = nullptr) {
    ImGui::Begin(I18n::Win("Control Tower"));

    DrawInstructionControls(cpu, state);
    ImGui::SameLine();
    DrawStepControl(cpu, state, T("STEP UOP"), true);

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

    DrawResetControl(cpu, state, p_state);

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
