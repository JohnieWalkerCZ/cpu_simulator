#pragma once

#include "i18n.hpp"
#include "imgui_internal.h"

inline void PushPrimaryButton() {
    ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::GetStyleColorVec4(ImGuiCol_HeaderActive));
}

enum class WorkspacePage { Home, Simulator, Configurator };

// Returns the selected destination. The caller owns navigation because
// desktop launches and browser tabs have different lifetimes.
inline WorkspacePage DrawWorkspaceNavigation(WorkspacePage page) {
    WorkspacePage destination = page;
    if (ImGui::BeginMainMenuBar()) {
        ImGui::TextUnformatted("CPU Sandbox");
        ImGui::Separator();
        if (ImGui::MenuItem(T("Home"), nullptr, page == WorkspacePage::Home))
            destination = WorkspacePage::Home;
        if (ImGui::MenuItem(T("Simulator"), nullptr, page == WorkspacePage::Simulator))
            destination = WorkspacePage::Simulator;
        if (ImGui::MenuItem(T("Configurator"), nullptr, page == WorkspacePage::Configurator))
            destination = WorkspacePage::Configurator;
        ImGui::EndMainMenuBar();
    }
    return destination;
}

// Match Dear ImGui's default DockSpaceOverViewport ID to keep existing INI layouts.
inline ImGuiID WorkspaceDockId(const ImGuiViewport &viewport) {
    char host[32];
    ImFormatString(host, sizeof(host), "WindowOverViewport_%08X", viewport.ID);
    return ImHashStr("DockSpace", 0, ImHashStr(host));
}

inline bool BeginWorkspaceToolbar(const char *id, int rows = 1) {
    const ImGuiStyle &style = ImGui::GetStyle();
    return ImGui::BeginViewportSideBar(id, ImGui::GetMainViewport(), ImGuiDir_Up,
                                      ImGui::GetFrameHeight() + (rows - 1) * ImGui::GetFrameHeightWithSpacing() + 2.0f * style.WindowPadding.y,
                                      ImGuiWindowFlags_NoSavedSettings |
                                          ImGuiWindowFlags_NoScrollbar);
}

#ifndef __EMSCRIPTEN__
inline WorkspacePage DrawWorkspaceHome() {
    const ImGuiViewport *viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::Begin("##WorkspaceHome", nullptr, ImGuiWindowFlags_NoDecoration |
                                             ImGuiWindowFlags_NoDocking |
                                             ImGuiWindowFlags_NoMove |
                                             ImGuiWindowFlags_NoSavedSettings);
    ImGui::TextUnformatted("CPU Sandbox");
    I18n::DrawLanguageCombo();
    ImGui::TextWrapped("%s", T("Follow a command from the program to its result. Open the simulator and choose Tour for a guided lesson."));
    ImGui::TextWrapped("%s", T("An .asm file contains program commands. A .json file describes the processor that runs them."));
    ImGui::Spacing();
    PushPrimaryButton();
    const bool simulator = ImGui::Button(T("Run a program"));
    ImGui::PopStyleColor(2);
    ImGui::SameLine();
    const bool configurator = ImGui::Button(T("Design a processor"));
    ImGui::End();
    if (simulator)
        return WorkspacePage::Simulator;
    if (configurator)
        return WorkspacePage::Configurator;
    return WorkspacePage::Home;
}
#endif
