#pragma once
// Pixel formats and colours for the grid_display / color_display peripherals.
//
// A format is a list of channels, most significant bits first:
//   "R5G6B5"  5 bits red, 6 green, 5 blue (red in the top bits)
//   "Y8"      8-bit grey level
// The channel order is free ("B5G6R5" puts blue on top). Aliases: RGB332
// RGB444 RGB565 RGB888 (digits = bits of R, G, B) and GRAY<n> (= Y<n>). Letters are R, G, B or Y (grey, alone); each channel is
// 1..8 bits and the whole pixel at most 32 bits. Case does not matter.
//
// Decoded colours use ImGui's IM_COL32 packing (0xAABBGGRR, alpha = 255), so
// the UI can hand them to ImDrawList unchanged.

#include <cctype>
#include <cstdint>
#include <string>

struct PixelFormat {
    int r = 0, g = 0, b = 0, y = 0;    // bits per channel (0 = channel absent)
    int rs = 0, gs = 0, bs = 0;        // bit position (LSB) of each colour channel
    int bits() const { return r + g + b + y; }
};

namespace pixel_format_detail {
inline uint32_t scale8(uint32_t v, int bits) {
    if (bits <= 0)
        return 0;
    const uint32_t max = (1u << bits) - 1u;
    return (v * 255u + max / 2u) / max;
}
} // namespace pixel_format_detail

// Returns false (and leaves `out` untouched) for anything not described above.
inline bool parse_pixel_format(const std::string &text, PixelFormat &out) {
    std::string s;
    for (char c : text)
        if (!std::isspace(static_cast<unsigned char>(c)))
            s += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));

    // Aliases rewrite to the generic form.
    if (s.size() == 6 && s.compare(0, 3, "RGB") == 0 &&
        std::isdigit(static_cast<unsigned char>(s[3])) &&
        std::isdigit(static_cast<unsigned char>(s[4])) &&
        std::isdigit(static_cast<unsigned char>(s[5])))
        s = std::string("R") + s[3] + "G" + s[4] + "B" + s[5];
    else if (s.size() > 4 && s.compare(0, 4, "GRAY") == 0)
        s = "Y" + s.substr(4);

    PixelFormat f;
    int consumed[3] = {0, 0, 0}; // bits taken before each of R, G, B (MSB first)
    int before = 0;
    size_t i = 0;
    while (i < s.size()) {
        int *slot = nullptr;
        switch (s[i]) {
        case 'R': slot = &f.r; break;
        case 'G': slot = &f.g; break;
        case 'B': slot = &f.b; break;
        case 'Y': slot = &f.y; break;
        default: return false;
        }
        if (*slot != 0)
            return false; // channel listed twice
        ++i;
        if (i >= s.size() || !std::isdigit(static_cast<unsigned char>(s[i])))
            return false;
        int n = 0;
        while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) {
            n = n * 10 + (s[i] - '0');
            if (n > 8)
                return false;
            ++i;
        }
        if (n < 1)
            return false;
        *slot = n;
        if (slot == &f.r) consumed[0] = before;
        else if (slot == &f.g) consumed[1] = before;
        else if (slot == &f.b) consumed[2] = before;
        before += n;
    }
    if (f.bits() < 1 || f.bits() > 32)
        return false;
    if (f.y != 0 && (f.r || f.g || f.b))
        return false; // grey cannot be mixed with colour channels
    f.rs = f.bits() - consumed[0] - f.r;
    f.gs = f.bits() - consumed[1] - f.g;
    f.bs = f.bits() - consumed[2] - f.b;
    out = f;
    return true;
}

// Pixel value (low format.bits() bits) -> IM_COL32-packed opaque colour.
inline uint32_t decode_pixel(uint32_t value, const PixelFormat &f) {
    using pixel_format_detail::scale8;
    uint32_t r, g, b;
    if (f.y) {
        r = g = b = scale8(value & ((1u << f.y) - 1u), f.y);
    } else {
        auto ch = [&](int shift, int bits) {
            return bits ? scale8((value >> shift) & ((1u << bits) - 1u), bits) : 0u;
        };
        r = ch(f.rs, f.r);
        g = ch(f.gs, f.g);
        b = ch(f.bs, f.b);
    }
    return r | (g << 8) | (b << 16) | 0xFF000000u;
}

// "#RRGGBB" -> IM_COL32-packed opaque colour.
inline bool parse_hex_color(const std::string &text, uint32_t &out) {
    if (text.size() != 7 || text[0] != '#')
        return false;
    uint32_t v = 0;
    for (size_t i = 1; i < 7; ++i) {
        const char c = text[i];
        uint32_t d;
        if (c >= '0' && c <= '9') d = static_cast<uint32_t>(c - '0');
        else if (c >= 'a' && c <= 'f') d = static_cast<uint32_t>(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') d = static_cast<uint32_t>(c - 'A' + 10);
        else return false;
        v = (v << 4) | d;
    }
    const uint32_t r = (v >> 16) & 0xFF, g = (v >> 8) & 0xFF, b = v & 0xFF;
    out = r | (g << 8) | (b << 16) | 0xFF000000u;
    return true;
}

// Dimmed copy of a packed colour (used for a switched-off LED).
inline uint32_t dim_color(uint32_t c, uint32_t percent) {
    const uint32_t r = (c & 0xFF) * percent / 100;
    const uint32_t g = ((c >> 8) & 0xFF) * percent / 100;
    const uint32_t b = ((c >> 16) & 0xFF) * percent / 100;
    return r | (g << 8) | (b << 16) | 0xFF000000u;
}
