#pragma once
// Browser (Emscripten) glue shared by cpu_sim and cpu_configurator.
// Everything here is a no-op or the desktop default outside the browser.
//
// Handing a CPU between the two pages: the page that launches the other
// stores the configuration JSON in localStorage ("cpu_sandbox_config") and
// opens the other page with ?config=@shared; that page writes it to its
// in-memory file system and loads it like any other file.

#include <SDL.h>
#include <cctype>
#include <string>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <filesystem>
#include <fstream>
#endif

namespace WebPlatform {

// GL context attributes; returns the matching GLSL version for ImGui.
inline const char *SetGLAttributes() {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);
#ifdef __EMSCRIPTEN__
    // WebGL2 = OpenGL ES 3.0.
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    return "#version 300 es";
#else
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    return "#version 130";
#endif
}

#ifdef __EMSCRIPTEN__
inline std::string RunScript(const char *script) {
    return emscripten_run_script_string(script);
}

// Configuration named by the page URL: ?config=16bit -> /configs/16bit.json,
// ?config=@shared -> the JSON the other page left in localStorage.
// Returns `fallback` when the URL names none (or an unusable name).
inline std::string StartupConfigPath(const std::string &fallback) {
    const std::string name =
        RunScript("new URLSearchParams(location.search).get('config') || ''");
    if (name == "@shared") {
        const std::string json = RunScript(
            "localStorage.getItem('cpu_sandbox_config') || ''");
        std::string file = RunScript(
            "localStorage.getItem('cpu_sandbox_config_name') || 'shared.json'");
        for (char &c : file)
            if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-' &&
                c != '.')
                c = '_';
        if (json.empty())
            return fallback;
        std::filesystem::create_directories("/shared");
        const std::string path = "/shared/" + file;
        std::ofstream(path) << json;
        return path;
    }
    if (name.empty())
        return fallback;
    for (char c : name)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-')
            return fallback;
    return "/configs/" + name + ".json";
}

// Browser storage shared by both pages (same origin), for the guided tour.
inline std::string StorageGet(const char *key) {
    return RunScript((std::string("localStorage.getItem('") + key + "') || ''").c_str());
}

inline void StorageSet(const char *key, const std::string &value) {
    EM_ASM({ try { localStorage.setItem(UTF8ToString($0), UTF8ToString($1)); } catch (e) {} },
           key, value.c_str());
}

// True when the page URL carries ?tour=1 (start page "show the tour" links).
inline bool TourRequestedByUrl() {
    return RunScript("new URLSearchParams(location.search).get('tour') || ''") == "1";
}

inline bool AdvancedModeRequestedByUrl() {
    return RunScript("new URLSearchParams(location.search).get('mode') || ''") == "advanced";
}

inline void LoadSimulatorPreset(const char *filename, bool advanced) {
    EM_ASM({
        const url = new URL("cpu_sim.html", location.href);
        url.searchParams.set("config", UTF8ToString($0).replace(/\.json$/, ""));
        if ($1) url.searchParams.set("mode", "advanced");
        location.assign(url.href);
    }, filename, advanced);
}

inline std::string BrowserLanguage() { return RunScript("navigator.language || ''"); }

// Keep the SDL window (and canvas) the size of the browser window.
inline void FollowBrowserWindowSize(SDL_Window *window) {
    const int width = EM_ASM_INT({ return window.innerWidth; });
    const int height = EM_ASM_INT({ return window.innerHeight; });
    int current_w = 0, current_h = 0;
    SDL_GetWindowSize(window, &current_w, &current_h);
    if (width != current_w || height != current_h)
        SDL_SetWindowSize(window, width, height);
}

// Name this browser tab, so the other page can reuse it instead of opening a
// new one every time ("cpu_sandbox_cpu_sim" / "cpu_sandbox_cpu_configurator").
inline void NameThisWindow(const std::string &page) {
    EM_ASM({ window.name = 'cpu_sandbox_' + UTF8ToString($0); }, page.c_str());
}

// Navigation only focuses an existing workspace. Sending a different model
// through OpenOtherPage below deliberately reloads the destination instead.
inline void NavigateTo(const char *page) {
    EM_ASM({
        const page = UTF8ToString($0);
        const url = page + '.html';
        const target = window.open("", "cpu_sandbox_" + page);
        if (!target) {
            location.href = url;
            return;
        }
        try {
            if (target.location.href === 'about:blank')
                target.location.replace(url);
        } catch (_) {
            // The named tab is currently on a different origin.
            target.location = url;
        }
        target.focus();
    }, page);
}

// Store a configuration for the other page and show it there: the tab already
// showing that page is reused (it reloads with the new configuration), so
// there is one simulator tab and one configurator tab, not a new one per
// launch. A new tab is opened when none exists (or the same tab when the
// browser blocks pop-ups).
inline void OpenOtherPage(const std::string &page, const std::string &json,
                          const std::string &file_name) {
    EM_ASM(
        {
            localStorage.setItem('cpu_sandbox_config', UTF8ToString($0));
            localStorage.setItem('cpu_sandbox_config_name', UTF8ToString($1));
            const page = UTF8ToString($2);
            const url = page + '.html?config=@shared';
            const target = window.open(url, 'cpu_sandbox_' + page);
            if (!target)
                location.href = url;
            else
                target.focus();
        },
        json.c_str(), file_name.c_str(), page.c_str());
}

// Ask the browser to confirm before this tab is closed or replaced while the
// document has unsaved changes (the other app reloading this tab counts).
inline void SetUnsavedChanges(bool dirty) {
    EM_ASM({
        window.onbeforeunload = $0 ? (e) => { e.preventDefault(); e.returnValue = ''; } : null;
    }, dirty ? 1 : 0);
}

// Offer a file from the in-memory file system as a browser download.
inline void Download(const std::string &path) {
    EM_ASM(
        {
            const path = UTF8ToString($0);
            const data = FS.readFile(path);
            const link = document.createElement('a');
            link.href = URL.createObjectURL(new Blob([data], {type : path.endsWith('.asm') ? 'text/plain' : 'application/json'}));
            link.download = path.split('/').pop();
            document.body.appendChild(link);
            link.click();
            setTimeout(() => { URL.revokeObjectURL(link.href); link.remove(); }, 1000);
        },
        path.c_str());
}

// Let the user pick a file (accept = <input accept> list); it lands in
// /uploads and its path is returned by TakeUpload() on a later frame (file
// reading is asynchronous).
inline void StartUpload(const char *accept = ".json,application/json") {
    EM_ASM({
        const input = document.createElement('input');
        input.type = 'file';
        input.accept = UTF8ToString($0);
        input.onchange = () => {
            const file = input.files[0];
            if (!file)
                return;
            file.text().then(text => {
                try { FS.mkdir('/uploads'); } catch (e) {}
                const name = file.name.replace(/[^A-Za-z0-9_.-]/g, '_');
                FS.writeFile('/uploads/' + name, text);
                Module.cpuSandboxUpload = '/uploads/' + name;
            });
        };
        input.click();
    }, accept);
}

inline std::string TakeUpload() {
    return RunScript("(() => { const p = Module.cpuSandboxUpload || ''; "
                     "Module.cpuSandboxUpload = ''; return p; })()");
}
#endif

} // namespace WebPlatform
