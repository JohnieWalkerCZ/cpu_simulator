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
}
