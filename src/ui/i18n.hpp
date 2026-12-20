#pragma once
// UI language (English / Czech) for the whole application.
//
// Texts are written in English in the code and looked up in a Czech table at
// run time: I18n::T("Open") returns "Otevřít" when Czech is selected and the
// text itself otherwise (also when a text has no translation). The table is
// the union of the src/ui/i18n/cs_*.hpp files, keyed by the exact English
// text including any "##id" / "###id" ImGui suffix, which a translation must
// repeat unchanged (tests/test_i18n.cpp checks that, plus the printf and {}
// placeholders).
//
//   T("Save")                       fixed text, also printf formats ("%d items")
//   Tf("Flag '{}' uses bit {}", a, b)   text with {} placeholders filled in order
//
// Only user-visible wording is translated; JSON keys, mnemonics and other
// identifiers stay as they are. The selected language is stored with the tour
// progress (browser localStorage / ~/.config/cpu_sandbox/tour.txt).

#include "i18n/cs_all.hpp"
#include "imgui.h"
#include "tour_progress.hpp"
#ifdef __EMSCRIPTEN__
#include "web_platform.hpp" // browser storage; elsewhere SDL.h stays out (it renames main)
#endif
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>

namespace I18n {

// ---- selected language + stored progress (shared with the guided tour) ----

inline std::string StoragePath() {
    const char *home = std::getenv("HOME");
    if (!home)
        home = std::getenv("USERPROFILE");
    return std::string(home ? home : ".") + "/.config/cpu_sandbox/tour.txt";
}

inline std::string LoadRaw() {
#ifdef __EMSCRIPTEN__
    return WebPlatform::StorageGet("cpu_sandbox_tour");
#else
    std::ifstream in(StoragePath());
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
#endif
}

inline void SaveProgress(const TourProgress &progress) {
    const std::string text = SerializeTourProgress(progress);
#ifdef __EMSCRIPTEN__
    WebPlatform::StorageSet("cpu_sandbox_tour", text);
#else
    const std::filesystem::path path(StoragePath());
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream(path, std::ios::trunc) << text;
#endif
}

inline std::string Locale() {
#ifdef __EMSCRIPTEN__
    return WebPlatform::BrowserLanguage();
#else
    for (const char *name : {"LC_ALL", "LC_MESSAGES", "LANG"}) {
        const char *value = std::getenv(name);
        if (value && *value)
            return value;
    }
    return "";
#endif
}

// Progress (done tours + language), loaded once by Init().
inline TourProgress &Progress() {
    static TourProgress progress;
    return progress;
}

inline bool &EnglishFlag() {
    static bool english = true; // tests and tools that never call Init()
    return english;
}

inline void ApplyProgress() {
    const TourProgress &p = Progress();
    EnglishFlag() = p.has_lang ? p.english : TourDefaultEnglish(Locale());
}

// Call once at start-up, before the first frame.
inline void Init() {
    Progress() = ParseTourProgress(LoadRaw());
    ApplyProgress();
}

inline bool English() { return EnglishFlag(); }

inline void SetEnglish(bool english) {
    TourProgress &p = Progress();
    p.has_lang = true;
    p.english = english;
    EnglishFlag() = english;
    SaveProgress(p);
}

// ---- translation table ----------------------------------------------------

inline const std::unordered_map<std::string_view, const char *> &Table() {
    static const std::unordered_map<std::string_view, const char *> table = [] {
        std::unordered_map<std::string_view, const char *> t;
        for (const auto &list : AllCsTables())
            for (const Entry &e : list)
                t.emplace(e.en, e.cs);
        return t;
    }();
    return table;
}

inline const char *Lookup(const char *en) {
    const auto &table = Table();
    const auto it = table.find(en);
    return it == table.end() ? en : it->second;
}

// Fixed text (may be a printf format: the translation keeps the specifiers).
inline const char *T(const char *en) { return English() ? en : Lookup(en); }

namespace Detail {
inline void Append(std::string &out, const std::string &v) { out += v; }
inline void Append(std::string &out, const char *v) { out += v; }
inline void Append(std::string &out, std::string_view v) { out.append(v); }
template <typename N> inline void Append(std::string &out, N v) { out += std::to_string(v); }
} // namespace Detail

// Fill the {} placeholders of `text` with the arguments, in order. Extra
// placeholders stay as they are; extra arguments are ignored.
template <typename... Args> inline std::string Fill(std::string_view text, const Args &...args) {
    std::string out;
    size_t pos = 0;
    const auto next = [&](const auto &arg) {
        const size_t hole = text.find("{}", pos);
        if (hole == std::string_view::npos)
            return;
        out.append(text.substr(pos, hole - pos));
        Detail::Append(out, arg);
        pos = hole + 2;
    };
    (next(args), ...);
    out.append(text.substr(pos));
    return out;
}

// Text with {} placeholders, translated first.
template <typename... Args> inline std::string Tf(const char *en, const Args &...args) {
    return Fill(T(en), args...);
}

} // namespace I18n

namespace I18n {
// Window titles. The visible title is translated, the ID stays the English
// name ("Živý assembler###Live Assembler"), so docking and saved layouts do
// not depend on the language. Code that refers to a window by name (docking,
// focus, FindWindowByName) uses WinId(): "###Live Assembler".
inline const char *Win(const char *en, const char *id = nullptr) {
    static std::string ring[16];
    static unsigned next = 0;
    std::string &slot = ring[next++ % 16];
    slot = std::string(T(en)) + "###" + (id ? id : en);
    return slot.c_str();
}

inline const char *WinId(const char *en) {
    static std::string ring[16];
    static unsigned next = 0;
    std::string &slot = ring[next++ % 16];
    slot = std::string("###") + en;
    return slot.c_str();
}
} // namespace I18n

namespace I18n {
// Language selector: a combo box that switches the whole UI at once.
inline void DrawLanguageCombo() {
    static const char *names[] = {"Čeština", "English"};
    int index = English() ? 1 : 0;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7.0f);
    if (ImGui::Combo(T("Language"), &index, names, 2))
        SetEnglish(index == 1);
}
} // namespace I18n

// Short names for the code that draws the UI.
using I18n::T;
using I18n::Tf;
