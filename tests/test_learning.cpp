// Keep this console test's plain main() on Windows. SDL.h otherwise
// renames it to SDL_main and the linker looks for WinMain.
#define SDL_MAIN_HANDLED
#include "ui/ui_assembler.hpp"
#include "ui/ui_peripherals.hpp"
#include "ui/value_guide.hpp"
#include "ui/config_guide.hpp"
#include "ui/ui_alu_monitor.hpp"
#include <iostream>

#define CHECK(condition)                                                                           \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            std::cerr << "Failed at " << __LINE__ << ": " #condition << '\n';                      \
            return 1;                                                                              \
        }                                                                                          \
    } while (false)

int main() {
    GUIState session;
    CHECK(!session.has_unsaved_session());
    session.asm_source[0] = 'X';
    CHECK(session.has_unsaved_session());
    session.sample_loaded = true;
    CHECK(!session.has_unsaved_session());
    Config sample_config = Config::from_file("../configs/mini8.json");
    CPU sample_cpu(sample_config);
    session.history.record(sample_cpu);
    CHECK(session.has_unsaved_session());
    session.history.clear();
    CHECK(!session.has_unsaved_session());

    using ConfigGuide::FreeRange;
    using nlohmann::json;
    const json tiny = {{"size", "0x10"}};
    const auto flat = FreeRange(tiny, json::array(), false);
    CHECK(flat && flat->start == 0 && flat->end == 15);
    const auto gap = FreeRange(tiny, json::parse(R"([{"start":9,"end":15},{"start":0,"end":4}])"), false);
    CHECK(gap && gap->start == 5 && gap->end == 8);
    const auto occupied = json::parse(R"([{"address":"0xf"},{"address_start":0,"address_end":10}])");
    const auto copy = FreeRange(tiny, occupied, true, 4);
    CHECK(copy && copy->start == 11 && copy->end == 14);
    CHECK(!FreeRange(tiny, occupied, true, 5));
    CHECK(!FreeRange(tiny, json::parse(R"([{"start":0,"end":15}])"), false));
    CHECK(!FreeRange(tiny, json::parse(R"([{"address":"?"}])"), true));
    const auto wide = FreeRange({{"size", "0x10000000000000001"}}, occupied, true);
    CHECK(wide && wide->start == (word_t{1} << 64));
    const auto ops = json::parse(R"([{"name":"SUM","flag_rules":{"EMPTY":"result_zero"}}])");
    CHECK(ConfigGuide::Users(ops, "EMPTY", true) == "SUM");
    CHECK(ConfigGuide::Users(ops, "Z", true).empty());
    const auto insts = json::parse(R"([{"name":"PLUS","microcode":[{"action":"alu","op":"SUM"},{"action":"alu","op":"SUM"}]}])");
    CHECK(ConfigGuide::Users(insts, "SUM", false) == "PLUS");
    CHECK(ValueGuide::AddressCount(4) == "16");
    CHECK(ValueGuide::AddressCount(128) == "340282366920938463463374607431768211456");
    CHECK(ValueGuide::Signed(1, 1) == "-1");
    CHECK(ValueGuide::Signed(127, 8) == "127");
    CHECK(ValueGuide::Signed(255, 8) == "-1");
    CHECK(ValueGuide::Signed(word_t{1} << 127, 128) == "-170141183460469231731687303715884105728");
    CHECK(ValueGuide::Binary(10, 8) == "0000 1010");
    CHECK(ValueGuide::Binary(31, 5) == "1 1111");
    CHECK(ValueGuide::Binary(~word_t{0}, 128).size() == 159);
    FlagDef custom{"CUSTOM", 3, "custom", "a & 1"};
    I18n::EnglishFlag() = true;
    CHECK(FlagRule(custom, "result_zero") == "Set when a & 1 is nonzero.");
    custom.expression.clear();
    CHECK(FlagRule(custom, "result_zero") == "The result is zero.");
    I18n::EnglishFlag() = false;
    CHECK(FlagRule(custom, "result_zero") == "Výsledek je nula.");
    CHECK(FlagRule(custom, "a & 1").find("a & 1") != std::string::npos);
    CHECK(std::string(ValueGuide::Role("pc")) == ValueGuide::Role("program_counter"));
    CHECK(std::string(ValueGuide::Role("unknown")).empty());
    for (const char *name : {"tiny4", "mini8", "8bit", "8bit_harvard", "16bit", "16bit_lab",
                             "4bit_realistic", "8bit_realistic"}) {
        auto cfg = Config::from_file(std::string("../configs/") + name + ".json");
        Assembler assembler(cfg);
        for (const auto &inst : cfg.instructions) {
            Learning::Operands fields;
            const auto example = Learning::Example(cfg, inst, &fields);
            CHECK(!assembler.assemble(example).empty());
            for (const auto &op : inst.microcode)
                CHECK(!Learning::Describe(cfg, op, fields).empty());
        }
        const auto example = TeachingExample(cfg);
        CHECK(!example.empty());
        CHECK(!assembler.assemble(example).empty());
        CPU preset_cpu(cfg);
        GUIState preset_gui;
        PeripheralsState preset_devices;
        CHECK(AssembleAndLoad(preset_cpu, preset_gui, preset_devices, example.c_str(), true));
    }
    {
        auto preset = Config::from_file("../configs/8bit.json");
        CPU history_cpu(preset);
        GUIState history_gui;
        PeripheralsState devices;
        history_gui.history.set_extra_state(&devices);
        devices.console_buffers["display"] = "A";
        devices.led_matrices["grid"] = {true, false};
        devices.pixel_buffers["screen"].raw = {1, 2};
        devices.key_states["input"] = 65;
        history_gui.history.record(history_cpu);
        devices.console_buffers["display"] += "B";
        devices.led_matrices["grid"][1] = true;
        devices.pixel_buffers["screen"].raw[0] = 3;
        devices.key_states["input"] = 0;
        CHECK(history_gui.history.step_back(history_cpu));
        CHECK(devices.console_buffers["display"] == "A");
        CHECK(!devices.led_matrices["grid"][1]);
        CHECK(devices.pixel_buffers["screen"].raw[0] == 1);
        CHECK(devices.key_states["input"] == 65);
        history_gui.history.seek(history_cpu, history_gui.history.size() - 1);
        CHECK(devices.console_buffers["display"] == "AB");
        CHECK(devices.led_matrices["grid"][1]);
        CHECK(devices.pixel_buffers["screen"].raw[0] == 3);
        CHECK(devices.key_states["input"] == 0);
        CHECK(history_gui.history.step_back(history_cpu));
        history_gui.history.record(history_cpu);
        devices.console_buffers["display"] += "C";
        CHECK(history_gui.history.step_back(history_cpu));
        CHECK(devices.console_buffers["display"] == "A");
        history_gui.history.seek(history_cpu, history_gui.history.size() - 1);
        CHECK(devices.console_buffers["display"] == "AC");
    }
    auto cfg = Config::from_file("../configs/8bit.json");
    for (auto &def : cfg.registers)
        if (def.name == "R0")
            def.name = "ACC";
    for (auto &inst : cfg.instructions) {
        if (inst.name == "LDI")
            inst.name = "PUT";
        if (inst.name == "ADD")
            inst.name = "COMBINE";
        if (inst.name == "HLT")
            inst.name = "STOP";
    }
    for (auto &alu : cfg.alu_ops)
        if (alu.name == "ADD")
            alu.expression = "a - b";
    CHECK(TeachingExample(cfg) == "PUT ACC, 1\nSTOP");
    CPU cpu(cfg);
    GUIState gui;
    PeripheralsState devices;
    const auto source =
        "; comment\nstart:\nPUT ACC, 5\nPUT R1, 3\nCOMBINE ACC, R1\nSTOREI ACC, 0x2000\nSTOP";
    CHECK(AssembleAndLoad(cpu, gui, devices, source, true));
    CHECK(gui.ready());
    CHECK(gui.source_lines.at(0) == 3);
    auto step = [&] {
        gui.history.record(cpu);
        cpu.step();
        return Learning::Explain(cpu, *gui.history.previous());
    };
    I18n::EnglishFlag() = true;
    CHECK(step().find("Copy 5 to ACC") != std::string::npos);
    CHECK(gui.source_lines.at(cpu.get_executor().instruction_address()) == 4);
    step();
    CHECK(step().find("5 - 3 = 2") != std::string::npos);
    CHECK(step().find("Last write: 2 to address 8192") != std::string::npos);
    CHECK(gui.history.previous()->memory.peek(8192) == 0);
    CHECK(cpu.get_memory().peek(8192) == 2);
    I18n::EnglishFlag() = false;
    CHECK(Learning::Explain(cpu, *gui.history.previous()).find("Poslední zápis") !=
          std::string::npos);
    CHECK(step().find("Program skončil") != std::string::npos);
    CHECK(gui.history.step_back(cpu) && gui.history.step_back(cpu));
    CHECK(cpu.get_memory().peek(8192) == 0);
    CHECK(Learning::Explain(cpu, *gui.history.previous()).find("5 - 3 = 2") != std::string::npos);
    std::strcpy(gui.asm_source, "STOP\nPUT ACC, missing");
    gui.source_edited();
    CHECK(!gui.ready() && !gui.sample_loaded);
    CHECK(!AssembleAndLoad(cpu, gui, devices, gui.asm_source));
    CHECK(gui.asm_error_line == 2 && gui.asm_status.starts_with("Řádek 2"));
    CHECK(!gui.ready());
    Assembler assembler(cfg);
    assembler.assemble(".db 1, 2\nlabel: STOP", 20);
    CHECK(assembler.source_lines().at(22) == 2);
    CHECK(assembler.source_lines().size() == 1);
    try {
        assembler.assemble("STOP\n\nBAD");
        return 1;
    } catch (const std::runtime_error &) {
        CHECK(assembler.error_line() == 3);
    }
    CHECK(AssembleAndLoad(cpu, gui, devices, kAdditionSample, true) == false);
    CHECK(AssembleAndLoad(cpu, gui, devices, source, true));
    gui.history.record(cpu);
    cpu.step_uop();
    CHECK(cpu.get_executor().instruction_address() == 0);
    CHECK(Learning::Explain(cpu, *gui.history.previous()).find("načetl") != std::string::npos);
    gui.history.record(cpu);
    cpu.step_uop();
    CHECK(Learning::Explain(cpu, *gui.history.previous()).find("rozpoznal") != std::string::npos);
    CHECK(gui.history.step_back(cpu));
    CHECK(cpu.get_executor().get_state() == ExecutionState::DECODE);
    // Two devices share 0xAA in this preset. Resolve the actual registered
    // handler, not just the first matching interval in the configuration.
    InitializePeripherals(cpu, devices);
    CHECK(AssembleAndLoad(cpu, gui, devices, "PUT ACC, 65\nSTOREI ACC, 0xAA\nSTOP", true));
    I18n::EnglishFlag() = true;
    step();
    CHECK(Learning::Transfer(cpu).find("Copy 65 to ACC") != std::string::npos);
    step();
    CHECK(Learning::Transfer(cpu).find("65 to address 170") != std::string::npos);
    const auto &ex = cpu.get_executor();
    CHECK(Learning::DeviceEvent(cfg, ex.last_device_access()).find("DeclarativeUART.UART_TX") != std::string::npos);
    step();
    I18n::EnglishFlag() = false;
    CHECK(Learning::DeviceEvent(cfg, ex.last_device_access()).find("Odeslaná hodnota: 65") != std::string::npos);
    CHECK(gui.history.step_back(cpu) && gui.history.step_back(cpu));
    CHECK(Learning::DeviceEvent(cfg, ex.last_device_access()).empty());
    CHECK(AssembleAndLoad(cpu, gui, devices, "PUT ACC, 17\nSTOREI ACC, 128\nSTOP", true));
    step();
    step();
    CHECK(Learning::DeviceEvent(cfg, ex.last_device_access()).find("MathCoProcessor.OP_A") != std::string::npos);
    cpu.reset();
    CHECK(ex.last_device_access().cycle == 0);

    // Time spent on an operation is distinct from the trailing delay.
    auto timed = cfg;
    for (auto &reg : timed.registers)
        if (reg.role == "stack_pointer") reg.name = "TOP";
    for (auto &ins : timed.instructions)
        if (ins.name == "PUT") {
            ins.latency_mode = LatencyMode::ADDITIVE;
            ins.execution_latency = 3;
        }
    CPU machine(timed);
    machine.load_program(Assembler(timed).assemble("PUT ACC, 9\nSTOP"));
    machine.reset();
    machine.step_uop();
    machine.step_uop();
    const auto &clock = machine.get_executor();
    const auto *def = Learning::Definition(timed, clock.get_current_inst().opcode);
    CHECK(def && def->name == "PUT");
    CHECK(Learning::ResolveFields(timed, clock.get_current_inst()).at("$SP") == "TOP");
    CHECK(Learning::RemainingExecutionCycles(*def, clock) == -1);
    machine.step_uop();
    for (int left = 3; left > 0; --left) {
        CHECK(Learning::RemainingExecutionCycles(*def, clock) == left);
        machine.step_uop();
    }
    CHECK(Learning::RemainingExecutionCycles(*def, clock) == 0);
    CHECK(clock.get_state() == ExecutionState::DONE);
    // Drawing a preview must never issue a CPU read, even at a device address.
    auto inspected = cfg;
    inspected.cache.enabled = true;
    CPU preview(inspected);
    preview.load_program(Assembler(inspected).assemble("PUT ACC, 5\nSTOP"));
    preview.reset();
    int reads = 0;
    auto &memory = preview.get_memory();
    memory.map_io_region(0, 0, [&](word_t) -> word_t {
        ++reads;
        return 0;
    }, nullptr);
    const auto before = memory.get_statistics();
    BusHighlighter lights;
    UpdateHighlights(preview, lights, 0.f);
    CHECK(InspectInstructionUnit(inspected, memory, 0) == preview.get_code().front());
    inspected.mmu_enabled = true;
    inspected.page_bits = 4;
    inspected.page_mappings = {{0x100, 0}};
    CHECK(InspectInstructionUnit(inspected, memory, 0x100) == preview.get_code().front());
    CHECK(!InspectInstructionUnit(inspected, memory, 0x200));
    CHECK(reads == 0);
    CHECK(memory.get_statistics().cache_hits == before.cache_hits);
    CHECK(memory.get_statistics().cache_misses == before.cache_misses);
    // Teach transfers by their real source and destination, not by an ISA mnemonic.
    auto guide_cfg = Config::from_file("../configs/mini8.json");
    guide_cfg.interrupts_enabled = true;
    guide_cfg.interrupt_vectors = {{4, 25, 3, true}, {5, 37, 9, false}};
    guide_cfg.interrupts_masked = true;
    guide_cfg.privilege.enabled = true;
    guide_cfg.privilege.initial_mode = "user";
    CPU guided(guide_cfg);
    auto &guide_ex = guided.get_executor();
    CHECK(!guide_ex.privileged_mode());
    I18n::EnglishFlag() = true;
    guided.trigger_interrupt(4);
    CHECK(guide_ex.pending_interrupt_id() < 0);
    CHECK(Learning::InterruptStatus(guide_cfg, guide_ex) == "No interrupt is pending.");
    guided.trigger_interrupt(1); // unlisted ID acts as its own target
    CHECK(Learning::InterruptStatus(guide_cfg, guide_ex) == "Pending interrupt 1: handler address 1.");
    guided.trigger_interrupt(5);
    CHECK(Learning::InterruptStatus(guide_cfg, guide_ex) == "Pending interrupt 5: handler address 37.");
    guided.load_program(Assembler(guide_cfg).assemble("LDI A, 3"));
    const auto irq_before = guided.take_snapshot();
    guided.step();
    CHECK(guided.get_registers().get_pc() == 37);
    CHECK(guide_ex.pending_interrupt_id() < 0 && !guide_ex.privileged_mode());
    CHECK(Learning::Explain(guided, irq_before).find("Interrupt accepted. Next instruction address: 37.")
          != std::string::npos);
    guided.restore_snapshot(irq_before);
    CHECK(guide_ex.pending_interrupt_id() == 5 && guided.get_registers().get_pc() == 0);
    Learning::Operands operands = {{"@port", "19"}, {"@dst", "ACC"}};
    const MicroOp port = {"port_read", {{"port", "@port"}, {"out", "@dst"}}};
    const MicroOp cp = {"coproc_write", {{"cp", "#3"}, {"reg", "#2"}, {"data", "@dst"}}};
    CHECK(Learning::Describe(guide_cfg, port, operands) == "Read port 19 into ACC");
    CHECK(Learning::Describe(guide_cfg, cp, operands) == "Write ACC to coprocessor 3, register 2");
    CHECK(Learning::ActionHint(port) != nullptr);
    CHECK(!Learning::ActionHint({"halt", {}}));
    I18n::EnglishFlag() = false;
    CHECK(Learning::Describe(guide_cfg, port, operands) == "Načíst hodnotu z portu 19 do ACC");
    CHECK(Learning::InterruptStatus(guide_cfg, guide_ex) == "Čeká přerušení 5. Adresa obsluhy: 37.");
    CHECK(Learning::Describe(guide_cfg, {"set_mode", {{"mode", "user"}}}, {}) ==
          "Přepnout do uživatelského režimu");
    return 0;
}
