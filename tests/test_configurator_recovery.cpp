#define SDL_MAIN_HANDLED
#include "ui/ui_configurator.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>

int main() {
    ConfiguratorState state;
    state.LoadTemplate();
    state.RefreshValidation();
    assert(state.valid && !state.document_type_error);
    state.doc["name"] = "work in progress";
    state.MarkDirty();
    const auto kept = state.doc;
    const auto version = state.doc_version;

    const auto file = std::filesystem::current_path() / "configurator-recovery-test.json";
    {
        std::ofstream out(file);
        out << "[1,2,3]";
    }
    const bool opened = state.LoadFromFile(file.string());
    std::filesystem::remove(file);
    assert(!opened);
    assert(state.doc == kept && state.doc_version == version && state.dirty);

    state.doc["name"] = 42; // JSON syntax is valid but a required string is not.
    state.MarkDirty();
    state.RefreshValidation();
    assert(!state.valid && state.document_type_error);
    state.doc["name"] = "recovered";
    state.MarkDirty();
    state.RefreshValidation();
    assert(state.valid && !state.document_type_error);

    // Exercise actual ImGui frames, not just the cached validation verdict.
    // On a tab request from a previous document the safe target is JSON.
    ImGui::CreateContext();
    auto &io = ImGui::GetIO();
    io.DisplaySize = {1024, 768};
    io.IniFilename = nullptr;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    auto frames = [&] {
        for (int i = 0; i < 3; ++i) {
            ImGui::NewFrame();
            ImGui::SetNextWindowSize({900, 650}, ImGuiCond_Always);
            UI_Configurator(state);
            ImGui::EndFrame();
        }
    };
    const auto healthy = state.doc;
    auto wrong_flags = healthy;
    wrong_flags["alu"]["flags"] = {{"named", healthy.at("alu").at("flags").at(0)}};
    for (const auto &broken : {nlohmann::json{{"name", "example"}}, wrong_flags}) {
        { std::ofstream out(file); out << broken; }
        assert(state.LoadFromFile(file.string()));
        state.goto_tab = "ALU";
        frames();
        assert(state.doc == broken && !state.valid && state.document_type_error);
        assert(state.active_tab == "JSON" && state.problem_count > 0);
        state.goto_tab = "Problems";
        frames();
        assert(state.active_tab == "Problems" && state.doc == broken);
    }
    { std::ofstream out(file); out << healthy; }
    assert(state.LoadFromFile(file.string()));
    state.goto_tab = "ALU";
    frames();
    assert(state.active_tab == "ALU" && state.valid && !state.document_type_error);
    auto sparse = healthy;
    sparse["registers"].erase("general_purpose");
    { std::ofstream out(file); out << sparse; }
    assert(state.LoadFromFile(file.string()));
    state.goto_tab = "Registers";
    frames();
    assert(state.active_tab == "Registers" && !state.document_type_error);
    assert(state.doc == sparse);
    ImGui::DestroyContext();
    std::filesystem::remove(file);
}
