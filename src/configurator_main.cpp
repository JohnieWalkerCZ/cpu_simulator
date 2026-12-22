#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl2.h"
#include "imgui_internal.h" // DockBuilder for the first-run layout
#include "ui/app_launcher.hpp"
#include "ui/i18n.hpp"
#include "ui/font_czech.hpp"
#include "ui/tour_steps.hpp"
#include "ui/ui_common.hpp"
#include "ui/ui_configurator.hpp"
#include "ui/ui_navigation.hpp"
#include "ui/web_platform.hpp"
#include <SDL.h>
#include <cstdlib>
#include <functional>
#include <iostream>
#ifdef __EMSCRIPTEN__
#include <SDL_opengles2.h>
#include <emscripten.h>
#else
#include <SDL_opengl.h>
#endif

// Graphical CPU configurator: edit a CPU architecture in forms and export
// it as JSON, or launch the simulator with it directly.
//
// Usage: cpu_configurator [config.json]
// With no argument (or an unreadable file) it starts with a blank,
// valid template configuration.
int main(int argc, char **argv) {
    I18n::Init(); // before anything that creates translated messages
    ConfiguratorState state;
    state.argv0 = argc > 0 ? argv[0] : "";
    // Persistent settings (UI scale + recent files): one file under
    // the user's home directory, never in the repo. Loaded before
    // the document so LoadFromFile can record the opened file.
    {
        const char *home = std::getenv("HOME");
        const std::string base = home ? home : ".";
        state.settings_path =
            base + "/.config/cpu_configurator/settings.txt";
        state.settings = LoadSettings(state.settings_path);
        if (state.settings.ui_scale < 0.5)
            state.settings.ui_scale = 0.5;
        if (state.settings.ui_scale > 2.0)
            state.settings.ui_scale = 2.0;
    }
#ifdef __EMSCRIPTEN__
    WebPlatform::NameThisWindow("cpu_configurator");
#else
    AppLauncher::RegisterInstance("cpu_configurator");
#endif
    std::string start_file = argc >= 2 ? argv[1] : "";
#ifdef __EMSCRIPTEN__
    // ?config=8bit or ?config=@shared (from the simulator page).
    if (start_file.empty())
        start_file = WebPlatform::StartupConfigPath("");
#endif
    if (!start_file.empty()) {
        if (!state.LoadFromFile(start_file)) {
            const std::string message = state.action_msg;
            state.LoadTemplate();
            state.action_msg = message +
                               " Started with a blank template instead.";
        }
    } else {
        state.LoadTemplate();
    }
#ifdef __EMSCRIPTEN__
    // The browser has no file dialog: give Save a default name; Save then
    // offers the file as a download.
    if (state.path.empty())
        state.path = "cpu.json";
#endif

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0)
        return -1;
    const char *glsl_version = WebPlatform::SetGLAttributes();
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_Window *window = SDL_CreateWindow(
        "CPU Configurator", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        1600, 1000, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    SDL_GLContext gl_context = SDL_GL_CreateContext(window);
    SDL_GL_SetSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    Fonts::AddCzechFallback();
    ImGuiIO &io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.FontGlobalScale = static_cast<float>(state.settings.ui_scale);
    io.IniFilename = "imgui-configurator.ini";

    ImGui_ImplSDL2_InitForOpenGL(window, gl_context);
    ImGui_ImplOpenGL3_Init(glsl_version);

    ApplyTheme(state.theme);
    bool done = false;
#ifndef __EMSCRIPTEN__
    bool home = false;
    std::string navigation_message;
#endif
    bool guided_design = false;
#ifdef __EMSCRIPTEN__
    guided_design = WebPlatform::RunScript("new URLSearchParams(location.search).get('guide') || ''") == "1";
#endif
    Tour::Init("cfg1", Tour::ConfiguratorSteps(),
               [&state](const char *tab) { state.goto_tab = tab; }, nullptr, !guided_design);
    if (guided_design) state.guide_step = 0;

    std::function<void()> frame = [&]() {
#ifdef __EMSCRIPTEN__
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
                // With unsaved changes, ask first: the quit modal
                // runs in the UI; only quit once it is confirmed.
                // A second close while the modal is open is ignored.
                if (state.dirty && !state.quit_confirmed)
                    state.quit_requested = true;
                else
                    done = true;
            }
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

#ifdef __EMSCRIPTEN__
        const auto destination = DrawWorkspaceNavigation(WorkspacePage::Configurator);
        if (destination == WorkspacePage::Home)
            WebPlatform::NavigateTo("index");
        if (destination == WorkspacePage::Simulator)
            WebPlatform::NavigateTo("cpu_sim");
        const bool show_workspace = true;
#else
        auto destination = DrawWorkspaceNavigation(home ? WorkspacePage::Home
                                                        : WorkspacePage::Configurator);
        if (destination == WorkspacePage::Home)
            destination = DrawWorkspaceHome();
        if (destination == WorkspacePage::Simulator) {
            AppLauncher::NavigateToSiblingApp(state.argv0.c_str(), "cpu_sim", navigation_message);
            home = false;
        } else {
            home = destination == WorkspacePage::Home;
        }
        const bool show_workspace = !home || state.quit_requested;
#endif
        const ImGuiID dockspace = WorkspaceDockId(*ImGui::GetMainViewport());
        if (show_workspace) {
            if (BeginWorkspaceToolbar("##ConfiguratorToolbar")) {
                const bool launch = ImGui::Button(T("Run simulator with configuration"));
                Tour::Anchor("#launch");
                ImGui::SameLine();
                ImGui::BeginDisabled(Tour::S().active || state.guide_step >= 0);
                if (ImGui::Button(T("Build a processor step by step"))) {
                    state.guide_step = 0;
                    state.goto_tab = "System";
                }
                ImGui::EndDisabled();
                if (launch)
                    ConfiguratorDetail::LaunchConfiguredSimulator(state);
#ifndef __EMSCRIPTEN__
                if (!navigation_message.empty()) {
                    ImGui::SameLine();
                    ImGui::TextUnformatted(navigation_message.c_str());
                }
#endif
            }
            ImGui::End();
            if (!ImGui::DockBuilderGetNode(dockspace)) {
                ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
                ImGui::DockBuilderDockWindow(I18n::WinId("CPU Configurator"), dockspace);
                ImGui::DockBuilderFinish(dockspace);
            }
            ImGui::DockSpaceOverViewport(dockspace);
            UI_Configurator(state);
        } else if (ImGui::DockBuilderGetNode(dockspace)) {
            ImGui::DockSpace(dockspace, ImVec2(0, 0), ImGuiDockNodeFlags_KeepAliveOnly);
        }
        static bool reported_dirty = false;
        if (state.dirty != reported_dirty) {
            reported_dirty = state.dirty;
#ifdef __EMSCRIPTEN__
            WebPlatform::SetUnsavedChanges(reported_dirty);
#else
            AppLauncher::SetUnsavedChanges(reported_dirty);
#endif
        }
        Tour::Draw();
        if (state.quit_confirmed)
            done = true;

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
#endif

    // Persist settings on a clean shutdown (scale + recent files;
    // loads and saves already persist them on the way).
    if (!state.settings_path.empty())
        SaveSettings(state.settings_path, state.settings);

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DeleteContext(gl_context);
    SDL_DestroyWindow(window);
    SDL_Quit();

    return 0;
}
