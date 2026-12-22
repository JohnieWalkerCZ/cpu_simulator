#pragma once
#include "core/wide_int.hpp"
#include "i18n.hpp"
#include <algorithm>
#include <string_view>

namespace ValueGuide {
inline std::string AddressCount(int bits) {
    // 2^128 itself requires one more bit than word_t.
    if (bits == 128)
        return "340282366920938463463374607431768211456";
    return word_to_dec_string(word_t{1} << std::clamp(bits, 0, 127));
}

inline std::string Binary(word_t value, int width) {
    std::string out;
    for (int bit = std::clamp(width, 1, 128) - 1; bit >= 0; --bit) {
        if (!out.empty() && bit % 4 == 3)
            out += ' ';
        out += ((value >> bit) & 1) ? '1' : '0';
    }
    return out;
}

inline std::string Signed(word_t value, int width) {
    const auto mask = mask_for_width(width);
    value &= mask;
    if (value > (mask >> 1))
        return "-" + word_to_dec_string((mask ^ value) + 1);
    return word_to_dec_string(value);
}

inline const char *Role(std::string_view role) {
    if (role == "program_counter" || role == "pc")
        return T("Points to the next instruction.");
    if (role == "stack_pointer" || role == "sp")
        return T("Tracks the current position in the stack.");
    if (role == "status_flags" || role == "flags")
        return T("Holds flags that describe calculation results.");
    if (role == "ir")
        return T("Holds the instruction being processed.");
    if (role == "accumulator")
        return T("Stores intermediate calculation results.");
    return "";
}

// Wrapped text cannot determine the width of an auto-sized popup on its first frame.
inline bool BeginInspector(const char *id) {
    const auto viewport = ImGui::GetMainViewport()->WorkSize;
    const float width = std::min(ImGui::GetFontSize() * 33.f, viewport.x * .92f);
    ImGui::SetNextWindowSize(ImVec2(width, 0));
    return ImGui::BeginPopup(id);
}

inline void Draw(word_t value, int bits) {
    ImGui::TextWrapped("%s", T("Three ways to write the same unsigned value"));
    ImGui::TextWrapped("%s", Tf("Decimal: {}", word_to_dec_string(value)).c_str());
    ImGui::TextWrapped("%s", Tf("Binary: {}", Binary(value, bits)).c_str());
    ImGui::TextWrapped("%s", Tf("Hexadecimal: 0x{}", word_to_hex_string(value, bits)).c_str());
    ImGui::Separator();
    ImGui::TextWrapped("%s", Tf("{} bits hold unsigned values from 0 to {}.", bits,
                                word_to_dec_string(mask_for_width(bits)))
                                 .c_str());
    ImGui::TextWrapped("%s",
                       Tf("Read as signed (two's complement): {}", Signed(value, bits)).c_str());
}
} // namespace ValueGuide
