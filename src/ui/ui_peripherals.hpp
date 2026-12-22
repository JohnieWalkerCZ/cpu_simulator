#pragma once
#include "peripheral_register_map.hpp"
#include "ui_common.hpp"
#include "learning.hpp"
#include <algorithm>

// Peripheral parameter helpers (parameters are stored as strings).
inline std::string PeripheralParam(const PeripheralDef &def, const char *key,
                                   const std::string &fallback) {
    auto it = def.parameters.find(key);
    return it == def.parameters.end() ? fallback : it->second;
}
inline int PeripheralParamInt(const PeripheralDef &def, const char *key,
                              int fallback) {
    try {
        return std::stoi(PeripheralParam(def, key, std::to_string(fallback)));
    } catch (...) {
        return fallback;
    }
}

inline void UI_Peripherals(CPU &cpu, const Config &config,
                           PeripheralsState &p_state, bool teaching = false) {
    if (config.peripherals.empty())
        return;

    if (!ImGui::Begin(I18n::Win("I/O Peripherals", teaching ? "TeachingPeripherals" : nullptr),
                      nullptr, teaching ? ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoFocusOnAppearing
                                        : ImGuiWindowFlags_None)) {
        ImGui::End();
        return;
    }

    ImGui::TextWrapped("%s", T("A peripheral is a connected device. The processor reads or writes its assigned addresses to communicate with it."));
    if (ImGui::TreeNode(T("Device address or I/O port?"))) {
        ImGui::TextWrapped("%s", T("Memory reads and writes reach these devices at the addresses shown below. A port instruction uses a separate space: port 5 and memory address 5 are not the same location."));
        ImGui::TreePop();
    }
    const auto &last = cpu.get_executor().last_device_access();
    if (last.cycle) {
        ImGui::TextWrapped("%s", T("Last device transfer"));
        ImGui::TextWrapped("%s", Learning::DeviceEvent(config, last).c_str());
    }
    for (const auto &def : config.peripherals) {
        if (ImGui::CollapsingHeader(def.name.c_str(), teaching ? ImGuiTreeNodeFlags_None
                                                              : ImGuiTreeNodeFlags_DefaultOpen)) {

            if (def.type == "text_display") {
                ImGui::TextDisabled(
                    T("Mapped to %s"),
                    FormatHexValue(def.address_start, config.addr_width).c_str());
                ImGui::BeginChild((def.name + "_scroll").c_str(),
                                  ImVec2(0, 100), true);
                ImGui::TextUnformatted(
                    p_state.console_buffers[def.name].c_str());
                if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY())
                    ImGui::SetScrollHereY(1.0f);
                ImGui::EndChild();
            }

            else if (def.type == "grid_display") {
                ImGui::TextDisabled(
                    T("Mapped to %s - %s"),
                    FormatHexValue(def.address_start, config.addr_width).c_str(),
                    FormatHexValue(def.address_end, config.addr_width).c_str());
                int width = def.parameters.count("width")
                                ? std::stoi(def.parameters.at("width"))
                                : 8;

                ImDrawList *draw_list = ImGui::GetWindowDrawList();
                ImVec2 cursor = ImGui::GetCursorScreenPos();
                float cell_size = 20.0f;

                uint32_t lit = IM_COL32(50, 255, 50, 255);
                parse_hex_color(PeripheralParam(def, "color", ""), lit);
                const uint32_t unlit = dim_color(lit, 12);

                for (size_t i = 0; i < p_state.led_matrices[def.name].size();
                     ++i) {
                    float x = cursor.x + (i % width) * cell_size;
                    float y = cursor.y + (i / width) * cell_size;

                    bool on = p_state.led_matrices[def.name][i];
                    ImU32 color = on ? lit : unlit;

                    draw_list->AddRectFilled(
                        ImVec2(x, y),
                        ImVec2(x + cell_size - 2, y + cell_size - 2), color);
                }
                ImGui::Dummy(
                    ImVec2(width * cell_size,
                           (p_state.led_matrices[def.name].size() / width) *
                               cell_size));
            }

            else if (def.type == "color_display") {
                const PixelBuffer &buf = p_state.pixel_buffers[def.name];
                const bool regs =
                    PeripheralParam(def, "mode", "pixels") == "registers";
                ImGui::TextDisabled(
                    T("Mapped to %s - %s"),
                    FormatHexValue(def.address_start, config.addr_width).c_str(),
                    FormatHexValue(def.address_end, config.addr_width).c_str());
                ImGui::TextDisabled(
                    "%dx%d  %s  %s", buf.width, buf.height,
                    PeripheralParam(def, "format", "RGB565").c_str(),
                    regs ? T("Register addressing") : T("Pixel addressing"));

                if (regs && ImGui::BeginTable((def.name + "_display_regs").c_str(), 2,
                                               ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
                    ImGui::TableSetupColumn(T("Register"));
                    ImGui::TableSetupColumn(T("Register address"));
                    ImGui::TableHeadersRow();
                    for (size_t i = 0; i < IM_ARRAYSIZE(kDisplayRegisters); ++i) {
                        ImGui::TableNextRow();
                        ImGui::TableNextColumn();
                        ImGui::TextUnformatted(kDisplayRegisters[i].name);
                        if (ImGui::IsItemHovered())
                            ImGui::SetTooltip("%s", T(kDisplayRegisters[i].purpose));
                        ImGui::TableNextColumn();
                        ImGui::TextUnformatted(FormatHexValue(def.address_start + i, config.addr_width).c_str());
                    }
                    ImGui::EndTable();
                }

                const int longest = std::max(buf.width, buf.height);
                const int scale = PeripheralParamInt(
                    def, "scale", std::clamp(320 / std::max(longest, 1), 2, 16));
                const float cell = static_cast<float>(std::max(scale, 1));
                ImDrawList *draw_list = ImGui::GetWindowDrawList();
                const ImVec2 origin = ImGui::GetCursorScreenPos();
                const ImVec2 extent(buf.width * cell, buf.height * cell);
                draw_list->AddRectFilled(
                    origin, ImVec2(origin.x + extent.x, origin.y + extent.y),
                    IM_COL32(0, 0, 0, 255));
                for (size_t i = 0; i < buf.raw.size(); ++i) {
                    if (buf.raw[i] == 0)
                        continue; // black on black: skip the common case
                    const float x = origin.x + (i % buf.width) * cell;
                    const float y = origin.y + (i / buf.width) * cell;
                    draw_list->AddRectFilled(
                        ImVec2(x, y), ImVec2(x + cell, y + cell),
                        decode_pixel(buf.raw[i], buf.format));
                }
                draw_list->AddRect(
                    origin, ImVec2(origin.x + extent.x, origin.y + extent.y),
                    IM_COL32(90, 90, 90, 255));
                ImGui::Dummy(extent);
                if (ImGui::IsItemHovered()) {
                    const ImVec2 m = ImGui::GetMousePos();
                    const int px = static_cast<int>((m.x - origin.x) / cell);
                    const int py = static_cast<int>((m.y - origin.y) / cell);
                    if (px >= 0 && py >= 0 && px < buf.width && py < buf.height)
                        ImGui::SetTooltip(
                            "(%d, %d) = 0x%X", px, py,
                            buf.raw[static_cast<size_t>(py) * buf.width + px]);
                }
            }

            else if (def.type == "input") {
                ImGui::TextDisabled(
                    T("Mapped to %s"),
                    FormatHexValue(def.address_start, config.addr_width).c_str());
                ImGui::Text("%s", T("Press a key to send to CPU:"));
                if (ImGui::Button(" A "))
                    p_state.key_states[def.name] = 'A';
                ImGui::SameLine();
                if (ImGui::Button(" B "))
                    p_state.key_states[def.name] = 'B';
                ImGui::SameLine();
                if (ImGui::Button(" ENT "))
                    p_state.key_states[def.name] = '\n';
                ImGui::TextColored(ImVec4(1, 1, 0, 1), T("Buffer: %c"),
                                   (char)p_state.key_states[def.name]);
            }

            else if (def.type == "declarative") {
                ImGui::TextDisabled(
                    T("Mapped to %s - %s"),
                    FormatHexValue(def.address_start, config.addr_width).c_str(),
                    FormatHexValue(def.address_end, config.addr_width).c_str());

                DeclarativePeripheral *active_dp = nullptr;
                for (auto &dp : cpu.get_peripherals()) {
                    if (dp.get_name() == def.name) {
                        active_dp = &dp;
                        break;
                    }
                }

                if (active_dp) {
                    if (!def.registers.empty()) {
                        ImGui::Text("%s", T("Memory-Mapped Registers:"));
                        if (ImGui::BeginTable((def.name + "_regs").c_str(), 3,
                                              ImGuiTableFlags_Borders |
                                                  ImGuiTableFlags_RowBg)) {
                            ImGui::TableSetupColumn(T("Register"));
                            ImGui::TableSetupColumn(T("Register address"));
                            ImGui::TableSetupColumn(T("Value"));
                            ImGui::TableHeadersRow();

                            const auto &live_regs = active_dp->get_registers();
                            for (const auto &rdef : def.registers) {
                                ImGui::TableNextRow();
                                ImGui::TableSetColumnIndex(0);
                                ImGui::TextUnformatted(rdef.name.c_str());
                                if (ImGui::IsItemHovered())
                                    ImGui::SetTooltip("+%d", rdef.offset);

                                ImGui::TableSetColumnIndex(1);
                                ImGui::TextUnformatted(
                                    FormatHexValue(def.address_start + rdef.offset, config.addr_width).c_str());
                                ImGui::TableSetColumnIndex(2);
                                word_t val = live_regs.count(rdef.name)
                                                ? live_regs.at(rdef.name)
                                                : 0;
                                ImGui::TextColored(
                                    ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "%s",
                                    FormatHexValue(val, rdef.size_bytes * 8)
                                        .c_str());
                                ImGui::SameLine();
                                ImGui::TextDisabled(
                                    "(%s)", word_to_dec_string(val).c_str());
                            }
                            ImGui::EndTable();
                        }
                    }

                    const auto &ivars = active_dp->get_internal_vars();
                    if (!ivars.empty()) {
                        ImGui::Spacing();
                        ImGui::Text("%s", T("Internal Hardware State (Hidden):"));
                        if (ImGui::BeginTable((def.name + "_ivars").c_str(), 2,
                                              ImGuiTableFlags_Borders |
                                                  ImGuiTableFlags_RowBg)) {
                            ImGui::TableSetupColumn(T("Variable"));
                            ImGui::TableSetupColumn(T("Value"));
                            ImGui::TableHeadersRow();

                            for (const auto &[var_name, val] : ivars) {
                                ImGui::TableNextRow();
                                ImGui::TableSetColumnIndex(0);
                                ImGui::TextDisabled("%s", var_name.c_str());

                                ImGui::TableSetColumnIndex(1);
                                ImGui::Text("%s",
                                           word_to_dec_string(val).c_str());
                            }
                            ImGui::EndTable();
                        }
                    }
                }
            }
            ImGui::Separator();
        }
    }
    ImGui::End();
}

inline void InitializePeripherals(CPU &cpu, PeripheralsState &p_state) {
    cpu.get_memory().reset_io_hooks();

    for (const auto &def : cpu.get_config().peripherals) {
        if (def.type == "text_display") {
            p_state.console_buffers[def.name] = "";
            cpu.get_memory().map_io_region(
                def.address_start, def.address_end, nullptr,
                [&p_state, name = def.name](word_t address, word_t val) {
                    if (val == '\n' || val == '\r')
                        p_state.console_buffers[name] += '\n';
                    else if (val >= 32 && val <= 126)
                        p_state.console_buffers[name] += (char)val;
                }, def.name);
        }
    }

    for (const auto &def : cpu.get_config().peripherals) {
        if (def.type != "grid_display")
            continue;
        // One byte per pixel, row-major: address_start + y*width + x.
        // Non-zero = lit. The grid has (address_end - address_start + 1) cells.
        auto &cells = p_state.led_matrices[def.name];
        cells.assign((size_t)(def.address_end - def.address_start + 1), false);
        cpu.get_memory().map_io_region(
            def.address_start, def.address_end,
            [&p_state, name = def.name, start = def.address_start](word_t addr) {
                const auto &c = p_state.led_matrices[name];
                size_t i = (size_t)(addr - start);
                return (word_t)(i < c.size() && c[i] ? 1 : 0);
            },
            [&p_state, name = def.name, start = def.address_start](word_t addr,
                                                                   word_t val) {
                auto &c = p_state.led_matrices[name];
                size_t i = (size_t)(addr - start);
                if (i < c.size())
                    c[i] = (val != 0);
            }, def.name);
    }

    for (const auto &def : cpu.get_config().peripherals) {
        if (def.type != "color_display")
            continue;
        PixelBuffer &buf = p_state.pixel_buffers[def.name];
        buf = PixelBuffer();
        buf.width = PeripheralParamInt(def, "width", 8);
        buf.height = PeripheralParamInt(def, "height", 8);
        parse_pixel_format(PeripheralParam(def, "format", "RGB565"),
                           buf.format);
        buf.raw.assign(static_cast<size_t>(buf.width) * buf.height, 0);
        const uint32_t mask = buf.format.bits() >= 32
                                  ? 0xFFFFFFFFu
                                  : (1u << buf.format.bits()) - 1u;

        if (PeripheralParam(def, "mode", "pixels") == "registers") {
            // Offsets: 0 X, 1 Y, 2 COLOR (bits 15..0), 3 COLOR_HI (bits
            // 31..16), 4 CMD (1 plot, 2 fill with colour, 3 clear).
            cpu.get_memory().map_io_region(
                def.address_start, def.address_end,
                [&p_state, name = def.name, start = def.address_start](word_t addr) {
                    const PixelBuffer &b = p_state.pixel_buffers[name];
                    switch (static_cast<int>(addr - start)) {
                    case 0: return (word_t)b.x;
                    case 1: return (word_t)b.y;
                    case 2: return (word_t)b.color;
                    case 3: return (word_t)b.color_hi;
                    default: return (word_t)0;
                    }
                },
                [&p_state, name = def.name, start = def.address_start, mask](
                    word_t addr, word_t val) {
                    PixelBuffer &b = p_state.pixel_buffers[name];
                    const uint32_t v = static_cast<uint32_t>(val);
                    switch (static_cast<int>(addr - start)) {
                    case 0: b.x = v; break;
                    case 1: b.y = v; break;
                    case 2: b.color = v & 0xFFFFu; break;
                    case 3: b.color_hi = v & 0xFFFFu; break;
                    case 4: {
                        const uint32_t col = (b.color | (b.color_hi << 16)) & mask;
                        if (v == 1) {
                            if (b.x < static_cast<uint32_t>(b.width) &&
                                b.y < static_cast<uint32_t>(b.height))
                                b.raw[static_cast<size_t>(b.y) * b.width + b.x] = col;
                        } else if (v == 2) {
                            std::fill(b.raw.begin(), b.raw.end(), col);
                        } else if (v == 3) {
                            std::fill(b.raw.begin(), b.raw.end(), 0u);
                        }
                        break;
                    }
                    default: break;
                    }
                }, def.name);
        } else {
            // One data word per pixel: address_start + y*width + x.
            cpu.get_memory().map_io_region(
                def.address_start, def.address_end,
                [&p_state, name = def.name, start = def.address_start](word_t addr) {
                    const PixelBuffer &b = p_state.pixel_buffers[name];
                    const size_t i = static_cast<size_t>(addr - start);
                    return (word_t)(i < b.raw.size() ? b.raw[i] : 0u);
                },
                [&p_state, name = def.name, start = def.address_start, mask](
                    word_t addr, word_t val) {
                    PixelBuffer &b = p_state.pixel_buffers[name];
                    const size_t i = static_cast<size_t>(addr - start);
                    if (i < b.raw.size())
                        b.raw[i] = static_cast<uint32_t>(val) & mask;
                }, def.name);
        }
    }

    auto &dec_peripherals = cpu.get_peripherals();
    for (auto &dp : dec_peripherals) {
        for (const auto &def : cpu.get_config().peripherals) {
            if (def.type == "declarative" && def.name == dp.get_name()) {

                dp.set_host_print_hook([&p_state, name = def.name](char c) {
                    p_state.console_buffers[name] += c;
                });
                dp.set_host_pop_hook([&p_state, name = def.name]() -> char {
                    char c = p_state.key_states[name];
                    p_state.key_states[name] = 0;
                    return c;
                });

                cpu.get_memory().map_io_region(
                    def.address_start, def.address_end,
                    [&dp, start = def.address_start](word_t addr) {
                        return dp.read(addr - start);
                    },
                    [&dp, start = def.address_start](word_t addr,
                                                     word_t val) {
                        dp.write(addr - start, val);
                    }, def.name);
            }
        }
    }
}

inline void ResetPeripheralsState(const Config &config,
                                  PeripheralsState &p_state) {
    for (const auto &def : config.peripherals) {
        if (def.type == "text_display") {
            p_state.console_buffers[def.name].clear();
        } else if (def.type == "grid_display") {
            std::fill(p_state.led_matrices[def.name].begin(),
                      p_state.led_matrices[def.name].end(), false);
        } else if (def.type == "color_display") {
            PixelBuffer &b = p_state.pixel_buffers[def.name];
            std::fill(b.raw.begin(), b.raw.end(), 0u);
            b.x = b.y = b.color = b.color_hi = 0;
        } else if (def.type == "input") {
            p_state.key_states[def.name] = 0;
        }
    }
}
