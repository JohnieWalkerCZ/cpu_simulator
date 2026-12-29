#pragma once
#include "app_launcher.hpp"
#include "ui_common.hpp"
#include "learning.hpp"
#include "web_platform.hpp"
#include <fstream>
#include "ui_navigation.hpp"
#include "ui_tour.hpp"
#include <cstdint>
#include <exception>

inline void SimulationTooltip(const char *text) {
    if (ImGui::BeginTooltip()) {
        const float width = std::min(ImGui::GetFontSize() * 28.0f,
                                     ImGui::GetMainViewport()->Size.x * .8f);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

inline void DrawStepControl(CPU &cpu, GUIState &state, const char *label, bool micro_op) {
    ImGui::BeginDisabled(!state.ready() || state.is_running || cpu.is_halted() ||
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
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        SimulationTooltip(!state.ready() ? T("Prepare the code in the editor first.") :
            T("One instruction runs a command. A micro-op step advances one clock cycle."));
}

inline void DrawInstructionControls(CPU &cpu, GUIState &state, bool teaching = false) {
    if (state.is_running) {
        if (ImGui::Button(T("Pause program")))
            state.is_running = false;
    } else {
        const char *label = teaching && state.sample_loaded &&
                                    cpu.get_executor().get_total_cycles() == 0
                                ? T("Run sample") : T("Run program");
        ImGui::BeginDisabled(!state.ready() || cpu.is_halted() || !state.cpu_error_message.empty());
        if (ImGui::Button(label))
            state.is_running = true;
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) && !state.ready())
            SimulationTooltip(T("Prepare the code in the editor first."));
    }

    ImGui::SameLine();
    DrawStepControl(cpu, state, T("Next instruction"), false);
}

inline void DrawResetControl(CPU &cpu, GUIState &state, PeripheralsState &p_state) {
    if (ImGui::Button(T("Restart"))) {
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
    if (ImGui::IsItemHovered())
        SimulationTooltip(T("Restart clears the history and restores the loaded program. Your code stays in the editor."));
}

inline void AfterTimeTravel(GUIState &state) {
    state.is_running = false;
    state.cpu_error_message.clear();
    state.last_breakpoint_hit = state.last_watchpoint_hit = ~static_cast<word_t>(0);
    state.highlighter = BusHighlighter();
    state.stack_frames = StackFrameState();
}

inline void DrawStepBack(CPU &cpu, GUIState &state) {
    ImGui::BeginDisabled(!state.history.previous());
    if (ImGui::Button(T("Step back")) && state.history.step_back(cpu))
        AfterTimeTravel(state);
    ImGui::EndDisabled();
}

inline const char *DrawSimulationToolbar(CPU &cpu, GUIState &gui, PeripheralsState &peripherals,
                                         bool &teaching, const std::string &navigation_message,
                                         const std::string &active_preset) {
    const char *selected_preset = nullptr;
    if (BeginWorkspaceToolbar("##SimulationToolbar", teaching ? 2 : 1)) {
        const bool touring = Tour::S().active;
        ImGui::BeginDisabled(touring);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(T("Basic"));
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
            static constexpr const char *hints[] = {
                "Three commands, values from 0 to 15", "Detailed stepping on a small processor",
                "Seven commands, no peripherals", "Recommended for the addition lesson",
                "Separate program and data memory", "Five commands and a device",
                "Larger values and input", "Displays and other devices"
            };
            static constexpr const char *presets[] = {
                "tiny4.json", "4bit_realistic.json", "mini8.json", "8bit.json",
                "8bit_harvard.json", "8bit_realistic.json", "16bit.json", "16bit_lab.json",
            };
            static_assert(std::size(presets) == std::size(hints));
            for (size_t i = 0; i < std::size(presets); ++i) {
                const auto preset = presets[i];
                const bool active = active_preset == preset;
                const auto label = std::string(preset) + "  -  " + T(hints[i]);
                if (ImGui::Selectable(label.c_str(), active) && !active)
                    gui.pending_preset = preset;
                if (active)
                    ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered())
            SimulationTooltip(T("Select a processor preset"));
        ImGui::SameLine();

        I18n::DrawLanguageCombo();
        if (gui.pending_preset && !ImGui::IsPopupOpen("###switch-cpu"))
            ImGui::OpenPopup("###switch-cpu");
        if (ImGui::BeginPopupModal(T("Change processor?###switch-cpu"), nullptr,
                                   ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::PushTextWrapPos(ImGui::GetFontSize() * 36);
            ImGui::TextWrapped("%s", Tf("Opening {} ends this simulation and clears its history. Commands can differ between processors.", gui.pending_preset).c_str());
            if (gui.asm_source[0]) {
                ImGui::TextWrapped("%s", T("The editor will be replaced. Keep a copy of your program before switching."));
#ifdef __EMSCRIPTEN__
                if (ImGui::Button(T("Download program (.asm)"))) {
                    std::ofstream("/program.asm") << gui.asm_source;
                    WebPlatform::Download("/program.asm");
                }
#else
                if (ImGui::Button(T("Copy program to clipboard"))) ImGui::SetClipboardText(gui.asm_source);
#endif
            }
            ImGui::PopTextWrapPos();
            if (ImGui::Button(T("Cancel")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                gui.pending_preset = nullptr;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button(T("Change processor"))) {
                selected_preset = gui.pending_preset;
                gui.pending_preset = nullptr;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        if (teaching) {
            const ImVec2 controls_start = ImGui::GetCursorScreenPos();
            DrawInstructionControls(cpu, gui, true);
            ImGui::SameLine();
            DrawStepControl(cpu, gui, T("Next micro-op"), true);
            ImGui::SameLine();
            DrawStepBack(cpu, gui);
            ImGui::SameLine();
            DrawResetControl(cpu, gui, peripherals);
            Tour::AnchorRect("#simplified-controls", controls_start, ImGui::GetItemRectMax());
            ImGui::SameLine();
            if (!gui.cpu_error_message.empty()) {
                ImGui::TextColored(ImVec4(1, 0.45f, 0.45f, 1), "%s", T("HARDWARE FAULT:"));
                if (ImGui::IsItemHovered())
                    SimulationTooltip(gui.cpu_error_message.c_str());
            } else if (cpu.is_halted()) {
                ImGui::TextUnformatted(T("Program finished"));
            }
        }
        if (!navigation_message.empty()) {
            ImGui::SameLine();
            ImGui::TextUnformatted(navigation_message.c_str());
        }
    }
    ImGui::End();
    return selected_preset;
}

// Optional detail: no extra controls in the beginner's default view.
inline void DrawInterruptGuide(const CPU &cpu) {
    if (!ImGui::TreeNode(T("Interrupts and processor modes")))
        return;
    const auto &cfg = cpu.get_config();
    const auto &ex = cpu.get_executor();
    ImGui::TextWrapped("%s", Learning::InterruptStatus(cfg, ex).c_str());
    if (cfg.interrupts_enabled) {
        ImGui::TextWrapped("%s", T("At an instruction boundary, the pending interrupt redirects the program counter to its handler. If a stack pointer exists, the return address is saved on the stack."));
        if (!cfg.interrupt_vectors.empty()) {
            ImGui::TextWrapped("%s", T("Only one request is kept. A higher priority replaces it; equal priority does not."));
            for (const auto &v : cfg.interrupt_vectors) {
                ImGui::Bullet();
                ImGui::TextWrapped("%s", Tf("IRQ {}: address {}, priority {}, {}",
                    v.id, word_to_dec_string(v.address), v.priority,
                    v.maskable && cfg.interrupts_masked ? T("masked") : T("not masked")).c_str());
            }
        } else {
            ImGui::TextWrapped("%s", T("No vectors are configured. The interrupt ID itself is the handler address."));
        }
    }
    ImGui::Separator();
    if (cfg.privilege.enabled) {
        ImGui::TextWrapped("%s", ex.privileged_mode() ? T("Processor mode: privileged") : T("Processor mode: user"));
        ImGui::TextWrapped("%s", T("A micro-operation marked privileged raises a fault in user mode. Servicing an interrupt does not change mode."));
    } else {
        ImGui::TextWrapped("%s", T("Privilege checks are disabled on this processor."));
    }
    ImGui::TreePop();
}

inline void DrawControlDivider() {
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const float y = start.y + 2.0f;
    ImGui::GetWindowDrawList()->AddLine(
        ImVec2(start.x, y), ImVec2(start.x + width, y),
        ImGui::GetColorU32(ImVec4(0.42f, 0.48f, 0.60f, 0.90f)), 2.0f);
    ImGui::Dummy(ImVec2(width, 7.0f));
}

inline void UI_ControlTower(CPU &cpu, GUIState &state,
                            PeripheralsState &p_state,
                            const std::string &config_path = "",
                            const char *argv0 = nullptr) {
    ImGui::Begin(I18n::Win("Control Tower"));

    DrawInstructionControls(cpu, state);
    ImGui::SameLine();
    DrawStepControl(cpu, state, T("Next micro-op"), true);
    ImGui::SameLine();
    DrawStepBack(cpu, state);
    ImGui::SameLine();
    DrawResetControl(cpu, state, p_state);

    DrawControlDivider();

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
        const bool can_return_to_latest =
            !live && state.history.cursor() + 1 < state.history.size();
        const std::string cycle_label = Tf("Timeline: cycle {}", cycle);
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        const float label_width = ImGui::CalcTextSize(cycle_label.c_str()).x;
        const float latest_width = ImGui::CalcTextSize(T("Latest")).x +
            ImGui::GetStyle().FramePadding.x * 2.0f + 6.0f;
        const float reserved_width = label_width + latest_width + spacing * 2.0f + 16.0f;
        ImGui::SetNextItemWidth(std::max(40.0f,
            ImGui::GetContentRegionAvail().x - reserved_width));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(5.0f, 1.0f));
        if (ImGui::SliderInt("##timeline", &position, 0, last, "") &&
            !(live && position == last)) {
            state.history.seek(cpu, static_cast<size_t>(position));
            AfterTimeTravel(state);
        }
        ImGui::PopStyleVar();
        ImGui::SameLine();
        ImGui::TextUnformatted(cycle_label.c_str());
        ImGui::SameLine();
        ImGui::BeginDisabled(!can_return_to_latest);
        if (ImGui::SmallButton(T("Latest")) && can_return_to_latest) {
            state.history.seek(cpu, state.history.size() - 1);
            AfterTimeTravel(state);
        }
        ImGui::EndDisabled();
        if (!live && std::any_of(cpu.get_config().peripherals.begin(), cpu.get_config().peripherals.end(),
            [](const PeripheralDef &device) { return device.type != "declarative"; }))
            ImGui::TextWrapped("%s", T("The timeline restores the CPU and declarative devices. Display contents and keyboard input are not rewound."));
    }

    if (!state.cpu_error_message.empty()) {
        ImGui::Separator();
        ImGui::TextColored(ImVec4(1.0f, 0.2f, 0.2f, 1.0f), "%s", T("HARDWARE FAULT:"));
        ImGui::TextWrapped("%s", Learning::FaultHint(state.cpu_error_message));
        if (ImGui::TreeNode(T("Technical details"))) {
            ImGui::TextWrapped("%s", state.cpu_error_message.c_str());
            ImGui::TreePop();
        }
    }

    DrawControlDivider();
    ImGui::Text("%s", T("Execution mode:"));
    if (ImGui::RadioButton(T("Instruction-by-Instruction"), !state.run_by_uop)) {
        state.run_by_uop = false;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton(T("Micro-op (Cycle-by-Cycle)"), state.run_by_uop)) {
        state.run_by_uop = true;
    }

    DrawControlDivider();
    const char *speed_unit = state.run_by_uop ? T("%.1f Hz (Clock Cycles)")
                                              : T("%.1f IPS (Instructions/s)");
    float speed = state.clock_speed.load();
    if (ImGui::SliderFloat(T("Speed"), &speed, 0.5f, 100.0f, speed_unit))
        state.clock_speed = speed;

    ImGui::Separator();
    ImGui::Text(T("Total Cycles: %d"), cpu.get_executor().get_total_cycles());

    DrawInterruptGuide(cpu);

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
        ImGui::TextColored(ImVec4(1, 0, 0, 1), "%s", T("Program finished"));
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
    if (stats.instructions && ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize()*28.f);
        ImGui::TextWrapped("%s", Tf("CPI is the average number of clock cycles per decoded instruction. Here, divide {} cycles by {} instructions.",
            cpu.get_executor().get_total_cycles(), stats.instructions).c_str());
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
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
