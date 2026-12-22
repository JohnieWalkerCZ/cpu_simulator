// Consistency of the Czech translation tables (src/ui/i18n/cs_*.hpp): every
// translation must keep what the code relies on: the ImGui "##id" suffix, the
// printf specifiers (same order) and the {} placeholders (same count).
// Explicit checks (not assert) so it also fails in Release builds.
#include "ui/i18n.hpp"
#include "ui/font_czech.hpp"
#include <iostream>
#include <set>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK_MSG(cond, key)                                                   \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::cerr << "FAILED: " #cond " for \"" << (key) << "\"\n";         \
            ++failures;                                                        \
        }                                                                      \
    } while (0)

// "%d %s ..." specifiers in order ("%%" is not one).
static std::vector<std::string> Specs(const std::string &s) {
    std::vector<std::string> out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '%')
            continue;
        if (i + 1 < s.size() && s[i + 1] == '%') {
            ++i;
            continue;
        }
        size_t j = i + 1;
        while (j < s.size() && std::string("-+ #0123456789.*lhzjt").find(s[j]) != std::string::npos)
            ++j;
        if (j < s.size())
            out.push_back(s.substr(i, j - i + 1));
        i = j;
    }
    return out;
}

static size_t Holes(const std::string &s) {
    size_t n = 0;
    for (size_t p = s.find("{}"); p != std::string::npos; p = s.find("{}", p + 2))
        ++n;
    return n;
}

static std::string IdSuffix(const std::string &s) {
    const size_t p = s.find("##");
    return p == std::string::npos ? "" : s.substr(p);
}

int main() {
    std::set<std::string> seen;
    size_t count = 0;
    for (const auto &table : I18n::AllCsTables())
        for (const I18n::Entry &e : table) {
            const std::string en = e.en, cs = e.cs;
            if (en.empty())
                continue; // placeholder rows
            ++count;
            CHECK_MSG(seen.insert(en).second, en + " (duplicate key)");
            CHECK_MSG(!cs.empty(), en);
            CHECK_MSG(IdSuffix(en) == IdSuffix(cs), en);
            CHECK_MSG(Specs(en) == Specs(cs), en);
            CHECK_MSG(Holes(en) == Holes(cs), en);
            CHECK_MSG(en != cs || en.size() < 4, en + " (untranslated)");
        }

    // Lookup behaviour: English returns the key, Czech the translation, and a
    // missing key falls back to the English text.
    I18n::EnglishFlag() = true;
    CHECK_MSG(std::string(I18n::T("no such text zz")) == "no such text zz", "fallback en");
    I18n::EnglishFlag() = false;
    CHECK_MSG(std::string(I18n::T("no such text zz")) == "no such text zz", "fallback cs");
    CHECK_MSG(I18n::Fill("a {} b {}", 1, std::string("x")) == "a 1 b x", "Fill");
    CHECK_MSG(I18n::Fill("only {}", 1, 2) == "only 1", "Fill extra arg");
    CHECK_MSG(std::string(I18n::Win("zz")) == "zz###zz", "Win");
    CHECK_MSG(std::string(I18n::WinId("zz")) == "###zz", "WinId");

    // Exercise the same atlas initialization as both GUI entry points.
    // These glyphs must be available without substituting a fallback square.
    ImGui::CreateContext();
    Fonts::AddCzechFallback();
    ImFont *font = ImGui::GetIO().Fonts->Fonts[0];
    for (float size : {13.0f, 19.5f}) {
        auto *baked = font->GetFontBaked(size);
        for (ImWchar cp : {ImWchar(0x0159), ImWchar(0x010d), ImWchar(0x017e), ImWchar(0x201e)})
            CHECK_MSG(baked->FindGlyphNoFallback(cp) != nullptr, "Czech glyph at UI scale");
    }
    ImGui::DestroyContext();

    if (failures == 0)
        std::cout << "test_i18n: OK (" << count << " translations)\n";
    return failures == 0 ? 0 : 1;
}
