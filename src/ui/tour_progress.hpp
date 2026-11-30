#pragma once
// Pure (no ImGui) part of the guided tour: which tours the user has finished
// or skipped, and the language they picked. Kept apart from the drawing code
// so tests can cover it.
//
// Stored as plain lines: `done=<tour id>` (one per tour) and `lang=cs|en`.
// Unknown lines are ignored. A tour id carries a version ("sim1"), so a
// rewritten tour gets a new id and is offered again.

#include <set>
#include <sstream>
#include <string>

struct TourProgress {
    std::set<std::string> done;
    bool has_lang = false; // false: the user never chose, use the locale
    bool english = false;

    bool is_done(const std::string &id) const { return done.count(id) != 0; }
};

// Locale such as "cs-CZ", "cs_CZ.UTF-8" or "en-US": Czech selects Czech,
// anything else (including an empty locale) selects English.
inline bool TourDefaultEnglish(const std::string &locale) {
    return locale.compare(0, 2, "cs") != 0;
}

inline TourProgress ParseTourProgress(const std::string &text) {
    TourProgress p;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
            line.pop_back();
        if (line.rfind("done=", 0) == 0 && line.size() > 5) {
            p.done.insert(line.substr(5));
        } else if (line == "lang=cs" || line == "lang=en") {
            p.has_lang = true;
            p.english = line == "lang=en";
        }
    }
    return p;
}

inline std::string SerializeTourProgress(const TourProgress &p) {
    std::string out;
    if (p.has_lang)
        out += p.english ? "lang=en\n" : "lang=cs\n";
    for (const std::string &id : p.done)
        out += "done=" + id + "\n";
    return out;
}
