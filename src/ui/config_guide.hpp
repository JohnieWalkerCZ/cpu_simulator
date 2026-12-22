#pragma once
#include "core/wide_int.hpp"
#include <algorithm>
#include <nlohmann/json.hpp>
#include <optional>
#include <vector>

namespace ConfigGuide {
using Json = nlohmann::json;

struct Range {
    word_t start, end;
};

inline std::optional<word_t> Number(const Json &obj, const char *key) {
    if (!obj.contains(key)) return {};
    const auto &v = obj[key];
    if (!v.is_string() && !v.is_number_integer()) return {};
    const auto text = v.is_string() ? v.get<std::string>() : v.dump();
    if (text.empty() || text.front() == '-') return {};
    try {
        return parse_word(text);
    } catch (const std::exception &) {
        return {};
    }
}

inline std::optional<Range> Bounds(const Json &item, bool device) {
    if (device && item.contains("address")) {
        if (auto address = Number(item, "address")) return Range{*address, *address};
        return {};
    }
    const auto start = Number(item, device ? "address_start" : "start");
    const auto end = Number(item, device ? "address_end" : "end");
    if (!start || !end || *end < *start) return {};
    return Range{*start, *end};
}

// Use the first gap for segments and the highest available addresses for
// devices, leaving low addresses available for program code.
inline std::optional<Range> FreeRange(const Json &memory, const Json &items,
                                      bool device, word_t count = 1) {
    const auto size = Number(memory, "size");
    if (!size || !*size || !count) return {};
    std::vector<Range> used;
    for (const auto &item : items) {
        auto range = Bounds(item, device);
        if (!range || range->end >= *size) return {};
        used.push_back(*range);
    }
    std::sort(used.begin(), used.end(), [](Range a, Range b) { return a.start < b.start; });
    word_t cursor = 0;
    std::optional<Range> result;
    auto gap = [&](word_t limit) {
        if (limit > cursor && limit - cursor >= count && (device || !result))
            result = Range{device ? limit - count : cursor, limit - 1};
    };
    for (const auto &r : used) {
        gap(r.start);
        cursor = std::max(cursor, r.end + 1);
    }
    gap(*size);
    return result;
}

inline std::string Users(const Json &items, const Json &name, bool flag) {
    std::string names;
    for (const auto &item : items) {
        if (!item.contains("name") || !item["name"].is_string() || !name.is_string()) continue;
        bool uses = false;
        if (flag) {
            uses = item.contains("flag_rules") && item["flag_rules"].contains(name.get<std::string>());
        } else if (item.contains("microcode")) {
            for (const auto &step : item["microcode"])
                if (step.contains("action") && step["action"] == "alu" &&
                    step.contains("op") && step["op"] == name) uses = true;
        }
        if (uses) {
            if (!names.empty()) names += ", ";
            names += item["name"].get<std::string>();
        }
    }
    return names;
}
} // namespace ConfigGuide
