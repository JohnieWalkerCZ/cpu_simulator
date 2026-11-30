#pragma once
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

// Assignment mode: a teacher's CPU template marks which parts a student may
// change. Everything else must stay as in the template.
//
//   "assignment_lock": {
//     "note": "Implement MUL.",
//     "editable": ["/alu/operations/2/expression"],          // JSON pointers
//     "editable_instructions": ["MUL/microcode"],            // name[/sub/path]
//     "editable_alu_operations": ["MUL_OP/expression"]       // name[/sub/path]
//   }
//
// Names are resolved to array indices in the template, so the student's
// file must keep the template's order (reordering shows up as changes).
namespace AssignmentLock {

inline const nlohmann::json *spec(const nlohmann::json &baseline) {
    if (!baseline.is_object() || !baseline.contains("assignment_lock") ||
        !baseline["assignment_lock"].is_object())
        return nullptr;
    return &baseline["assignment_lock"];
}

// JSON pointers the student may change, as "/a/b" prefixes.
inline std::vector<std::string> editable_paths(const nlohmann::json &baseline) {
    std::vector<std::string> paths;
    const nlohmann::json *lock = spec(baseline);
    if (!lock)
        return paths;
    for (const auto &path : lock->value("editable", nlohmann::json::array()))
        if (path.is_string())
            paths.push_back(path.get<std::string>());

    auto by_name = [&](const char *key, const nlohmann::json::json_pointer &list) {
        if (!baseline.contains(list) || !baseline[list].is_array())
            return;
        const auto &items = baseline[list];
        for (const auto &entry : lock->value(key, nlohmann::json::array())) {
            if (!entry.is_string())
                continue;
            const std::string text = entry.get<std::string>();
            const size_t slash = text.find('/');
            const std::string name = text.substr(0, slash);
            const std::string sub = slash == std::string::npos ? "" : text.substr(slash);
            for (size_t i = 0; i < items.size(); ++i)
                if (items[i].is_object() && items[i].value("name", "") == name)
                    paths.push_back(list.to_string() + "/" + std::to_string(i) + sub);
        }
    };
    by_name("editable_instructions", nlohmann::json::json_pointer("/instruction_set/instructions"));
    by_name("editable_alu_operations", nlohmann::json::json_pointer("/alu/operations"));
    return paths;
}

// Leaf paths that differ between `baseline` and `current` outside the
// editable parts (at most `limit`). Empty when the baseline has no lock.
inline std::vector<std::string> locked_changes(const nlohmann::json &baseline,
                                               const nlohmann::json &current,
                                               size_t limit = 20) {
    std::vector<std::string> changes;
    if (!spec(baseline))
        return changes;
    const std::vector<std::string> editable = editable_paths(baseline);
    auto allowed = [&](const std::string &path) {
        for (const auto &prefix : editable)
            if (path == prefix ||
                (path.size() > prefix.size() && path.compare(0, prefix.size(), prefix) == 0 &&
                 path[prefix.size()] == '/'))
                return true;
        return false;
    };

    const nlohmann::json a = baseline.flatten();
    const nlohmann::json b = current.is_object() ? current.flatten() : nlohmann::json::object();
    auto note = [&](const std::string &path) {
        if (changes.size() < limit && !allowed(path))
            changes.push_back(path);
    };
    for (const auto &[path, value] : a.items())
        if (!b.contains(path) || b[path] != value)
            note(path);
    for (const auto &[path, value] : b.items())
        if (!a.contains(path))
            note(path);
    return changes;
}

} // namespace AssignmentLock
