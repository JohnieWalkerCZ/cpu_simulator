#pragma once

struct DisplayRegisterInfo {
    const char *name;
    const char *purpose;
};

// Offsets are the indices used by the color display's registers mode.
inline constexpr DisplayRegisterInfo kDisplayRegisters[] = {
    {"X", "Pixel column"},
    {"Y", "Pixel row"},
    {"COLOR", "Color bits 15–0"},
    {"COLOR_HI", "Color bits 31–16"},
    {"CMD", "Write 1 to draw a pixel, 2 to fill, or 3 to clear."},
};
