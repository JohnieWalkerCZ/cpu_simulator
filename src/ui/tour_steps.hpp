#pragma once
// Texts of the guided tours (Czech + English). One table per app; keep them
// here so a UI change means editing one file. Bump the id passed to
// Tour::Init when a tour is rewritten, so users who finished the old one
// are offered the new one.

#include "ui_tour.hpp"

namespace Tour {

inline std::vector<Step> SimplifiedSimulatorSteps() {
    return {
        {"TeachingAssembler", nullptr,
         {"1. Připravte program", "1. Prepare a program"},
         {"Program je seznam příkazů. Každý příkaz se nazývá instrukce. Tlačítko níže načte kód z editoru a vrátí procesor na začátek. Pokud je editor prázdný, zkusí vytvořit ukázku pro váš procesor.",
          "A program is a list of commands called instructions. The button loads your code and restarts the processor. If the editor is empty, it tries to build an example for your processor."},
         Action::LoadSample},
        {"TeachingProgramExecution", nullptr,
         {"2. Proveďte první příkaz", "2. Run the first command"},
         {"Zvolte Další instrukce. Sledujte, co procesor provedl a kam se posunula šipka. V ukázce 5 + 3 první příkaz uloží 5 do R0.",
          "Choose Next instruction. Watch what changed and where the arrow moved. In the 5 + 3 example, the first command puts 5 in R0."},
         Action::StepInstruction},
        {"TeachingRegisters", nullptr,
         {"3. Sledujte hodnoty", "3. Watch the values"},
         {"Registr je malé úložiště v procesoru. Proveďte další příkaz a porovnejte původní a novou hodnotu. V ukázce součtu se do R1 uloží 3.",
          "A register stores a value inside the processor. Run another command and compare the old and new values. In the addition example, R1 becomes 3."},
         Action::StepInstruction},
        {"TeachingProgramExecution", nullptr,
         {"4. Odhadněte výsledek", "4. Predict the result"},
         {"Podívejte se na další příkaz. Co se změní? Proveďte ho a ověřte svůj odhad v panelu Co se právě stalo? V ukázce součtu získáte v R0 hodnotu 8.",
          "Look at the next command. What will change? Run it and check What just happened? In the addition example, R0 becomes 8."},
         Action::StepInstruction},
        {"#simplified-controls", nullptr,
         {"5. Vraťte se o krok", "5. Go back one step"},
         {"Vraťte poslední krok a porovnejte hodnoty. Potom můžete příkaz zopakovat. Další mikrooperace ukáže jeden cyklus uvnitř instrukce.",
          "Undo the last step and compare the values. You can repeat the command. Next micro-op shows one clock cycle inside an instruction."},
         Action::Rewind},
        {"TeachingAssembler", nullptr,
         {"6. Zkuste vlastní změnu", "6. Try a change"},
         {"Po dokončení průvodce změňte v ukázce 5 na 7 nebo upravte svůj program. Zvolte Připravit program a pak Spustit program. Zkontrolujte výsledek.",
          "After the guide, change 5 to 7 in the example or edit your own code. Choose Prepare program, then Run program. Check the result."},
         Action::None},
    };
}

inline std::vector<Step> SimulatorSteps() {
    return {
        {nullptr, nullptr,
         {"Vítejte v CPU Sandboxu", "Welcome to CPU Sandbox"},
         {"Za dvě minuty projdeme okna simulátoru. Simulátor vykonává program na procesoru, "
          "který je popsaný konfigurací (JSON), a ukazuje každou mikrooperaci.\n\n"
          "Prohlídku můžete kdykoli přeskočit (Esc). Znovu ji spustíte tlačítkem „Prohlídka“ "
          "v okně Řízení. Šipka doprava = další krok.",
          "We will walk through the simulator's windows in about two minutes. The simulator "
          "runs a program on a processor described by a configuration (JSON) and shows every "
          "micro-operation.\n\n"
          "You can skip the tour at any time (Esc) and restart it with the \"Tour\" button in "
          "the Control Tower window. Right arrow = next step."},
         Action::None},
        {"Live Assembler", nullptr,
         {"1. Napište program", "1. Write a program"},
         {"Připravit program přeloží kód z editoru a načte ho do paměti. V prázdném editoru tlačítko níže zkusí vytvořit ukázku pro váš procesor.",
          "Prepare program translates the editor contents and loads them into memory. With an empty editor the button below tries to create an example for your processor."},
         Action::LoadSample},
        {"Control Tower", nullptr,
         {"2. Ovládání běhu", "2. Controlling execution"},
         {"Další instrukce provede příkaz. Další mikrooperace posune procesor o jeden cyklus. Zkuste jeden krok a vraťte se pomocí Krok zpět nebo časové osy.",
          "Next instruction runs a command. Next micro-op advances one clock cycle. Try one step and go back using Step back or the timeline."},
         Action::StepInstruction},
        {"System Schematic", nullptr,
         {"3. Schéma procesoru", "3. Processor schematic"},
         {"Blokové schéma celého systému: řadič, registry, ALU, paměť a periferie. Barevné "
          "sběrnice ukazují, kudy právě putují adresy, data a instrukce. Aktivní cesta se "
          "rozsvítí a pomalu doznívá, takže je vidět i to, co se stalo před chvílí.\n\n"
          "Posun: tažení pravým tlačítkem myši, přiblížení: kolečko, tlačítko Vše celé schéma vycentruje. Legenda "
          "vysvětluje barvy.",
          "Block diagram of the whole system: control unit, registers, ALU, memory and "
          "peripherals. The coloured buses show where addresses, data and instructions travel "
          "right now. The active path lights up and fades slowly, so you also see what happened "
          "a moment ago.\n\n"
          "Pan by dragging with the right mouse button, zoom with the wheel, the Fit button fits everything. The "
          "legend explains the colours."},
         Action::None},
        {"Micro-op Pipeline", nullptr,
         {"4. Mikrooperace", "4. Micro-operations"},
         {"Rozpis aktuální instrukce: v jaké je fázi (FETCH, DECODE, EXECUTE), jak se jmenuje a "
          "které mikrooperace (copy, čtení paměti, ALU, skok…) právě provádí. Mikrokód každé "
          "instrukce definujete v konfigurátoru.",
          "Breakdown of the current instruction: its phase (FETCH, DECODE, EXECUTE), its name and "
          "which micro-operations (copy, memory read, ALU, branch…) it is executing. You define "
          "each instruction's microcode in the configurator."},
         Action::None},
        {"Register File", nullptr,
         {"5. Registry", "5. Registers"},
         {"Hodnoty všech registrů, včetně podregistrů (např. horní a dolní polovina). Volbou „Zobrazit bity registrů“ v okně Řízení zobrazíte "
          "jednotlivé bity a můžete je klikáním přepínat.",
          "Values of all registers, including sub-registers (for example the upper and lower "
          "half). Enable \"Show Register "
          "Bits\" in the Control Tower to see single bits and toggle them by clicking."},
         Action::None},
        {"ALU Monitor", nullptr,
         {"6. ALU a příznaky", "6. ALU and flags"},
         {"Příznaky popisují výsledky výpočtů. Rozbalte pravidla příznaku a podívejte se, které operace jej mohou změnit.",
          "Flags describe calculation results. Expand a flag's rules to see which operations can change it."},
         Action::None},
        {"Memory Explorer", nullptr,
         {"7. Paměť", "7. Memory"},
         {"Kliknutím na bajt zjistíte jeho adresu a hodnotu. V části Sledování adres můžete zastavit program při čtení nebo zápisu.",
          "Click a byte to see its address and value. Use Watchpoints to stop on a read or write."},
         Action::None},
        {"I/O Peripherals", nullptr,
         {"8. Periferie", "8. Peripherals"},
         {"Zařízení namapovaná do paměti (displej, klávesnice, časovač…). Program s nimi mluví "
          "obyčejným čtením a zápisem na jejich adresy. Které periferie existují, nastavíte "
          "v konfigurátoru.",
          "Memory-mapped devices (display, keyboard, timer…). A program talks to them with plain "
          "reads and writes to their addresses. Which peripherals exist is set in the "
          "configurator."},
         Action::None},
        {"Stack Frame Explorer", nullptr,
         {"9. Zásobník", "9. Stack"},
         {"Pokud má procesor ukazatel zásobníku, sledujte jeho změny. Hloubka je odhad z pohybu ukazatele směrem k nižším adresám.",
          "If your processor has a stack pointer, watch it change. The depth estimate assumes a stack that grows toward lower addresses."},
         Action::None},
        {nullptr, nullptr,
         {"Hotovo", "That's it"},
         {"Dál můžete ladit vlastní programy, nebo si navrhnout vlastní procesor: tlačítko "
          "„Upravit v konfigurátoru“ v okně Řízení otevře konfigurátor (v prohlížeči je odkaz "
          "na startovní stránce). Tuto prohlídku najdete pod tlačítkem „Prohlídka“.",
          "Go on and debug your own programs, or design your own processor: the \"Edit in "
          "Configurator\" button in the Control Tower opens the configurator (in the browser "
          "use the link on the start page). You can replay this tour with the \"Tour\" button."},
         Action::None},
    };
}

inline std::vector<Step> ConfiguratorSteps() {
    return {
        {nullptr, nullptr,
         {"Vítejte v konfigurátoru", "Welcome to the configurator"},
         {"Tady si navrhnete vlastní procesor: registry, šířky sběrnic, paměť, ALU, instrukce "
          "s mikrokódem a periferie. Výsledkem je JSON soubor, který načte simulátor.\n\n"
          "Prohlídku můžete kdykoli přeskočit (Esc) a znovu spustit tlačítkem „Prohlídka“ "
          "v horní liště.",
          "Design your own processor here: registers, bus widths, memory, ALU, instructions "
          "with microcode and peripherals. The result is a JSON file the simulator loads.\n\n"
          "You can skip the tour at any time (Esc) and restart it with the \"Tour\" button in "
          "the top bar."},
         Action::None},
        {"#presets", nullptr,
         {"1. Začněte hotovým procesorem", "1. Start from a ready-made CPU"},
         {"Předvolby (tiny4, 8bit, 16bit…) jsou hotové procesory. Nejjednodušší cesta je jeden "
          "otevřít a upravovat. „Nový“ vytvoří prázdnou šablonu, „Otevřít“ načte soubor.",
          "The presets (tiny4, 8bit, 16bit…) are ready-made processors. The easiest way is to "
          "open one and modify it. \"New\" creates a blank template, \"Open\" loads a file."},
         Action::None},
        {"#topbar", nullptr,
         {"2. Soubor, zpět a ověření", "2. File, undo and validation"},
         {"Uložit uloží JSON (v prohlížeči ho stáhne). Zpět a Znovu (Ctrl+Z, Ctrl+Y) vrací změny. "
          "Zelený nebo červený řádek hlásí, jestli je konfigurace platná.",
          "Save writes the JSON (in the browser it downloads it). Undo and Redo (Ctrl+Z, Ctrl+Y) "
          "revert changes. The green or red line reports whether the configuration is valid."},
         Action::None},
        {"#launch", nullptr,
         {"3. Vyzkoušejte procesor", "3. Try your processor"},
         {"„Spustit simulátor“ uloží konfiguraci a otevře simulátor s vaším procesorem. Rychlý "
          "cyklus úprava, spuštění, pozorování je hlavní způsob práce.",
          "\"Launch Simulator\" saves the configuration and opens the simulator with your "
          "processor. The quick loop edit, launch, observe is the main way of working."},
         Action::None},
        {"#tabbar", "System",
         {"4. Záložka Systém", "4. System tab"},
         {"Základ procesoru: názvy a šířky sběrnic (data, adresa, instrukce) a obecné parametry "
          "architektury.",
          "The basics of the processor: names and widths of the buses (data, address, "
          "instruction) and general architecture parameters."},
         Action::None},
        {"#tabbody", "Registers",
         {"5. Registry", "5. Registers"},
         {"Obecné registry, řídicí registry (PC, SP, FLAGS…) a podregistry. U každého nastavíte "
          "šířku, počáteční hodnotu a roli. Bitové rozložení podregistrů je vidět v grafu.",
          "General-purpose and control registers (PC, SP, FLAGS…) and sub-registers. For each "
          "you set the width, the initial value and the role. The bit layout of sub-registers "
          "is drawn as a chart."},
         Action::None},
        {"#tabbody", "Memory",
         {"6. Paměť", "6. Memory"},
         {"Velikost paměti, architektura (společná, nebo Harvardská), pořadí bajtů a segmenty "
          "s oprávněními čtení, zápisu a spuštění (R/W/X). Zápis do ROM tak simulátor zachytí "
          "jako chybu.",
          "Memory size, architecture (unified or Harvard), byte order and segments with read, "
          "write and execute permissions (R/W/X). A write to ROM is then caught by the "
          "simulator as a fault."},
         Action::None},
        {"#tabbody", "ALU",
         {"7. ALU", "7. ALU"},
         {"Stavové příznaky (Z, C, O, N…) a operace ALU. Operaci popíšete jedním výrazem "
          "(např. a + b), nebo krátkým programem v mini-jazyce.",
          "Status flags (Z, C, O, N…) and the ALU operations. Describe an operation with a "
          "single expression (for example a + b) or a short program in the mini-language."},
         Action::None},
        {"#tabbody", "Instructions",
         {"8. Instrukce", "8. Instructions"},
         {"Srdce návrhu. Každá instrukce má kódování (opcode a pole operandů), latenci a mikrokód "
          "ze základních kroků: copy, čtení a zápis paměti, ALU, skok. Pod instrukcí vidíte "
          "její podobu v assembleru.",
          "The heart of the design. Each instruction has an encoding (opcode and operand "
          "fields), a latency and microcode made of basic steps: copy, memory read and write, "
          "ALU, branch. Below the instruction you see its assembly form."},
         Action::None},
        {"#tabbody", "Problems",
         {"9. Problémy", "9. Problems"},
         {"Kontrola konfigurace. Seznam chyb a varování s návrhem opravy; kliknutím na položku "
          "skočíte přesně na místo, které je potřeba opravit.",
          "Configuration check. A list of errors and warnings with a suggested fix; clicking an "
          "item jumps to the exact place that needs fixing."},
         Action::None},
        {"#tabbody", "Peripherals",
         {"10. Periferie", "10. Peripherals"},
         {"Zařízení namapovaná do paměti: displej, klávesnice a další. Určíte typ, adresu "
          "a registry zařízení; program je pak ovládá čtením a zápisem na tyto adresy.",
          "Memory-mapped devices: display, keyboard and others. You set the type, the address "
          "and the device registers; a program then controls them by reading and writing "
          "those addresses."},
         Action::None},
        {"#tabbody", "JSON",
         {"11. JSON", "11. JSON"},
         {"Celá konfigurace jako text. Můžete ji upravit ručně a „Použít JSON“ ji použije, nebo "
          "zkopírovat a sdílet.",
          "The whole configuration as text. Edit it by hand and \"Apply JSON\" uses it, or copy "
          "it to share."},
         Action::None},
        {nullptr, "System",
         {"Hotovo", "That's it"},
         {"Teď zkuste otevřít předvolbu, změnit třeba šířku registru nebo přidat instrukci, "
          "a v simulátoru ověřit, co se změnilo. Prohlídku spustíte znovu tlačítkem "
          "„Prohlídka“.",
          "Now open a preset, change a register width or add an instruction, and check in the "
          "simulator what changed. Replay the tour with the \"Tour\" button."},
         Action::None},
    };
}

} // namespace Tour
