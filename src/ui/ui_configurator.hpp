#pragma once
// Graphical CPU configurator: edits a CPU architecture as an in-memory
// nlohmann::json document (not the flattened Config structs), so a loaded
// file round-trips faithfully -- nested sub-registers, hex strings such as
// "0x2000" and raw peripheral JSON are preserved as written. The document
// is validated live with Config::from_json() + Config::validate(); Export
// and Launch are blocked while it is invalid. On top of the loader's
// pass/fail verdict, ConfigDiagnostics::Diagnose() lists every problem
// with a concrete fix: per instruction under its editor, and all of them
// grouped by area in the Problems tab.
//
// Layout: top bar (file path, presets, Save / Save As / Export / Launch,
// validation status) plus tabs for System, Registers, Memory, ALU,
// Instructions, Problems, Peripherals and a raw JSON view.

#include "ui_tour.hpp"
#include "value_guide.hpp"
#include "config_guide.hpp"
#include "learning.hpp"
#include "core/assembly/assembler.hpp"
#include "app_launcher.hpp"
#include "app_settings.hpp"
#include "config_diagnostics.hpp"
#include "core/assignment_lock.hpp"
#include "core/config.hpp"
#include "duplicate.hpp"
#include "example_items.hpp"
#include "hook_editor.hpp"
#include "instruction_preview.hpp"
#include "microop_editor.hpp"
#include "register_layout.hpp"
#include "peripheral_register_map.hpp"
#include "ui_common.hpp"
#include "undo_history.hpp"
#include "web_platform.hpp"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <functional>
#include <nlohmann/json.hpp>
#include <optional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ConfiguratorDetail {

inline std::string Trim(const std::string &s) {
    size_t begin = 0;
    while (begin < s.size() &&
           std::isspace(static_cast<unsigned char>(s[begin])))
        ++begin;
    size_t end = s.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(s[end - 1])))
        --end;
    return s.substr(begin, end - begin);
}

inline std::vector<std::string> SplitLines(const std::string &text) {
    std::vector<std::string> lines;
    std::string current;
    for (char c : text) {
        if (c == '\n') {
            lines.push_back(current);
            current.clear();
        } else if (c != '\r') {
            current += c;
        }
    }
    lines.push_back(current);
    while (!lines.empty() && Trim(lines.back()).empty())
        lines.pop_back();
    return lines;
}

inline std::string JoinLines(const std::vector<std::string> &lines) {
    std::string out;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (i > 0)
            out += '\n';
        out += lines[i];
    }
    return out;
}

// Display form of a JSON scalar: strings are shown raw (so "0x2000" stays
// "0x2000"), numbers/booleans are dumped.
inline std::string JsonScalarToString(const nlohmann::json &v) {
    if (v.is_string())
        return v.get<std::string>();
    return v.dump();
}

// Smallest non-negative integer not used as `key` in any object of `arr`,
// capped at `max_value`. Returns -1 when every value in [0, max_value] is
// taken. Used so a newly added ALU operation or instruction gets the first
// free code/opcode instead of colliding with an existing one (code 0 is
// only free when nothing uses it yet).
inline int FirstFreeCode(const nlohmann::json &arr, const char *key,
                         int max_value) {
    if (!arr.is_array())
        return 0;
    std::vector<bool> used(static_cast<size_t>(max_value) + 1, false);
    for (const auto &item : arr) {
        if (item.is_object() && item.contains(key) &&
            item[key].is_number_integer()) {
            const int v = item[key].get<int>();
            if (v >= 0 && v <= max_value)
                used[static_cast<size_t>(v)] = true;
        }
    }
    for (int v = 0; v <= max_value; ++v)
        if (!used[static_cast<size_t>(v)])
            return v;
    return -1;
}

// Keep an instruction's encoding in sync with its opcode: the first
// encoding element is the opcode literal (it occupies opcode_width bits
// in the decoder layout), so it must equal `opcode`. A missing or empty
// encoding becomes [opcode]; otherwise its first element is replaced.
inline void SyncEncodingWithOpcode(nlohmann::json &inst, int opcode) {
    if (!inst.contains("encoding") || !inst["encoding"].is_array() ||
        inst["encoding"].empty())
        inst["encoding"] = nlohmann::json::array({opcode});
    else
        inst["encoding"][0] = opcode;
}

// Commit an edited word-sized value (register initial, segment start/end,
// peripheral address). Hex/binary strings stay strings, plain integers
// become JSON numbers, anything else is kept as a string (the config
// parser accepts decimal strings too).
inline void CommitWordText(nlohmann::json &slot, const std::string &text) {
    const std::string t = Trim(text);
    if (t.empty())
        return;
    if (t.size() > 2 && (t.compare(0, 2, "0x") == 0 ||
                         t.compare(0, 2, "0X") == 0 ||
                         t.compare(0, 2, "0b") == 0 ||
                         t.compare(0, 2, "0B") == 0)) {
        slot = t;
        return;
    }
    try {
        size_t used = 0;
        const long long v = std::stoll(t, &used);
        if (used == t.size() && v >= 0) {
            slot = v;
            return;
        }
    } catch (...) {
    }
    slot = t;
}

inline int TextResizeCallback(ImGuiInputTextCallbackData *data) {
    if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        auto *str = static_cast<std::string *>(data->UserData);
        str->resize(static_cast<size_t>(data->BufTextLen));
        data->Buf = str->data();
    }
    return 0;
}

// Parse "key = value" (or "key: value") lines into pairs. Returns false
// with `error` set when a non-empty line has no separator.
inline bool ParseKeyValueLines(
    const std::string &text,
    std::vector<std::pair<std::string, std::string>> &out,
    std::string &error) {
    out.clear();
    for (const std::string &raw : SplitLines(text)) {
        const std::string line = Trim(raw);
        if (line.empty() || line.rfind("//", 0) == 0)
            continue;
        const size_t sep = line.find_first_of("=:");
        if (sep == std::string::npos) {
            error = Tf("Line has no '=' or ':': {}", line);
            return false;
        }
        const std::string key = Trim(line.substr(0, sep));
        const std::string value = Trim(line.substr(sep + 1));
        if (key.empty()) {
            error = Tf("Empty key in line: {}", line);
            return false;
        }
        out.emplace_back(key, value);
    }
    return true;
}

inline std::string KeyValueMapToText(const nlohmann::json &obj) {
    std::string out;
    if (!obj.is_object())
        return out;
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        if (!out.empty())
            out += '\n';
        out += it.key();
        out += " = ";
        out += JsonScalarToString(it.value());
    }
    return out;
}

// A valid starting point when the configurator is opened without a file:
// the smallest architecture that passes Config::validate().
inline nlohmann::json DefaultTemplate() {
    return nlohmann::json::parse(R"({
        "name": "NewCPU",
        "data_bus": { "width": 8 },
        "address_bus": { "width": 16 },
        "memory": {
            "size": 65536,
            "architecture": "von_neumann",
            "endianness": "little",
            "segments": [
                { "name": "RAM", "start": "0x0000", "end": "0xFFFF",
                  "R": true, "W": true, "X": true }
            ]
        },
        "registers": {
            "general_purpose": [
                { "name": "R0", "width": 8, "initial": 0 }
            ],
            "special": [
                { "name": "PC", "width": 16, "initial": 0,
                  "role": "program_counter" },
                { "name": "FLAGS", "width": 8, "initial": 0,
                  "role": "status_flags" }
            ]
        },
        "alu": {
            "flags": [
                { "name": "Z", "bit": 0, "type": "zero" }
            ],
            "operations": [
                { "name": "ADD", "code": 1, "expression": "a + b",
                  "flag_rules": { "Z": "result_zero" }, "latency": 1 }
            ]
        },
        "instruction_set": {
            "instructions": [
                { "name": "HLT", "opcode": 15, "encoding": [15],
                  "microcode": [ { "action": "halt" } ] }
            ]
        },
        "peripherals": []
    })");
}

inline std::string ResolvePresetPath(const std::string &file) {
    for (const char *base : {"configs/", "../configs/", "../../configs/"}) {
        const std::string candidate = std::string(base) + file;
        std::ifstream f(candidate);
        if (f.good())
            return candidate;
    }
    return "configs/" + file;
}

} // namespace ConfiguratorDetail

struct ConfiguratorState {
    nlohmann::json doc = ConfiguratorDetail::DefaultTemplate();
    // Assignment mode: the file as opened, when it has an assignment_lock.
    // Changes outside its editable parts are listed as problems.
    nlohmann::json lock_baseline;
    std::string path;
    std::string argv0;
    bool dirty = false;
    bool valid = false;
    bool document_type_error = false;
    std::string validation_msg = "Not validated yet.";
    int problem_count = 0; // issues found by ConfigDiagnostics::Diagnose
    std::vector<ConfigDiagnostics::Issue> problems; // same list, cached
    std::string action_msg;
    std::string launch_message;
    UITheme theme = UITheme::MODERN_DARK;

    int doc_version = 0;
    int last_validated_version = -1;
    int preview_version = -1;
    int preview_index = -1;
    std::string preview_source, preview_bytes;

    // Undo/redo history (Group 1): snapshots of the whole document.
    // The top snapshot always equals the current document.
    UndoHistory history;

    // Pending delete confirmation (Group 1): one shared modal for
    // every Remove button. The pending delete is resolved when the
    // user confirms, so list indices cannot go stale in between.
    enum class DeleteKind {
        None,
        Instruction,
        MicroOp,
        Register,
        SubRegister,
        Segment,
        Flag,
        AluOp,
        Peripheral,
        PeriphReg,
        HookNode,
        HookArg,
        HookElseBranch
    };
    DeleteKind pending_delete_kind = DeleteKind::None;
    int pending_delete_index = -1; // list index for the pending delete
    int pending_delete_group = -1; // register group (Register deletes)
    std::string pending_delete_path; // register path (SubRegister deletes)
    std::string pending_delete_hook_id; // hook id (hook deletes)
    HookEditor::NodePath pending_delete_node_path; // node path (hook deletes)
    std::string pending_delete_name; // shown in the modal

    // Pending unsaved-changes confirmations (Group 1).
    bool open_confirm_pending = false;
    std::string pending_open_path; // empty = New template
    bool quit_requested = false;   // SDL_QUIT seen with unsaved work
    bool quit_confirmed = false;   // set by the quit modal; main loop reads
    bool discard_json_confirm_pending = false;

    // Pending navigation from a clicked problem (Group 2): the tab to
    // switch to, consumed by UI_Configurator on the next frame.
    std::string goto_tab;

    // List filters (Group 2): name substring, case-insensitive.
    std::string filter_instructions;
    std::string filter_registers;
    std::string filter_alu;
    std::string filter_peripherals;

    // Active tab (Group 3, for Ctrl+D) and persistent UI settings
    // (Group 3/5): recent files and the UI scale.
    std::string active_tab = "System";
    int guide_step = -1;
    AppSettings settings;
    std::string settings_path;

    // User-adjustable widths for editor columns, keyed by their ImGui ID.
    std::unordered_map<std::string, float> column_widths;

    // Text buffers keyed by a stable id (e.g. "reg:gp/0/name"). A buffer is
    // re-synced from the document whenever its source value changed and the
    // widget is not being edited; buffers flagged in no_resync keep
    // user-typed text that failed to parse, so it is not lost.
    std::unordered_map<std::string, std::string> text_bufs;
    std::unordered_set<std::string> text_no_resync;
    std::string active_text_key;
    static constexpr const char *kJsonBufferKey = "__json__";
    // Unlike the widget cache, this draft survives switching tabs and
    // rebuilding editors. It becomes part of doc only on Apply.
    std::optional<std::string> json_draft;

    // List selections.
    int sel_group = 0; // 0 = general_purpose, 1 = special
    int sel_register = 0;
    int sel_segment = 0;
    int sel_flag = 0;
    int sel_alu_op = 0;
    int sel_instruction = 0;
    int sel_microop = 0;
    int sel_peripheral = 0;
    int sel_periph_reg = 0;

    // Hook ids shown in text mode; the rest use the graphical blocks
    // view (default). A hook id is the peripheral/register path of the
    // hook ("per/0/tick", "per/1/preg/0/on_write"). Indices shift when
    // a peripheral or register is removed, which only ever flips a view
    // back to blocks.
    std::unordered_set<std::string> hook_text_view;

    // A drag-and-drop of a hook node recorded during rendering, applied
    // at the end of the hook editor that owns the drop target. Applying
    // it immediately would mutate the hook array while its lists are
    // being drawn and invalidate the references the drawing code holds.
    // `hook_drop_from` is the payload of the drag: "move\n<hook id>\n
    // <node path>" for a moved block, "new\n<node type>" for a palette
    // drag; `hook_drop_to_list` is the target list's path ("" is the
    // top-level list of the hook).
    bool hook_drop_pending = false;
    std::string hook_drop_hook_id;
    std::string hook_drop_from;
    std::string hook_drop_to_list;
    int hook_drop_to_index = 0;

    void MarkDirty() {
        dirty = true;
        ++doc_version;
    }

    bool HasJsonDraft() const { return json_draft.has_value(); }
    bool HasUnsavedWork() const { return dirty || HasJsonDraft(); }

    void SetJsonDraft(const std::string &text, const std::string &document_text) {
        if (text == document_text)
            json_draft.reset();
        else
            json_draft = text;
    }

    void DiscardJsonDraft() {
        json_draft.reset();
        text_bufs.erase(kJsonBufferKey);
        text_no_resync.erase(kJsonBufferKey);
        if (active_text_key == kJsonBufferKey)
            active_text_key.clear();
    }

    bool RequireAppliedJsonDraft() {
        if (!HasJsonDraft())
            return true;
        goto_tab = "JSON";
        action_msg = I18n::English()
            ? "Apply or discard the JSON draft first."
            : "Nejprve použijte nebo zahoďte rozepsaný JSON.";
        return false;
    }

    void ClearTextBufs() {
        text_bufs.clear();
        text_no_resync.clear();
        active_text_key.clear();
    }

    void LoadTemplate() {
        doc = ConfiguratorDetail::DefaultTemplate();
        DiscardJsonDraft();
        lock_baseline = nullptr;
        path.clear();
        dirty = false;
        ++doc_version;
        ClearTextBufs();
        history.clear();
        history.push(doc);
        history.markSaved();
        action_msg = T("Started with a blank template.");
    }

    bool LoadFromFile(const std::string &file_path) {
        std::ifstream f(file_path);
        if (!f.is_open()) {
            action_msg = Tf("Cannot open file: {}", file_path);
            return false;
        }
        nlohmann::json parsed;
        try {
            f >> parsed;
            if (!parsed.is_object())
                throw std::invalid_argument(T("The configuration document is not a JSON object."));
        } catch (const std::exception &e) {
            action_msg = Tf("Cannot parse JSON in {}: {}", file_path, e.what());
            return false;
        }
        doc = parsed;
        DiscardJsonDraft();
        lock_baseline = AssignmentLock::spec(parsed) ? parsed : nlohmann::json();
        path = file_path;
        dirty = false;
        ++doc_version;
        ClearTextBufs();
        history.clear();
        history.push(doc);
        history.markSaved();
        if (!settings_path.empty()) {
            AddRecent(settings, file_path);
            SaveSettings(settings_path, settings);
        }
        action_msg = Tf("Loaded {}.", file_path);
        return true;
    }

    bool SaveToFile(const std::string &file_path) {
        if (!RequireAppliedJsonDraft())
            return false;
        std::ofstream f(file_path);
        if (!f.is_open()) {
            action_msg = Tf("Cannot write file: {}", file_path);
            return false;
        }
        f << doc.dump(2) << '\n';
        if (!f.good()) {
            action_msg = Tf("Failed while writing: {}", file_path);
            return false;
        }
        path = file_path;
        dirty = false;
        history.push(doc);
        history.markSaved();
        if (!settings_path.empty()) {
            AddRecent(settings, file_path);
            SaveSettings(settings_path, settings);
        }
        action_msg = Tf("Saved {}.", file_path);
        return true;
    }

    // One problem per changed locked path, pointing at its tab.
    void AddLockedChangeIssues(std::vector<ConfigDiagnostics::Issue> &issues) const {
        std::string editable;
        for (const auto &p : AssignmentLock::editable_paths(lock_baseline))
            editable += (editable.empty() ? "" : ", ") + p;
        for (const auto &changed : AssignmentLock::locked_changes(lock_baseline, doc)) {
            ConfigDiagnostics::Issue issue;
            issue.where = T("Assignment / locked part");
            issue.problem = Tf("Changed {}, which the assignment locks.", changed);
            issue.fix = Tf("Undo this change (Ctrl+Z). Only these parts may change: {}.",
                           editable.empty() ? std::string(T("none")) : editable);
            auto index_after = [&](const std::string &prefix) {
                if (changed.rfind(prefix, 0) != 0)
                    return -2;
                try {
                    return std::stoi(changed.substr(prefix.size()));
                } catch (...) {
                    return -1;
                }
            };
            if (int i = index_after("/instruction_set/instructions/"); i != -2)
                issue.nav_tab = "Instructions", issue.nav_index = i;
            else if (int i = index_after("/alu/operations/"); i != -2)
                issue.nav_tab = "ALU", issue.nav_index = i;
            else if (int i = index_after("/peripherals/"); i != -2)
                issue.nav_tab = "Peripherals", issue.nav_index = i;
            else if (changed.rfind("/registers", 0) == 0)
                issue.nav_tab = "Registers";
            else if (changed.rfind("/memory", 0) == 0)
                issue.nav_tab = "Memory";
            else
                issue.nav_tab = "System";
            issues.push_back(issue);
        }
    }

    // Live validation: the loader (Config::from_json + validate())
    // stays authoritative for the pass/fail verdict that gates Export
    // and Launch, while ConfigDiagnostics::Diagnose() supplies the
    // detailed problem list shown in the Problems tab and under each
    // instruction. Reject unparseable structures before array-indexed forms
    // see them. Keep the original JSON and publish the failure in Problems.
    void RefreshValidation() {
        document_type_error = false;
        problems.clear();
        try {
            Config cfg = Config::from_json(doc);
            valid = cfg.validate();
            problems = ConfigDiagnostics::Diagnose(doc);
            if (!lock_baseline.is_null())
                AddLockedChangeIssues(problems);
        } catch (const std::exception &e) {
            document_type_error = true;
            valid = false;
            validation_msg = Tf("Cannot parse/validate: {}", e.what());
            problems.push_back({"JSON", validation_msg,
                I18n::English() ? "Correct this field in the JSON tab."
                                : "Oprav toto pole v záložce JSON.", "JSON", -1, ""});
            problem_count = static_cast<int>(problems.size());
            last_validated_version = doc_version;
            return;
        }
        const auto &issues = problems;
        problem_count = static_cast<int>(issues.size());
        if (issues.empty()) {
            validation_msg =
                valid ? T("Valid configuration.")
                      : T("Invalid CPU configuration (see the Problems "
                          "tab).");
        } else {
            validation_msg =
                issues.size() == 1
                    ? Tf("{} problem: {}", issues.size(),
                         issues.front().problem)
                    : Tf("{} problems: {}", issues.size(),
                         issues.front().problem);
        }
        last_validated_version = doc_version;
    }
};

namespace ConfiguratorDetail {

// Start the left side of a horizontally resizable editor pair. Call
// EndResizableColumnPair before opening the right side. Keeping the splitter
// in the normal layout makes the affordance work in both the desktop and
// embedded ImGui views.
inline void BeginResizableColumn(ConfiguratorState &st, const char *id,
                                 float default_width, float height = 0.0f) {
    float &width = st.column_widths[id];
    if (width <= 0.0f)
        width = default_width;
    const float available = ImGui::GetContentRegionAvail().x;
    width = std::clamp(width, 80.0f, std::max(80.0f, available - 120.0f));
    ImGui::BeginChild(id, ImVec2(width, height), true);
}

inline void EndResizableColumnPair(ConfiguratorState &st, const char *id,
                                   const char *right_id,
                                   float right_height = 0.0f) {
    ImGui::EndChild();
    ImGui::SameLine(0.0f, 0.0f);
    ImGui::PushID(id);
    const float avail_h = ImGui::GetContentRegionAvail().y;
    const float splitter_h = right_height > 0.0f ? right_height : avail_h;
    ImGui::InvisibleButton("##column_splitter", ImVec2(8.0f, splitter_h));
    const bool hovered = ImGui::IsItemHovered();
    if (hovered || ImGui::IsItemActive())
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    const ImVec2 split_min = ImGui::GetItemRectMin();
    const ImVec2 split_max = ImGui::GetItemRectMax();
    ImGui::GetWindowDrawList()->AddRectFilled(
        ImVec2(split_min.x + 3.0f, split_min.y),
        ImVec2(split_min.x + 5.0f, split_max.y),
        ImGui::GetColorU32((hovered || ImGui::IsItemActive())
                               ? ImGuiCol_SeparatorActive
                               : ImGuiCol_Separator));
    if (hovered)
        ImGui::SetTooltip("%s", I18n::English() ? "Drag to resize" : "Tažením změníte šířku");
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left))
        st.column_widths[id] += ImGui::GetIO().MouseDelta.x;
    ImGui::PopID();
    ImGui::SameLine(0.0f, 0.0f);
    ImGui::BeginChild(right_id, ImVec2(0.0f, right_height), true);
}

inline std::string &TextBuffer(ConfiguratorState &st, const std::string &key,
                               const std::string &current) {
    auto &buf = st.text_bufs[key];
    if (buf.capacity() < 256)
        buf.reserve(256);
    if (buf != current && st.active_text_key != key &&
        st.text_no_resync.count(key) == 0)
        buf = current;
    return buf;
}

// Forward declarations: the Group 1-5 UI helpers are defined
// before DrawTopBar, but the tab renderers below use them; the
// field editors call PushUndoSnapshot when an edit commits.
inline void PushUndoSnapshot(ConfiguratorState &st);
inline void AskDelete(ConfiguratorState &st,
                      ConfiguratorState::DeleteKind kind,
                      const std::string &name, int index = -1,
                      int group = -1, const std::string &path = "",
                      const std::string &hook_id = "",
                      const HookEditor::NodePath &node_path = {});
inline bool DuplicateSelectedItem(ConfiguratorState &st);
inline bool NameMatchesFilter(const std::string &name,
                              const std::string &filter);
inline void NavigateToIssue(ConfiguratorState &st,
                            const ConfigDiagnostics::Issue &issue);
inline void HelpMarker(const char *text);

inline void InsertExampleHook(ConfiguratorState &st, nlohmann::json &obj,
                              const char *key);
inline void OfferDownload(ConfiguratorState &st);

inline bool InputTextBuf(ConfiguratorState &st, const char *label,
                         const std::string &key, std::string &value,
                         ImGuiInputTextFlags flags = 0) {
    std::string &buf = TextBuffer(st, key, value);
    const bool changed = ImGui::InputText(
        label, buf.data(), buf.capacity() + 1,
        flags | ImGuiInputTextFlags_CallbackResize, TextResizeCallback, &buf);
    if (ImGui::IsItemActive())
        st.active_text_key = key;
    if (changed)
        value = buf;
    return changed;
}

inline bool InputTextMultilineBuf(ConfiguratorState &st, const char *label,
                                  const std::string &key, std::string &value,
                                  const ImVec2 &size) {
    std::string &buf = TextBuffer(st, key, value);
    if (buf.capacity() < 8192)
        buf.reserve(8192);
    const bool changed = ImGui::InputTextMultiline(
        label, buf.data(), buf.capacity() + 1, size,
        ImGuiInputTextFlags_CallbackResize, TextResizeCallback, &buf);
    if (ImGui::IsItemActive())
        st.active_text_key = key;
    if (changed)
        value = buf;
    return changed;
}

inline void DrawNameFilter(ConfiguratorState &st, const char *id,
                           std::string &filter, size_t shown, size_t total) {
    ImGui::TextWrapped("%s", T("Filter by name:"));
    ImGui::PushID(id);
    ImGui::SetNextItemWidth(-FLT_MIN);
    InputTextBuf(st, "##name", id, filter);
    ImGui::PopID();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped(T("%zu of %zu"), shown, total);
    ImGui::PopStyleColor();
}

// Edit a JSON string field; erases the key when the text is cleared and
// `erase_when_empty` is set.
inline void EditJsonString(ConfiguratorState &st, const char *label,
                           nlohmann::json &obj, const char *key,
                           const std::string &id,
                           bool erase_when_empty = false) {
    std::string v = obj.contains(key) ? JsonScalarToString(obj.at(key)) : "";
    if (InputTextBuf(st, label, id, v)) {
        if (v.empty() && erase_when_empty)
            obj.erase(key);
        else
            obj[key] = v;
        st.MarkDirty();
    }
    // Text fields push once, when the edit commits (deactivation
    // after a real change), never per keystroke.
    if (ImGui::IsItemDeactivatedAfterEdit())
        PushUndoSnapshot(st);
}

inline void EditJsonWordText(ConfiguratorState &st, const char *label,
                             nlohmann::json &obj, const char *key,
                             const std::string &id) {
    std::string v = obj.contains(key) ? JsonScalarToString(obj[key]) : "0";
    if (InputTextBuf(st, label, id, v)) {
        CommitWordText(obj[key], v);
        st.MarkDirty();
    }
    if (ImGui::IsItemDeactivatedAfterEdit())
        PushUndoSnapshot(st);
}

inline void EditJsonInt(ConfiguratorState &st, const char *label,
                        nlohmann::json &obj, const char *key, int def,
                        int lo, int hi, bool push_undo = true) {
    int v = obj.value(key, def);
    if (ImGui::InputInt(label, &v)) {
        v = std::clamp(v, lo, hi);
        obj[key] = v;
        st.MarkDirty();
        // Discrete widgets push right after the change (dedup makes
        // no-change frames a no-op). Compound edits pass
        // push_undo=false and push once after the whole change.
        if (push_undo)
            PushUndoSnapshot(st);
    }
}

inline void EditJsonCompatibleInt(ConfiguratorState &st, const char *label,
                                  nlohmann::json &obj, const char *key,
                                  int def, int lo, int hi) {
    int value = def;
    if (obj.contains(key)) {
        const auto &stored = obj[key];
        try {
            if (stored.is_number_integer())
                value = stored.get<int>();
            else if (stored.is_string())
                value = std::stoi(stored.get<std::string>());
        } catch (...) {
            value = def;
        }
    }
    if (ImGui::InputInt(label, &value)) {
        obj[key] = std::clamp(value, lo, hi);
        st.MarkDirty();
        PushUndoSnapshot(st);
    }
}

inline void EditJsonCombo(ConfiguratorState &st, const char *label,
                          nlohmann::json &obj, const char *key,
                          const char *const *items, int count,
                          const std::string &def, bool push_undo = true) {
    const std::string cur = obj.contains(key) ? JsonScalarToString(obj.at(key)) : def;
    int idx = 0;
    for (int i = 0; i < count; ++i)
        if (cur == items[i])
            idx = i;
    if (ImGui::Combo(label, &idx, items, count)) {
        obj[key] = items[idx];
        st.MarkDirty();
        if (push_undo)
            PushUndoSnapshot(st);
    }
}

inline void EditJsonBool(ConfiguratorState &st, const char *label,
                         nlohmann::json &obj, const char *key, bool def) {
    bool b = obj.value(key, def);
    if (ImGui::Checkbox(label, &b)) {
        obj[key] = b;
        st.MarkDirty();
        PushUndoSnapshot(st);
    }
}

// Edit a JSON object of string->string as "key = value" lines. On a parse
// error the document is left alone and the message is shown; the typed
// text is kept (no_resync) so the user can fix it.
inline void EditJsonKeyValueLines(ConfiguratorState &st, const char *label,
                                  nlohmann::json &obj, const char *key,
                                  const std::string &id, bool numeric_values) {
    const nlohmann::json current =
        obj.contains(key) ? obj[key] : nlohmann::json::object();
    std::string text = KeyValueMapToText(current);
    if (InputTextMultilineBuf(st, label, id, text, ImVec2(-1, 180))) {
        std::vector<std::pair<std::string, std::string>> pairs;
        std::string error;
        if (!ParseKeyValueLines(text, pairs, error)) {
            st.action_msg = error;
            st.text_no_resync.insert(id);
            return;
        }
        st.text_no_resync.erase(id);
        nlohmann::json rebuilt = nlohmann::json::object();
        for (const auto &[k, v] : pairs) {
            if (numeric_values) {
                nlohmann::json slot = 0;
                CommitWordText(slot, v);
                rebuilt[k] = slot;
            } else {
                rebuilt[k] = v;
            }
        }
        if (rebuilt.empty())
            obj.erase(key);
        else
            obj[key] = rebuilt;
        st.MarkDirty();
    }
    if (ImGui::IsItemDeactivatedAfterEdit())
        PushUndoSnapshot(st);
}

// Edit an arbitrary JSON value (AST nodes for on_read/on_write/
// tick_behavior) as pretty-printed raw JSON text.
inline void EditJsonRaw(ConfiguratorState &st, const char *label,
                        nlohmann::json &obj, const char *key,
                        const std::string &id) {
    const nlohmann::json current =
        obj.contains(key) ? obj[key] : nlohmann::json::array();
    std::string text = current.dump(2);
    if (InputTextMultilineBuf(st, label, id, text, ImVec2(-1, 240))) {
        try {
            const nlohmann::json parsed = nlohmann::json::parse(text);
            st.text_no_resync.erase(id);
            obj[key] = parsed;
            st.MarkDirty();
        } catch (const std::exception &e) {
            st.action_msg = Tf("Invalid JSON: {}", e.what());
            st.text_no_resync.insert(id);
        }
    }
    if (ImGui::IsItemDeactivatedAfterEdit())
        PushUndoSnapshot(st);
}

} // namespace ConfiguratorDetail

namespace ConfiguratorDetail {

inline void DrawSystemTab(ConfiguratorState &st) {
    nlohmann::json &doc = st.doc;
    EditJsonString(st, T("Name"), doc, "name", "sys:name");
    ImGui::Separator();
    ImGui::Text("%s", T("Bus widths (bits, multiple of 4, 4-128):"));
    if (doc.contains("data_bus"))
        EditJsonInt(st, T("Data bus width"), doc["data_bus"], "width", 8, 4,
                    128);
    if (doc.contains("address_bus"))
        EditJsonInt(st, T("Address bus width"), doc["address_bus"], "width", 16,
                    4, 128);
    for (const char *bus : {"data_bus", "address_bus"}) {
        if (!doc.contains(bus) || !doc[bus].contains("width") || !doc[bus]["width"].is_number_integer())
            continue;
        const int bits = doc[bus]["width"].get<int>();
        if (bits < 4 || bits > 128 || bits % 4) continue;
        if (std::string_view(bus) == "data_bus")
            ImGui::TextWrapped("%s", Tf("{} bits hold unsigned values from 0 to {}.", bits,
                word_to_dec_string(mask_for_width(bits))).c_str());
        else
            ImGui::TextWrapped("%s", Tf("{} address bits allow {} addresses. Memory size is set separately.",
                bits, ValueGuide::AddressCount(bits)).c_str());
    }
    if (doc.contains("instruction_set")) {
        int def_opcode = 8;
        if (doc.contains("data_bus") && doc["data_bus"].contains("width"))
            def_opcode = doc["data_bus"].value("width", 8) >= 8
                             ? 8
                             : doc["data_bus"].value("width", 8);
        EditJsonInt(st, T("Opcode width"), doc["instruction_set"],
                    "opcode_width", def_opcode, 1, 16);
        HelpMarker(T("How many bits the opcode field takes in each "
                   "instruction's encoding."));
        ImGui::SameLine();
        ImGui::TextDisabled("(instruction_set.opcode_width)");
    }
    ImGui::TextWrapped("%s", T("Note: opcode_width defaults to 8 (or the data-bus "
                       "width below 8 bits) when the key is absent."));
}

// Recursive register editor. `path` is a stable id prefix for text buffers.
inline void DrawRegisterEditor(ConfiguratorState &st, nlohmann::json &reg,
                               bool is_top, const std::string &path,
                               int depth) {
    ImGui::PushID(path.c_str());
    EditJsonString(st, T("Name"), reg, "name", path + "/name");
    EditJsonInt(st, T("Width (bits)"), reg, "width", 8, 1, 128);
    EditJsonWordText(st, T("Initial"), reg, "initial", path + "/initial");
    {
        static const char *roles[] = {"",       "program_counter", "pc",
                                      "stack_pointer", "sp", "status_flags",
                                      "flags",  "ir", "accumulator"};
        const std::string cur = reg.value("role", "");
        int idx = 0;
        for (int i = 0; i < 9; ++i)
            if (cur == roles[i])
                idx = i;
        if (ImGui::Combo(T("Role"), &idx, roles, 9)) {
            if (idx == 0)
                reg.erase("role");
            else
                reg["role"] = roles[idx];
            st.MarkDirty();
            PushUndoSnapshot(st);
        }
    }
    if (reg.contains("role") && reg["role"].is_string()) {
        const auto *meaning = ValueGuide::Role(reg["role"].get<std::string>());
        if (*meaning) ImGui::TextWrapped("%s", meaning);
    }
    EditJsonBool(st, T("Coprocessor register"), reg, "coproc", false);
    HelpMarker(T("Microcode can access this register with coproc_read and coproc_write.\n"
                 "Coproc ID identifies the coprocessor.\n"
                 "Coproc register ID identifies the register within it."));
    if (reg.value("coproc", false)) {
        EditJsonInt(st, T("Coproc ID"), reg, "coproc_id", -1, -1, 65535);
        EditJsonInt(st, T("Coproc register ID"), reg, "coproc_reg_id", -1, -1,
                    65535);
    }
    if (!is_top) {
        static const char *slice_modes[] = {"offset", "mask"};
        const int mode = reg.contains("mask") ? 1 : 0;
        int idx = mode;
        if (ImGui::Combo(T("Slice by"), &idx, slice_modes, 2)) {
            if (idx == 0) {
                reg.erase("mask");
                reg["offset"] = 0;
            } else {
                reg.erase("offset");
                reg["mask"] = "0b1";
            }
            st.MarkDirty();
            PushUndoSnapshot(st);
        }
        HelpMarker(T("Offset slices a fixed range of bits out of the "
                   "parent register; mask picks individual bits with a "
                   "bit pattern."));
        if (idx == 0)
            EditJsonInt(st, T("Offset (bits)"), reg, "offset", 0, 0, 127);
        else
            EditJsonString(st, T("Mask (e.g. 0b0101)"), reg, "mask",
                           path + "/mask");
    }
    if (reg.contains("sub_registers")) {
        ImGui::Separator();
        ImGui::Text("%s", T("Sub-registers:"));
        for (size_t i = 0; i < reg["sub_registers"].size(); ++i) {
            nlohmann::json &child = reg["sub_registers"][i];
            const std::string child_path =
                path + "/sub/" + std::to_string(i);
            const std::string label =
                child.value("name", "sub") + "###sub" + std::to_string(i);
            if (ImGui::TreeNode(label.c_str())) {
                DrawRegisterEditor(st, child, false, child_path, depth + 1);
                if (ImGui::SmallButton(T("Remove this sub-register")))
                    AskDelete(
                        st, ConfiguratorState::DeleteKind::SubRegister,
                        child.value("name", "sub"), static_cast<int>(i),
                        -1, path);
                ImGui::TreePop();
            }
        }
        // (Sub-register deletes go through the shared confirmation
        // modal now; see AskDelete above. The actual erase happens in
        // ApplyPendingDelete once the user confirms.)
    }
    // Bit bar: where the sub-registers sit inside this register.
    // Bit 0 is on the right, one block per used parent bit.
    {
        const std::vector<RegisterLayout::SubSpan> spans =
            RegisterLayout::SubRegisterSpans(reg);
        if (!spans.empty()) {
            const int pw = reg.value("width", 0);
            ImGui::Separator();
            ImGui::Text(T("Bit layout (%d bits, bit 0 on the right):"), pw);
            static const ImU32 kPalette[] = {
                IM_COL32(66, 135, 245, 255), IM_COL32(76, 175, 80, 255),
                IM_COL32(255, 152, 0, 255), IM_COL32(156, 39, 176, 255),
                IM_COL32(0, 188, 212, 255), IM_COL32(233, 30, 99, 255),
                IM_COL32(139, 195, 74, 255), IM_COL32(255, 235, 59, 255)};
            const float available_w = ImGui::GetContentRegionAvail().x;
            const float row_h = ImGui::GetTextLineHeightWithSpacing();
            const ImGuiStyle &style = ImGui::GetStyle();
            float label_w = 0.0f;
            for (const auto &span : spans)
                label_w = std::max(label_w, ImGui::CalcTextSize(span.name.c_str()).x);
            label_w = std::min(label_w + style.ItemSpacing.x, available_w * 0.35f);
            const std::string largest_label = std::to_string(std::max(0, pw - 1));
            const float min_bit_w = ImGui::CalcTextSize(largest_label.c_str()).x + 4.0f;
            const float bar_w = std::max(available_w - label_w, pw * min_bit_w);
            const float width = label_w + bar_w;
            const float bit_w = pw > 0 ? bar_w / static_cast<float>(pw) : 0.0f;
            const bool scroll = width > available_w + 0.5f;
            if (scroll) {
                const float height = row_h + spans.size() * (row_h + style.ItemSpacing.y)
                                     + style.ScrollbarSize;
                ImGui::SetNextWindowContentSize(ImVec2(width, 0.0f));
                ImGui::BeginChild("BitLayoutScroll", ImVec2(0.0f, height), ImGuiChildFlags_None,
                                  ImGuiWindowFlags_HorizontalScrollbar);
            }
            ImDrawList *draw = ImGui::GetWindowDrawList();
            const ImVec2 header = ImGui::GetCursorScreenPos();
            if (pw > 0) {
                const ImU32 tick_color = ImGui::GetColorU32(ImGuiCol_TextDisabled);
                for (int bit = 0; bit < pw; ++bit) {
                    const std::string label = std::to_string(bit);
                    const float x = header.x + label_w + (pw - 1 - bit) * bit_w
                                    + (bit_w - ImGui::CalcTextSize(label.c_str()).x) * 0.5f;
                    draw->AddText(ImVec2(x, header.y), tick_color, label.c_str());
                }
                ImGui::Dummy(ImVec2(width, ImGui::GetTextLineHeight()));
            }

            for (size_t s = 0; s < spans.size(); ++s) {
                const auto &span = spans[s];
                const ImVec2 pos = ImGui::GetCursorScreenPos();
                const float grid_x = pos.x + label_w;
                const float bottom = pos.y + row_h;
                const ImU32 label_color = span.out_of_range ? IM_COL32(255, 180, 51, 255)
                                                            : ImGui::GetColorU32(ImGuiCol_Text);
                draw->PushClipRect(pos, ImVec2(grid_x, bottom), true);
                draw->AddText(pos, label_color, span.name.c_str());
                draw->PopClipRect();

                const ImU32 fill = kPalette[s % IM_ARRAYSIZE(kPalette)];
                if (bit_w > 0.0f) {
                    const float gap = std::min(bit_w * 0.2f, 1.0f);
                    for (int bit = 0; bit < pw; ++bit) {
                        const float x = grid_x + (pw - 1 - bit) * bit_w;
                        const bool used = std::binary_search(span.bits.begin(), span.bits.end(), bit);
                        draw->AddRectFilled(ImVec2(x + gap, pos.y),
                                            ImVec2(x + bit_w - gap, bottom),
                                            used ? fill : ImGui::GetColorU32(ImGuiCol_FrameBg));
                    }
                }
                ImGui::Dummy(ImVec2(width, row_h));
                if (ImGui::IsItemHovered()) {
                    std::string range;
                    if (span.bits.empty()) {
                        range = T("no bits in range");
                    } else if (span.is_mask) {
                        std::string list = "{";
                        for (int bit : span.bits) {
                            if (list.size() > 1)
                                list += ", ";
                            list += std::to_string(bit);
                        }
                        range = Tf("bits {} (mask)", list + "}");
                    } else {
                        range = Tf("bits {}..{}", span.last_bit, span.first_bit);
                    }
                    ImGui::SetTooltip(span.out_of_range ? T("%s: %s  (extends past this register)")
                                                        : "%s: %s",
                                      span.name.c_str(), range.c_str());
                }
            }
            if (scroll)
                ImGui::EndChild();
        }
    }
    if (ImGui::Button(T("Add sub-register"))) {
        if (!reg.contains("sub_registers"))
            reg["sub_registers"] = nlohmann::json::array();
        // Start at the first free bit instead of always offset 0.
        const int off = RegisterLayout::FirstFreeOffset(reg, 1);
        reg["sub_registers"].push_back(
            {{"name", "SUB"}, {"width", 1}, {"offset", off < 0 ? 0 : off}});
        st.ClearTextBufs();
        st.MarkDirty();
        PushUndoSnapshot(st);
    }
    ImGui::PopID();
}

inline void DrawRegistersTab(ConfiguratorState &st) {
    nlohmann::json &doc = st.doc;
    static const char *groups[] = {"general_purpose", "special"};
    static const char *group_labels[] = {"General purpose", "Special"};
    // Optional groups need not exist in legacy files. Looking at this tab
    // must not insert JSON null where the parser expects an array.
    nlohmann::json empty_group = nlohmann::json::array();
    auto group = [&](int g) -> nlohmann::json & {
        return doc.contains("registers") && doc["registers"].contains(groups[g])
            ? doc["registers"][groups[g]] : empty_group;
    };

    BeginResizableColumn(st, "reg_list", 230);
    size_t reg_shown = 0, reg_total = 0;
    for (int g = 0; g < 2; ++g) {
        const nlohmann::json &arr = group(g);
        reg_total += arr.size();
        for (size_t i = 0; i < arr.size(); ++i)
            if (NameMatchesFilter(arr[i].value("name", "?"),
                                  st.filter_registers))
                ++reg_shown;
    }
    DrawNameFilter(st, "filter/registers", st.filter_registers, reg_shown, reg_total);
    for (int g = 0; g < 2; ++g) {
        ImGui::Text("%s:", T(group_labels[g]));
        nlohmann::json &arr = group(g);
        for (size_t i = 0; i < arr.size(); ++i) {
            if (!NameMatchesFilter(arr[i].value("name", "?"),
                                   st.filter_registers))
                continue;
            const std::string label =
                arr[i].value("name", "?") + "###reg" + std::to_string(g) +
                "_" + std::to_string(i);
            if (ImGui::Selectable(label.c_str(), st.sel_group == g &&
                                                     st.sel_register ==
                                                         static_cast<int>(i))) {
                st.sel_group = g;
                st.sel_register = static_cast<int>(i);
            }
        }
        static const char *add_labels[] = {"+ Add General purpose register",
                                           "+ Add Special register"};
        if (ImGui::SmallButton(T(add_labels[g]))) {
            nlohmann::json fresh = {{"name", "R_NEW"},
                                    {"width", 8},
                                    {"initial", 0}};
            if (g == 1)
                fresh["role"] = "";
            auto &destination = doc["registers"][groups[g]];
            destination.push_back(fresh);
            st.sel_group = g;
            st.sel_register = static_cast<int>(destination.size()) - 1;
            st.ClearTextBufs();
            st.MarkDirty();
            PushUndoSnapshot(st);
        }
    }
    EndResizableColumnPair(st, "reg_list", "reg_editor");
    nlohmann::json &arr = group(st.sel_group);
    if (!arr.empty()) {
        st.sel_register =
            std::clamp(st.sel_register, 0, static_cast<int>(arr.size()) - 1);
        nlohmann::json &reg = arr[st.sel_register];
        ImGui::Text(T(st.sel_group == 0 ? "General purpose register: %s"
                                        : "Special register: %s"),
                    reg.value("name", "?").c_str());
        DrawRegisterEditor(st, reg, true,
                           std::string(groups[st.sel_group]) + "/" +
                               std::to_string(st.sel_register),
                           0);
        ImGui::Separator();
        if (ImGui::Button(T("Remove this register"))) {
            AskDelete(st, ConfiguratorState::DeleteKind::Register,
                      reg.value("name", "?"), st.sel_register, st.sel_group);
        }
        ImGui::SameLine();
        if (ImGui::Button(T("Duplicate"))) {
            DuplicateSelectedItem(st);
        }
    } else {
        ImGui::TextDisabled("%s", T("No registers in this group yet."));
    }
    ImGui::EndChild();
}

inline bool ReadConfigWord(const nlohmann::json &object, const char *key, word_t &result) {
    try {
        if (!object.contains(key))
            return false;
        const auto &value = object[key];
        if (!value.is_string() && !value.is_number_integer())
            return false;
        result = parse_word(JsonScalarToString(value));
        return true;
    } catch (const std::exception &) {
        return false;
    }
}

inline std::string FormatConfigAddress(const nlohmann::json &doc, word_t address) {
    int width = 16;
    if (doc.contains("address_bus") && doc["address_bus"].is_object() &&
        doc["address_bus"].contains("width") && doc["address_bus"]["width"].is_number_integer())
        width = std::clamp(doc["address_bus"]["width"].get<int>(), 1, 128);
    while (width < 128 && address > mask_for_width(width))
        width = std::min(width + 4, 128);
    return FormatHexValue(address, width);
}

inline void DrawMemorySegmentMap(ConfiguratorState &st, const nlohmann::json &mem) {
    const auto &segments = mem["segments"];
    word_t size = 0;
    const bool has_memory = ReadConfigWord(mem, "size", size) && size > 0;
    if (segments.empty() && !has_memory)
        return;

    struct MapRow {
        word_t start = 0;
        word_t end = 0;
        bool has_start = true;
        bool has_end = true;
        bool uncovered = false;
        int segment = -1;
    };
    std::vector<MapRow> rows;
    std::vector<std::pair<word_t, word_t>> coverage;
    if (segments.empty()) {
        rows.push_back({0, size - 1}); // An empty list uses implicit FLAT_RAM.
    } else {
        for (size_t i = 0; i < segments.size(); ++i) {
            MapRow row;
            row.segment = static_cast<int>(i);
            row.has_start = ReadConfigWord(segments[i], "start", row.start);
            row.has_end = ReadConfigWord(segments[i], "end", row.end);
            if (has_memory && row.has_start && row.has_end && row.start <= row.end && row.start < size)
                coverage.emplace_back(row.start, std::min(row.end, size - 1) + 1);
            rows.push_back(row);
        }
        std::sort(coverage.begin(), coverage.end());
        word_t covered_until = 0;
        for (const auto &[start, past_end] : coverage) {
            if (start > covered_until)
                rows.push_back({covered_until, start - 1, true, true, true});
            covered_until = std::max(covered_until, past_end);
        }
        if (has_memory && covered_until < size)
            rows.push_back({covered_until, size - 1, true, true, true});
    }
    std::stable_sort(rows.begin(), rows.end(), [](const MapRow &a, const MapRow &b) {
        if (a.has_start != b.has_start)
            return a.has_start;
        return a.start < b.start;
    });

    ImGui::Separator();
    ImGui::TextUnformatted(T("Memory map"));
    if (ImGui::BeginTable("MemorySegmentMap", 4, ImGuiTableFlags_BordersInnerH |
                                                ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableSetupColumn(T("Segment"));
        ImGui::TableSetupColumn(T("Start"));
        ImGui::TableSetupColumn(T("End"));
        ImGui::TableSetupColumn(T("Memory range"), ImGuiTableColumnFlags_WidthStretch, 2.0f);
        ImGui::TableHeadersRow();

        const ImVec4 warning_color(1.0f, 0.72f, 0.28f, 1.0f);
        for (const auto &row : rows) {
            const auto [start, end, has_start, has_end, uncovered, segment] = row;
            const bool selected = segment >= 0 && st.sel_segment == segment;
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (uncovered) {
                ImGui::TextColored(warning_color, "%s", T("Unmapped range"));
            } else if (segment < 0) {
                ImGui::TextUnformatted("FLAT_RAM");
            } else {
                ImGui::PushID(segment);
                const std::string name = segments[segment].value("name", "?");
                if (ImGui::Selectable((name + "###map-segment").c_str(), selected))
                    st.sel_segment = segment;
                ImGui::PopID();
            }
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(has_start ? FormatConfigAddress(st.doc, start).c_str() : "—");
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(has_end ? FormatConfigAddress(st.doc, end).c_str() : "—");
            ImGui::TableNextColumn();
            const ImVec2 pos = ImGui::GetCursorScreenPos();
            const float width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
            const float height = ImGui::GetTextLineHeight();
            ImDrawList *draw = ImGui::GetWindowDrawList();
            draw->AddRectFilled(pos, ImVec2(pos.x + width, pos.y + height),
                                ImGui::GetColorU32(ImGuiCol_FrameBg), 2.0f);
            if (has_memory && has_start && has_end && start <= end && start < size) {
                const long double extent = static_cast<long double>(size);
                const float left = std::min(width - 1.0f, width * static_cast<float>(
                    static_cast<long double>(start) / extent));
                const float right = std::max(left + 1.0f, width * static_cast<float>(
                    static_cast<long double>(std::min(end, size - 1) + 1) / extent));
                draw->AddRectFilled(ImVec2(pos.x + left, pos.y),
                                    ImVec2(pos.x + right, pos.y + height),
                                    uncovered ? ImGui::GetColorU32(warning_color)
                                              : ImGui::GetColorU32(selected ? ImGuiCol_ButtonActive
                                                                           : ImGuiCol_HeaderHovered),
                                    2.0f);
            }
            ImGui::Dummy(ImVec2(width, height));
        }
        ImGui::EndTable();
    }
}

inline void DrawMemoryTab(ConfiguratorState &st) {
    nlohmann::json &doc = st.doc;
    if (!doc.contains("memory") || !doc["memory"].is_object())
        doc["memory"] = nlohmann::json::object();
    nlohmann::json &mem = doc["memory"];
    EditJsonWordText(st, T("Memory size (bytes)"), mem, "size", "mem:size");
    const auto size = ConfigGuide::Number(mem, "size");
    if (size && *size)
        ImGui::TextWrapped("%s", Tf("Addresses start at 0. The last address is {}.",
            FormatConfigAddress(doc, *size - 1)).c_str());
    {
        static const char *archs[] = {"von_neumann", "harvard"};
        EditJsonCombo(st, T("Architecture"), mem, "architecture", archs, 2,
                      "von_neumann");
        ImGui::TextWrapped("%s", mem.contains("architecture") && mem["architecture"] == "harvard"
            ? T("Harvard: program and data are separate. The same address can hold an instruction and a different data value.")
            : T("Von Neumann: program and data share memory. Writing data over a command can change the program."));
    }
    {
        static const char *ends[] = {"little", "big"};
        EditJsonCombo(st, T("Endianness"), mem, "endianness", ends, 2, "little");
        HelpMarker(T("Little-endian stores the lowest byte first; "
                   "big-endian stores the highest byte first."));
    }
    ImGui::Separator();
    ImGui::Text("%s", T("Memory segments:"));
    ImGui::TextWrapped("%s", T("R allows reading, W allows writing and X allows running instructions."));
    if (!mem.contains("segments") || !mem["segments"].is_array())
        mem["segments"] = nlohmann::json::array();
    nlohmann::json &segs = mem["segments"];
    BeginResizableColumn(st, "seg_list", 200);
    for (size_t i = 0; i < segs.size(); ++i) {
        const std::string label = segs[i].value("name", "?") + "###seg" +
                                  std::to_string(i);
        if (ImGui::Selectable(label.c_str(),
                              st.sel_segment == static_cast<int>(i)))
            st.sel_segment = static_cast<int>(i);
    }
    const auto gap = ConfigGuide::FreeRange(mem, segs, false);
    ImGui::BeginDisabled(!gap);
    const bool add = ImGui::SmallButton(T("+ Add segment"));
    ImGui::EndDisabled();
    if (!gap)
        ImGui::TextWrapped("%s", T("Check the ranges. If memory is full, shorten a segment to make room."));
    if (add && gap) {
        segs.push_back({{"name", "SEG"},
                        {"start", FormatConfigAddress(doc, gap->start)},
                        {"end", FormatConfigAddress(doc, gap->end)},
                        {"R", true}, {"W", true}, {"X", segs.empty()}});
        st.sel_segment = static_cast<int>(segs.size()) - 1;
        st.ClearTextBufs();
        st.MarkDirty();
        PushUndoSnapshot(st);
    }
    EndResizableColumnPair(st, "seg_list", "seg_editor");
    if (!segs.empty()) {
        st.sel_segment =
            std::clamp(st.sel_segment, 0, static_cast<int>(segs.size()) - 1);
        nlohmann::json &seg = segs[st.sel_segment];
        const std::string base = "seg/" + std::to_string(st.sel_segment);
        EditJsonString(st, T("Name"), seg, "name", base + "/name");
        EditJsonWordText(st, T("Start"), seg, "start", base + "/start");
        EditJsonWordText(st, T("End"), seg, "end", base + "/end");
        const auto bounds = ConfigGuide::Bounds(seg, false);
        if (!bounds || !size || bounds->end >= *size)
            ImGui::TextWrapped("%s", T("Use two addresses inside memory. The end must be at least the start."));
        else
            ImGui::TextWrapped("%s", Tf("Size in bytes, including both ends: {}",
                word_to_dec_string(bounds->end - bounds->start + 1)).c_str());
        EditJsonBool(st, T("Read (R)"), seg, "R", true);
        EditJsonBool(st, T("Write (W)"), seg, "W", true);
        EditJsonBool(st, T("Execute (X)"), seg, "X", true);
        ImGui::Separator();
        if (ImGui::Button(T("Remove this segment"))) {
            AskDelete(st, ConfiguratorState::DeleteKind::Segment,
                      seg.value("name", "?"), st.sel_segment);
        }
    } else {
        ImGui::TextDisabled("%s", T("No segments. (An empty list means one flat "
                            "RAM segment covering all memory.)"));
    }
    DrawMemorySegmentMap(st, mem);
    ImGui::EndChild();
}

} // namespace ConfiguratorDetail

namespace ConfiguratorDetail {

inline void DrawAluTab(ConfiguratorState &st) {
    nlohmann::json &doc = st.doc;
    if (!doc.contains("alu") || !doc["alu"].is_object())
        doc["alu"] = {{"flags", nlohmann::json::array()},
                      {"operations", nlohmann::json::array()}};
    nlohmann::json &alu = doc["alu"];
    if (!alu.contains("flags"))
        alu["flags"] = nlohmann::json::array();
    if (!alu.contains("operations"))
        alu["operations"] = nlohmann::json::array();

    ImGui::TextWrapped("%s", T("The ALU calculates a result. Flags record details about it so an instruction can decide whether to jump."));
    ImGui::Text("%s", T("Flags:"));
    BeginResizableColumn(st, "flag_list", 180, 180);
    for (size_t i = 0; i < alu["flags"].size(); ++i) {
        const std::string label = alu["flags"][i].value("name", "?") +
                                  "###flag" + std::to_string(i);
        if (ImGui::Selectable(label.c_str(),
                              st.sel_flag == static_cast<int>(i)))
            st.sel_flag = static_cast<int>(i);
    }
    if (ImGui::SmallButton(T("+ Add flag"))) {
        alu["flags"].push_back(ExampleItems::NewFlag(doc));
        st.sel_flag = static_cast<int>(alu["flags"].size()) - 1;
        st.ClearTextBufs();
        st.MarkDirty();
        PushUndoSnapshot(st);
    }
    EndResizableColumnPair(st, "flag_list", "flag_editor", 180);
    if (!alu["flags"].empty()) {
        st.sel_flag =
            std::clamp(st.sel_flag, 0, static_cast<int>(alu["flags"].size()) - 1);
        nlohmann::json &flag = alu["flags"][st.sel_flag];
        const std::string base = "flag/" + std::to_string(st.sel_flag);
        EditJsonString(st, T("Name"), flag, "name", base + "/name");
        if (flag.contains("name")) {
            const auto users = ConfigGuide::Users(alu["operations"], flag["name"], true);
            ImGui::TextWrapped("%s", users.empty() ? T("No operation has a rule for this flag.")
                : Tf("Operations with a rule for this flag: {}", users).c_str());
        }
        EditJsonInt(st, T("Bit"), flag, "bit", 0, 0, 127);
        ImGui::TextUnformatted(T("Type"));
        HelpMarker(T("Optional name for use in branch conditions, e.g. zero, carry or parity.\n"
                     "A branch can use the flag name or type, e.g. Z, zero or !zero.\n"
                     "The type does not determine how the flag is calculated."));
        EditJsonString(st, "##flag_type", flag, "type", base + "/type");
        EditJsonString(st, T("Expression (optional)"), flag, "expression",
                       base + "/expression", true);
        HelpMarker(T("Optional one-line expression that sets this flag. It may "
                   "use a, b, c (the ALU inputs), res (the result) and "
                   "max_val (the all-ones mask of the operand width), e.g. "
                   "(res & 1) == 0. Only ALU operations that list this "
                   "flag in their flag_rules update it. Empty means the "
                   "operation's rule (result_zero, carry_add, ...) decides."));
        if (ImGui::Button(T("Remove this flag"))) {
            AskDelete(st, ConfiguratorState::DeleteKind::Flag,
                      flag.value("name", "?"), st.sel_flag);
        }
    } else {
        ImGui::TextDisabled("%s", T("No flags defined."));
    }
    ImGui::EndChild();

    ImGui::Separator();
    ImGui::Text("%s", T("Operations:"));
    BeginResizableColumn(st, "op_list", 180);
    size_t op_shown = 0;
    for (size_t i = 0; i < alu["operations"].size(); ++i)
        if (NameMatchesFilter(alu["operations"][i].value("name", "?"),
                              st.filter_alu))
            ++op_shown;
    DrawNameFilter(st, "filter/alu", st.filter_alu, op_shown, alu["operations"].size());
    for (size_t i = 0; i < alu["operations"].size(); ++i) {
        if (!NameMatchesFilter(alu["operations"][i].value("name", "?"),
                               st.filter_alu))
            continue;
        const std::string label = alu["operations"][i].value("name", "?") +
                                  "###op" + std::to_string(i);
        if (ImGui::Selectable(label.c_str(),
                              st.sel_alu_op == static_cast<int>(i)))
            st.sel_alu_op = static_cast<int>(i);
    }
    if (ImGui::SmallButton(T("+ Add operation"))) {
        const int code =
            FirstFreeCode(alu["operations"], "code", 255);
        if (code < 0) {
            st.action_msg = T("No free ALU code left (0-255 are all used).");
        } else {
            alu["operations"].push_back({{"name", "OP"},
                                         {"code", code},
                                         {"expression", "a + b"},
                                         {"latency", 1}});
            st.sel_alu_op = static_cast<int>(alu["operations"].size()) - 1;
            st.ClearTextBufs();
            st.MarkDirty();
            PushUndoSnapshot(st);
        }
    }
    EndResizableColumnPair(st, "op_list", "op_editor");
    if (!alu["operations"].empty()) {
        st.sel_alu_op = std::clamp(st.sel_alu_op, 0,
                                   static_cast<int>(alu["operations"].size()) - 1);
        nlohmann::json &op = alu["operations"][st.sel_alu_op];
        const std::string base = "aluop/" + std::to_string(st.sel_alu_op);
        EditJsonString(st, T("Name"), op, "name", base + "/name");
        if (op.contains("name") && doc.contains("instruction_set") &&
            doc["instruction_set"].contains("instructions")) {
            const auto users = ConfigGuide::Users(doc["instruction_set"]["instructions"], op["name"], false);
            ImGui::TextWrapped("%s", users.empty() ? T("No instruction names this operation in its microcode.")
                : Tf("Instructions using this operation: {}", users).c_str());
        }
        EditJsonInt(st, T("Code"), op, "code", 0, 0, 255);
        EditJsonInt(st, T("Latency (cycles)"), op, "latency", 1, 1, 1000000);
        const int mode = op.contains("program") ? 1 : 0;
        ImGui::PushID("alu-operation-mode");
        if (ImGui::RadioButton(T("Expression"), mode == 0)) {
            if (mode == 1) {
                std::string first = "a + b";
                if (op["program"].is_array() && !op["program"].empty())
                    first = op["program"][0].get<std::string>();
                else if (op["program"].is_string())
                    first = op["program"].get<std::string>();
                first = Trim(first);
                if (first.starts_with("return ") && first.ends_with(';'))
                    first = Trim(first.substr(7, first.size() - 8));
                op.erase("program");
                op["expression"] = first;
                st.ClearTextBufs();
                st.MarkDirty();
                PushUndoSnapshot(st);
            }
        }
        ImGui::SameLine();
        if (ImGui::RadioButton(T("Program (mini-language)"), mode == 1)) {
            if (mode == 0) {
                const std::string expr = op.value("expression", "a + b");
                op.erase("expression");
                op["program"] = nlohmann::json::array({"return " + expr + ";"});
                st.ClearTextBufs();
                st.MarkDirty();
                PushUndoSnapshot(st);
            }
        }
        ImGui::PopID();
        if (ImGui::CollapsingHeader(T("Expression and program syntax"))) {
            ImGui::TextWrapped("%s", T("Expression: use a, b and c, decimal or hexadecimal numbers and parentheses. Example: (a + b) & 0xFF."));
            ImGui::TextWrapped("%s", T("Operators: + - * /, & | ^ ~, << >>, == != < <= > >=, && || !."));
            ImGui::TextWrapped("%s", T("Program: use the same operators, local variables and width (result width in bits). End assignments and return statements with a semicolon. Use braces for blocks and // for comments."));
            ImGui::TextUnformatted("sum = a + b;\nif (sum > 0) { return sum; }\nreturn 0;");
            ImGui::TextWrapped("%s", T("Loops: while (condition) { ... } or for i in 0..width { ... }. The end of a for range is exclusive."));
        }
        if (op.contains("program")) {
            std::string prog_text;
            if (op["program"].is_string())
                prog_text = op["program"].get<std::string>();
            else if (op["program"].is_array()) {
                std::vector<std::string> lines;
                for (const auto &l : op["program"])
                    lines.push_back(l.get<std::string>());
                prog_text = JoinLines(lines);
            }
            ImGui::Text("%s", T("Program (one statement per line):"));
            if (InputTextMultilineBuf(st, "##program", base + "/program",
                                      prog_text, ImVec2(-1, 240))) {
                op["program"] = SplitLines(prog_text);
                st.MarkDirty();
            }
            if (ImGui::IsItemDeactivatedAfterEdit())
                PushUndoSnapshot(st);
        } else {
            EditJsonString(st, T("Expression"), op, "expression",
                           base + "/expression");
        }
        ImGui::Text("%s", T("Flag rules (one per line, e.g. Z = result_zero):"));
        if (ImGui::CollapsingHeader(T("Flag rule reference"))) {
            ImGui::TextWrapped("%s", T("Write one flag name = rule per line. The name must exist in Flags. Omit a flag to leave it unchanged. The ALU micro-op must have update_flags enabled to write the flags."));
            ImGui::TextWrapped("%s", T("result_zero: the result is zero. result_negative: the sign bit is set."));
            ImGui::TextWrapped("%s", T("carry_add: unsigned carry. carry_sub: unsigned borrow."));
            ImGui::TextWrapped("%s", T("Example: with C = carry_add, 8-bit addition of 255 + 1 gives result 0 and C = 1."));
            ImGui::TextWrapped("%s", T("overflow_add / overflow_sub: signed overflow in addition / subtraction."));
            ImGui::TextWrapped("%s", T("Custom rules can use a, b, c, res and max_val, e.g. Z = res == 0. If the flag has its own expression in Flags, that expression takes precedence."));
        }
        EditJsonKeyValueLines(st, "##flagrules", op, "flag_rules",
                              base + "/flag_rules", false);
        ImGui::Separator();
        ImGui::TextWrapped("%s", T("Inputs a, b, c are automatic: they are bound at run time by "
            "the microcode 'alu' action of the instruction that uses this "
            "operation (its a/b/c arguments; the result width comes from "
            "its 'out'). You do not declare them here. The latency *type* "
            "(mode) is not set on the operation either: it lives on each "
            "instruction, in the Instructions tab."));
        ImGui::Separator();
        if (ImGui::Button(T("Remove this operation"))) {
            AskDelete(st, ConfiguratorState::DeleteKind::AluOp,
                      op.value("name", "?"), st.sel_alu_op);
        }
        ImGui::SameLine();
        if (ImGui::Button(T("Duplicate"))) {
            DuplicateSelectedItem(st);
        }
    } else {
        ImGui::TextDisabled("%s", T("No ALU operations defined."));
    }
    ImGui::EndChild();
}

inline std::string EncodingToText(const nlohmann::json &enc) {
    std::string out;
    if (!enc.is_array())
        return out;
    for (size_t i = 0; i < enc.size(); ++i) {
        if (i > 0)
            out += ", ";
        out += JsonScalarToString(enc[i]);
    }
    return out;
}

inline bool ParseEncodingText(const std::string &text, nlohmann::json &out,
                              std::string &error) {
    out = nlohmann::json::array();
    for (const std::string &raw : SplitLines(text)) {
        // Commas and newlines both separate tokens.
        std::string token;
        for (size_t i = 0; i <= raw.size(); ++i) {
            if (i == raw.size() || raw[i] == ',') {
                const std::string t = Trim(token);
                token.clear();
                if (t.empty())
                    continue;
                try {
                    size_t used = 0;
                    const long long v = std::stoll(t, &used);
                    if (used == t.size()) {
                        out.push_back(v);
                        continue;
                    }
                } catch (...) {
                }
                out.push_back(t);
            } else {
                token += raw[i];
            }
        }
    }
    if (out.empty()) {
        error = T("Encoding must contain at least the opcode.");
        return false;
    }
    return true;
}

inline std::string JoinComma(const std::vector<std::string> &items) {
    std::string out;
    for (size_t i = 0; i < items.size(); ++i) {
        if (i > 0)
            out += ", ";
        out += items[i];
    }
    return out;
}

// Instruction preview: assembly form, encoding, per-micro-op
// inputs -> outputs with cycle counts, effective latency, and the two
// latency warnings. Pure derivation lives in instruction_preview.hpp;
// this only renders it. Errors live in the Problems list below, not
// here, so nothing is reported twice.
inline void DrawInstructionPreview(const nlohmann::json &doc,
                                   const nlohmann::json &inst) {
    const InstructionPreview::Preview pv =
        InstructionPreview::Build(doc, inst);
    ImGui::Text("%s", T("Preview:"));
    ImGui::Text("  %s", pv.assembly.c_str());
    ImGui::TextDisabled(T("  Encoding: %s"),
                        JoinComma(pv.encoding_tokens).c_str());
    if (ImGui::BeginTable("inst_preview", 5,
                          ImGuiTableFlags_Borders |
                              ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("#");
        ImGui::TableSetupColumn(T("Micro-op"));
        ImGui::TableSetupColumn(T("Inputs"));
        ImGui::TableSetupColumn(T("Outputs"));
        ImGui::TableSetupColumn(T("Cycles"));
        ImGui::TableHeadersRow();
        for (size_t i = 0; i < pv.uops.size(); ++i) {
            const auto &u = pv.uops[i];
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::Text("%zu", i + 1);
            ImGui::TableNextColumn();
            ImGui::TextWrapped("%s", u.summary.c_str());
            ImGui::TableNextColumn();
            ImGui::TextWrapped("%s", JoinComma(u.inputs).c_str());
            ImGui::TableNextColumn();
            ImGui::TextWrapped("%s", JoinComma(u.outputs).c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%d", u.latency);
        }
        ImGui::EndTable();
    }
    ImGui::Text(T("Effective latency: %d cycles (%s)"),
                pv.effective_cycles, pv.effective_explanation.c_str());
    if (pv.mode_raw != pv.mode_effective) {
        ImGui::TextWrapped(T("Mode as written: '%s'; mode applied by the loader: "
                           "'%s'."),
                           pv.mode_raw.c_str(), pv.mode_effective.c_str());
        for (const auto &w : pv.warnings) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.7f, 0.2f, 1.0f));
            ImGui::TextWrapped(T("Warning: %s"), w.c_str());
            ImGui::PopStyleColor();
        }
    }
}

// Problems of one instruction: each issue as a red problem line followed
// by its concrete fix. Rendered under the instruction's Preview panel.
inline void DrawInstructionProblems(ConfiguratorState &st,
                                    const nlohmann::json &doc,
                                    const nlohmann::json &inst) {
    const std::vector<ConfigDiagnostics::Issue> issues =
        ConfigDiagnostics::DiagnoseInstruction(doc, inst);
    ImGui::Text("%s", T("Problems:"));
    if (issues.empty()) {
        ImGui::TextColored(ImVec4(0.3f, 0.9f, 0.3f, 1.0f),
                           "%s", T("No problems in this instruction."));
        return;
    }
    int row = 0;
    for (const auto &issue : issues) {
        const std::string row_label =
            issue.problem + "###instprob" + std::to_string(row++);
        ImGui::PushStyleColor(ImGuiCol_Text,
                              ImVec4(1.0f, 0.3f, 0.3f, 1.0f));
        if (ImGui::Selectable(row_label.c_str(), false))
            NavigateToIssue(st, issue);
        ImGui::PopStyleColor();
        ImGui::TextWrapped(T("Fix: %s"), issue.fix.c_str());
    }
}

// Tooltip of a clickable problem row: the tab (and item) it jumps to.
inline std::string GoToTip(const ConfigDiagnostics::Issue &issue) {
    std::string tip = Tf("Go to {}", T(issue.nav_tab.c_str()));
    if (!issue.nav_name.empty())
        tip += " / " + issue.nav_name;
    return tip;
}

// All problems in the document, grouped by area. Rendered as the
// "Problems" tab; the top status line only shows the count and the
// first problem. The list is cached in the state by RefreshValidation,
// so opening the tab does not re-run the diagnosis.
inline void DrawProblemsTab(ConfiguratorState &st) {
    if (st.problems.empty()) {
        ImGui::TextColored(ImVec4(0.3f, 0.9f, 0.3f, 1.0f), "%s", T("No problems."));
        return;
    }
    int row = 0; // shared across the area loop and the "Other" loop,
                 // so the ###prob ids stay unique
    static const char *areas[] = {"System", "Registers", "ALU",
                                  "Instructions", "Memory", "Peripherals"};
    for (const char *area : areas) {
        bool first_in_area = true;
        for (const auto &issue : st.problems) {
            if (ConfigDiagnostics::AreaOf(issue) != area)
                continue;
            if (first_in_area) {
                ImGui::Separator();
                ImGui::Text("%s:", T(area));
                first_in_area = false;
            }
            // Clickable row: the whole where + problem line navigates
            // to the issue. (Selectable does not wrap, so a long
            // problem runs past the right edge on one line; the Fix
            // line below still wraps.)
            const std::string row_label =
                issue.where + ": " + issue.problem + "###prob" +
                std::to_string(row++);
            ImGui::PushStyleColor(ImGuiCol_Text,
                                  ImVec4(1.0f, 0.3f, 0.3f, 1.0f));
            if (ImGui::Selectable(row_label.c_str(), false))
                NavigateToIssue(st, issue);
            ImGui::PopStyleColor();
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", GoToTip(issue).c_str());
            }
            ImGui::TextWrapped(T("Fix: %s"), issue.fix.c_str());
        }
    }
    // Any issue whose area is not one of the six above (none are
    // expected, but a future rule should not silently disappear).
    bool other_heading_shown = false;
    for (const auto &issue : st.problems) {
        const std::string area = ConfigDiagnostics::AreaOf(issue);
        bool known = false;
        for (const char *a : areas)
            if (area == a)
                known = true;
        if (known)
            continue;
        if (!other_heading_shown) {
            ImGui::Separator();
            ImGui::Text("%s", T("Other:"));
            other_heading_shown = true;
        }
        const std::string row_label =
            issue.where + ": " + issue.problem + "###prob" +
            std::to_string(row++);
        ImGui::PushStyleColor(ImGuiCol_Text,
                              ImVec4(1.0f, 0.3f, 0.3f, 1.0f));
        if (ImGui::Selectable(row_label.c_str(), false))
            NavigateToIssue(st, issue);
        ImGui::PopStyleColor();
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", GoToTip(issue).c_str());
        }
        ImGui::TextWrapped(T("Fix: %s"), issue.fix.c_str());
    }
}

// One micro-op argument as a guided field: a combo over the valid
// values for that slot (see microop_editor.hpp), plus a free-text
// field whenever the current value is not among them -- a literal
// (#...), or a value typed before the action changed -- so nothing
// expressible in JSON becomes impossible.
inline void EditMicroOpArg(ConfiguratorState &st, const nlohmann::json &doc,
                           const nlohmann::json &inst, nlohmann::json &uop,
                           const MicroOpEditor::ArgSpec &spec,
                           const std::string &ubase) {
    const std::string key = spec.key;
    const std::string cur = uop.contains(key) ? JsonScalarToString(uop.at(key)) : "";
    if (spec.kind == MicroOpEditor::ArgKind::kBool) {
        // Boolean flags are stored as the strings "true"/"false".
        bool b = (cur == "true");
        if (ImGui::Checkbox(T(spec.label.c_str()), &b)) {
            uop[key] = b ? "true" : "false";
            st.MarkDirty();
        }
        return;
    }
    std::vector<std::string> options;
    bool literal_entry = false;
    if (spec.kind == MicroOpEditor::ArgKind::kOperand) {
        options = MicroOpEditor::OperandOptions(doc, inst, spec.writable);
        literal_entry = true;
    } else if (spec.kind == MicroOpEditor::ArgKind::kAluOp) {
        options = MicroOpEditor::AluOpNames(doc);
    } else { // kCondition
        options = MicroOpEditor::ConditionOptions(doc);
    }
    // Items: an optional argument offers "(not set)" first; then the
    // valid options; then "# (literal...)" for operands; then
    // "Custom...". An unset optional argument (cur == "") used to fall
    // through to "Custom..." and show an empty, unlabeled text box
    // underneath -- those were the mystery empty fields. Now it shows
    // "(not set)" and no box at all.
    const bool can_unset = !spec.required;
    const int base = can_unset ? 1 : 0;
    std::vector<std::string> items;
    if (can_unset)
        items.push_back(T("(not set)"));
    for (const auto &o : options)
        items.push_back(o);
    if (literal_entry)
        items.push_back(T("# (literal...)"));
    items.push_back(T("Custom..."));
    int idx = static_cast<int>(items.size()) - 1; // "Custom..." default
    if (cur.empty() && can_unset) {
        idx = 0; // "(not set)"
    } else {
        for (int i = 0; i < static_cast<int>(items.size()); ++i)
            if (items[i] == cur) {
                idx = i;
                break;
            }
        if (literal_entry && !cur.empty() && cur[0] == '#')
            idx = base + static_cast<int>(options.size());
    }
    std::vector<const char *> citems;
    for (const auto &s : items)
        citems.push_back(s.c_str());
    // Label above the combo, not beside it: the editor column is
    // narrow and the beside-label was clipped at the window edge.
    ImGui::Text("%s", T(spec.label.c_str()));
    if (ImGui::Combo(("##arg_" + key).c_str(), &idx, citems.data(),
                     static_cast<int>(citems.size()))) {
        if (can_unset && idx == 0) {
            uop.erase(key); // genuinely unset, not an empty string
        } else if (idx >= base &&
                   idx < base + static_cast<int>(options.size())) {
            uop[key] = options[idx - base];
        } else if (literal_entry &&
                   idx == base + static_cast<int>(options.size())) {
            uop[key] = "#0"; // editable as free text below
        } else {
            uop[key] = ""; // blank custom value, typed below
        }
        st.MarkDirty();
    }
    // Free-text box only when the value is a literal or a custom
    // value, with a visible label saying what it is.
    if (MicroOpEditor::ShowsTextBox(doc, inst, spec, cur)) {
        const bool is_literal = literal_entry && cur[0] == '#';
        ImGui::Text("%s",
                    is_literal ? T("Literal value") : T("Custom value"));
        std::string v = cur;
        if (InputTextBuf(st, ("##custom_" + key).c_str(),
                         ubase + "/arg/" + key, v)) {
            uop[key] = v;
            st.MarkDirty();
        }
        if (ImGui::IsItemDeactivatedAfterEdit())
            PushUndoSnapshot(st);
    }
}

inline int AvailableOpcode(const nlohmann::json &doc) {
    return ConfigDiagnostics::Detail::FirstFreeOpcode(doc, ConfigDiagnostics::BuildContext(doc));
}

// Use the assembler itself so bit packing, padding and byte order match the simulator.
inline void DrawEncodedExample(ConfiguratorState &st) {
    if (st.preview_version != st.doc_version || st.preview_index != st.sel_instruction) {
        st.preview_version = st.doc_version;
        st.preview_index = st.sel_instruction;
        st.preview_source.clear();
        st.preview_bytes.clear();
        try {
            const auto cfg = Config::from_json(st.doc);
            const auto &inst = cfg.instructions.at(st.sel_instruction);
            const auto source = Learning::Example(cfg, inst);
            const auto code = Assembler(cfg).assemble(source);
            for (const auto byte : code) {
                if (!st.preview_bytes.empty()) st.preview_bytes += " ";
                st.preview_bytes += word_to_hex_string(byte, 8);
            }
            st.preview_source = source;
        } catch (const std::exception &) {
            // Incomplete edits are expected. Diagnostics provide the actionable details.
            st.preview_bytes.clear();
        }
    }
    if (st.preview_bytes.empty() || st.text_no_resync.count("inst/" + std::to_string(st.sel_instruction) + "/encoding"))
        ImGui::TextWrapped("%s", T("Check the encoding and the Problems tab to see a compiled example."));
    else
        ImGui::TextWrapped("%s", Tf("Example at address 0: {}   Bytes in memory (hex): {}",
                                   st.preview_source, st.preview_bytes).c_str());
}

inline void DrawInstructionsTab(ConfiguratorState &st) {
    nlohmann::json &doc = st.doc;
    if (!doc.contains("instruction_set") ||
        !doc["instruction_set"].is_object())
        doc["instruction_set"] = nlohmann::json::object();
    nlohmann::json &iset = doc["instruction_set"];
    if (!iset.contains("instructions"))
        iset["instructions"] = nlohmann::json::array();
    nlohmann::json &insts = iset["instructions"];

    BeginResizableColumn(st, "inst_list", 280);
    size_t inst_shown = 0;
    for (size_t i = 0; i < insts.size(); ++i)
        if (NameMatchesFilter(insts[i].value("name", "?"),
                              st.filter_instructions))
            ++inst_shown;
    DrawNameFilter(st, "filter/instructions", st.filter_instructions, inst_shown, insts.size());
    for (size_t i = 0; i < insts.size(); ++i) {
        if (!NameMatchesFilter(insts[i].value("name", "?"),
                               st.filter_instructions))
            continue; // hidden by the filter; `i` still indexes the
                      // underlying array, so selection is unaffected
        const size_t uop_count =
            insts[i].contains("microcode") &&
                    insts[i]["microcode"].is_array()
                ? insts[i]["microcode"].size()
                : 0;
        const std::string label =
            insts[i].value("name", "?") +
            Tf(" (opcode {}, {} uops)", insts[i].value("opcode", 0),
               uop_count) +
            "###inst" + std::to_string(i);
        if (ImGui::Selectable(label.c_str(),
                              st.sel_instruction == static_cast<int>(i)))
            st.sel_instruction = static_cast<int>(i);
    }
    if (ImGui::SmallButton(T("+ Add instruction"))) {
        const int opcode =
            AvailableOpcode(doc);
        if (opcode < 0) {
            st.action_msg =
                T("All codes of this width are in use. Free a code or increase the opcode width in System.");
        } else {
            nlohmann::json fresh_inst;
            fresh_inst["name"] = "NEW";
            fresh_inst["opcode"] = opcode;
            // Keep the encoding's leading literal in sync with the
            // opcode, as in every shipped config.
            fresh_inst["encoding"] = nlohmann::json::array({opcode});
            nlohmann::json halt_uop;
            halt_uop["action"] = "halt";
            fresh_inst["microcode"] = nlohmann::json::array({halt_uop});
            insts.push_back(fresh_inst);
            st.sel_instruction = static_cast<int>(insts.size()) - 1;
            st.ClearTextBufs();
            st.MarkDirty();
            PushUndoSnapshot(st);
        }
    }
    EndResizableColumnPair(st, "inst_list", "inst_editor");
    if (!insts.empty()) {
        st.sel_instruction = std::clamp(
            st.sel_instruction, 0, static_cast<int>(insts.size()) - 1);
        nlohmann::json &inst = insts[st.sel_instruction];
        const std::string base = "inst/" + std::to_string(st.sel_instruction);
        ImGui::TextUnformatted(inst.value("name", "?").c_str());
        if (ImGui::CollapsingHeader(T("Instruction definition"), ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::TextWrapped("%s", T("The name is what you type in a program. The opcode is the number the processor uses to recognize it."));
            if (ImGui::BeginTable("InstructionFields", 2, ImGuiTableFlags_SizingStretchSame)) {
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(T("Name"));
                ImGui::SetNextItemWidth(-FLT_MIN);
                EditJsonString(st, "##instruction_name", inst, "name", base + "/name");
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(T("Opcode"));
                ImGui::SetNextItemWidth(-FLT_MIN);
                const int old_opcode = inst.value("opcode", 0);
                EditJsonInt(st, "##instruction_opcode", inst, "opcode", 0, 0, 65535, false);
                if (inst.value("opcode", 0) != old_opcode) {
                    SyncEncodingWithOpcode(inst, inst.value("opcode", 0));
                    st.ClearTextBufs();
                    PushUndoSnapshot(st);
                }

                ImGui::TableNextColumn();
                ImGui::TextUnformatted(T("Latency (-1 = none)"));
                ImGui::SetNextItemWidth(-FLT_MIN);
                int lat = inst.value("latency", -1);
                if (ImGui::InputInt("##instruction_latency", &lat)) {
                    lat = std::clamp(lat, -1, 1000000);
                    if (lat < 0)
                        inst.erase("latency");
                    else
                        inst["latency"] = lat;
                    st.MarkDirty();
                    PushUndoSnapshot(st);
                }

                ImGui::TableNextColumn();
                ImGui::TextUnformatted(T("Latency mode"));
                HelpMarker(T("How the instruction's latency combines with its "
                             "micro-ops: dynamic adds them up, strict uses the "
                             "latency as-is, bottleneck takes the slower of "
                             "the two, additive adds the latency on top."));
                static const char *modes[] = {"dynamic", "strict", "bottleneck", "additive"};
                ImGui::SetNextItemWidth(-FLT_MIN);
                EditJsonCombo(st, "##instruction_latency_mode", inst, "latency_mode",
                              modes, 4, "dynamic");
                ImGui::EndTable();
            }
            std::string enc_text = EncodingToText(
                inst.contains("encoding") ? inst["encoding"]
                                          : nlohmann::json::array());
            ImGui::TextUnformatted(T("Encoding"));
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (InputTextBuf(st, "##instruction_encoding", base + "/encoding", enc_text)) {
                nlohmann::json parsed;
                std::string error;
                if (!ParseEncodingText(enc_text, parsed, error)) {
                    st.action_msg = error;
                    st.text_no_resync.insert(base + "/encoding");
                } else {
                    st.text_no_resync.erase(base + "/encoding");
                    inst["encoding"] = parsed;
                    // The other direction of the same invariant: the
                    // first encoding element is the opcode literal, so
                    // changing it here renumbers the opcode as well.
                    if (!parsed.empty() && parsed[0].is_number_integer()) {
                        const int enc_opcode = parsed[0].get<int>();
                        if (enc_opcode >= 0 && enc_opcode <= 65535)
                            inst["opcode"] = enc_opcode;
                    }
                    st.MarkDirty();
                }
            }
            if (ImGui::IsItemDeactivatedAfterEdit())
                PushUndoSnapshot(st);
            DrawEncodedExample(st);
            if (ImGui::CollapsingHeader(T("How encoding works"))) {
                ImGui::TextWrapped("%s", T("Encoding describes the order of bit fields in a machine instruction. "
                                           "The assembler packs them in this order and the CPU decoder reads them back."));
                ImGui::TextWrapped("%s", T("Enter comma-separated fields. The first number is the opcode and uses the "
                                           "opcode width set in System. Later numbers are fixed 4-bit values."));
                ImGui::TextWrapped("%s", T("Example: with opcode 5, encoding 5, dest, imm8 lets a load-immediate instruction "
                                           "take a destination register and an 8-bit number. For LDI R2, 42, the "
                                           "assembler writes opcode 5, the register number for R2, then the value 42."));
                ImGui::TextWrapped("%s", T("Register fields: dest, src, addr_reg. Immediate fields: imm8 and imm (8 bits), "
                                           "imm16 (16 bits), address (address-bus width), offset (8-bit signed displacement)."));
            }
        }
        if (ImGui::CollapsingHeader(T("Microcode"), ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::TextWrapped("%s", T("List the steps in execution order. Use @ for an input from the command, $ for a fixed register and # for a constant."));
            ImGui::TextDisabled("%s", T("Drag the bottom edge to resize the microcode editor."));
            const float line = ImGui::GetFrameHeightWithSpacing();
            ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, line * 7.0f),
                                                ImVec2(FLT_MAX, FLT_MAX));
            if (ImGui::BeginChild("MicrocodeEditor", ImVec2(0.0f, line * 12.0f),
                                 ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeY)) {
                if (!inst.contains("microcode"))
                    inst["microcode"] = nlohmann::json::array();
                nlohmann::json &uops = inst["microcode"];
                BeginResizableColumn(st, "uop_list", 180);
                for (size_t i = 0; i < uops.size(); ++i) {
                    const std::string label =
                        uops[i].value("action", "?") + "###uop" + std::to_string(i);
                    if (ImGui::Selectable(label.c_str(),
                                          st.sel_microop == static_cast<int>(i)))
                        st.sel_microop = static_cast<int>(i);
                }
                if (ImGui::SmallButton(T("+ Add micro-op"))) {
                    uops.push_back({{"action", "halt"}});
                    st.sel_microop = static_cast<int>(uops.size()) - 1;
                    st.ClearTextBufs();
                    st.MarkDirty();
                    PushUndoSnapshot(st);
                }
                EndResizableColumnPair(st, "uop_list", "uop_editor");
                if (!uops.empty()) {
                    st.sel_microop = std::clamp(st.sel_microop, 0,
                                                static_cast<int>(uops.size()) - 1);
                    nlohmann::json &uop = uops[st.sel_microop];
                    const std::string ubase =
                        base + "/uop/" + std::to_string(st.sel_microop);
                    static const char *actions[] = {
                        "copy", "alu", "mem_read", "mem_write", "port_read",
                        "port_write", "coproc_read", "coproc_write", "branch", "halt"};
                    const std::string old_action = uop.value("action", "halt");
                    // Label above the combo, like the argument fields below:
                    // the beside-label was clipped at the window edge.
                    ImGui::Text("%s", T("Action"));
                    EditJsonCombo(st, "##action", uop, "action", actions, 10,
                                  "halt", false);
                    const std::string action = uop.value("action", "halt");
                    if (action != old_action) {
                        // The new action needs different arguments: drop the
                        // ones that do not belong to it, and prefill any
                        // missing required argument with its first valid
                        // picker option.
                        const std::vector<MicroOpEditor::ArgSpec> specs =
                            MicroOpEditor::ArgSpecs(action);
                        std::unordered_set<std::string> keep;
                        for (const auto &s : specs)
                            keep.insert(s.key);
                        for (auto it = uop.begin(); it != uop.end();) {
                            if (it.key() != "action" && !keep.count(it.key()))
                                it = uop.erase(it);
                            else
                                ++it;
                        }
                        for (const auto &s : specs)
                            if (s.required && !uop.contains(s.key)) {
                                const std::string def =
                                    MicroOpEditor::DefaultValue(doc, inst, s);
                                if (!def.empty())
                                    uop[s.key] = def;
                            }
                        st.ClearTextBufs();
                        st.MarkDirty();
                        PushUndoSnapshot(st);
                    }
                    // Guided arguments: exactly what this action needs, each
                    // as its own picker field. No free-text box to mistype
                    // an operand reference in.
                    const std::vector<MicroOpEditor::ArgSpec> specs =
                        MicroOpEditor::ArgSpecs(action);
                    for (const auto &spec : specs)
                        EditMicroOpArg(st, doc, inst, uop, spec, ubase);
                    if (specs.empty() && action != "halt")
                        ImGui::TextDisabled("%s", T("Unknown action: pick a known action above, or edit "
                            "this micro-op in the raw JSON tab."));
                    // Arguments that are not part of this action (e.g. left
                    // over from the raw JSON tab) stay in the document but are
                    // not editable here; show them so nothing is hidden.
                    {
                        std::unordered_set<std::string> known;
                        for (const auto &s : specs)
                            known.insert(s.key);
                        for (auto it = uop.begin(); it != uop.end(); ++it)
                            if (it.key() != "action" && !known.count(it.key()))
                                ImGui::TextDisabled(
                                    T("Other argument (not used by this action): "
                                    "%s = %s"),
                                    it.key().c_str(),
                                    ConfigDiagnostics::ScalarText(it.value())
                                        .c_str());
                    }
                    if (ImGui::Button(T("Remove this micro-op"))) {
                        AskDelete(st, ConfiguratorState::DeleteKind::MicroOp,
                                  uop.value("action", "?"), st.sel_microop);
                    }
                } else {
                    ImGui::TextDisabled("%s", T("No micro-ops. An instruction needs at "
                                        "least one."));
                }
                ImGui::EndChild();
            }
            ImGui::EndChild();
        }
        if (ImGui::CollapsingHeader(T("Preview and problems"), ImGuiTreeNodeFlags_DefaultOpen)) {
            DrawInstructionPreview(doc, inst);
            ImGui::Separator();
            DrawInstructionProblems(st, doc, inst);
        }
        ImGui::Spacing();
        if (ImGui::Button(T("Remove this instruction"))) {
            AskDelete(st, ConfiguratorState::DeleteKind::Instruction,
                      inst.value("name", "?"), st.sel_instruction);
        }
        ImGui::SameLine();
        if (ImGui::Button(T("Duplicate"))) {
            DuplicateSelectedItem(st);
        }
    } else {
        ImGui::TextDisabled("%s", T("No instructions defined."));
    }
    ImGui::EndChild();
}

} // namespace ConfiguratorDetail

namespace ConfiguratorDetail {

// Scratch-style block editor for one peripheral hook (on_read,
// on_write or tick_behavior): a JSON array of AST nodes. Each node is
// a coloured, rounded block (if = orange, assign = blue, call =
// green); `if` blocks are C-shaped, their then/else lists render
// indented inside the parent block. Blocks are draggable by their
// header: reorder within a list, or drop into another list (top
// level, a then-list, an else-list); a palette at the top of each
// hook editor drags in new blocks. The drag-and-drop model (paths,
// MoveNode, InsertNode) lives in hook_editor.hpp and is unit-tested;
// the UI only records a drop in ConfiguratorState and DrawHookEditor
// applies it after drawing, so the hook array is never mutated while
// its lists are being drawn.
//
// ID safety (this used to crash with ImGui's "3 visible items with
// conflicting ID!" popup): every hook editor PushIDs its hook id, so
// the three hooks of one peripheral never share a scope, and every
// node list PushIDs its path id, so a node 0 in a then-list and a
// node 0 in an else-list under the same parent are distinct too.
// Every repeated label inside ("##type", "##up", "##down", "##drag",
// "##drop_end", "+ Add node", ...) is therefore scoped by hook +
// list + index. Text view is the existing EditJsonRaw pretty-printed
// box; if the typed text does not parse, the text is kept, the error
// is shown, and Blocks stays disabled until the JSON parses again. A
// node with an unknown type is preserved as-is and shown greyed-out
// with a hint to use Text mode.

inline void DrawHookNodeList(ConfiguratorState &st,
                             const nlohmann::json &periph,
                             nlohmann::json &nodes, const std::string &id,
                             const HookEditor::NodePath &list_path,
                             const std::string &hook_id);
inline void DrawHookNode(ConfiguratorState &st,
                         const nlohmann::json &periph, nlohmann::json &node,
                         const std::string &id,
                         const HookEditor::NodePath &node_path,
                         const std::string &hook_id, int &erase_out,
                         int &move_out);

// Scratch-style colours per node type: the block background tint and
// the header text colour. Unknown types get a grey block.
inline void HookBlockColors(const std::string &type, ImVec4 &bg,
                            ImVec4 &header) {
    if (type == "if") {
        bg = ImVec4(0.42f, 0.26f, 0.08f, 1.0f);
        header = ImVec4(1.0f, 0.65f, 0.25f, 1.0f);
    } else if (type == "call") {
        bg = ImVec4(0.08f, 0.36f, 0.16f, 1.0f);
        header = ImVec4(0.45f, 0.95f, 0.55f, 1.0f);
    } else if (type == "assign") {
        bg = ImVec4(0.10f, 0.24f, 0.46f, 1.0f);
        header = ImVec4(0.55f, 0.80f, 1.0f, 1.0f);
    } else {
        bg = ImVec4(0.25f, 0.25f, 0.25f, 1.0f);
        header = ImVec4(0.75f, 0.75f, 0.75f, 1.0f);
    }
}

// Parse a drag payload: "move\n<hook id>\n<node path>" for a moved
// block, "new\n<node type>" for a palette drag. Returns false for
// anything that is not a hook-node drag.
inline bool ParseHookDragPayload(const std::string &data, bool &is_new,
                                 std::string &hook_id,
                                 std::string &path_or_type) {
    const size_t nl1 = data.find('\n');
    if (nl1 == std::string::npos)
        return false;
    const std::string kind = data.substr(0, nl1);
    if (kind == "new") {
        is_new = true;
        hook_id.clear();
        path_or_type = data.substr(nl1 + 1);
        return !path_or_type.empty();
    }
    if (kind != "move")
        return false;
    const size_t nl2 = data.find('\n', nl1 + 1);
    if (nl2 == std::string::npos)
        return false;
    is_new = false;
    hook_id = data.substr(nl1 + 1, nl2 - nl1 - 1);
    path_or_type = data.substr(nl2 + 1);
    return !hook_id.empty() && !path_or_type.empty();
}

// Call right after the item that starts a hook-node drag (a block's
// header handle, or a palette button). `payload` is the full payload
// string; `label` is the text shown in the drag preview.
inline void HookDragSource(const std::string &payload, const char *label) {
    if (ImGui::BeginDragDropSource()) {
        ImGui::SetDragDropPayload("HOOK_NODE", payload.c_str(),
                                  payload.size() + 1);
        ImGui::Text("%s", label);
        ImGui::EndDragDropSource();
    }
}

// Call right after the item that should accept hook-node drops (a
// block, after EndChild, or a list's trailing drop zone). `index` is
// the position a drop inserts at; when `split` is true the mouse
// being in the lower half of the item moves the position one down, so
// dropping on a block inserts before or after it. While a payload
// hovers the item an insertion line is drawn at the effective edge.
// Drops from a different hook, and moves into the dragged node's own
// descendant, are not accepted at all. A drop is only recorded (into
// ConfiguratorState, applied by DrawHookEditor after drawing);
// nothing is mutated here. ImGui accepts the smallest overlapping
// target, so a nested block wins over the block it sits in.
inline void HookDropTarget(ConfiguratorState &st,
                           const std::string &hook_id,
                           const HookEditor::NodePath &list_path, int index,
                           bool split) {
    if (!ImGui::BeginDragDropTarget())
        return;
    const ImVec2 mn = ImGui::GetItemRectMin();
    const ImVec2 mx = ImGui::GetItemRectMax();
    const bool lower_half =
        split && ImGui::GetMousePos().y > (mn.y + mx.y) * 0.5f;
    const int at = lower_half ? index + 1 : index;
    const ImGuiPayload *hover = ImGui::GetDragDropPayload();
    bool acceptable = false;
    if (hover != nullptr && hover->IsDataType("HOOK_NODE")) {
        const std::string data(static_cast<const char *>(hover->Data));
        bool is_new = false;
        std::string src_hook, src_path;
        if (ParseHookDragPayload(data, is_new, src_hook, src_path)) {
            if (is_new) {
                acceptable = true;
            } else if (src_hook == hook_id) {
                HookEditor::NodePath from;
                acceptable =
                    HookEditor::ParsePath(src_path, from) &&
                    !HookEditor::MoveIsSelfTarget(from, list_path);
            }
        }
    }
    if (acceptable) {
        // AcceptBeforeDelivery makes AcceptDragDropPayload return the
        // payload while the mouse is still down, so the line shows
        // only for the smallest (winning) target; the drop is
        // recorded only on the delivery frame. The default target
        // rectangle is suppressed: the insertion line is the visual.
        if (const ImGuiPayload *pl = ImGui::AcceptDragDropPayload(
                "HOOK_NODE",
                ImGuiDragDropFlags_AcceptBeforeDelivery |
                    ImGuiDragDropFlags_AcceptNoDrawDefaultRect)) {
            const float y = lower_half ? mx.y - 2.0f : mn.y + 2.0f;
            ImGui::GetWindowDrawList()->AddLine(
                ImVec2(mn.x, y), ImVec2(mx.x, y), IM_COL32(255, 200, 40, 255),
                2.0f);
            if (pl->Delivery) {
                st.hook_drop_pending = true;
                st.hook_drop_hook_id = hook_id;
                st.hook_drop_from =
                    std::string(static_cast<const char *>(pl->Data));
                st.hook_drop_to_list = HookEditor::PathToString(list_path);
                st.hook_drop_to_index = at;
            }
        }
    }
    ImGui::EndDragDropTarget();
}

// One hook: Blocks/Text toggle, a hint about the `value` context
// variable, then either the node blocks or the raw JSON box. The
// whole editor is scoped by the hook id (see the header comment):
// this is what stops the three hooks of one peripheral from
// colliding on the toggle, "+ Add node", and node labels.
inline void DrawHookEditor(ConfiguratorState &st,
                           const nlohmann::json &periph, nlohmann::json &obj,
                           const char *key, const std::string &id,
                           const char *value_hint) {
    ImGui::PushID(id.c_str());
    ImGui::Text(T("%s (optional):"), key);
    const bool bad_json = st.text_no_resync.count(id) > 0;
    const bool not_array = obj.contains(key) && !obj[key].is_array();
    const bool forced_text = bad_json || not_array;
    const bool text_view =
        forced_text || st.hook_text_view.count(id) > 0;
    if (forced_text)
        ImGui::BeginDisabled();
    if (ImGui::SmallButton(text_view ? T("Blocks") : "Text")) {
        if (st.hook_text_view.count(id))
            st.hook_text_view.erase(id);
        else
            st.hook_text_view.insert(id);
    }
    if (forced_text)
        ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextDisabled(
        "%s", text_view
            ? T("Text view: the hook as pretty-printed JSON.")
            : T("Blocks view: drag a block by its header to move it, "
                "or drag one in from the palette."));
    ImGui::TextDisabled("%s", T(value_hint));
    if (text_view) {
        if (bad_json)
            ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.2f, 1.0f),
                               "%s", T("Blocks view is disabled until this JSON "
                               "parses again."));
        if (not_array)
            ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.2f, 1.0f),
                               "%s", T("A hook must be a JSON array of nodes."));
        EditJsonRaw(st, ("##" + std::string(key)).c_str(), obj, key, id);
    } else if (!obj.contains(key)) {
        ImGui::TextDisabled("%s", T("No nodes yet."));
        if (ImGui::SmallButton(T("+ Add node"))) {
            obj[key] = nlohmann::json::array(
                {HookEditor::DefaultNode(
                    "assign", HookEditor::AvailableTargets(periph))});
            st.ClearTextBufs();
            st.MarkDirty();
            PushUndoSnapshot(st);
        }
        ImGui::SameLine();
        if (ImGui::SmallButton(T("Insert example hook")))
            InsertExampleHook(st, obj, key);
    } else {
        // Palette: drag a type onto any list, or click to append a
        // node of that type to this hook's top-level list.
        ImGui::Text("%s", T("Palette (drag onto a list, or click to append):"));
        for (const std::string &type : HookEditor::NodeTypes()) {
            ImVec4 bg, header_col;
            HookBlockColors(type, bg, header_col);
            ImGui::PushStyleColor(ImGuiCol_Button, bg);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, header_col);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, header_col);
            if (ImGui::SmallButton(type.c_str())) {
                obj[key].push_back(HookEditor::DefaultNode(
                    type, HookEditor::AvailableTargets(periph)));
                st.ClearTextBufs();
                st.MarkDirty();
                PushUndoSnapshot(st);
            }
            ImGui::PopStyleColor(3);
            HookDragSource("new\n" + type, Tf("{} block", type).c_str());
            ImGui::SameLine();
        }
        ImGui::NewLine();
        DrawHookNodeList(st, periph, obj[key], id, {}, id);
        // Apply a drag-and-drop recorded while the list was drawing.
        // The hook array must not be mutated while its lists are
        // being drawn, so the drop is recorded in ConfiguratorState
        // and applied here, once drawing is done.
        if (st.hook_drop_pending && st.hook_drop_hook_id == id) {
            st.hook_drop_pending = false;
            bool ok = false;
            bool is_new = false;
            std::string src_hook, src_path;
            if (ParseHookDragPayload(st.hook_drop_from, is_new, src_hook,
                                     src_path)) {
                HookEditor::NodePath to_list;
                if (HookEditor::ParsePath(st.hook_drop_to_list, to_list)) {
                    if (is_new) {
                        ok = HookEditor::InsertNode(
                            obj[key], to_list, st.hook_drop_to_index,
                            HookEditor::DefaultNode(
                                src_path,
                                HookEditor::AvailableTargets(periph)));
                    } else if (src_hook == id) {
                        HookEditor::NodePath from;
                        if (HookEditor::ParsePath(src_path, from))
                            ok = HookEditor::MoveNode(
                                obj[key], from, to_list,
                                st.hook_drop_to_index);
                    }
                }
            }
            if (ok) {
                st.ClearTextBufs();
                st.MarkDirty();
                PushUndoSnapshot(st);
            }
        }
        if (ImGui::SmallButton(T("Insert example hook")))
            InsertExampleHook(st, obj, key);
    }
    ImGui::PopID();
}

// A vertical list of node blocks, each with move-up / move-down /
// remove, a trailing drop zone (dropping there appends), and a
// "+ Add node" button (new node defaults to assign). The list scopes
// itself by its path id, so a node 0 in a then-list and a node 0 in
// an else-list under the same parent never share an ImGui ID.
inline void DrawHookNodeList(ConfiguratorState &st,
                             const nlohmann::json &periph,
                             nlohmann::json &nodes, const std::string &id,
                             const HookEditor::NodePath &list_path,
                             const std::string &hook_id) {
    ImGui::PushID(id.c_str());
    int erase_idx = -1, move_idx = -1, move_dir = 0;
    for (size_t i = 0; i < nodes.size(); ++i) {
        nlohmann::json &node = nodes[i];
        ImGui::PushID(static_cast<int>(i));
        int erase = 0, move = 0;
        HookEditor::NodePath node_path = list_path;
        node_path.push_back(HookEditor::PathSeg::Index(static_cast<int>(i)));
        DrawHookNode(st, periph, node, id + "/" + std::to_string(i),
                     node_path, hook_id, erase, move);
        if (erase)
            erase_idx = static_cast<int>(i);
        if (move != 0) {
            move_idx = static_cast<int>(i);
            move_dir = move;
        }
        ImGui::PopID();
        if (i + 1 < nodes.size())
            ImGui::Separator();
    }
    if (erase_idx >= 0) {
        HookEditor::NodePath node_path = list_path;
        node_path.push_back(HookEditor::PathSeg::Index(erase_idx));
        AskDelete(st, ConfiguratorState::DeleteKind::HookNode,
                  nodes[erase_idx].value("type", "?"), erase_idx, -1, "",
                  hook_id, node_path);
    } else if (move_idx >= 0) {
        const int j = move_idx + move_dir;
        if (j >= 0 && j < static_cast<int>(nodes.size())) {
            std::swap(nodes[move_idx], nodes[j]);
            st.ClearTextBufs();
            st.MarkDirty();
            PushUndoSnapshot(st);
        }
    }
    // Trailing drop zone: dropping here appends to this list.
    const float zone_h = nodes.empty() ? 36.0f : 10.0f;
    ImGui::InvisibleButton("##drop_end",
                           ImVec2(ImGui::GetContentRegionAvail().x, zone_h));
    if (nodes.empty()) {
        const ImVec2 mn = ImGui::GetItemRectMin();
        ImGui::GetWindowDrawList()->AddText(
            ImVec2(mn.x + 6.0f, mn.y + 8.0f), IM_COL32(160, 160, 160, 255),
            T("Drop a block here, or use + Add node below."));
    }
    HookDropTarget(st, hook_id, list_path,
                   static_cast<int>(nodes.size()), false);
    if (ImGui::SmallButton(T("+ Add node"))) {
        nodes.push_back(HookEditor::DefaultNode(
            "assign", HookEditor::AvailableTargets(periph)));
        st.ClearTextBufs();
        st.MarkDirty();
        PushUndoSnapshot(st);
    }
    ImGui::PopID();
}

// One node as a Scratch-style block: a rounded, coloured child window
// with a header (type, drag handle, move-up / move-down / remove) and
// its fields inline. `if` blocks are C-shaped: their then/else node
// lists render indented inside the parent block, with an "else:"
// divider. The whole block is a drop target: dropping on its upper
// half inserts before it, on its lower half after it (the smallest
// overlapping target wins, so a nested block wins over the block it
// sits in). Changing the type rebuilds the node with that type's
// defaults; unknown types are preserved and shown greyed-out.
inline void DrawHookNode(ConfiguratorState &st,
                         const nlohmann::json &periph, nlohmann::json &node,
                         const std::string &id,
                         const HookEditor::NodePath &node_path,
                         const std::string &hook_id, int &erase_out,
                         int &move_out) {
    erase_out = 0;
    move_out = 0;
    const bool known = HookEditor::IsRepresentable(node);
    const std::string cur_type =
        node.is_object() ? node.value("type", "?") : "?";
    ImVec4 bg, header_col;
    HookBlockColors(known ? cur_type : "?", bg, header_col);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, bg);
    ImGui::PushStyleColor(
        ImGuiCol_Border,
        ImVec4(header_col.x, header_col.y, header_col.z, 0.55f));
    ImGui::BeginChild("##block", ImVec2(0, 0),
                      ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
    // Header: type, drag handle, move-up / move-down / remove.
    bool type_changed = false;
    if (known) {
        const std::vector<std::string> types = HookEditor::NodeTypes();
        int idx = 1; // assign
        for (int i = 0; i < static_cast<int>(types.size()); ++i)
            if (types[i] == cur_type)
                idx = i;
        std::vector<const char *> citems;
        for (const auto &t : types)
            citems.push_back(t.c_str());
        ImGui::SetNextItemWidth(96.0f);
        ImGui::PushStyleColor(ImGuiCol_Button, bg);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, header_col);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, header_col);
        if (ImGui::Combo("##type", &idx, citems.data(),
                         static_cast<int>(citems.size()))) {
            node = HookEditor::DefaultNode(
                types[idx], HookEditor::AvailableTargets(periph));
            st.ClearTextBufs();
            st.MarkDirty();
            PushUndoSnapshot(st);
            type_changed = true;
        }
        ImGui::PopStyleColor(3);
    } else {
        ImGui::TextColored(header_col, "%s", T("unknown"));
    }
    ImGui::SameLine();
    const float fh = ImGui::GetFrameHeight();
    const float sp = ImGui::GetStyle().ItemSpacing.x;
    const float xw = ImGui::CalcTextSize("x").x +
                     2.0f * ImGui::GetStyle().FramePadding.x;
    float drag_w = ImGui::GetContentRegionAvail().x -
                   (2.0f * (fh + sp) + (xw + sp));
    if (drag_w < 24.0f)
        drag_w = 24.0f;
    ImGui::InvisibleButton("##drag",
                           ImVec2(drag_w, ImGui::GetTextLineHeight()));
    HookDragSource("move\n" + hook_id + "\n" +
                       HookEditor::PathToString(node_path),
                   Tf("{} block", cur_type).c_str());
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T("Drag to move this block"));
    ImGui::SameLine();
    if (ImGui::ArrowButton("##up", ImGuiDir_Up))
        move_out = -1;
    ImGui::SameLine();
    if (ImGui::ArrowButton("##down", ImGuiDir_Down))
        move_out = 1;
    ImGui::SameLine();
    if (ImGui::SmallButton("x"))
        erase_out = 1;
    if (!type_changed) {
        if (!known) {
            ImGui::TextDisabled("%s", T("Unknown node type -- edit in Text mode:"));
            ImGui::TextWrapped("%s", node.dump(2).c_str());
        } else if (cur_type == "if") {
            ImGui::Text("%s", T("condition"));
            std::string cond = node.value("condition", "1");
            if (InputTextBuf(st, "##condition", id + "/condition", cond)) {
                node["condition"] = cond;
                st.MarkDirty();
            }
            if (ImGui::IsItemDeactivatedAfterEdit())
                PushUndoSnapshot(st);
            ImGui::Text("%s", T("then:"));
            ImGui::Indent();
            HookEditor::NodePath then_path = node_path;
            then_path.push_back(HookEditor::PathSeg::Key("then"));
            DrawHookNodeList(st, periph, node["then"], id + "/then",
                             then_path, hook_id);
            ImGui::Unindent();
            if (node.contains("else")) {
                ImGui::Text("%s", T("else:"));
                ImGui::Indent();
                HookEditor::NodePath else_path = node_path;
                else_path.push_back(HookEditor::PathSeg::Key("else"));
                DrawHookNodeList(st, periph, node["else"], id + "/else",
                                 else_path, hook_id);
                ImGui::Unindent();
                if (ImGui::SmallButton(T("Remove else branch"))) {
                    AskDelete(st,
                              ConfiguratorState::DeleteKind::HookElseBranch,
                              T("else branch"), -1, -1, "", hook_id, node_path);
                }
            } else if (ImGui::SmallButton(T("+ Add else branch"))) {
                node["else"] = nlohmann::json::array();
                st.ClearTextBufs();
                st.MarkDirty();
                PushUndoSnapshot(st);
            }
        } else if (cur_type == "assign") {
            const std::vector<std::string> options =
                HookEditor::AvailableTargets(periph);
            std::vector<std::string> items = options;
            items.push_back(T("Custom..."));
            const std::string cur = node.value("target", "");
            int tidx = static_cast<int>(items.size()) - 1;
            for (int i = 0; i < static_cast<int>(options.size()); ++i)
                if (options[i] == cur)
                    tidx = i;
            std::vector<const char *> titems;
            for (const auto &s : items)
                titems.push_back(s.c_str());
            ImGui::Text("%s", T("target"));
            if (ImGui::Combo("##target", &tidx, titems.data(),
                             static_cast<int>(titems.size()))) {
                node["target"] =
                    tidx < static_cast<int>(options.size())
                        ? options[tidx]
                        : "";
                st.MarkDirty();
                PushUndoSnapshot(st);
            }
            if (std::find(options.begin(), options.end(), cur) ==
                options.end()) {
                ImGui::Text("%s", T("Custom value"));
                std::string v = cur;
                if (InputTextBuf(st, "##target_custom",
                                 id + "/target_custom", v)) {
                    node["target"] = v;
                    st.MarkDirty();
                }
                if (ImGui::IsItemDeactivatedAfterEdit())
                    PushUndoSnapshot(st);
            }
            ImGui::Text("%s", T("expr"));
            std::string expr = node.value("expr", "0");
            if (InputTextBuf(st, "##expr", id + "/expr", expr)) {
                node["expr"] = expr;
                st.MarkDirty();
            }
            if (ImGui::IsItemDeactivatedAfterEdit())
                PushUndoSnapshot(st);
        } else if (cur_type == "call") {
            const std::vector<std::string> funcs = HookEditor::CallFuncs();
            const std::string cur = node.value("func", "trigger_interrupt");
            int fidx = static_cast<int>(funcs.size()); // Custom...
            for (int i = 0; i < static_cast<int>(funcs.size()); ++i)
                if (funcs[i] == cur)
                    fidx = i;
            std::vector<std::string> items = funcs;
            items.push_back(T("Custom..."));
            std::vector<const char *> fitems;
            for (const auto &s : items)
                fitems.push_back(s.c_str());
            ImGui::Text("%s", T("func"));
            if (ImGui::Combo("##func", &fidx, fitems.data(),
                             static_cast<int>(fitems.size()))) {
                const std::string next =
                    fidx < static_cast<int>(funcs.size()) ? funcs[fidx]
                                                          : "";
                node["func"] = next;
                // Pad the arguments to the new function's arity;
                // extras stay.
                const int arity = HookEditor::CallFuncArity(next);
                if (arity >= 0) {
                    if (!node.contains("args") ||
                        !node["args"].is_array())
                        node["args"] = nlohmann::json::array();
                    while (static_cast<int>(node["args"].size()) < arity)
                        node["args"].push_back("0");
                }
                st.MarkDirty();
                PushUndoSnapshot(st);
            }
            if (std::find(funcs.begin(), funcs.end(), cur) ==
                funcs.end()) {
                ImGui::Text("%s", T("Custom value"));
                std::string v = cur;
                if (InputTextBuf(st, "##func_custom", id + "/func_custom",
                                 v)) {
                    node["func"] = v;
                    st.MarkDirty();
                }
                if (ImGui::IsItemDeactivatedAfterEdit())
                    PushUndoSnapshot(st);
            }
            const int arity =
                HookEditor::CallFuncArity(node.value("func", ""));
            if (arity >= 0)
                ImGui::TextDisabled(T("%s expects %d argument(s)."),
                                    node.value("func", "").c_str(), arity);
            ImGui::Text("%s", T("args:"));
            const size_t nargs =
                (node.contains("args") && node["args"].is_array())
                    ? node["args"].size()
                    : 0;
            int erase_arg = -1;
            for (size_t j = 0; j < nargs; ++j) {
                ImGui::PushID(static_cast<int>(j));
                std::string a =
                    node["args"][j].is_string()
                        ? node["args"][j].get<std::string>()
                        : "";
                if (InputTextBuf(st, "##arg",
                                 id + "/args/" + std::to_string(j), a)) {
                    node["args"][j] = a;
                    st.MarkDirty();
                }
                if (ImGui::IsItemDeactivatedAfterEdit())
                    PushUndoSnapshot(st);
                ImGui::SameLine();
                if (ImGui::SmallButton("x"))
                    erase_arg = static_cast<int>(j);
                ImGui::PopID();
            }
            if (erase_arg >= 0) {
                AskDelete(st, ConfiguratorState::DeleteKind::HookArg,
                          Tf("argument {}", erase_arg + 1),
                          erase_arg, -1, "", hook_id, node_path);
            }
            if (ImGui::SmallButton(T("+ Add argument"))) {
                if (!node.contains("args") || !node["args"].is_array())
                    node["args"] = nlohmann::json::array({"0"});
                else
                    node["args"].push_back("0");
                st.ClearTextBufs();
                st.MarkDirty();
                PushUndoSnapshot(st);
            }
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor(2);
    // The whole block is a drop target (see HookDropTarget).
    HookDropTarget(st, hook_id, HookEditor::ParentPath(node_path),
                   node_path.back().index, true);
}


inline const char *PeripheralTypeDescription(const std::string &type) {
    if (type == "text_display")
        return T("Text display: writes send characters to the simulator's text output.");
    if (type == "grid_display")
        return T("LED grid: each address controls one LED. Writing a nonzero value turns it on.");
    if (type == "color_display")
        return T("Color display: draws pixels using the selected format and addressing mode.");
    if (type == "input")
        return T("Input: a keyboard widget in the simulator. The CPU cannot read it through memory.");
    if (type == "declarative")
        return T("Declarative device: define its registers, internal state and behavior below.");
    return T("This device type is not available in the type picker. You can inspect its settings in JSON.");
}

inline std::string PeripheralRegisterAddress(const nlohmann::json &doc,
                                              const nlohmann::json &peripheral, word_t offset) {
    word_t start = 0;
    const char *field = peripheral.contains("address") ? "address" : "address_start";
    if (!ReadConfigWord(peripheral, field, start) || offset > (~word_t{0}) - start)
        return "—";
    return FormatConfigAddress(doc, start + offset);
}

inline void DrawDisplayRegisterAddresses(const nlohmann::json &doc,
                                         const nlohmann::json &peripheral) {
    if (!ImGui::CollapsingHeader(T("Built-in display registers"), ImGuiTreeNodeFlags_DefaultOpen))
        return;
    if (ImGui::BeginTable("DisplayRegisterAddresses", 3, ImGuiTableFlags_BordersInnerH |
                                                        ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn(T("Register"), ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn(T("Register address"), ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn(T("Purpose"), ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();
        for (size_t i = 0; i < IM_ARRAYSIZE(kDisplayRegisters); ++i) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(kDisplayRegisters[i].name);
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(PeripheralRegisterAddress(doc, peripheral, i).c_str());
            ImGui::TableNextColumn();
            ImGui::TextWrapped("%s", T(kDisplayRegisters[i].purpose));
        }
        ImGui::EndTable();
    }
}

inline void DrawPeripheralsTab(ConfiguratorState &st) {
    nlohmann::json &doc = st.doc;
    if (!doc.contains("peripherals") || !doc["peripherals"].is_array())
        doc["peripherals"] = nlohmann::json::array();
    nlohmann::json &periphs = doc["peripherals"];

    BeginResizableColumn(st, "periph_list", 200);
    size_t per_shown = 0;
    for (size_t i = 0; i < periphs.size(); ++i)
        if (NameMatchesFilter(periphs[i].value("name", "?"),
                              st.filter_peripherals))
            ++per_shown;
    DrawNameFilter(st, "filter/peripherals", st.filter_peripherals, per_shown, periphs.size());
    for (size_t i = 0; i < periphs.size(); ++i) {
        if (!NameMatchesFilter(periphs[i].value("name", "?"),
                               st.filter_peripherals))
            continue;
        const std::string label = periphs[i].value("name", "?") + "###per" +
                                  std::to_string(i);
        if (ImGui::Selectable(label.c_str(),
                              st.sel_peripheral == static_cast<int>(i)))
            st.sel_peripheral = static_cast<int>(i);
    }
    const auto free = doc.contains("memory")
        ? ConfigGuide::FreeRange(doc["memory"], periphs, true) : std::nullopt;
    ImGui::BeginDisabled(!free);
    const bool add = ImGui::SmallButton(T("+ Add peripheral"));
    const bool timer = ImGui::SmallButton(T("Insert example peripheral"));
    ImGui::EndDisabled();
    if (!free)
        ImGui::TextWrapped("%s", T("Check memory size and device ranges. Each new device needs a free address."));
    if ((add || timer) && free) {
        const std::string prefix = timer ? "ExampleTimer" : "Peripheral";
        std::string name = prefix;
        for (int n = 2; std::any_of(periphs.begin(), periphs.end(), [&](const auto &p) {
                 return p.contains("name") && p["name"] == name;
             }); ++n)
            name = prefix + std::to_string(n);
        auto device = timer ? ExampleItems::ExamplePeripheral(name)
                            : nlohmann::json{{"name", name}, {"type", "text_display"}};
        // COUNT needs only one byte, even on a CPU with very little memory.
        device["address_start"] = device["address_end"] = FormatConfigAddress(doc, free->start);
        periphs.push_back(std::move(device));
        st.sel_peripheral = static_cast<int>(periphs.size()) - 1;
        st.filter_peripherals.clear();
        st.ClearTextBufs();
        st.MarkDirty();
        PushUndoSnapshot(st);
    }
    EndResizableColumnPair(st, "periph_list", "periph_editor");
    if (!periphs.empty()) {
        st.sel_peripheral = std::clamp(st.sel_peripheral, 0,
                                       static_cast<int>(periphs.size()) - 1);
        nlohmann::json &p = periphs[st.sel_peripheral];
        const std::string base = "per/" + std::to_string(st.sel_peripheral);
        ImGui::TextUnformatted(p.value("name", "?").c_str());
        if (ImGui::CollapsingHeader(T("Device and address mapping"), ImGuiTreeNodeFlags_DefaultOpen)) {
            if (ImGui::BeginTable("PeripheralFields", 2, ImGuiTableFlags_SizingStretchSame)) {
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(T("Name"));
                ImGui::SetNextItemWidth(-FLT_MIN);
                EditJsonString(st, "##device_name", p, "name", base + "/name");
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(T("Type"));
                ImGui::SetNextItemWidth(-FLT_MIN);
                static const char *types[] = {"text_display", "grid_display", "color_display",
                                              "input", "declarative"};
                const std::string old_type = p.value("type", "text_display");
                EditJsonCombo(st, "##device_type", p, "type", types, IM_ARRAYSIZE(types),
                              "text_display", false);
                const std::string type = p.value("type", "text_display");
                if (type != old_type) {
                    if (type == "grid_display")
                        p["parameters"] = {{"width", 8}, {"color", "#32FF32"}};
                    else if (type == "color_display")
                        p["parameters"] = {{"width", 8}, {"height", 8},
                                            {"format", "RGB565"}, {"mode", "pixels"}};
                    else
                        p.erase("parameters");
                    st.ClearTextBufs();
                    st.MarkDirty();
                    PushUndoSnapshot(st);
                }
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(p.contains("address") ? T("Device address") : T("Address start"));
                ImGui::SetNextItemWidth(-FLT_MIN);
                if (p.contains("address")) {
                    EditJsonWordText(st, "##device_address", p, "address", base + "/address");
                } else {
                    EditJsonWordText(st, "##device_start", p, "address_start", base + "/address_start");
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(T("Address end"));
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    EditJsonWordText(st, "##device_end", p, "address_end", base + "/address_end");
                }
                ImGui::EndTable();
            }
            if (const auto range = ConfigGuide::Bounds(p, true)) {
                for (const auto &other : periphs) {
                    if (&other == &p) continue;
                    const auto used = ConfigGuide::Bounds(other, true);
                    if (used && used->start <= range->end && range->start <= used->end)
                        ImGui::TextWrapped("%s", Tf("Address {} is also used by {}. Check which device should respond.",
                            FormatConfigAddress(doc, std::max(range->start, used->start)),
                            other.value("name", "?")).c_str());
                }
            }
            ImGui::TextWrapped("%s", PeripheralTypeDescription(p.value("type", "text_display")));
            if (p.value("type", "text_display") != "input")
                ImGui::TextWrapped("%s", T("The CPU communicates with this device through memory reads and writes. "
                                           "The address range includes both endpoints. Hex addresses start with 0x."));
        }
        const std::string type = p.value("type", "text_display");
        if ((type == "grid_display" || type == "color_display") &&
            ImGui::CollapsingHeader(T("Display settings"), ImGuiTreeNodeFlags_DefaultOpen)) {
            if (!p.contains("parameters") || !p["parameters"].is_object())
                p["parameters"] = nlohmann::json::object();
            nlohmann::json &params = p["parameters"];
            if (type == "grid_display") {
                EditJsonCompatibleInt(st, T("Width (LEDs per row)"), params, "width", 8, 1, 256);
                EditJsonString(st, T("LED color (#RRGGBB)"), params, "color", base + "/parameters/color");
                ImGui::TextWrapped("%s", T("The address range and width determine how many LED rows are available."));
            } else {
                EditJsonCompatibleInt(st, T("Width (pixels)"), params, "width", 8, 1, 256);
                EditJsonCompatibleInt(st, T("Height (pixels)"), params, "height", 8, 1, 256);
                static const char *formats[] = {"RGB332", "RGB444", "RGB565",
                                                "RGB888", "GRAY1", "GRAY2", "GRAY4", "GRAY8"};
                EditJsonCombo(st, T("Pixel format"), params, "format", formats, 8, "RGB565");
                HelpMarker(T("In RGB565, the digits give the number of bits for red, green and blue."));
                static const char *modes[] = {"pixels", "registers"};
                EditJsonCombo(st, T("Addressing mode"), params, "mode", modes, 2, "pixels");
                ImGui::TextWrapped("%s", T("Pixels mode uses one address per pixel. Registers mode uses five "
                                           "addresses for X, Y, COLOR, COLOR_HI and CMD."));
            }
            if (params.empty())
                p.erase("parameters");
        }
        if (type == "color_display" && p.contains("parameters") && p["parameters"].is_object() &&
            p["parameters"].contains("mode") && p["parameters"]["mode"] == "registers")
            DrawDisplayRegisterAddresses(doc, p);
        if (type == "declarative" && ImGui::CollapsingHeader(T("Parameters and internal state"))) {
            ImGui::TextWrapped("%s", T("Parameters describe device settings. Internal state holds values "
                                       "that the behavior can change while the CPU runs."));
            ImGui::TextUnformatted(T("Custom parameters (one per line, key = value):"));
            EditJsonKeyValueLines(st, "##params", p, "parameters", base + "/parameters", false);
            ImGui::TextUnformatted(T("Internal state (one per line, e.g. COUNT = 0):"));
            EditJsonKeyValueLines(st, "##internal", p, "internal_state", base + "/internal_state", true);
        }
        ImGui::PushID(type.c_str());
        if (ImGui::CollapsingHeader(T("Peripheral registers"),
                                    type == "declarative" ? ImGuiTreeNodeFlags_DefaultOpen : ImGuiTreeNodeFlags_None)) {
            ImGui::TextWrapped("%s", T("Register address = device start address + offset. Size is in bytes. "
                                       "Access: r = read, w = write, rw = both. Initial is the value after reset."));
            if (!p.contains("registers"))
                p["registers"] = nlohmann::json::array();
            nlohmann::json &regs = p["registers"];
            const float register_height = std::max(175.0f, ImGui::GetFrameHeightWithSpacing() * 8.0f);
            BeginResizableColumn(st, "preg_list", 180, register_height);
            for (size_t i = 0; i < regs.size(); ++i) {
                const std::string name = regs[i].value("name", "?");
                word_t offset = 0;
                const std::string address = ReadConfigWord(regs[i], "offset", offset)
                                                ? PeripheralRegisterAddress(doc, p, offset) : "—";
                const std::string label = name + "  " + address + "###preg" + std::to_string(i);
                if (ImGui::Selectable(label.c_str(), st.sel_periph_reg == static_cast<int>(i)))
                    st.sel_periph_reg = static_cast<int>(i);
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s  %s", name.c_str(), address.c_str());
            }
            if (ImGui::SmallButton(T("+ Add register"))) {
                regs.push_back({{"name", "REG"},
                                {"offset", 0},
                                {"size_bytes", 1},
                                {"access", "rw"},
                                {"initial", 0}});
                st.sel_periph_reg = static_cast<int>(regs.size()) - 1;
                st.ClearTextBufs();
                st.MarkDirty();
                PushUndoSnapshot(st);
            }
            EndResizableColumnPair(st, "preg_list", "preg_editor", register_height);
            if (!regs.empty()) {
                st.sel_periph_reg = std::clamp(
                    st.sel_periph_reg, 0, static_cast<int>(regs.size()) - 1);
                nlohmann::json &r = regs[st.sel_periph_reg];
                const std::string rbase =
                    base + "/preg/" + std::to_string(st.sel_periph_reg);
                EditJsonString(st, T("Name"), r, "name", rbase + "/name");
                EditJsonInt(st, T("Offset"), r, "offset", 0, 0, 1000000);
                word_t offset = 0;
                const std::string address = ReadConfigWord(r, "offset", offset)
                                                ? PeripheralRegisterAddress(doc, p, offset) : "—";
                ImGui::Text("%s: %s", T("Register address"), address.c_str());
                EditJsonInt(st, T("Size (bytes)"), r, "size_bytes", 1, 1, 16);
                {
                    static const char *acc[] = {"r", "w", "rw"};
                    EditJsonCombo(st, T("Access"), r, "access", acc, 3, "rw");
                }
                EditJsonWordText(st, T("Initial"), r, "initial", rbase + "/initial");
                if (ImGui::Button(T("Remove this register"))) {
                    AskDelete(st, ConfiguratorState::DeleteKind::PeriphReg,
                              r.value("name", "?"), st.sel_periph_reg);
                }
            } else {
                ImGui::TextDisabled("%s", T("No registers."));
            }
            ImGui::EndChild();

            if (!regs.empty()) {
                nlohmann::json &r = regs[st.sel_periph_reg];
                const std::string rbase = base + "/preg/" + std::to_string(st.sel_periph_reg);
                if (ImGui::CollapsingHeader(T("When the register is read"))) {
                    ImGui::TextWrapped("%s", T("Runs on a CPU read from this register in a declarative device."));
                    DrawHookEditor(st, p, r, "on_read", rbase + "/on_read", "value = current register value");
                }
                if (ImGui::CollapsingHeader(T("When the register is written"))) {
                    ImGui::TextWrapped("%s", T("Runs on a CPU write to this register in a declarative device."));
                    DrawHookEditor(st, p, r, "on_write", rbase + "/on_write", "value = written value");
                }
            }
        }
        if ((type == "declarative" || p.contains("tick_behavior")) &&
            ImGui::CollapsingHeader(T("Clock tick behavior"))) {
            ImGui::TextWrapped("%s", T("For a declarative device, these blocks run on each CPU clock cycle, "
                                       "even when the CPU does not access the device."));
            DrawHookEditor(st, p, p, "tick_behavior", base + "/tick", "no context value in tick_behavior");
        }
        ImGui::PopID();
        ImGui::Separator();
        if (ImGui::Button(T("Remove this peripheral"))) {
            AskDelete(st, ConfiguratorState::DeleteKind::Peripheral,
                      p.value("name", "?"), st.sel_peripheral);
        }
        ImGui::SameLine();
        if (ImGui::Button(T("Duplicate"))) {
            DuplicateSelectedItem(st);
        }
    } else {
        ImGui::TextDisabled("%s", T("No peripherals defined."));
    }
    ImGui::EndChild();
}

inline bool ApplyJsonDraft(ConfiguratorState &st) {
    if (!st.HasJsonDraft())
        return false;
    try {
        nlohmann::json parsed = nlohmann::json::parse(*st.json_draft);
        if (!parsed.is_object())
            throw std::invalid_argument(T("The configuration document is not a JSON object."));
        if (st.doc != parsed) {
            st.doc = std::move(parsed);
            st.MarkDirty();
            PushUndoSnapshot(st);
        }
        st.DiscardJsonDraft();
        st.ClearTextBufs();
        st.action_msg = T("Applied edited JSON.");
        return true;
    } catch (const std::exception &e) {
        st.action_msg = Tf("Invalid JSON: {}", e.what());
        return false;
    }
}

inline void DrawJsonTab(ConfiguratorState &st) {
    ImGui::TextWrapped("%s", T("Raw JSON view of the whole configuration. Edit the text and press "
        "Apply to replace the document (the other tabs then show the new "
        "values). Invalid JSON is rejected and the document is kept."));
    const std::string document_text = st.doc.dump(2);
    std::string text = st.json_draft.value_or(document_text);
    if (InputTextMultilineBuf(st, "##rawjson", ConfiguratorState::kJsonBufferKey, text,
                              ImVec2(-1, -40)))
        st.SetJsonDraft(text, document_text);
    ImGui::BeginDisabled(!st.HasJsonDraft());
    if (ImGui::Button(T("Apply JSON")))
        ApplyJsonDraft(st);
    ImGui::SameLine();
    if (ImGui::Button(T("Reload from document")))
        st.discard_json_confirm_pending = true;
    ImGui::EndDisabled();
}

// ---- Group 1 (Safety): undo/redo, delete confirmation, unsaved
// ---- changes warnings. The snapshot rule: push the document AFTER
// ---- a mutation (UndoHistory owns the current state, so undo can
// ---- put it on the redo stack); identical consecutive snapshots
// ---- are deduped inside push(), so unconditional pushes are safe.

inline void PushUndoSnapshot(ConfiguratorState &st) {
    st.history.push(st.doc);
}

inline void DoUndo(ConfiguratorState &st) {
    if (!st.RequireAppliedJsonDraft())
        return;
    const std::optional<nlohmann::json> prev = st.history.undo();
    if (!prev.has_value())
        return;
    st.doc = *prev;
    st.dirty = !st.history.isSaved(st.doc);
    ++st.doc_version;
    st.ClearTextBufs();
}

inline void DoRedo(ConfiguratorState &st) {
    if (!st.RequireAppliedJsonDraft())
        return;
    const std::optional<nlohmann::json> next = st.history.redo();
    if (!next.has_value())
        return;
    st.doc = *next;
    st.dirty = !st.history.isSaved(st.doc);
    ++st.doc_version;
    st.ClearTextBufs();
}

// Resolve a register by its editor path ("general_purpose/0",
// "special/2", optionally "/sub/<i>" repeated for nested
// sub-registers). Used to find a sub-register's parent when its
// delete is confirmed. Returns nullptr when the path is stale.
inline nlohmann::json *ResolveRegisterByPath(ConfiguratorState &st,
                                             const std::string &path) {
    std::vector<std::string> parts;
    size_t pos = 0;
    while (pos <= path.size()) {
        const size_t slash = path.find('/', pos);
        parts.push_back(path.substr(
            pos, slash == std::string::npos ? std::string::npos
                                            : slash - pos));
        if (slash == std::string::npos)
            break;
        pos = slash + 1;
    }
    if (parts.size() < 2 || !st.doc.contains("registers") ||
        !st.doc["registers"].is_object())
        return nullptr;
    nlohmann::json *cur = nullptr;
    try {
        const int idx = std::stoi(parts[1]);
        nlohmann::json &arr = st.doc["registers"][parts[0]];
        if (!arr.is_array() || idx < 0 ||
            idx >= static_cast<int>(arr.size()))
            return nullptr;
        cur = &arr[static_cast<size_t>(idx)];
        size_t i = 2;
        while (i + 1 < parts.size()) {
            if (parts[i] != "sub")
                return nullptr;
            const int sub = std::stoi(parts[i + 1]);
            if (!cur->contains("sub_registers") ||
                !(*cur)["sub_registers"].is_array() || sub < 0 ||
                sub >= static_cast<int>((*cur)["sub_registers"].size()))
                return nullptr;
            cur = &(*cur)["sub_registers"][static_cast<size_t>(sub)];
            i += 2;
        }
    } catch (...) {
        return nullptr;
    }
    return cur;
}

// Resolve a hook array by its editor id ("per/<p>/tick" or
// "per/<p>/preg/<r>/on_read|on_write"). Returns nullptr when stale.
inline nlohmann::json *ResolveHookArray(ConfiguratorState &st,
                                        const std::string &hook_id) {
    std::vector<std::string> parts;
    size_t pos = 0;
    while (pos <= hook_id.size()) {
        const size_t slash = hook_id.find('/', pos);
        parts.push_back(hook_id.substr(
            pos, slash == std::string::npos ? std::string::npos
                                            : slash - pos));
        if (slash == std::string::npos)
            break;
        pos = slash + 1;
    }
    if (parts.size() < 3 || parts[0] != "per" ||
        !st.doc.contains("peripherals") ||
        !st.doc["peripherals"].is_array())
        return nullptr;
    try {
        const int p = std::stoi(parts[1]);
        nlohmann::json &periphs = st.doc["peripherals"];
        if (p < 0 || p >= static_cast<int>(periphs.size()))
            return nullptr;
        nlohmann::json &periph = periphs[static_cast<size_t>(p)];
        if (parts.size() == 3 && parts[2] == "tick") {
            if (!periph.contains("tick_behavior"))
                return nullptr;
            return &periph["tick_behavior"];
        }
        if (parts.size() == 5 && parts[2] == "preg") {
            const int r = std::stoi(parts[3]);
            if (!periph.contains("registers") ||
                !periph["registers"].is_array())
                return nullptr;
            nlohmann::json &regs = periph["registers"];
            if (r < 0 || r >= static_cast<int>(regs.size()))
                return nullptr;
            nlohmann::json &reg = regs[static_cast<size_t>(r)];
            if (!reg.contains(parts[4]))
                return nullptr;
            return &reg[parts[4]];
        }
    } catch (...) {
        return nullptr;
    }
    return nullptr;
}

// Record a pending delete; the shared modal asks for confirmation
// and ApplyPendingDelete resolves it. `path` is the register path
// for SubRegister deletes, `hook_id` + `node_path` identify hook
// deletes; the rest use `index` (+ `group` for registers).
inline void AskDelete(ConfiguratorState &st,
                      ConfiguratorState::DeleteKind kind,
                      const std::string &name, int index, int group,
                      const std::string &path,
                      const std::string &hook_id,
                      const HookEditor::NodePath &node_path) {
    st.pending_delete_kind = kind;
    st.pending_delete_name = name;
    st.pending_delete_index = index;
    st.pending_delete_group = group;
    st.pending_delete_path = path;
    st.pending_delete_hook_id = hook_id;
    st.pending_delete_node_path = node_path;
}

// Carry out the pending delete (called from the modal's Delete
// button). Every branch re-checks its bounds, so a delete recorded
// before the document changed cannot erase the wrong item. The
// snapshot is pushed after the mutation.
inline void ApplyPendingDelete(ConfiguratorState &st) {
    using Kind = ConfiguratorState::DeleteKind;
    const Kind kind = st.pending_delete_kind;
    const int idx = st.pending_delete_index;
    nlohmann::json &doc = st.doc;
    bool done = false;
    switch (kind) {
        case Kind::Instruction: {
            if (!doc.contains("instruction_set") ||
                !doc["instruction_set"].contains("instructions") ||
                !doc["instruction_set"]["instructions"].is_array())
                break;
            nlohmann::json &insts =
                doc["instruction_set"]["instructions"];
            if (idx < 0 || idx >= static_cast<int>(insts.size()))
                break;
            insts.erase(insts.begin() + idx);
            st.sel_instruction = 0;
            done = true;
            break;
        }
        case Kind::MicroOp: {
            if (!doc.contains("instruction_set") ||
                !doc["instruction_set"].contains("instructions") ||
                !doc["instruction_set"]["instructions"].is_array())
                break;
            nlohmann::json &insts =
                doc["instruction_set"]["instructions"];
            if (st.sel_instruction < 0 ||
                st.sel_instruction >= static_cast<int>(insts.size()))
                break;
            nlohmann::json &inst = insts[st.sel_instruction];
            if (!inst.contains("microcode") ||
                !inst["microcode"].is_array())
                break;
            nlohmann::json &uops = inst["microcode"];
            if (idx < 0 || idx >= static_cast<int>(uops.size()))
                break;
            uops.erase(uops.begin() + idx);
            st.sel_microop = 0;
            done = true;
            break;
        }
        case Kind::Register: {
            const char *group = st.pending_delete_group == 0
                                    ? "general_purpose"
                                    : "special";
            if (!doc.contains("registers") ||
                !doc["registers"].contains(group))
                break;
            nlohmann::json &arr = doc["registers"][group];
            if (!arr.is_array() || idx < 0 ||
                idx >= static_cast<int>(arr.size()))
                break;
            arr.erase(arr.begin() + idx);
            st.sel_register = 0;
            done = true;
            break;
        }
        case Kind::SubRegister: {
            nlohmann::json *reg =
                ResolveRegisterByPath(st, st.pending_delete_path);
            if (!reg || !reg->contains("sub_registers") ||
                !(*reg)["sub_registers"].is_array())
                break;
            nlohmann::json &subs = (*reg)["sub_registers"];
            if (idx < 0 || idx >= static_cast<int>(subs.size()))
                break;
            subs.erase(subs.begin() + idx);
            done = true;
            break;
        }
        case Kind::Segment: {
            if (!doc.contains("memory") ||
                !doc["memory"].contains("segments") ||
                !doc["memory"]["segments"].is_array())
                break;
            nlohmann::json &segs = doc["memory"]["segments"];
            if (idx < 0 || idx >= static_cast<int>(segs.size()))
                break;
            segs.erase(segs.begin() + idx);
            st.sel_segment = 0;
            done = true;
            break;
        }
        case Kind::Flag: {
            if (!doc.contains("alu") || !doc["alu"].contains("flags") ||
                !doc["alu"]["flags"].is_array())
                break;
            nlohmann::json &flags = doc["alu"]["flags"];
            if (idx < 0 || idx >= static_cast<int>(flags.size()))
                break;
            flags.erase(flags.begin() + idx);
            st.sel_flag = 0;
            done = true;
            break;
        }
        case Kind::AluOp: {
            if (!doc.contains("alu") ||
                !doc["alu"].contains("operations") ||
                !doc["alu"]["operations"].is_array())
                break;
            nlohmann::json &ops = doc["alu"]["operations"];
            if (idx < 0 || idx >= static_cast<int>(ops.size()))
                break;
            ops.erase(ops.begin() + idx);
            st.sel_alu_op = 0;
            done = true;
            break;
        }
        case Kind::Peripheral: {
            if (!doc.contains("peripherals") ||
                !doc["peripherals"].is_array())
                break;
            nlohmann::json &periphs = doc["peripherals"];
            if (idx < 0 || idx >= static_cast<int>(periphs.size()))
                break;
            periphs.erase(periphs.begin() + idx);
            st.sel_peripheral = 0;
            done = true;
            break;
        }
        case Kind::PeriphReg: {
            if (!doc.contains("peripherals") ||
                !doc["peripherals"].is_array())
                break;
            nlohmann::json &periphs = doc["peripherals"];
            if (st.sel_peripheral < 0 ||
                st.sel_peripheral >= static_cast<int>(periphs.size()))
                break;
            nlohmann::json &periph = periphs[st.sel_peripheral];
            if (!periph.contains("registers") ||
                !periph["registers"].is_array())
                break;
            nlohmann::json &regs = periph["registers"];
            if (idx < 0 || idx >= static_cast<int>(regs.size()))
                break;
            regs.erase(regs.begin() + idx);
            st.sel_periph_reg = 0;
            done = true;
            break;
        }
        case Kind::HookNode: {
            nlohmann::json *hook =
                ResolveHookArray(st, st.pending_delete_hook_id);
            if (hook && hook->is_array() &&
                HookEditor::RemoveNode(*hook, st.pending_delete_node_path))
                done = true;
            break;
        }
        case Kind::HookArg: {
            nlohmann::json *hook =
                ResolveHookArray(st, st.pending_delete_hook_id);
            if (!hook || !hook->is_array())
                break;
            nlohmann::json *node = HookEditor::FindNode(
                *hook, st.pending_delete_node_path);
            if (!node || !node->contains("args") ||
                !(*node)["args"].is_array())
                break;
            nlohmann::json &args = (*node)["args"];
            if (idx < 0 || idx >= static_cast<int>(args.size()))
                break;
            args.erase(args.begin() + idx);
            done = true;
            break;
        }
        case Kind::HookElseBranch: {
            nlohmann::json *hook =
                ResolveHookArray(st, st.pending_delete_hook_id);
            if (!hook || !hook->is_array())
                break;
            nlohmann::json *node = HookEditor::FindNode(
                *hook, st.pending_delete_node_path);
            if (!node || !node->contains("else"))
                break;
            node->erase("else");
            done = true;
            break;
        }
        case Kind::None:
            break;
    }
    if (done) {
        st.ClearTextBufs();
        st.MarkDirty();
        PushUndoSnapshot(st);
    }
}

// Load a file (or the blank template) only after the user confirms
// when the document has unsaved changes; otherwise load at once.
inline void RequestLoad(ConfiguratorState &st,
                        const std::string &file_path) {
    if (st.HasUnsavedWork()) {
        st.pending_open_path = file_path;
        st.open_confirm_pending = true;
        return;
    }
    st.LoadFromFile(file_path);
}

inline void RequestNewTemplate(ConfiguratorState &st) {
    if (st.HasUnsavedWork()) {
        st.pending_open_path.clear();
        st.open_confirm_pending = true;
        return;
    }
    st.LoadTemplate();
}

// The three confirmation modals, rendered at the end of
// UI_Configurator. OpenPopup is called right before BeginPopupModal
// in the same frame, which is the documented way to open a modal.
inline void RenderDeleteModal(ConfiguratorState &st) {
    if (st.pending_delete_kind == ConfiguratorState::DeleteKind::None)
        return;
    ImGui::OpenPopup("###ConfirmDelete");
    if (ImGui::BeginPopupModal(T("Confirm delete###ConfirmDelete"), nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text(T("Delete %s? You can undo with Ctrl+Z."),
                    st.pending_delete_name.c_str());
        if (ImGui::Button(T("Delete"))) {
            ApplyPendingDelete(st);
            st.pending_delete_kind = ConfiguratorState::DeleteKind::None;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(T("Cancel"))) {
            st.pending_delete_kind = ConfiguratorState::DeleteKind::None;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

inline void RenderOpenConfirmModal(ConfiguratorState &st) {
    if (!st.open_confirm_pending)
        return;
    ImGui::OpenPopup("###UnsavedChanges");
    if (ImGui::BeginPopupModal(T("Unsaved changes###UnsavedChanges"), nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("%s", T("You have unsaved changes. Discard them?"));
        if (ImGui::Button(T("Discard"))) {
            st.open_confirm_pending = false;
            ImGui::CloseCurrentPopup();
            if (st.pending_open_path.empty())
                st.LoadTemplate();
            else
                st.LoadFromFile(st.pending_open_path);
        }
        ImGui::SameLine();
        if (ImGui::Button(T("Cancel"))) {
            st.open_confirm_pending = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

inline void RenderDiscardJsonModal(ConfiguratorState &st) {
    if (!st.discard_json_confirm_pending)
        return;
    ImGui::OpenPopup("###DiscardJsonDraft");
    const char *title = I18n::English()
        ? "Discard JSON draft?###DiscardJsonDraft"
        : "Zahodit rozepsaný JSON?###DiscardJsonDraft";
    if (ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped("%s", I18n::English()
            ? "Reload the current document and discard text not yet applied?"
            : "Obnovit aktuální dokument a zahodit dosud nepoužité úpravy?");
        if (ImGui::Button(T("Discard"))) {
            st.DiscardJsonDraft();
            st.discard_json_confirm_pending = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(T("Cancel"))) {
            st.discard_json_confirm_pending = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

inline void RenderQuitModal(ConfiguratorState &st) {
    if (!st.quit_requested)
        return;
    ImGui::OpenPopup("###QuitModal");
    if (ImGui::BeginPopupModal(T("Quit without saving?###QuitModal"), nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("%s", T("You have unsaved changes. Quit without saving?"));
        if (ImGui::Button(T("Quit"))) {
            st.quit_confirmed = true;
            st.quit_requested = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(T("Cancel"))) {
            st.quit_requested = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

// ---- Group 2 (Navigation): clickable problems and list filters.

// Case-insensitive substring match for list filters; an empty filter
// matches everything.
inline bool NameMatchesFilter(const std::string &name,
                              const std::string &filter) {
    if (filter.empty())
        return true;
    auto lower = [](const std::string &s) {
        std::string out = s;
        for (char &c : out)
            c = static_cast<char>(
                std::tolower(static_cast<unsigned char>(c)));
        return out;
    };
    return lower(name).find(lower(filter)) != std::string::npos;
}

// Navigate to an issue: switch to its tab (consumed next frame by
// UI_Configurator via st.goto_tab) and select its item. nav_index -1
// switches the tab only. Registers use a flattened top-level index
// (general_purpose first, then special): split it into
// (sel_group, sel_register). The ALU tab holds two lists; flags and
// operations are told apart by the "ALU / flag ..." prefix of `where`.
// Every tab's editor clamps its sel_* on draw, so an out-of-range
// nav_index is harmless.
inline void NavigateToIssue(ConfiguratorState &st,
                            const ConfigDiagnostics::Issue &issue) {
    st.goto_tab = issue.nav_tab;
    if (issue.nav_index < 0)
        return;
    if (issue.nav_tab == "Instructions") {
        st.sel_instruction = issue.nav_index;
    } else if (issue.nav_tab == "Registers") {
        int gp_count = 0;
        if (st.doc.contains("registers") &&
            st.doc["registers"].is_object() &&
            st.doc["registers"].contains("general_purpose") &&
            st.doc["registers"]["general_purpose"].is_array())
            gp_count = static_cast<int>(
                st.doc["registers"]["general_purpose"].size());
        if (issue.nav_index < gp_count) {
            st.sel_group = 0;
            st.sel_register = issue.nav_index;
        } else {
            st.sel_group = 1;
            st.sel_register = issue.nav_index - gp_count;
        }
    } else if (issue.nav_tab == "ALU") {
        if (issue.where.rfind("ALU / flag ", 0) == 0)
            st.sel_flag = issue.nav_index;
        else
            st.sel_alu_op = issue.nav_index;
    } else if (issue.nav_tab == "Peripherals") {
        st.sel_peripheral = issue.nav_index;
        // Also select the peripheral register named in `where`
        // ("Peripherals / 'P' register 'R'"), when there is one.
        const std::string marker = " register '";
        const size_t pos = issue.where.find(marker);
        if (pos != std::string::npos) {
            const size_t begin = pos + marker.size();
            const size_t end = issue.where.find('\'', begin);
            if (end != std::string::npos &&
                st.doc.contains("peripherals") &&
                st.doc["peripherals"].is_array() &&
                issue.nav_index >= 0 &&
                issue.nav_index <
                    static_cast<int>(st.doc["peripherals"].size())) {
                const std::string reg_name =
                    issue.where.substr(begin, end - begin);
                const auto &regs =
                    st.doc["peripherals"][issue.nav_index]["registers"];
                if (regs.is_array())
                    for (size_t r = 0; r < regs.size(); ++r)
                        if (regs[r].value("name", "") == reg_name) {
                            st.sel_periph_reg = static_cast<int>(r);
                            break;
                        }
            }
        }
    } else if (issue.nav_tab == "Memory") {
        st.sel_segment = issue.nav_index;
    }
}

// ---- Group 3 (Speed): duplicate, keyboard shortcuts, recent files.

// Names of the items in an array, for UniqueCopyName.
inline std::vector<std::string>
ItemNames(const nlohmann::json &arr) {
    std::vector<std::string> names;
    if (arr.is_array())
        for (const auto &it : arr)
            names.push_back(it.value("name", ""));
    return names;
}

// Duplicate the selected item in the active tab. Instructions and
// ALU operations get the first free opcode/code (reuse
// FirstFreeCode) and the instruction's encoding is synced to the new
// opcode. Returns false when nothing can be duplicated (empty list,
// full code range, or a tab with no duplicable list).
inline bool DuplicateSelectedItem(ConfiguratorState &st) {
    nlohmann::json &doc = st.doc;
    if (st.active_tab == "Instructions") {
        if (!doc.contains("instruction_set") ||
            !doc["instruction_set"].contains("instructions") ||
            !doc["instruction_set"]["instructions"].is_array())
            return false;
        nlohmann::json &insts = doc["instruction_set"]["instructions"];
        if (insts.empty() || st.sel_instruction < 0 ||
            st.sel_instruction >= static_cast<int>(insts.size()))
            return false;
        const nlohmann::json &src = insts[st.sel_instruction];
        const int code = AvailableOpcode(doc);
        if (code < 0) {
            st.action_msg =
                T("All codes of this width are in use. Free a code or increase the opcode width in System.");
            return false;
        }
        nlohmann::json copy = DuplicateItem(
            src,
            UniqueCopyName(ItemNames(insts), src.value("name", "?")));
        copy["opcode"] = code;
        SyncEncodingWithOpcode(copy, code);
        insts.push_back(copy);
        st.sel_instruction = static_cast<int>(insts.size()) - 1;
        st.ClearTextBufs();
        st.MarkDirty();
        PushUndoSnapshot(st);
        return true;
    }
    if (st.active_tab == "Registers") {
        const char *group =
            st.sel_group == 0 ? "general_purpose" : "special";
        if (!doc.contains("registers") ||
            !doc["registers"].contains(group))
            return false;
        nlohmann::json &arr = doc["registers"][group];
        if (!arr.is_array() || arr.empty() || st.sel_register < 0 ||
            st.sel_register >= static_cast<int>(arr.size()))
            return false;
        const nlohmann::json &src = arr[st.sel_register];
        nlohmann::json copy = DuplicateItem(
            src, UniqueCopyName(ItemNames(arr), src.value("name", "?")));
        arr.push_back(copy);
        st.sel_register = static_cast<int>(arr.size()) - 1;
        st.ClearTextBufs();
        st.MarkDirty();
        PushUndoSnapshot(st);
        return true;
    }
    if (st.active_tab == "ALU") {
        if (!doc.contains("alu") || !doc["alu"].contains("operations") ||
            !doc["alu"]["operations"].is_array())
            return false;
        nlohmann::json &ops = doc["alu"]["operations"];
        if (ops.empty() || st.sel_alu_op < 0 ||
            st.sel_alu_op >= static_cast<int>(ops.size()))
            return false;
        const nlohmann::json &src = ops[st.sel_alu_op];
        const int code = FirstFreeCode(ops, "code", 255);
        if (code < 0) {
            st.action_msg =
                T("No free ALU code left (0-255 are all used).");
            return false;
        }
        nlohmann::json copy = DuplicateItem(
            src, UniqueCopyName(ItemNames(ops), src.value("name", "?")));
        copy["code"] = code;
        ops.push_back(copy);
        st.sel_alu_op = static_cast<int>(ops.size()) - 1;
        st.ClearTextBufs();
        st.MarkDirty();
        PushUndoSnapshot(st);
        return true;
    }
    if (st.active_tab == "Peripherals") {
        if (!doc.contains("peripherals") ||
            !doc["peripherals"].is_array())
            return false;
        nlohmann::json &periphs = doc["peripherals"];
        if (periphs.empty() || st.sel_peripheral < 0 ||
            st.sel_peripheral >= static_cast<int>(periphs.size()))
            return false;
        const nlohmann::json &src = periphs[st.sel_peripheral];
        nlohmann::json copy = DuplicateItem(
            src,
            UniqueCopyName(ItemNames(periphs), src.value("name", "?")));
        const auto bounds = ConfigGuide::Bounds(src, true);
        const auto space = bounds && st.doc.contains("memory")
            ? ConfigGuide::FreeRange(st.doc["memory"], periphs, true,
                                     bounds->end - bounds->start + 1)
            : std::nullopt;
        if (!space) {
            st.action_msg = T("Cannot place the copy. Check device addresses and free a contiguous range of the same size.");
            return false;
        }
        if (copy.contains("address")) {
            copy["address"] = FormatConfigAddress(st.doc, space->start);
        } else {
            copy["address_start"] = FormatConfigAddress(st.doc, space->start);
            copy["address_end"] = FormatConfigAddress(st.doc, space->end);
        }
        periphs.push_back(copy);
        st.sel_peripheral = static_cast<int>(periphs.size()) - 1;
        st.ClearTextBufs();
        st.MarkDirty();
        PushUndoSnapshot(st);
        return true;
    }
    return false;
}

// Keyboard shortcuts (also Group 1's Ctrl+Z / Ctrl+Shift+Z / Ctrl+Y
// for undo/redo). Never fires while a text field is being edited
// (io.WantTextInput), so typing in a field cannot save, undo or
// duplicate by accident. Redo is checked before undo so
// Ctrl+Shift+Z cannot also match plain Ctrl+Z.
inline void HandleKeyboardShortcuts(ConfiguratorState &st) {
    ImGuiIO &io = ImGui::GetIO();
    if (io.WantTextInput)
        return;
    if (ImGui::Shortcut(ImGuiKey_S | ImGuiMod_Ctrl)) {
        if (st.path.empty())
            st.action_msg = T("No file path set. Type a path above first.");
        else if (st.SaveToFile(st.path))
            OfferDownload(st);
    }
    if (ImGui::Shortcut(ImGuiKey_Z | ImGuiMod_Ctrl | ImGuiMod_Shift) ||
        ImGui::Shortcut(ImGuiKey_Y | ImGuiMod_Ctrl)) {
        DoRedo(st);
    } else if (ImGui::Shortcut(ImGuiKey_Z | ImGuiMod_Ctrl)) {
        DoUndo(st);
    }
    if (ImGui::Shortcut(ImGuiKey_D | ImGuiMod_Ctrl))
        DuplicateSelectedItem(st);
}

// Recent files (persisted in the settings file, see
// configurator_main.cpp): one clickable button per path, on one row
// after a "Recent:" label. Loading through RequestLoad keeps the
// unsaved-changes warning.
inline void RenderRecentFiles(ConfiguratorState &st) {
    if (st.settings.recent_files.empty())
        return;
    ImGui::Text("%s", T("Recent:"));
    // RequestLoad -> AddRecent reorders settings.recent_files, so iterate a
    // copy and load after the loop (loading inside it left dangling labels).
    // "###index" keeps the widget ids unique and stable.
    const std::vector<std::string> recents = st.settings.recent_files;
    std::string clicked;
    for (size_t i = 0; i < recents.size(); ++i) {
        ImGui::SameLine();
        const std::string label = recents[i] + "###recent" + std::to_string(i);
        if (ImGui::Button(label.c_str()))
            clicked = recents[i];
    }
    ImGui::NewLine();
    if (!clicked.empty())
        RequestLoad(st, clicked);
}

// ---- Group 4 (Clarity): help markers and example inserts.

// One uniform tooltip pattern: a grey "(?)" after a field; hovering
// shows the one-sentence explanation.
inline void HelpMarker(const char *text) {
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    if (ImGui::BeginItemTooltip()) {
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30.0f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

// Insert the MathCoProcessor-style sample hook (see
// example_items.hpp): fills the hook when it is absent or empty,
// appends the sample nodes when it already has nodes.
inline void InsertExampleHook(ConfiguratorState &st, nlohmann::json &obj,
                              const char *key) {
    const nlohmann::json example = ExampleItems::ExampleHook();
    if (!obj.contains(key) || !obj[key].is_array() ||
        obj[key].empty())
        obj[key] = example;
    else
        for (const auto &node : example)
            obj[key].push_back(node);
    st.ClearTextBufs();
    st.MarkDirty();
    PushUndoSnapshot(st);
}

// Browser: a saved file lives only in the page's memory, so also offer it
// as a download. Desktop: nothing to do.
inline void OfferDownload(ConfiguratorState &st) {
#ifdef __EMSCRIPTEN__
    WebPlatform::Download(st.path);
    st.action_msg += T(" Downloading it.");
#else
    (void)st;
#endif
}

inline bool CanLaunchConfiguredSimulator(ConfiguratorState &st) {
    st.launch_message.clear();
    if (!st.RequireAppliedJsonDraft())
        return false;
    if (st.last_validated_version != st.doc_version)
        st.RefreshValidation();
    if (!st.valid) {
        st.action_msg =
            T("Cannot launch: the configuration is invalid (see above).");
        return false;
    }
    return true;
}

// Keep the transferable snapshot independent of the source document.
// The browser may refuse to open the destination or the user may cancel
// replacing it; even a successful handoff is not an explicit Save.
template <typename Transfer>
inline bool TransferConfiguratorDocument(ConfiguratorState &st, Transfer transfer) {
    if (!CanLaunchConfiguredSimulator(st))
        return false;
    const std::string filename = std::filesystem::path(st.path).filename().string();
    if (!transfer(st.doc.dump(2), filename.empty() ? "cpu.json" : filename)) {
        st.launch_message = I18n::English()
            ? "Could not open the simulator. Allow pop-ups and browser storage, or download the JSON and open it separately."
            : "Simulátor se nepodařilo otevřít. Povolte vyskakovací okna a úložiště prohlížeče nebo stáhněte JSON a otevřete jej samostatně.";
        return false;
    }
    st.launch_message = I18n::English()
        ? "Configuration transfer requested. Confirm the tab switch if the browser asks. Save the source separately."
        : "Konfigurace je připravena k předání. Pokud se prohlížeč zeptá, potvrďte přechod. Zdroj uložte samostatně.";
    return true;
}

inline void LaunchConfiguredSimulator(ConfiguratorState &st) {
#ifdef __EMSCRIPTEN__
    TransferConfiguratorDocument(st, [](const std::string &json, const std::string &name) {
        return WebPlatform::OpenOtherPage("cpu_sim", json, name);
    });
#else
    if (!CanLaunchConfiguredSimulator(st))
        return;
    if (st.path.empty()) {
        st.action_msg =
            T("Cannot launch: save the configuration to a file first.");
    } else if (st.SaveToFile(st.path)) {
        AppLauncher::LaunchSiblingApp(st.argv0.c_str(), "cpu_sim",
                                      st.path, st.launch_message);
    }
#endif
}

inline void DrawTopBar(ConfiguratorState &st) {
    if (const nlohmann::json *lock = AssignmentLock::spec(st.lock_baseline)) {
        std::string editable;
        for (const auto &p : AssignmentLock::editable_paths(st.lock_baseline))
            editable += (editable.empty() ? "" : ", ") + p;
        ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "%s", T("ASSIGNMENT MODE"));
        ImGui::SameLine();
        const std::string note = lock->contains("note") && (*lock)["note"].is_string()
                                     ? (*lock)["note"].get<std::string>()
                                     : "";
        ImGui::TextWrapped(T("%s Editable: %s"), note.c_str(),
                           editable.empty() ? T("nothing") : editable.c_str());
    }
    ImGui::Text("%s", T("File:"));
    ImGui::SameLine();
    {
        std::string path_value = st.path;
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 18.0f);
        if (InputTextBuf(st, "##path", "path", path_value))
            st.path = path_value;
    }
    ImGui::SameLine();
    if (ImGui::Button(T("Open"))) {
        RequestLoad(st, st.path);
    }
    ImGui::SameLine();
    if (ImGui::Button(T("Save"))) {
        if (st.path.empty())
            st.action_msg = T("No file path set. Type a path above first.");
        else if (st.SaveToFile(st.path))
            OfferDownload(st);
    }
    ImGui::SameLine();
    if (ImGui::Button(T("Save As"))) {
        if (st.path.empty())
            st.action_msg = T("No file path set. Type a path above first.");
        else if (st.SaveToFile(st.path))
            OfferDownload(st);
    }
#ifdef __EMSCRIPTEN__
    // Browser: open a .json from the user's computer (Open reads only the
    // page's in-memory files: the presets and what was saved here).
    ImGui::SameLine();
    if (ImGui::Button(T("Upload JSON...")))
        WebPlatform::StartUpload();
    if (const std::string uploaded = WebPlatform::TakeUpload(); !uploaded.empty())
        RequestLoad(st, uploaded);
#endif
    ImGui::SameLine();
    ImGui::BeginDisabled(st.HasJsonDraft() || !st.history.canUndo());
    if (ImGui::Button(T("Undo (Ctrl+Z)"))) {
        DoUndo(st);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(st.HasJsonDraft() || !st.history.canRedo());
    if (ImGui::Button(T("Redo (Ctrl+Y)"))) {
        DoRedo(st);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button(T("New"))) {
        RequestNewTemplate(st);
    }
    ImGui::SameLine();
    Tour::DrawReplayButton();

    RenderRecentFiles(st);

    const float presets_y0 = ImGui::GetCursorScreenPos().y;
    ImGui::Text("%s", T("Presets:"));
    ImGui::SameLine();
    static const char *presets[] = {"tiny4.json", "8bit.json",
                                    "8bit_harvard.json", "16bit.json",
                                    "16bit_lab.json"};
    for (const char *preset : presets) {
        if (ImGui::Button(preset)) {
            RequestLoad(st, ResolvePresetPath(preset));
        }
        ImGui::SameLine();
    }
    ImGui::NewLine();
    {
        const ImGuiWindow *w = ImGui::GetCurrentWindow();
        Tour::AnchorRect("#presets", ImVec2(w->Pos.x, presets_y0),
                         ImVec2(w->Pos.x + w->Size.x, ImGui::GetCursorScreenPos().y));
    }

    if (st.valid && st.problem_count == 0)
        ImGui::TextColored(ImVec4(0.3f, 0.9f, 0.3f, 1.0f), "%s",
                           st.validation_msg.c_str());
    else
        ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "%s",
                           st.validation_msg.c_str());
    ImGui::SameLine();
    if (st.HasUnsavedWork())
        ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "%s", T("(unsaved "
                                                          "changes)"));
    if (!st.action_msg.empty()) {
        ImGui::TextWrapped("%s", st.action_msg.c_str());
    }

    if (ImGui::Button(T("Export JSON"))) {
        if (!st.valid) {
            st.action_msg =
                T("Cannot export: the configuration is invalid (see above).");
        } else if (st.path.empty()) {
            st.action_msg = T(
                "Cannot export: no file path set. Type a path above first.");
        } else if (st.SaveToFile(st.path)) {
            st.action_msg = Tf("Exported JSON to {}.", st.path);
            OfferDownload(st);
        }
    }
    ImGui::SameLine();
    if (!st.launch_message.empty()) {
        ImGui::SameLine();
        ImGui::TextWrapped("%s", st.launch_message.c_str());
    }

    ImGui::SameLine();
    const char *themes[] = {T("Modern Dark"), T("Retro Amber"),
                            T("Green Phosphor"), T("Flat Classic Windows")};
    int theme_idx = static_cast<int>(st.theme);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9.0f);
    if (ImGui::Combo(T("Theme"), &theme_idx, themes, IM_ARRAYSIZE(themes))) {
        st.theme = static_cast<UITheme>(theme_idx);
        ApplyTheme(st.theme);
    }
    ImGui::SameLine();
    I18n::DrawLanguageCombo();

    ImGui::SameLine();
    static const char *scales[] = {"0.9x", "1.0x", "1.25x", "1.5x"};
    static const double scale_values[] = {0.9, 1.0, 1.25, 1.5};
    int scale_idx = 1;
    for (int i = 0; i < 4; ++i)
        if (std::abs(st.settings.ui_scale - scale_values[i]) < 0.001)
            scale_idx = i;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5.0f);
    if (ImGui::Combo(T("UI scale"), &scale_idx, scales,
                     IM_ARRAYSIZE(scales))) {
        st.settings.ui_scale = scale_values[scale_idx];
        ImGui::GetIO().FontGlobalScale =
            static_cast<float>(st.settings.ui_scale);
        if (!st.settings_path.empty())
            SaveSettings(st.settings_path, st.settings);
    }
}

inline void DrawProcessorGuide(ConfiguratorState &st) {
    if (st.guide_step < 0 || Tour::S().active) return;
    struct Stage { const char *tab, *title, *hint; };
    static constexpr Stage stages[] = {
        {"System", "Choose data and address widths", "Data width limits the values you can process. For example, 8 bits hold 0 to 255 unsigned. Address width determines how many locations you can address."},
        {"Registers", "Give values a place to live", "Add a register for calculations. Assign the program counter role to the register that points to the next command."},
        {"Memory", "Choose where the program runs", "Check that the start address is executable. With separate program and data memory, check both address spaces."},
        {"ALU", "Define calculations", "For addition, try a + b. Give the operation a name so instructions can use it. Skip this step if you need no calculations."},
        {"Instructions", "Build a command", "Choose an unused opcode. Define the inputs and the steps to perform. A command with no inputs and one halt step makes a simple first test."},
        {"Peripherals", "Connect devices (optional)", "Choose an unused address range for each device. If you have no devices, continue to the checks."},
        {"Problems", "Check and try the processor", "Open a problem to jump to its field. When the configuration is valid, use Run simulator with configuration above."}
    };
    constexpr int last = int(std::size(stages)) - 1;
    const auto &stage = stages[st.guide_step];
    ImGui::PushID("processor-guide");
    ImGui::TextWrapped("%d / %d   %s", st.guide_step + 1, last + 1, T(stage.title));
    ImGui::TextWrapped("%s", T(stage.hint));
    for (const auto &issue : st.problems) {
        if (issue.nav_tab == stage.tab) {
            ImGui::TextWrapped("%s  %s", issue.problem.c_str(), issue.fix.c_str());
            break;
        }
    }
    if (st.guide_step == last)
        ImGui::TextWrapped("%s", st.validation_msg.c_str());
    const int current = st.guide_step;
    ImGui::BeginDisabled(current == 0);
    if (ImGui::Button(T("Previous step"))) st.goto_tab = stages[--st.guide_step].tab;
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (current < last) {
        if (ImGui::Button(T("Continue guide"))) st.goto_tab = stages[++st.guide_step].tab;
        ImGui::SameLine();
    }
    if (st.active_tab != stage.tab && st.goto_tab.empty()) {
        if (ImGui::Button(T("Show this step"))) st.goto_tab = stage.tab;
        ImGui::SameLine();
    }
    if (ImGui::Button(T("Close guide"))) st.guide_step = -1;
    ImGui::PopID();
    ImGui::Separator();
}

} // namespace ConfiguratorDetail

inline void UI_Configurator(ConfiguratorState &st) {
    if (st.last_validated_version != st.doc_version)
        st.RefreshValidation();
    ImGui::Begin(I18n::Win("CPU Configurator"));
    // Fields default to ~65% of the window, far too wide for names and bus
    // widths: a fixed, readable width instead (multi-line boxes and
    // explicit SetNextItemWidth calls are unaffected).
    ImGui::PushItemWidth(ImGui::GetFontSize() * 16.0f);
    if (!st.document_type_error && !st.HasJsonDraft())
        ConfiguratorDetail::HandleKeyboardShortcuts(st);
    const float topbar_y0 = ImGui::GetCursorScreenPos().y;
    ConfiguratorDetail::DrawTopBar(st);
    // Open, undo and redo may have replaced the document in this same frame.
    if (st.last_validated_version != st.doc_version)
        st.RefreshValidation();
    const bool forms_available = !st.document_type_error && !st.HasJsonDraft();
    ImGui::Separator();
    {
        const ImGuiWindow *w = ImGui::GetCurrentWindow();
        Tour::AnchorRect("#topbar", ImVec2(w->Pos.x, topbar_y0),
                         ImVec2(w->Pos.x + w->Size.x, ImGui::GetCursorScreenPos().y));
    }
    if (forms_available)
        ConfiguratorDetail::DrawProcessorGuide(st);
    else if (st.document_type_error)
        ImGui::TextWrapped("%s", I18n::English()
            ? "This configuration cannot be read. Open Problems for details, then fix it in the JSON tab."
            : "Konfiguraci nelze načíst. Podrobnosti najdeš v záložce Problémy a chybu můžeš opravit v záložce JSON.");
    else
        ImGui::TextWrapped("%s", I18n::English()
            ? "Apply or discard the JSON draft to return to the forms."
            : "Pro návrat k formulářům použij nebo zahoď rozepsané změny JSON.");
    if (ImGui::BeginTabBar("ConfiguratorTabs")) {
        {
            const ImGuiWindow *w = ImGui::GetCurrentWindow();
            const ImRect bar = ImGui::GetCurrentTabBar()->BarRect;
            Tour::AnchorRect("#tabbar", bar.Min, bar.Max);
            Tour::AnchorRect("#tabbody", ImVec2(bar.Min.x, bar.Max.y),
                             ImVec2(w->Pos.x + w->Size.x, w->Pos.y + w->Size.y));
        }
        // A clicked problem selects its tab; the flag is consumed
        // (cleared) once that tab is open. The click takes effect on
        // the next frame, since the target tab's BeginTabItem already
        // ran this frame -- a one-frame delay, imperceptible.
        const std::string want_tab = st.goto_tab;
        const auto tab_flags = [&want_tab](const char *label) {
            return want_tab == label ? ImGuiTabItemFlags_SetSelected
                                     : ImGuiTabItemFlags_None;
        };
        if (forms_available && ImGui::BeginTabItem(T("System###tab_system"), nullptr, tab_flags("System"))) {
            if (want_tab == "System")
                st.goto_tab.clear();
            st.active_tab = "System";
            ConfiguratorDetail::DrawSystemTab(st);
            ImGui::EndTabItem();
        }
        if (forms_available && ImGui::BeginTabItem(T("Registers###tab_registers"), nullptr,
                                tab_flags("Registers"))) {
            if (want_tab == "Registers")
                st.goto_tab.clear();
            st.active_tab = "Registers";
            ConfiguratorDetail::DrawRegistersTab(st);
            ImGui::EndTabItem();
        }
        if (forms_available && ImGui::BeginTabItem(T("Memory###tab_memory"), nullptr, tab_flags("Memory"))) {
            if (want_tab == "Memory")
                st.goto_tab.clear();
            st.active_tab = "Memory";
            ConfiguratorDetail::DrawMemoryTab(st);
            ImGui::EndTabItem();
        }
        if (forms_available && ImGui::BeginTabItem("ALU", nullptr, tab_flags("ALU"))) {
            if (want_tab == "ALU")
                st.goto_tab.clear();
            st.active_tab = "ALU";
            ConfiguratorDetail::DrawAluTab(st);
            ImGui::EndTabItem();
        }
        if (forms_available && ImGui::BeginTabItem(T("Instructions###tab_instructions"), nullptr,
                                tab_flags("Instructions"))) {
            if (want_tab == "Instructions")
                st.goto_tab.clear();
            st.active_tab = "Instructions";
            ConfiguratorDetail::DrawInstructionsTab(st);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(T("Problems###tab_problems"), nullptr,
                                tab_flags("Problems"))) {
            if (want_tab == "Problems")
                st.goto_tab.clear();
            st.active_tab = "Problems";
            ConfiguratorDetail::DrawProblemsTab(st);
            ImGui::EndTabItem();
        }
        if (forms_available && ImGui::BeginTabItem(T("Peripherals###tab_peripherals"), nullptr,
                                tab_flags("Peripherals"))) {
            if (want_tab == "Peripherals")
                st.goto_tab.clear();
            st.active_tab = "Peripherals";
            ConfiguratorDetail::DrawPeripheralsTab(st);
            ImGui::EndTabItem();
        }
        const bool open_json = !forms_available && !want_tab.empty() && want_tab != "Problems";
        if (ImGui::BeginTabItem("JSON", nullptr,
                                open_json ? ImGuiTabItemFlags_SetSelected : tab_flags("JSON"))) {
            if (want_tab == "JSON" || open_json)
                st.goto_tab.clear();
            st.active_tab = "JSON";
            ConfiguratorDetail::DrawJsonTab(st);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ConfiguratorDetail::RenderDeleteModal(st);
    ConfiguratorDetail::RenderOpenConfirmModal(st);
    ConfiguratorDetail::RenderDiscardJsonModal(st);
    ConfiguratorDetail::RenderQuitModal(st);
    ImGui::PopItemWidth();
    ImGui::End();
}
