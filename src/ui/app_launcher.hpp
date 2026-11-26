#pragma once
// Shared two-way launch helper between cpu_sim and cpu_configurator.
//
// Both apps are built into the same directory, so a sibling executable is
// found next to the running one (via /proc/self/exe on Linux, falling back
// to the argv[0] directory and then the working directory). The launched
// app is started detached in the background; the caller keeps running.
// A missing sibling is reported as a message instead of failing silently.

#include <string>

namespace AppLauncher {

// Launch `<sibling-dir>/<exe_name> "<config_path>"` detached.
// Returns false (with `message` explaining why) when the sibling binary
// cannot be found or the process fails to start.
bool LaunchSiblingApp(const char *argv0, const std::string &exe_name,
                      const std::string &config_path, std::string &message);

} // namespace AppLauncher
