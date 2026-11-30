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
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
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

int main(int argc, char **argv) {
    I18n::Init(); // before anything that creates translated messages
#ifdef __EMSCRIPTEN__
    // ?config=16bit or ?config=@shared (from the configurator page).
    const std::string config_path =
        argc >= 2 ? argv[1] : WebPlatform::StartupConfigPath("/configs/8bit.json");
#else
    if (argc < 2) {
        std::cout << "Usage: cpu_sim <config.json>\n";
        return 1;
    }
    const std::string config_path = argv[1];
#endif
    Config cfg;
    try {
        cfg = Config::from_file(config_path);
    } catch (const std::exception &e) {
        std::cerr << "Hardware Configuration Error: " << e.what() << "\n";
        return 1;
    }
    if (!cfg.validate()) {
        std::cerr << "Hardware Configuration Error: The specified architecture "
                     "layout is invalid.\n";
        return 1;
    }
#ifdef __EMSCRIPTEN__
    WebPlatform::NameThisWindow("cpu_sim");
#else
    AppLauncher::RegisterInstance("cpu_sim");
#endif
    CPU cpu(cfg);
    PeripheralsState p_state;
    InitializePeripherals(cpu, p_state);

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0)
        return -1;
    const char *glsl_version = WebPlatform::SetGLAttributes();
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_Window *window = SDL_CreateWindow(
        "Modular CPU Sandbox", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        1280, 800, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    SDL_GLContext gl_context = SDL_GL_CreateContext(window);
    SDL_GL_SetSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    Fonts::AddCzechFallback();
    ImGuiIO &io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    // An imgui.ini written before the windows got language-independent IDs
    // ("Title###Name") would leave every window floating: rebuild the layout.
    bool need_default_layout = !std::filesystem::exists(io.IniFilename);
    if (!need_default_layout) {
        std::ifstream ini(io.IniFilename);
        std::stringstream text;
        text << ini.rdbuf();
        need_default_layout = text.str().find("###") == std::string::npos;
    }

    ImGui_ImplSDL2_InitForOpenGL(window, gl_context);
    ImGui_ImplOpenGL3_Init(glsl_version);

    GUIState gui;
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

    // Guided tour. "Load a sample program" tries the register naming of the
    // bundled configs (R0/R1, then A/B); on a custom ISA it reports the error.
    Tour::Init("sim1", Tour::SimulatorSteps(), nullptr, [&](Tour::Action) {
        static const char *samples[] = {"LDI R0, 5\nLDI R1, 3\nADD R0, R1\nHLT\n",
                                        "LDI A, 5\nLDI B, 3\nADD A, B\nHLT\n"};
        std::lock_guard<std::mutex> lock(gui.cpu_mutex);
        for (const char *source : samples) {
            try {
                Assembler assembler(cpu.get_config());
                auto machine_code = assembler.assemble(source, 0);
                std::snprintf(gui.asm_source, sizeof(gui.asm_source), "%s", source);
                cpu.load_program(machine_code, 0);
                cpu.reset();
                gui.history.clear();
                gui.stack_frames = StackFrameState();
                ResetPeripheralsState(cpu.get_config(), p_state);
                gui.asm_status = Tf("Success! Compiled {} memory units.", machine_code.size());
                gui.asm_error = false;
                Tour::S().action_result.clear();
                return;
            } catch (const std::exception &e) {
                gui.asm_status = std::string("Sample program does not fit this CPU: ") + e.what();
                gui.asm_error = true;
            }
        }
        Tour::S().action_result = Tour::Tr(
            "Ukázka se na tento procesor nehodí (jeho instrukční sada ji neumí přeložit). "
            "Napište vlastní program podle tabulky instrukcí vpravo.",
            "The sample does not fit this CPU (its instruction set cannot assemble it). "
            "Write your own program using the instruction table on the right.");
    });

    // CPU execution runs on a background thread (RunCPUWorkerLoop) so that
    // high clock_speed settings can step as fast as requested without
    // blocking SDL/ImGui rendering. gui.cpu_mutex serializes access between
    // that thread and the UI-thread block below that reads/mutates the CPU.
    // The browser has no worker thread: RunStepsForFrame() steps the CPU once
    // per rendered frame instead.
#ifndef __EMSCRIPTEN__
    std::thread cpu_worker(RunCPUWorkerLoop, std::ref(cpu), std::ref(gui));
#endif

    const char *argv0 = argc > 0 ? argv[0] : "";
    std::function<void()> frame = [&]() {
#ifdef __EMSCRIPTEN__
        WebPlatform::FollowBrowserWindowSize(window);
#endif
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL2_ProcessEvent(&event);
            if (event.type == SDL_QUIT)
                done = true;
        }

        static Uint64 last_ticks = SDL_GetPerformanceCounter();
        Uint64 current_ticks = SDL_GetPerformanceCounter();
        float delta_time = static_cast<float>(current_ticks - last_ticks) /
                           SDL_GetPerformanceFrequency();
        last_ticks = current_ticks;

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        const ImGuiID dockspace = ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport());
        if (need_default_layout) {
            BuildDefaultLayout(dockspace, ImGui::GetMainViewport()->Size);
            need_default_layout = false;
        }

        {
            std::lock_guard<std::mutex> lock(gui.cpu_mutex);
#ifdef __EMSCRIPTEN__
            RunStepsForFrame(cpu, gui, delta_time);
#endif

            UpdateHighlights(cpu, gui.highlighter, delta_time);
            UpdateStackFrameTracking(cpu, gui);

            UI_ControlTower(cpu, gui, p_state, config_path, argv0);
            UI_RegisterFile(cpu, gui); // Pass GUIState
            UI_ALUMonitor(cpu);
            UI_MemoryView(cpu, gui);
            UI_StackFrameExplorer(cpu, gui);
            UI_FlashROMView(cpu, gui);
            // Tab order of the bottom-centre dock follows submission order on
            // the first run: Live Assembler, Program Execution, Micro-op Pipeline.
            UI_Assembler(cpu, gui, p_state);
            UI_ProgramView(cpu, gui);
            UI_MicrocodePipeline(cpu);
            UI_Peripherals(cpu, cfg, p_state);
            UI_SystemSchematic(cpu, gui); // Pass GUIState
        }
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
