// Single-instance helper (src/ui/app_launcher.cpp): TerminatePrevious ends the
// recorded process only when it really is the named executable. POSIX only;
// the Windows variant is exercised by the CI build.
#include "ui/app_launcher.hpp"
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>

#ifndef _WIN32
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;

static int failures = 0;
#define CHECK(cond)                                                            \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::cerr << "FAILED: " #cond " (line " << __LINE__ << ")\n";      \
            ++failures;                                                        \
        }                                                                      \
    } while (0)

static pid_t started[8];
static int started_count = 0;

static pid_t StartSleep() {
    char arg0[] = "sleep", arg1[] = "30";
    char *args[] = {arg0, arg1, nullptr};
    pid_t pid = 0;
    posix_spawnp(&pid, "sleep", nullptr, nullptr, args, environ);
    if (started_count < 8)
        started[started_count++] = pid;
    return pid;
}

static bool ExitedSoon(pid_t pid) {
    for (int i = 0; i < 50; ++i) {
        int status = 0;
        if (waitpid(pid, &status, WNOHANG) == pid)
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return false;
}

int main() {
    const auto dir = std::filesystem::temp_directory_path() /
        ("cpu_sandbox_launcher_test_" + std::to_string(getpid()));
    std::filesystem::create_directories(dir);

    // No pid file: nothing to end.
    CHECK(!AppLauncher::TerminatePrevious("sleep", dir));

    // A pid file whose process has another name is stale: it must survive.
    pid_t victim = StartSleep();
    std::ofstream(dir / "not_sleep.pid") << victim << '\n';
    CHECK(!AppLauncher::TerminatePrevious("not_sleep", dir));
    int status = 0;
    CHECK(waitpid(victim, &status, WNOHANG) == 0); // still running

    // Matching name: ended.
    std::ofstream(dir / "sleep.pid") << victim << '\n';
    CHECK(AppLauncher::TerminatePrevious("sleep", dir));
    CHECK(ExitedSoon(victim));

    // Unsaved-changes flag: only reported for a live, matching process.
    pid_t other = StartSleep();
    std::ofstream(dir / "sleep.pid") << other << "\ndirty\n";
    CHECK(AppLauncher::PreviousHasUnsavedChanges("sleep", dir));
    std::ofstream(dir / "sleep.pid") << other << '\n';
    CHECK(!AppLauncher::PreviousHasUnsavedChanges("sleep", dir));
    std::ofstream(dir / "other_name.pid") << other << "\ndirty\n";
    CHECK(!AppLauncher::PreviousHasUnsavedChanges("other_name", dir));
    kill(other, SIGTERM);
    CHECK(ExitedSoon(other));

    // Our own pid is never ended.
    std::ofstream(dir / "self.pid") << getpid() << '\n';
    CHECK(!AppLauncher::TerminatePrevious("self", dir));

    // Garbage content.
    std::ofstream(dir / "junk.pid") << "hello\n";
    CHECK(!AppLauncher::TerminatePrevious("junk", dir));

    // A replacement warning must bind to the actual recipient and config,
    // not to any subsequent click on the same kind of application.
    const auto original_cwd = std::filesystem::current_path();
    CHECK(setenv("HOME", dir.c_str(), 1) == 0);
    std::filesystem::current_path(dir);
    std::filesystem::create_directories(AppLauncher::InstanceDir());
    const auto pid_file = AppLauncher::InstanceDir() / "sleep.pid";
    std::ofstream(dir / "sleep") << "#!/bin/sh\nexit 0\n";
    std::filesystem::permissions(dir / "sleep", std::filesystem::perms::owner_all);
    const pid_t first_run = StartSleep();
    std::ofstream(pid_file) << first_run << "\ndirty\n";
    std::string message;
    CHECK(!AppLauncher::LaunchSiblingApp(nullptr, "sleep", "a.json", message));
    CHECK(waitpid(first_run, &status, WNOHANG) == 0);
    CHECK(!AppLauncher::LaunchSiblingApp(nullptr, "sleep", "b.json", message));
    CHECK(waitpid(first_run, &status, WNOHANG) == 0);
    const pid_t second_run = StartSleep();
    std::ofstream(pid_file) << second_run << "\ndirty\n";
    CHECK(!AppLauncher::LaunchSiblingApp(nullptr, "sleep", "b.json", message));
    CHECK(waitpid(second_run, &status, WNOHANG) == 0);
    CHECK(AppLauncher::LaunchSiblingApp(nullptr, "sleep", "b.json", message));
    CHECK(ExitedSoon(second_run));
    CHECK(waitpid(first_run, &status, WNOHANG) == 0);

    // Updating our flag must not rewrite a record owned by a newer process.
    AppLauncher::RegisterInstance("test_app_launcher");
    const auto own_file = AppLauncher::InstanceDir() / "test_app_launcher.pid";
    AppLauncher::SetUnsavedChanges(true);
    {
        std::ifstream in(own_file);
        long owner = 0;
        std::string flag;
        CHECK((in >> owner >> flag) && owner == getpid() && flag == "dirty");
    }
    std::ofstream(own_file) << first_run << '\n';
    AppLauncher::SetUnsavedChanges(true);
    {
        std::ifstream in(own_file);
        long owner = 0;
        CHECK((in >> owner) && owner == first_run);
    }
    std::filesystem::current_path(original_cwd);

    for (int i = 0; i < started_count; ++i) { // do not leave sleeps behind on failure
        kill(started[i], SIGKILL);
        waitpid(started[i], &status, 0);
    }
    std::filesystem::remove_all(dir);
    if (failures == 0)
        std::cout << "test_app_launcher: OK\n";
    return failures == 0 ? 0 : 1;
}
#else
int main() { return 0; }
#endif
