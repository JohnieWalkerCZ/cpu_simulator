#pragma once
// Union of the Czech translation tables: every cs_<module>.hpp defines
// `inline constexpr Entry kCs<Module>[]` (English text -> Czech text); list
// them in AllCsTables() below.

#include "cs_configurator.hpp"
#include "cs_core.hpp"
#include "cs_diagnostics.hpp"
#include "cs_editors.hpp"
#include <span>
#include <vector>

namespace I18n {

inline const std::vector<std::span<const Entry>> &AllCsTables() {
    static const std::vector<std::span<const Entry>> tables = {
        std::span<const Entry>(kCsConfigurator),
        std::span<const Entry>(kCsCore),
        std::span<const Entry>(kCsDiagnostics),
        std::span<const Entry>(kCsEditors),
    };
    return tables;
}

} // namespace I18n
