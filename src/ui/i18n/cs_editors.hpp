#pragma once
// Czech translations: editors.
#include "entry.hpp"

namespace I18n {
inline constexpr Entry kCsEditors[] = {
    // instruction_preview.hpp
    {"Strict: exactly the instruction latency in cycles. Micro-ops are compressed into fewer cycles or padded to fill the window.",
     "Strict: přesně latence instrukce v cyklech. Mikrooperace se stlačí do méně cyklů nebo doplní, aby okno vyplnily."},
    {"Bottleneck: the slower of the instruction latency and the micro-op latencies wins.",
     "Bottleneck: platí pomalejší z latence instrukce a latencí mikrooperací."},
    {"Additive: the micro-ops run first, then the instruction latency is added as extra cycles on top.",
     "Additive: nejdřív proběhnou mikrooperace, pak se latence instrukce přičte jako další cykly."},
    {"Dynamic: one micro-op per cycle; an ALU micro-op stalls for its operation's latency. The instruction latency is ignored.",
     "Dynamic: jedna mikrooperace za cyklus; ALU mikrooperace čeká po dobu latence své operace. Latence instrukce se ignoruje."},
    {"No instruction latency is set, so the latency mode is ignored and the loader forces dynamic mode.",
     "Latence instrukce není nastavena, proto se režim latence ignoruje a zavaděč vynutí režim dynamic."},
    {"The loader maps latency mode '{}' to '{}' when a latency is set (only strict/fixed, bottleneck/max and additive are honoured as written).",
     "Zavaděč při nastavené latenci mapuje režim latence '{}' na '{}' (jako zapsané se respektují jen strict/fixed, bottleneck/max a additive)."},
    {"updates FLAGS", "mění FLAGS"},
    {"if {} then PC = {}", "pokud {}, pak PC = {}"},
    {"relative", "relativní"},
    {"halt: stop the CPU", "halt: zastaví CPU"},
    {"unknown action '{}'", "neznámá akce '{}'"},
    {"strict: exactly {} cycles", "strict: přesně {} cyklů"},
    {"bottleneck: max({}, {}) = {} cycles", "bottleneck: max({}, {}) = {} cyklů"},
    {"additive: {} (micro-ops) + {} (latency) = {} cycles", "additive: {} (mikrooperace) + {} (latence) = {} cyklů"},
    {"dynamic: {} cycles of micro-ops (instruction latency ignored)",
     "dynamic: {} cyklů mikrooperací (latence instrukce se ignoruje)"},
    // microop_editor.hpp (ArgSpec labels; the configurator translates them when drawing)
    {"op (ALU operation)", "op (operace ALU)"},
    {"b (optional)", "b (volitelné)"},
    {"c (optional)", "c (volitelné)"},
    {"update_flags (optional)", "update_flags (volitelné)"},
    {"condition (optional)", "condition (volitelné)"},
    {"relative (optional)", "relative (volitelné)"},
};
} // namespace I18n
