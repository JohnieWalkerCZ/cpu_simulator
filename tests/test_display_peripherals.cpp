// MMIO behaviour of grid_display and color_display (both modes) as wired by
// InitializePeripherals, using the bundled 16bit_lab configuration.
// Explicit checks (not assert) so it also fails in Release builds.
// ui_common.hpp includes SDL.h, which renames main() to SDL_main (Windows
// then wants WinMain); keep the plain main() of this console test.
#define SDL_MAIN_HANDLED
#include "ui/ui_peripherals.hpp"
#include <iostream>

static int failures = 0;
#define CHECK(cond)                                                            \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::cerr << "FAILED: " #cond " (line " << __LINE__ << ")\n";      \
            ++failures;                                                        \
        }                                                                      \
    } while (0)

int main() {
    Config cfg = Config::from_file("../configs/16bit_lab.json");
    CHECK(cfg.validate());
    CPU cpu(cfg);
    PeripheralsState p;
    InitializePeripherals(cpu, p);
    Memory &m = cpu.get_memory();

    // grid_display "Screen" 0xF100.. (8 wide): non-zero lights, zero clears.
    CHECK(p.led_matrices["Screen"].size() == 64);
    m.write(0xF100 + 9, 7);
    CHECK(p.led_matrices["Screen"][9] && !p.led_matrices["Screen"][8]);
    CHECK(m.read(0xF100 + 9) == 1);
    m.write(0xF100 + 9, 0);
    CHECK(!p.led_matrices["Screen"][9]);

    // color_display "LCD" (pixels, RGB565, 16x16) at 0xF200.
    const PixelBuffer &lcd = p.pixel_buffers["LCD"];
    CHECK(lcd.width == 16 && lcd.height == 16 && lcd.raw.size() == 256);
    m.write(0xF200 + 2 * 16 + 3, 0xF800);
    CHECK(lcd.raw[2 * 16 + 3] == 0xF800);
    CHECK(decode_pixel(lcd.raw[2 * 16 + 3], lcd.format) == 0xFF0000FFu);
    CHECK(m.read(0xF200 + 2 * 16 + 3) == 0xF800);

    // color_display "Canvas" (registers, RGB888, 16x16) at 0xF300.
    const PixelBuffer &cv = p.pixel_buffers["Canvas"];
    m.write(0xF300, 5);          // X
    m.write(0xF301, 1);          // Y
    m.write(0xF302, 0xBBCC);     // COLOR (bits 15..0)
    m.write(0xF303, 0x00AA);     // COLOR_HI (bits 31..16)
    m.write(0xF304, 1);          // plot
    CHECK(cv.raw[1 * 16 + 5] == 0xAABBCCu);
    CHECK(decode_pixel(cv.raw[1 * 16 + 5], cv.format) == 0xFFCCBBAAu);
    CHECK(m.read(0xF300) == 5 && m.read(0xF302) == 0xBBCC);
    m.write(0xF300, 99);         // off-screen plot is ignored
    m.write(0xF304, 1);
    size_t lit = 0;
    for (uint32_t v : cv.raw) lit += v != 0;
    CHECK(lit == 1);
    m.write(0xF304, 2);          // fill
    CHECK(cv.raw[0] == 0xAABBCCu && cv.raw[255] == 0xAABBCCu);
    m.write(0xF304, 3);          // clear
    CHECK(cv.raw[0] == 0 && cv.raw[255] == 0);

    // Reset clears everything.
    m.write(0xF200, 0x1234);
    ResetPeripheralsState(cfg, p);
    CHECK(p.pixel_buffers["LCD"].raw[0] == 0);

    if (failures) return 1;
    std::cout << "test_display_peripherals passed\n";
    return 0;
}
