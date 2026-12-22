// Implementation of app_launcher.hpp. Kept out of the header so that
// <windows.h> (and its macros such as STRICT, which clashes with
// LatencyMode::STRICT) stays local to this file.
#include "app_launcher.hpp"

#include "i18n.hpp"
#include "web_platform.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#ifndef _WIN32
#include <csignal>
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <libproc.h> // proc_pidpath: macOS has no /proc
#endif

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

// ---- single instance ----------------------------------------------------

#ifndef __EMSCRIPTEN__
static long OwnPid() {
#ifdef _WIN32
    return static_cast<long>(GetCurrentProcessId());
#else
    return static_cast<long>(getpid());
#endif
}

// File name of the executable running as `pid`, empty when there is no such
// process (or it cannot be inspected).
static std::string ProcessImageName(long pid) {
#ifdef _WIN32
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(pid));
    if (!process)
        return "";
    char buf[MAX_PATH];
    DWORD size = MAX_PATH;
    std::string name;
    if (QueryFullProcessImageNameA(process, 0, buf, &size))
        name = std::filesystem::path(std::string(buf, size)).filename().string();
    CloseHandle(process);
    return name;
#elif defined(__APPLE__)
    char buf[PROC_PIDPATHINFO_MAXSIZE];
    const int length = proc_pidpath(static_cast<int>(pid), buf, sizeof(buf));
    if (length <= 0)
        return "";
    return std::filesystem::path(std::string(buf, static_cast<size_t>(length))).filename().string();
#else
    std::error_code ec;
    std::string path =
        std::filesystem::read_symlink("/proc/" + std::to_string(pid) + "/exe", ec).string();
    if (ec)
        return "";
    const std::string deleted = " (deleted)"; // binary rebuilt while running
    if (path.size() > deleted.size() &&
        path.compare(path.size() - deleted.size(), deleted.size(), deleted) == 0)
        path.erase(path.size() - deleted.size());
    return std::filesystem::path(path).filename().string();
#endif
}

static std::string ExeFileName(const std::string &exe_name) {
#ifdef _WIN32
    return exe_name + ".exe";
#else
    return exe_name;
#endif
}

static std::filesystem::path PidFile(const std::string &exe_name, const std::filesystem::path &dir) {
    return dir / (exe_name + ".pid");
}
#endif

std::filesystem::path InstanceDir() {
    const char *home = std::getenv("HOME");
    if (!home)
        home = std::getenv("USERPROFILE");
    return std::filesystem::path(home ? home : ".") / ".config" / "cpu_sandbox";
}

#ifndef __EMSCRIPTEN__
static std::filesystem::path g_registered_pid_file;

static std::filesystem::path FocusPath(const std::filesystem::path &dir, long pid) {
    return dir / (std::to_string(pid) + ".focus");
}

static void RemoveOwnPidFile() {
    std::ifstream in(g_registered_pid_file);
    long pid = 0;
    if (in >> pid && pid == OwnPid()) {
        in.close();
        std::error_code ec;
        std::filesystem::remove(g_registered_pid_file, ec);
        std::filesystem::remove(FocusPath(g_registered_pid_file.parent_path(), pid), ec);
    }
}
#endif

void RegisterInstance(const std::string &exe_name) {
#ifdef __EMSCRIPTEN__
    (void)exe_name;
#else
    const std::filesystem::path dir = InstanceDir();
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    g_registered_pid_file = PidFile(exe_name, dir);
    std::ofstream(g_registered_pid_file, std::ios::trunc) << OwnPid() << '\n';
    std::atexit(RemoveOwnPidFile);
#endif
}

void SetUnsavedChanges(bool dirty) {
#ifdef __EMSCRIPTEN__
    (void)dirty;
#else
    if (g_registered_pid_file.empty())
        return;
    const auto still_owns_record = [] {
        std::ifstream in(g_registered_pid_file);
        long pid = 0;
        return (in >> pid) && pid == OwnPid();
    };
    if (!still_owns_record())
        return;
    auto staged = g_registered_pid_file;
    staged += "." + std::to_string(OwnPid()) + ".tmp";
    {
        std::ofstream out(staged, std::ios::trunc);
        out << OwnPid() << '\n' << (dirty ? "dirty\n" : "");
        out.close();
        if (!out) {
            std::error_code ec;
            std::filesystem::remove(staged, ec);
            return;
        }
    }
    // Never present a temporarily empty pid file to a launcher while the
    // simulator or configurator switches between clean and dirty.
    std::error_code ec;
    if (still_owns_record()) {
        std::filesystem::rename(staged, g_registered_pid_file, ec);
        if (!ec)
            return;
    }
    std::filesystem::remove(staged, ec);
#endif
}

// True when `exe_name` has a live instance recorded in `dir` (the same check
// TerminatePrevious applies); `pid` receives it.
#ifndef __EMSCRIPTEN__
static bool RecordedInstance(const std::string &exe_name, const std::filesystem::path &dir,
                             long &pid, bool &dirty) {
    std::ifstream in(PidFile(exe_name, dir));
    std::string flag;
    pid = 0;
    if (!(in >> pid) || pid <= 0 || pid == OwnPid())
        return false;
    in >> flag;
    dirty = flag == "dirty";
    return ProcessImageName(pid) == ExeFileName(exe_name);
}
#endif

#ifndef __EMSCRIPTEN__
bool NavigateToSiblingApp(const char *argv0, const std::string &exe_name,
                          std::string &message) {
    const auto dir = InstanceDir();
    long pid;
    bool dirty;
    if (!RecordedInstance(exe_name, dir, pid, dirty))
        return LaunchSiblingApp(argv0, exe_name, "", message);

#ifdef _WIN32
    AllowSetForegroundWindow(static_cast<DWORD>(pid));
#endif
    std::ofstream request(FocusPath(dir, pid));
    if (!request) {
        message = Tf("Cannot focus {}.", exe_name);
        return false;
    }
    message.clear();
    return true;
}

bool ConsumeFocusRequest() {
    using Clock = std::chrono::steady_clock;
    static auto next_poll = Clock::time_point::min();
    const auto now = Clock::now();
    if (now < next_poll || g_registered_pid_file.empty())
        return false;
    next_poll = now + std::chrono::milliseconds(200);
    std::error_code ec;
    return std::filesystem::remove(FocusPath(g_registered_pid_file.parent_path(), OwnPid()), ec);
}

std::string FindSimulatorPreset(const char *argv0, const char *filename) {
    const auto sibling = SiblingDir(argv0);
    for (const auto &directory : {sibling, sibling.parent_path(), std::filesystem::current_path()}) {
        const auto candidate = directory / "configs" / filename;
        std::error_code ec;
        if (std::filesystem::is_regular_file(candidate, ec))
            return candidate.string();
    }
    return {};
}
#endif

bool PreviousHasUnsavedChanges(const std::string &exe_name, const std::filesystem::path &dir) {
#ifdef __EMSCRIPTEN__
    (void)exe_name;
    (void)dir;
    return false;
#else
    long pid = 0;
    bool dirty = false;
    return RecordedInstance(exe_name, dir, pid, dirty) && dirty;
#endif
}

#ifndef __EMSCRIPTEN__
static bool TerminateInstance(const std::string &exe_name, long pid) {
    if (pid <= 0 || pid == OwnPid() || ProcessImageName(pid) != ExeFileName(exe_name))
        return false;
#ifdef _WIN32
    HANDLE process = OpenProcess(PROCESS_TERMINATE, FALSE, static_cast<DWORD>(pid));
    if (!process)
        return false;
    const bool ended = TerminateProcess(process, 0) != 0;
    CloseHandle(process);
    return ended;
#else
    return kill(static_cast<pid_t>(pid), SIGTERM) == 0;
#endif
}
#endif

bool TerminatePrevious(const std::string &exe_name, const std::filesystem::path &dir) {
#ifdef __EMSCRIPTEN__
    (void)exe_name;
    (void)dir;
    return false;
#else
    long pid;
    bool dirty;
    return RecordedInstance(exe_name, dir, pid, dirty) && TerminateInstance(exe_name, pid);
#endif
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
        message = Tf("Cannot read {}.", config_path);
        return false;
    }
    std::ostringstream json;
    json << file.rdbuf();
    if (!WebPlatform::OpenOtherPage(exe_name, json.str(),
                                    std::filesystem::path(config_path).filename().string())) {
        message = I18n::English()
            ? "Cannot transfer the configuration. Allow pop-ups, check browser storage, or download the JSON."
            : "Konfiguraci nelze předat. Povolte vyskakovací okna, zkontrolujte úložiště prohlížeče nebo stáhněte JSON.";
        return false;
    }
    message = I18n::English()
        ? "Requested a configuration transfer. Confirm the tab switch if the browser asks."
        : "Konfigurace je připravena k předání. Pokud se prohlížeč zeptá, potvrďte přechod.";
    return true;
#else
    std::filesystem::path exe;
#ifdef _WIN32
    const std::string file_name = exe_name + ".exe";
#else
    const std::string &file_name = exe_name;
#endif
    if (!FindSiblingExe(argv0, file_name, exe)) {
        message = Tf("Cannot find {} next to this executable. Build it first: cmake --build "
                     "build --target {}.",
                     exe_name, exe_name);
        return false;
    }
    std::error_code ec;
    std::string launch_config;
    if (!config_path.empty()) {
        const auto absolute = std::filesystem::absolute(config_path, ec);
        launch_config = ec ? config_path : absolute.string();
    }

    // Confirmation belongs to the exact receiving process and file. A later
    // click on a different configuration/instance is not permission to end it.
    using Clock = std::chrono::steady_clock;
    struct PendingReplacement {
        std::string executable;
        std::string config;
        long pid = 0;
        Clock::time_point expires;
    };
    static PendingReplacement pending;
    const auto now = Clock::now();
    const auto dir = InstanceDir();
    long pid = 0;
    bool dirty = false;
    const bool previous = RecordedInstance(exe_name, dir, pid, dirty);
    if (previous && dirty && (pending.pid != pid || pending.executable != exe_name ||
                              pending.config != launch_config || now >= pending.expires)) {
        pending = {exe_name, launch_config, pid, now + std::chrono::seconds(30)};
        message = Tf("The open {} has unsaved changes that would be lost. Save them there "
                     "first, or click again to replace it anyway.",
                     exe_name);
        return false;
    }
    pending = {};
    const bool replaced = previous && TerminateInstance(exe_name, pid);
#ifdef _WIN32
    // No shell: CreateProcess detached, without a console window.
    std::string cmdline =
        "\"" + exe.string() + "\" \"" + launch_config + "\"";
    STARTUPINFOA si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessA(nullptr, cmdline.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW | DETACHED_PROCESS, nullptr, nullptr,
                        &si, &pi)) {
        message = Tf("Failed to launch {} (error {}).", exe_name,
                     static_cast<unsigned long>(GetLastError()));
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
#else
    const std::string command = ShellQuote(exe.string()) + " " +
                                ShellQuote(launch_config) +
                                " >/dev/null 2>&1 &";
    const int rc = std::system(command.c_str());
    if (rc != 0) {
        message = Tf("Failed to launch {} (shell returned {}).", exe_name, rc);
        return false;
    }
#endif
    if (config_path.empty()) {
        message.clear();
        return true;
    }
    message = replaced
                  ? Tf("Launched {} with {}. The previous window was closed.", exe_name,
                       launch_config)
                  : Tf("Launched {} with {}.", exe_name, launch_config);
    return true;
#endif
}

} // namespace AppLauncher
