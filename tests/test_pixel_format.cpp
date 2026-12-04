#include "core/config.hpp"
#include "core/peripherals/pixel_format.hpp"
#include <cassert>
#include <iostream>
#include <nlohmann/json.hpp>

static PixelFormat fmt(const char *s) {
    PixelFormat f;
    bool ok = parse_pixel_format(s, f);
    assert(ok);
    return f;
}

static bool valid_with(const char *peripheral_json, int data_width = 16) {
    nlohmann::json j = nlohmann::json::parse(R"({
        "name": "T", "data_bus": {"width": 16}, "address_bus": {"width": 16},
        "memory": {"size": 65536},
        "registers": {"general_purpose": [{"name": "R0", "width": 16, "initial": 0}],
                      "special": [{"name": "PC", "width": 16, "initial": 0, "role": "program_counter"}]},
        "peripherals": []
    })");
    j["data_bus"]["width"] = data_width;
    j["peripherals"].push_back(nlohmann::json::parse(peripheral_json));
    return Config::from_json(j).validate();
}

int main() {
    // Formats: aliases and generic channel lists.
    assert(fmt("RGB565").r == 5 && fmt("rgb565").g == 6 && fmt("RGB565").b == 5);
    assert(fmt("R5G6B5").bits() == 16 && fmt("RGB332").bits() == 8);
    assert(fmt("RGB888").bits() == 24 && fmt("GRAY8").y == 8 && fmt("Y4").bits() == 4);
    PixelFormat f;
    for (const char *bad : {"", "RGB", "R0G8B8", "R9G1B1", "R5R5", "Y8R1", "XYZ", "R8G8B8Y1",
                            "R8G8B8R8"})
        assert(!parse_pixel_format(bad, f));

    // Decoding (IM_COL32: 0xAABBGGRR).
    assert(decode_pixel(0xFFFF, fmt("RGB565")) == 0xFFFFFFFFu);
    assert(decode_pixel(0x0000, fmt("RGB565")) == 0xFF000000u);
    assert(decode_pixel(0xF800, fmt("RGB565")) == 0xFF0000FFu);  // red
    assert(decode_pixel(0x07E0, fmt("RGB565")) == 0xFF00FF00u);  // green
    assert(decode_pixel(0x001F, fmt("RGB565")) == 0xFFFF0000u);  // blue
    assert(decode_pixel(0xE0, fmt("RGB332")) == 0xFF0000FFu);
    assert(decode_pixel(0x123456, fmt("RGB888")) == 0xFF563412u);
    assert(decode_pixel(0xF800, fmt("B5G6R5")) == 0xFFFF0000u);  // blue on top
    assert(decode_pixel(0x001F, fmt("B5G6R5")) == 0xFF0000FFu);  // red at the bottom
    assert(decode_pixel(0x80, fmt("GRAY8")) == 0xFF808080u);
    assert(decode_pixel(1, fmt("GRAY1")) == 0xFFFFFFFFu);

    // Colours.
    uint32_t c = 0;
    assert(parse_hex_color("#FF8000", c) && c == 0xFF0080FFu);
    assert(!parse_hex_color("FF8000", c) && !parse_hex_color("#FF80", c) &&
           !parse_hex_color("#GG0000", c));
    assert(dim_color(0xFFFFFFFFu, 50) == 0xFF7F7F7Fu);

    // Config validation.
    assert(valid_with(R"({"name":"S","type":"grid_display","address_start":"0xF100",
        "address_end":"0xF13F","parameters":{"width":"8","color":"#FF3030"}})"));
    assert(!valid_with(R"({"name":"S","type":"grid_display","address_start":"0xF100",
        "address_end":"0xF13F","parameters":{"color":"red"}})"));
    assert(valid_with(R"({"name":"L","type":"color_display","address_start":"0xF200",
        "address_end":"0xF2FF","parameters":{"width":"16","height":"16","format":"RGB565"}})"));
    // Region too small for 16x16 words.
    assert(!valid_with(R"({"name":"L","type":"color_display","address_start":"0xF200",
        "address_end":"0xF2FE","parameters":{"width":"16","height":"16"}})"));
    // RGB888 does not fit one 16-bit word...
    assert(!valid_with(R"({"name":"L","type":"color_display","address_start":"0xF200",
        "address_end":"0xF2FF","parameters":{"width":"16","height":"16","format":"RGB888"}})"));
    // ...but works in registers mode, which needs only 5 addresses.
    assert(valid_with(R"({"name":"L","type":"color_display","address_start":"0xF200",
        "address_end":"0xF204","parameters":{"width":"32","height":"32","format":"RGB888",
        "mode":"registers"}})"));
    assert(!valid_with(R"({"name":"L","type":"color_display","address_start":"0xF200",
        "address_end":"0xF203","parameters":{"mode":"registers"}})"));
    assert(!valid_with(R"({"name":"L","type":"color_display","address_start":"0xF200",
        "address_end":"0xF2FF","parameters":{"mode":"bitmap"}})"));
    assert(!valid_with(R"({"name":"L","type":"color_display","address_start":"0xF200",
        "address_end":"0xF2FF","parameters":{"format":"nope"}})"));

    std::cout << "test_pixel_format passed\n";
    return 0;
}
