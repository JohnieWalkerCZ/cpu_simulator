#pragma once
// Shared two-way launch helper between cpu_sim and cpu_configurator.
//
// Both apps are built into the same directory, so a sibling executable is
// found next to the running one (via /proc/self/exe on Linux, falling back
// to the argv[0] directory and then the working directory). The launched
// app is started detached in the background; the caller keeps running.
// A missing sibling is reported as a message instead of failing silently.

#include <filesystem>
#include <string>

namespace AppLauncher {

// Launch `<sibling-dir>/<exe_name> "<config_path>"` detached.
// Returns false (with `message` explaining why) when the sibling binary
// cannot be found or the process fails to start. If the instance it would
// replace has unsaved changes, the first call only warns (returns false) and
// repeating the same request for the same receiving process within 30 seconds
// confirms and replaces it.
bool LaunchSiblingApp(const char *argv0, const std::string &exe_name,
                      const std::string &config_path, std::string &message);

#ifndef __EMSCRIPTEN__
// Plain navigation raises a live window; sending a new model still uses
// LaunchSiblingApp and its unsaved-changes check.
bool NavigateToSiblingApp(const char *argv0, const std::string &exe_name,
                          std::string &message);
bool ConsumeFocusRequest();
std::string FindSimulatorPreset(const char *argv0, const char *filename = "8bit.json");
#endif

// One simulator window and one configurator window: each app records its
// process id in `<InstanceDir()>/<exe_name>.pid` (removed again at exit), and
// LaunchSiblingApp first ends the previous instance of the app it is about to
// start. A pid is only acted on when the process behind it is really that
// executable, so a stale file never ends an unrelated process.
std::filesystem::path InstanceDir();
void RegisterInstance(const std::string &exe_name);
// Ends the instance recorded for `exe_name` in `dir`; true if one was ended.
bool TerminatePrevious(const std::string &exe_name, const std::filesystem::path &dir);
// Both apps report unsaved work through their pid files, so a launcher
// can warn before replacing it. True when the recorded instance of `exe_name`
// is running and has unsaved changes.
void SetUnsavedChanges(bool dirty);
bool PreviousHasUnsavedChanges(const std::string &exe_name, const std::filesystem::path &dir);

} // namespace AppLauncher
