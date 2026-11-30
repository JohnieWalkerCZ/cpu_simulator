#pragma once
// Guided tour: dims the screen, spotlights one window (or an "anchor" rect a
// panel registered) per step and explains it in a small bubble. Czech and
// English texts, switchable inside the bubble. Skipping or finishing is
// remembered (browser localStorage / ~/.config/cpu_sandbox/tour.txt) so the
// tour does not return by itself; the "Tour" button (or ?tour=1 in the
// browser) starts it again.
//
// Usage: Tour::Init(id, steps, on_tab, on_action) once; Tour::Draw() last in
// every frame; Tour::Anchor("#name") right after an item to make its rect a
// step target; Tour::DrawReplayButton() wherever the button should live.

#include "imgui.h"
#include "imgui_internal.h"
#include "tour_progress.hpp"
#include "web_platform.hpp"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace Tour {

struct Text {
    const char *cs;
    const char *en;
};

enum class Action { None, LoadSample };

struct Step {
    // nullptr: centered bubble, no spotlight. "#name": rect registered with
    // Anchor(). Anything else: the ImGui window with that name.
    const char *target;
    const char *tab; // configurator tab to open for this step, or nullptr
    Text title;
    Text body;
    Action action; // optional button inside the bubble
};

struct State {
    std::vector<Step> steps;
    std::string id;
    TourProgress progress;
    bool active = false;
    int index = 0;
    int entered_index = -1; // step whose "on enter" work has run
    int warmup_frames = 0;  // windows need a frame or two before they have a rect
    ImVec2 bubble_size = ImVec2(0, 0);
    std::string action_result; // host's feedback for the step's action button
    std::map<std::string, ImRect> anchors;
    std::function<void(const char *tab)> on_tab;
    std::function<void(Action)> on_action;
};

inline State &S() {
    static State state;
    return state;
}

// ---- persistence --------------------------------------------------------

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

inline void SaveProgress() {
    const std::string text = SerializeTourProgress(S().progress);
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

inline bool English() {
    const TourProgress &p = S().progress;
    return p.has_lang ? p.english : TourDefaultEnglish(Locale());
}

inline const char *Pick(const Text &t) { return English() ? t.en : t.cs; }
inline const char *Tr(const char *cs, const char *en) { return English() ? en : cs; }

// ---- control --------------------------------------------------------------

inline void Start() {
    State &s = S();
    s.active = true;
    s.index = 0;
    s.entered_index = -1;
}

inline void Finish() {
    State &s = S();
    s.active = false;
    s.progress.done.insert(s.id); // skipping counts: it must not nag again
    SaveProgress();
}

// Starts the tour when the user never finished or skipped it (or the page URL
// asks for it).
inline void Init(const std::string &id, std::vector<Step> steps,
                 std::function<void(const char *)> on_tab = nullptr,
                 std::function<void(Action)> on_action = nullptr) {
    State &s = S();
    s.id = id;
    s.steps = std::move(steps);
    s.on_tab = std::move(on_tab);
    s.on_action = std::move(on_action);
    s.progress = ParseTourProgress(LoadRaw());
    bool requested = false;
#ifdef __EMSCRIPTEN__
    requested = WebPlatform::TourRequestedByUrl();
#endif
    if (requested || !s.progress.is_done(id))
        Start();
}

// Remember the rect of the item just submitted as a tour target.
inline void Anchor(const char *name) {
    S().anchors[name] = ImRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
}

inline void AnchorRect(const char *name, ImVec2 min, ImVec2 max) {
    S().anchors[name] = ImRect(min, max);
}

inline void DrawReplayButton() {
    if (S().steps.empty())
        return;
    if (ImGui::SmallButton(Tr("Prohlídka", "Tour"))) {
        Start();
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", Tr("Spustit prohlídku aplikace znovu",
                                   "Start the guided tour again"));
}

// ---- drawing ----------------------------------------------------------------

// Rect of the step's target in screen space; false while it is not visible
// (not created yet, or docked behind another tab).
inline bool TargetRect(const Step &step, ImRect &out) {
    if (!step.target)
        return false;
    if (step.target[0] == '#') {
        const auto it = S().anchors.find(step.target);
        if (it == S().anchors.end())
            return false;
        out = it->second;
        return true;
    }
    const ImGuiWindow *w = ImGui::FindWindowByName(step.target);
    if (!w || !w->Active || w->Hidden || (w->DockIsActive && !w->DockTabIsVisible))
        return false;
    out = w->Rect();
    return true;
}

inline ImVec2 ClampToViewport(ImVec2 pos, ImVec2 size, const ImRect &view) {
    pos.x = ImClamp(pos.x, view.Min.x + 8.0f, ImMax(view.Min.x + 8.0f, view.Max.x - size.x - 8.0f));
    pos.y = ImClamp(pos.y, view.Min.y + 8.0f, ImMax(view.Min.y + 8.0f, view.Max.y - size.y - 8.0f));
    return pos;
}

// Next to the target if it fits in that direction, otherwise on top of it.
inline ImVec2 BubblePosition(const ImRect &target, ImVec2 size, const ImRect &view) {
    const float gap = 14.0f;
    const ImVec2 candidates[] = {
        ImVec2(target.Max.x + gap, target.Min.y),            // right
        ImVec2(target.Min.x - gap - size.x, target.Min.y),   // left
        ImVec2(target.Min.x, target.Max.y + gap),            // below
        ImVec2(target.Min.x, target.Min.y - gap - size.y),   // above
    };
    for (const ImVec2 &c : candidates)
        if (c.x >= view.Min.x && c.y >= view.Min.y && c.x + size.x <= view.Max.x &&
            c.y + size.y <= view.Max.y)
            return c;
    return ClampToViewport(ImVec2(target.Max.x - size.x - gap, target.Max.y - size.y - gap),
                           size, view);
}

inline void Draw() {
    State &s = S();
    if (!s.active || s.steps.empty())
        return;
    if (s.warmup_frames < 3) { // first frames: window rects are not valid yet
        ++s.warmup_frames;
        return;
    }
    const int count = static_cast<int>(s.steps.size());
    s.index = ImClamp(s.index, 0, count - 1);
    const Step &step = s.steps[s.index];

    if (s.entered_index != s.index) { // once per step
        s.entered_index = s.index;
        s.action_result.clear();
        if (step.tab && s.on_tab)
            s.on_tab(step.tab);
        if (step.target && step.target[0] != '#')
            ImGui::SetWindowFocus(step.target); // select its dock tab
    }

    ImGuiViewport *viewport = ImGui::GetMainViewport();
    const ImRect view(viewport->Pos,
                      ImVec2(viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y));
    ImRect target;
    const bool has_target = TargetRect(step, target);

    // Dim everything except the target (drawing only: input still reaches the
    // app, so the user can try the thing being explained).
    // A full-screen, input-less window carries the dimming, so the bubble (a
    // window brought to front after it) stays bright. The foreground draw list
    // would paint over the bubble.
    ImGui::SetNextWindowPos(viewport->Pos);
    ImGui::SetNextWindowSize(viewport->Size);
    ImGui::Begin("##tour_dim", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
                     ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBackground |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking |
                     ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
    ImDrawList *dl = ImGui::GetWindowDrawList();
    const ImU32 dim = IM_COL32(0, 0, 0, 150);
    if (has_target) {
        ImRect t(ImVec2(ImMax(target.Min.x, view.Min.x), ImMax(target.Min.y, view.Min.y)),
                 ImVec2(ImMin(target.Max.x, view.Max.x), ImMin(target.Max.y, view.Max.y)));
        dl->AddRectFilled(view.Min, ImVec2(view.Max.x, t.Min.y), dim);
        dl->AddRectFilled(ImVec2(view.Min.x, t.Max.y), view.Max, dim);
        dl->AddRectFilled(ImVec2(view.Min.x, t.Min.y), ImVec2(t.Min.x, t.Max.y), dim);
        dl->AddRectFilled(ImVec2(t.Max.x, t.Min.y), ImVec2(view.Max.x, t.Max.y), dim);
        dl->AddRect(t.Min, t.Max, IM_COL32(255, 200, 60, 255), 3.0f, 0, 2.5f);
    } else {
        dl->AddRectFilled(view.Min, view.Max, dim);
    }
    ImGui::End();

    const float font = ImGui::GetFontSize();
    const float width = font * 26.0f;
    if (has_target && s.bubble_size.x > 0) {
        ImGui::SetNextWindowPos(BubblePosition(target, s.bubble_size, view));
    } else {
        ImGui::SetNextWindowPos(ImVec2((view.Min.x + view.Max.x) * 0.5f,
                                       (view.Min.y + view.Max.y) * 0.5f),
                                ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    }
    ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0), ImVec2(width, FLT_MAX));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.10f, 0.11f, 0.15f, 0.98f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 0.78f, 0.24f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14, 12));
    ImGui::Begin("##tour", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoDocking |
                     ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoFocusOnAppearing |
                     ImGuiWindowFlags_NoNav);
    ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
    s.bubble_size = ImGui::GetWindowSize();

    // Header: step counter on the left, language switch on the right.
    ImGui::TextDisabled("%d / %d", s.index + 1, count);
    ImGui::SameLine(width - font * 5.6f);
    const bool en = English();
    if (ImGui::SmallButton(en ? "CS" : "[CS]") && en) {
        s.progress.has_lang = true;
        s.progress.english = false;
        SaveProgress();
    }
    ImGui::SameLine();
    if (ImGui::SmallButton(en ? "[EN]" : "EN") && !en) {
        s.progress.has_lang = true;
        s.progress.english = true;
        SaveProgress();
    }

    ImGui::PushTextWrapPos(width - 28.0f);
    ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.24f, 1.0f), "%s", Pick(step.title));
    ImGui::Spacing();
    ImGui::TextUnformatted(Pick(step.body));
    ImGui::PopTextWrapPos();

    if (step.action == Action::LoadSample && s.on_action) {
        ImGui::Spacing();
        if (ImGui::Button(Tr("Vložit a nahrát ukázkový program", "Load a sample program")))
            s.on_action(step.action);
        if (!s.action_result.empty()) {
            ImGui::PushTextWrapPos(width - 28.0f);
            ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "%s", s.action_result.c_str());
            ImGui::PopTextWrapPos();
        }
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::BeginDisabled(s.index == 0);
    if (ImGui::Button(Tr("Zpět", "Back")))
        --s.index;
    ImGui::EndDisabled();
    ImGui::SameLine();
    const bool last = s.index == count - 1;
    if (ImGui::Button(last ? Tr("Hotovo", "Done") : Tr("Další", "Next")) ||
        (ImGui::IsKeyPressed(ImGuiKey_RightArrow) && !ImGui::GetIO().WantTextInput)) {
        if (last)
            Finish();
        else
            ++s.index;
    }
    if (!last) {
        ImGui::SameLine();
        if (ImGui::Button(Tr("Přeskočit", "Skip")))
            Finish();
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Escape) && !ImGui::GetIO().WantTextInput)
        Finish();

    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
}

} // namespace Tour
