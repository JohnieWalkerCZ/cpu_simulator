#define SDL_MAIN_HANDLED
#include "ui/ui_configurator.hpp"
#include <cassert>

namespace {
void edit_json(ConfiguratorState &st, const std::string &text) {
    st.SetJsonDraft(text, st.doc.dump(2));
}
}

int main() {
    ConfiguratorState st;
    st.LoadTemplate();
    const auto original = st.doc;
    assert(!st.HasUnsavedWork());

    // A draft is independent of the structured document and widget cache.
    edit_json(st, "{");
    st.ClearTextBufs();
    assert(st.HasJsonDraft());
    assert(st.HasUnsavedWork());
    assert(!st.dirty);
    assert(st.doc == original);
    assert(!ConfiguratorDetail::ApplyJsonDraft(st));
    assert(st.json_draft == "{");
    assert(st.doc == original);

    // Opening another file or creating a template requires confirmation.
    ConfiguratorDetail::RequestLoad(st, "does-not-exist.json");
    assert(st.open_confirm_pending);
    assert(st.pending_open_path == "does-not-exist.json");
    st.open_confirm_pending = false; // Cancel
    assert(st.json_draft == "{");
    ConfiguratorDetail::RequestNewTemplate(st);
    assert(st.open_confirm_pending);
    assert(st.pending_open_path.empty());
    st.open_confirm_pending = false; // Cancel
    assert(!st.SaveToFile(""));
    assert(st.HasUnsavedWork());
    assert(st.history.isSaved(original));

    edit_json(st, "[]");
    assert(!ConfiguratorDetail::ApplyJsonDraft(st));
    assert(st.json_draft == "[]");
    st.DiscardJsonDraft();
    assert(!st.HasUnsavedWork());

    // Applying a draft adds one document undo step. An unapplied draft cannot
    // be silently discarded or superseded by document-level undo/redo.
    auto edited = original;
    edited["name"] = "Edited architecture";
    edit_json(st, edited.dump(2));
    assert(ConfiguratorDetail::ApplyJsonDraft(st));
    assert(st.dirty && !st.HasJsonDraft());
    assert(st.doc == edited);
    assert(st.history.size() == 2);
    edit_json(st, "{");
    ConfiguratorDetail::DoUndo(st);
    assert(st.HasJsonDraft() && st.doc == edited);
    st.DiscardJsonDraft();
    ConfiguratorDetail::DoUndo(st);
    assert(!st.HasUnsavedWork() && st.doc == original);
    edit_json(st, "{");
    ConfiguratorDetail::DoRedo(st);
    assert(st.HasJsonDraft() && st.doc == original);
    st.DiscardJsonDraft();
    ConfiguratorDetail::DoRedo(st);
    assert(st.dirty && st.doc == edited);

    st.path = "/uploads/prototype.json";
    const int version = st.doc_version;
    const auto undo_count = st.history.size();
    for (bool destination_opened : {false, true}) {
        int calls = 0;
        const bool sent = ConfiguratorDetail::TransferConfiguratorDocument(
            st, [&](const std::string &json, const std::string &name) {
                ++calls;
                assert(nlohmann::json::parse(json) == edited);
                assert(name == "prototype.json");
                return destination_opened;
            });
        assert(sent == destination_opened && calls == 1);
        assert(st.path == "/uploads/prototype.json");
        assert(st.doc == edited && st.doc_version == version);
        assert(st.HasUnsavedWork() && st.history.isSaved(original));
        assert(st.history.size() == undo_count && !st.history.isSaved(edited));
    }

    // A draft is never quietly omitted from a launch.
    edit_json(st, "{");
    assert(!ConfiguratorDetail::TransferConfiguratorDocument(
        st, [](const auto &, const auto &) {
            assert(false && "Unapplied JSON must block transfer");
            return true;
        }));
    assert(st.HasJsonDraft() && st.doc == edited && st.dirty);
    st.LoadTemplate(); // confirmed replacement
    assert(!st.HasUnsavedWork() && st.doc == original);
}
