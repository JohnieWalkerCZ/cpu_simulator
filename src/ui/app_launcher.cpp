// Implementation of app_launcher.hpp. Kept out of the header so that
// <windows.h> (and its macros such as STRICT, which clashes with
// LatencyMode::STRICT) stays local to this file.
#include "app_launcher.hpp"

#include "web_platform.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace AppLauncher {

// Quote one shell argument with single quotes (handles embedded quotes).
static std::string ShellQuote(const std::string &value) {
    std::string out = "'";
    for (char c : value) {
        if (c == '\'')
            out += "'\\''";
        else
            out += c;
    }
    out += "'";
    return out;
}

static std::filesystem::path SiblingDir(const char *argv0) {
    std::error_code ec;
#ifdef _WIN32
    char buf[MAX_PATH];
    const DWORD n = GetModuleFileNameA(nullptr, buf, MAX_PATH);
    std::filesystem::path exe;
    if (n > 0 && n < MAX_PATH)
        exe = buf;
    else
        ec = std::make_error_code(std::errc::io_error);
#else
    std::filesystem::path exe =
        std::filesystem::read_symlink("/proc/self/exe", ec);
#endif
    if (!ec && !exe.empty() && exe.has_parent_path())
        return exe.parent_path();
    if (argv0 != nullptr && *argv0 != '\0') {
        std::filesystem::path p(argv0);
        if (p.has_parent_path() && !p.parent_path().empty())
            return p.parent_path();
    }
    return std::filesystem::current_path();
}

static bool FindSiblingExe(const char *argv0, const std::string &exe_name,
                           std::filesystem::path &out) {
    std::filesystem::path candidate = SiblingDir(argv0) / exe_name;
    if (std::filesystem::exists(candidate)) {
        out = candidate;
        return true;
    }
    candidate = std::filesystem::current_path() / exe_name;
    if (std::filesystem::exists(candidate)) {
        out = candidate;
        return true;
    }
    return false;
}

// Launch `<sibling-dir>/<exe_name> "<config_path>"` detached.
// Returns false (with `message` explaining why) when the sibling binary
// cannot be found or the shell fails to start it.
bool LaunchSiblingApp(const char *argv0, const std::string &exe_name,
                             const std::string &config_path,
                             std::string &message) {
#ifdef __EMSCRIPTEN__
    // Browser: hand the configuration to the other page (exe_name.html).
    (void)argv0;
    std::ifstream file(config_path);
    if (!file) {
        message = "Cannot read " + config_path + ".";
        return false;
    }
    std::ostringstream json;
    json << file.rdbuf();
    WebPlatform::OpenOtherPage(exe_name, json.str(),
                               std::filesystem::path(config_path).filename().string());
    message = "Opened " + exe_name + " with " + config_path + ".";
    return true;
#endif
    std::filesystem::path exe;
#ifdef _WIN32
    const std::string file_name = exe_name + ".exe";
#else
    const std::string &file_name = exe_name;
#endif
    if (!FindSiblingExe(argv0, file_name, exe)) {
        message = "Cannot find " + exe_name +
                  " next to this executable. Build it first: cmake --build "
                  "build --target " +
                  exe_name + ".";
        return false;
    }
    std::error_code ec;
    std::filesystem::path abs_config =
        std::filesystem::absolute(config_path, ec);
    if (ec)
        abs_config = config_path;
#ifdef _WIN32
    // No shell: CreateProcess detached, without a console window.
    std::string cmdline =
        "\"" + exe.string() + "\" \"" + abs_config.string() + "\"";
    STARTUPINFOA si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessA(nullptr, cmdline.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW | DETACHED_PROCESS, nullptr, nullptr,
                        &si, &pi)) {
        message = "Failed to launch " + exe_name + " (error " +
                  std::to_string(GetLastError()) + ").";
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    message = "Launched " + exe_name + " with " + abs_config.string() + ".";
    return true;
#else
    const std::string command = ShellQuote(exe.string()) + " " +
                                ShellQuote(abs_config.string()) +
                                " >/dev/null 2>&1 &";
    const int rc = std::system(command.c_str());
    if (rc != 0) {
        message = "Failed to launch " + exe_name + " (shell returned " +
                  std::to_string(rc) + ").";
        return false;
    }
    message = "Launched " + exe_name + " with " + abs_config.string() + ".";
    return true;
#endif
}

} // namespace AppLauncher
