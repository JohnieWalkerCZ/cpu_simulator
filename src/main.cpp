#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl2.h"
#include "imgui_internal.h" // DockBuilder for the default layout
#include "ui/ui_assembler.hpp"
#include "ui/ui_common.hpp"
#include "ui/ui_cpu.hpp"
#include "ui/ui_memory.hpp"
#include "ui/ui_peripherals.hpp"
#include "ui/app_launcher.hpp"
#include "ui/i18n.hpp"
#include "ui/font_czech.hpp"
#include "ui/tour_steps.hpp"
#include "ui/ui_stack_frame_explorer.hpp"
#include "ui/web_platform.hpp"
#include <SDL.h>
#include <filesystem>
#include <functional>
#include <iostream>
#include <mutex>
#include <thread>
#ifdef __EMSCRIPTEN__
#include <SDL_opengles2.h>
#include <emscripten.h>
#else
#include <SDL_opengl.h>
#endif

// First-run layout (no imgui.ini yet, always the case in the browser):
// controls and registers left, schematic and assembler in the middle,
// memory and peripherals right. A saved imgui.ini takes precedence.
static void BuildDefaultLayout(ImGuiID dockspace, ImVec2 size) {
    ImGui::DockBuilderRemoveNode(dockspace);
    ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockspace, size);
    ImGuiID center = dockspace;
    ImGuiID left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.25f, nullptr, &center);
    ImGuiID right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.36f, nullptr, &center);
    ImGuiID left_bottom = ImGui::DockBuilderSplitNode(left, ImGuiDir_Down, 0.55f, nullptr, &left);
    ImGuiID center_bottom =
        ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.45f, nullptr, &center);
    ImGuiID right_bottom = ImGui::DockBuilderSplitNode(right, ImGuiDir_Down, 0.5f, nullptr, &right);
    ImGui::DockBuilderDockWindow(I18n::WinId("Control Tower"), left);
    ImGui::DockBuilderDockWindow(I18n::WinId("Register File"), left_bottom);
    ImGui::DockBuilderDockWindow(I18n::WinId("ALU Monitor"), left_bottom);
    ImGui::DockBuilderDockWindow(I18n::WinId("System Schematic"), center);
    ImGui::DockBuilderDockWindow(I18n::WinId("Live Assembler"), center_bottom);
    ImGui::DockBuilderDockWindow(I18n::WinId("Program Execution"), center_bottom);
    ImGui::DockBuilderDockWindow(I18n::WinId("Micro-op Pipeline"), center_bottom);
    ImGui::DockBuilderDockWindow(I18n::WinId("Memory Explorer"), right);
    ImGui::DockBuilderDockWindow(I18n::WinId("Instruction ROM (Flash)"), right);
    ImGui::DockBuilderDockWindow(I18n::WinId("I/O Peripherals"), right_bottom);
    ImGui::DockBuilderDockWindow(I18n::WinId("Stack Frame Explorer"), right_bottom);
    ImGui::DockBuilderFinish(dockspace);
}

static void BuildTeachingLayout(ImGuiID dockspace, ImVec2 size) {
    ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockspace, size);
    ImGuiID schematic = dockspace;
    ImGuiID assembler = ImGui::DockBuilderSplitNode(schematic, ImGuiDir_Right, 0.37f,
                                                    nullptr, &schematic);
    ImGuiID registers = ImGui::DockBuilderSplitNode(assembler, ImGuiDir_Down, 0.27f,
                                                    nullptr, &assembler);
    ImGuiID execution = ImGui::DockBuilderSplitNode(assembler, ImGuiDir_Down, 0.53f,
                                                    nullptr, &assembler);
    ImGui::DockBuilderDockWindow(I18n::WinId("TeachingSchematic"), schematic);
    ImGui::DockBuilderDockWindow(I18n::WinId("TeachingAssembler"), assembler);
    ImGui::DockBuilderDockWindow(I18n::WinId("TeachingProgramExecution"), execution);
    ImGui::DockBuilderDockWindow(I18n::WinId("TeachingRegisters"), registers);
    ImGui::DockBuilderFinish(dockspace);
}

int main(int argc, char **argv) {
    I18n::Init(); // before anything that creates translated messages
#ifdef __EMSCRIPTEN__
    // ?config=16bit or ?config=@shared (from the configurator page).
    const std::string config_path =
        argc >= 2 ? argv[1] : WebPlatform::StartupConfigPath("/configs/8bit.json");
#else
    const std::string config_path = argc >= 2 && argv[1][0] != '\0'
                                        ? argv[1] : AppLauncher::FindSimulatorPreset(argv[0]);
    if (config_path.empty()) {
        std::cout << "Usage: cpu_sim <config.json>\n";
        return 1;
    }
#endif
    Config cfg;
    try {
        cfg = Config::from_file(config_path);
    } catch (const std::exception &e) {
        WebPlatform::ReportStartupError("configuration", e.what());
        return 1;
    }
    if (!cfg.validate()) {
        WebPlatform::ReportStartupError("configuration", "The architecture layout is invalid.");
        return 1;
    }
    CPU cpu(cfg);
    PeripheralsState p_state;
    InitializePeripherals(cpu, p_state);

    SDL_Window *window = nullptr;
    SDL_GLContext gl_context = nullptr;
    const char *glsl_version = nullptr;
    if (!WebPlatform::CreateGraphicsWindow("Modular CPU Sandbox", 1280, 800, window,
                                            gl_context, glsl_version))
        return 1;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    Fonts::AddCzechFallback();
    ImGuiIO &io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    ImGui_ImplSDL2_InitForOpenGL(window, gl_context);
    ImGui_ImplOpenGL3_Init(glsl_version);
#ifdef __EMSCRIPTEN__
    WebPlatform::NameThisWindow("cpu_sim");
#else
    AppLauncher::RegisterInstance("cpu_sim");
#endif

    GUIState gui;
    gui.history.set_extra_state(&p_state);
    cpu.get_executor().set_watchpoint_callback(
        [&gui](word_t address, bool is_write) {
            const auto &watchpoints =
                is_write ? gui.write_watchpoints : gui.read_watchpoints;
            if (watchpoints.count(address)) {
                gui.is_running = false;
                gui.last_watchpoint_hit = address;
                gui.last_watchpoint_write = is_write;
            }
        });
    ApplyTheme(gui.active_theme);
    bool done = false;

    const char *argv0 = argc > 0 ? argv[0] : "";
    const auto find_preset = [&](const char *filename) -> std::string {
#ifdef __EMSCRIPTEN__
        return std::string("/configs/") + filename;
#else
        return AppLauncher::FindSimulatorPreset(argv0, filename);
#endif
    };
    bool teaching = true;
#ifdef __EMSCRIPTEN__
    teaching = !WebPlatform::AdvancedModeRequestedByUrl();
#endif
    std::string navigation_message;
#ifndef __EMSCRIPTEN__
    bool home = false;
#endif
    // A handoff can have the same filename as the preset, but lives in /shared.
    const auto preset_path = std::filesystem::path(config_path).lexically_normal();
    const std::string preset_filename = preset_path.filename().string();
    std::error_code preset_error;
    const bool is_preset = std::filesystem::equivalent(preset_path,
                                      find_preset(preset_filename.c_str()), preset_error);
    const std::string active_preset = is_preset ? preset_filename : "";
    bool open_editor = false;
#ifdef __EMSCRIPTEN__
    open_editor = WebPlatform::RunScript("new URLSearchParams(location.search).get('editor') || ''") == "1";
#endif
    if (!open_editor && !active_preset.empty()) {
        const std::string sample = active_preset == "8bit.json" && cfg.name == "8-Bit"
                                       ? kAdditionSample : TeachingExample(cfg);
        if (!sample.empty())
            AssembleAndLoad(cpu, gui, p_state, sample.c_str(), true);
    }

    Tour::Init(teaching ? "sim-simplified2" : "sim1",
               teaching ? Tour::SimplifiedSimulatorSteps() : Tour::SimulatorSteps(),
               nullptr, [&](Tour::Action action) {
        std::lock_guard<std::mutex> lock(gui.cpu_mutex);
        auto &tour = Tour::S();
        gui.is_running = false;
        auto error = [&](const std::string &message) {
            tour.action_error = true;
            tour.action_result = message;
        };
        if (action == Tour::Action::LoadSample) {
            const bool empty = !gui.asm_source[0];
            const std::string source = empty ? TeachingExample(cfg) : gui.asm_source;
            if (source.empty() || source.size() >= sizeof(gui.asm_source)) {
                error(T("Enter a command from the examples and prepare it."));
                return;
            }
            const bool addition = gui.sample_loaded;
            if (!AssembleAndLoad(cpu, gui, p_state, source.c_str(), empty))
                return error(gui.asm_status);
            gui.sample_loaded = addition;
            tour.action_result = T("Ready. Continue to the next step.");
            return;
        }
        if (!gui.ready()) return error(T("Prepare the code in the editor first."));
        if (action == Tour::Action::Rewind) {
            if (!gui.history.step_back(cpu)) return error(T("Already at the first step."));
            AfterTimeTravel(gui);
        } else {
            if (cpu.is_halted()) return error(T("Program finished. Restart to run it again."));
            if (!gui.cpu_error_message.empty()) return error(Learning::FaultHint(gui.cpu_error_message));
            if (cpu.get_executor().get_state() == ExecutionState::FETCH &&
                !gui.source_lines.contains(cpu.get_registers().get_pc()))
                return error(T("There is no source instruction here. Add a command or go back."));
            try {
                CaptureSnapshot(cpu, gui);
                cpu.step();
                gui.execution_focus = GUIState::ExecutionFocus::Instructions;
            } catch (const std::exception &e) {
                gui.cpu_error_message = e.what();
                return error(Learning::FaultHint(gui.cpu_error_message));
            }
        }
        auto *before = gui.history.previous();
        tour.action_result = before ? Learning::Explain(cpu, *before) : T("Back at the start.");
    }, teaching && !open_editor);

    // CPU execution runs on a background thread (RunCPUWorkerLoop) so that
    // high clock_speed settings can step as fast as requested without
    // blocking SDL/ImGui rendering. gui.cpu_mutex serializes access between
    // that thread and the UI-thread block below that reads/mutates the CPU.
    // The browser has no worker thread: RunStepsForFrame() steps the CPU once
    // per rendered frame instead.
#ifndef __EMSCRIPTEN__
    std::thread cpu_worker(RunCPUWorkerLoop, std::ref(cpu), std::ref(gui));
#endif

    bool reported_unsaved_session = false;
#ifndef __EMSCRIPTEN__
    bool quit_requested = false;
#endif
    std::function<void()> frame = [&]() {
#ifdef __EMSCRIPTEN__
        bool confirmed_preset_switch = false;
        WebPlatform::FollowBrowserWindowSize(window);
#else
        if (AppLauncher::ConsumeFocusRequest()) {
            home = false;
            SDL_RaiseWindow(window);
        }
#endif
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL2_ProcessEvent(&event);
            if (event.type == SDL_QUIT) {
#ifdef __EMSCRIPTEN__
                done = true;
#else
                std::lock_guard<std::mutex> lock(gui.cpu_mutex);
                if (gui.has_unsaved_session())
                    quit_requested = true;
                else
                    done = true;
#endif
            }
        }

        static Uint64 last_ticks = SDL_GetPerformanceCounter();
        Uint64 current_ticks = SDL_GetPerformanceCounter();
        float delta_time = static_cast<float>(current_ticks - last_ticks) /
                           SDL_GetPerformanceFrequency();
        last_ticks = current_ticks;

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

#ifdef __EMSCRIPTEN__
        const auto destination = DrawWorkspaceNavigation(WorkspacePage::Simulator);
        if (destination == WorkspacePage::Home)
            WebPlatform::NavigateTo("index");
        if (destination == WorkspacePage::Configurator)
            WebPlatform::NavigateTo("cpu_configurator");
        const bool show_workspace = true;
#else
        auto destination = DrawWorkspaceNavigation(home ? WorkspacePage::Home
                                                        : WorkspacePage::Simulator);
        if (destination == WorkspacePage::Home)
            destination = DrawWorkspaceHome();
        if (destination == WorkspacePage::Configurator)
            AppLauncher::NavigateToSiblingApp(argv0, "cpu_configurator", navigation_message);
        else
            home = destination == WorkspacePage::Home;
        const bool show_workspace = !home;
#endif
        {
            std::lock_guard<std::mutex> lock(gui.cpu_mutex);
#ifdef __EMSCRIPTEN__
            RunStepsForFrame(cpu, gui, delta_time);
#endif
            UpdateHighlights(cpu, gui.highlighter, delta_time);
            UpdateStackFrameTracking(cpu, gui);

            if (show_workspace) {
                const bool was_teaching = teaching;
                const char *preset = DrawSimulationToolbar(cpu, gui, p_state, teaching,
                                                          navigation_message, active_preset);
                if (teaching != was_teaching) {
                    Tour::S().id = teaching ? "sim-simplified2" : "sim1";
                    Tour::S().steps = teaching ? Tour::SimplifiedSimulatorSteps()
                                               : Tour::SimulatorSteps();
                }
                if (preset) {
                    try {
                        const std::string path = find_preset(preset);
                        if (!Config::from_file(path).validate())
                            throw std::runtime_error(T("Invalid configuration."));
#ifdef __EMSCRIPTEN__
                        // The in-app preset dialog already confirmed loss of this run.
                        confirmed_preset_switch = true;
                        WebPlatform::SetUnsavedChanges(false);
                        WebPlatform::LoadSimulatorPreset(preset, !teaching);
#else
                        if (AppLauncher::LaunchSiblingApp(argv0, "cpu_sim", path, navigation_message))
                            done = true;
#endif
                    } catch (const std::exception &e) {
                        navigation_message = Tf("Cannot load preset {}: {}", preset, e.what());
                    }
                }
            }

            const ImGuiViewport *viewport = ImGui::GetMainViewport();
            const ImGuiID advanced_dock = WorkspaceDockId(*viewport);
            // Use a new teaching layout so saved three-panel layouts gain the execution window.
            const ImGuiID teaching_dock = ImHashStr("TeachingDockSpaceV2");
            const bool show_teaching = teaching;
            const ImGuiID active_dock = show_teaching ? teaching_dock : advanced_dock;
            for (const ImGuiID dock : {advanced_dock, teaching_dock}) {
                if ((!show_workspace || dock != active_dock) && ImGui::DockBuilderGetNode(dock))
                    ImGui::DockSpace(dock, ImVec2(0, 0), ImGuiDockNodeFlags_KeepAliveOnly);
            }
            if (show_workspace) {
                if (!ImGui::DockBuilderGetNode(active_dock)) {
                    if (show_teaching)
                        BuildTeachingLayout(active_dock, viewport->WorkSize);
                    else
                        BuildDefaultLayout(active_dock, viewport->WorkSize);
                }
                ImGui::DockSpaceOverViewport(active_dock, viewport,
                    show_teaching ? ImGuiDockNodeFlags_NoDockingSplit |
                                        ImGuiDockNodeFlags_NoUndocking
                                  : ImGuiDockNodeFlags_None);

                if (!show_teaching) {
                    UI_ControlTower(cpu, gui, p_state, config_path, argv0);
                }
                UI_RegisterFile(cpu, gui, show_teaching);
                if (!show_teaching) {
                    UI_ALUMonitor(cpu, gui);
                    UI_MemoryView(cpu, gui);
                    UI_StackFrameExplorer(cpu, gui);
                    UI_FlashROMView(cpu, gui);
                }
                UI_Assembler(cpu, gui, p_state, show_teaching);
                UI_ProgramView(cpu, gui, show_teaching);
                if (!show_teaching) {
                    UI_MicrocodePipeline(cpu, gui.execution_focus == GUIState::ExecutionFocus::Microcode);
                } else if (!cfg.peripherals.empty()) {
                    if (const ImGuiWindow *registers =
                            ImGui::FindWindowByName(I18n::WinId("TeachingRegisters")))
                        ImGui::SetNextWindowDockID(registers->DockId, ImGuiCond_FirstUseEver);
                }
                UI_Peripherals(cpu, cfg, p_state, show_teaching);
                gui.execution_focus = GUIState::ExecutionFocus::None;
                UI_SystemSchematic(cpu, gui, show_teaching);
            }
            const bool protect_run = gui.has_unsaved_session();
#ifdef __EMSCRIPTEN__
            if (!confirmed_preset_switch && protect_run != reported_unsaved_session) {
                reported_unsaved_session = protect_run;
                WebPlatform::SetUnsavedChanges(protect_run);
            }
#else
            if (protect_run != reported_unsaved_session) {
                reported_unsaved_session = protect_run;
                AppLauncher::SetUnsavedChanges(protect_run);
            }
#endif
        }
#ifndef __EMSCRIPTEN__
        if (quit_requested && !ImGui::IsPopupOpen("###QuitModal"))
            ImGui::OpenPopup("###QuitModal");
        if (ImGui::BeginPopupModal(T("Quit without saving?###QuitModal"), nullptr,
                                   ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextUnformatted(T("You have unsaved changes. Quit without saving?"));
            if (ImGui::Button(T("Cancel")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                quit_requested = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button(T("Quit"))) {
                done = true;
                quit_requested = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
#endif
        Tour::Draw(); // after the windows, outside the CPU lock (the action takes it)

        ImGui::Render();
        glViewport(0, 0, (int)(io.DisplaySize.x * io.DisplayFramebufferScale.x),
                   (int)(io.DisplaySize.y * io.DisplayFramebufferScale.y));
        glClearColor(0.1f, 0.1f, 0.12f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        SDL_GL_SwapWindow(window);
    };

#ifdef __EMSCRIPTEN__
    // The browser drives the loop; this call does not return.
    emscripten_set_main_loop_arg(
        [](void *arg) { (*static_cast<std::function<void()> *>(arg))(); }, &frame, 0,
        true);
#else
    while (!done)
        frame();

    gui.stop_worker = true;
    cpu_worker.join();
#endif

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DeleteContext(gl_context);
    SDL_DestroyWindow(window);
    SDL_Quit();

    return 0;
}
