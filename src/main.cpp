#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl2.h"
#include "imgui_internal.h" // DockBuilder for the default layout
#include "ui/ui_assembler.hpp"
#include "ui/ui_common.hpp"
#include "ui/ui_cpu.hpp"
#include "ui/ui_memory.hpp"
#include "ui/ui_peripherals.hpp"
#include "ui/ui_stack_frame_explorer.hpp"
#include <SDL.h>
#include <cctype>
#include <filesystem>
#include <functional>
#include <iostream>
#include <mutex>
#include <thread>
#ifdef __EMSCRIPTEN__
#include <SDL_opengles2.h>
#include <emscripten.h>

// Browser build: configs are preloaded under /configs; ?config=16bit in
// the page URL picks one (letters, digits, '_' and '-' only).
static std::string WebConfigPath() {
    std::string name = emscripten_run_script_string(
        "new URLSearchParams(location.search).get('config') || '8bit'");
    for (char c : name)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-')
            return "/configs/8bit.json";
    return "/configs/" + name + ".json";
}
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
    ImGui::DockBuilderDockWindow("Control Tower", left);
    ImGui::DockBuilderDockWindow("Register File", left_bottom);
    ImGui::DockBuilderDockWindow("ALU Monitor", left_bottom);
    ImGui::DockBuilderDockWindow("System Schematic", center);
    ImGui::DockBuilderDockWindow("Live Assembler", center_bottom);
    ImGui::DockBuilderDockWindow("Program Execution", center_bottom);
    ImGui::DockBuilderDockWindow("Micro-op Pipeline", center_bottom);
    ImGui::DockBuilderDockWindow("Memory Explorer", right);
    ImGui::DockBuilderDockWindow("Instruction ROM (Flash)", right);
    ImGui::DockBuilderDockWindow("I/O Peripherals", right_bottom);
    ImGui::DockBuilderDockWindow("Stack Frame Explorer", right_bottom);
    ImGui::DockBuilderFinish(dockspace);
}

int main(int argc, char **argv) {
#ifdef __EMSCRIPTEN__
    const std::string config_path = argc >= 2 ? argv[1] : WebConfigPath();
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
    CPU cpu(cfg);
    PeripheralsState p_state;
    InitializePeripherals(cpu, p_state);

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0)
        return -1;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);
#ifdef __EMSCRIPTEN__
    // WebGL2 = OpenGL ES 3.0.
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    const char *glsl_version = "#version 300 es";
#else
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                        SDL_GL_CONTEXT_PROFILE_CORE);
    const char *glsl_version = "#version 130";
#endif
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_Window *window = SDL_CreateWindow(
        "Modular CPU Sandbox", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        1280, 800, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
    SDL_GLContext gl_context = SDL_GL_CreateContext(window);
    SDL_GL_SetSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    bool need_default_layout = !std::filesystem::exists(io.IniFilename);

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
        // Follow the browser window size (the page gives the canvas all of it).
        const int width = EM_ASM_INT({ return window.innerWidth; });
        const int height = EM_ASM_INT({ return window.innerHeight; });
        int current_w = 0, current_h = 0;
        SDL_GetWindowSize(window, &current_w, &current_h);
        if (width != current_w || height != current_h)
            SDL_SetWindowSize(window, width, height);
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
            UI_MicrocodePipeline(cpu);
            UI_Assembler(cpu, gui, p_state);
            UI_ProgramView(cpu, gui);
            UI_Peripherals(cpu, cfg, p_state);
            UI_SystemSchematic(cpu, gui); // Pass GUIState
        }

        ImGui::Render();
        glViewport(0, 0, (int)io.DisplaySize.x, (int)io.DisplaySize.y);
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
