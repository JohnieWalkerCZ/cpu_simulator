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
         {"Program a instrukce", "Program and instructions"},
         {"Vlevo je zdrojový kód. Vpravo jsou instrukce a operandy vybraného procesoru. "
          "Po úpravě kódu použijte „Přeložit a načíst program“. Ukázku součtu můžete načíst i tady.",
          "The source editor is on the left. The table on the right lists the selected CPU's "
          "instructions and operands. After editing, use Assemble & Load Program. You can also load the addition sample here."},
         Action::LoadSample},
        {"#simplified-controls", nullptr,
         {"Ovládání běhu", "Execution controls"},
         {"„Spustit“ provede program souvisle a „Krok instrukce“ provede jednu instrukci. "
          "„Krok mikrooperace“ posune procesor o jeden cyklus a otevře záložku Mikrooperace. "
          "„Obnovit“ vrátí procesor na začátek programu.",
          "Run executes continuously and Step instruction executes one instruction. "
          "Step micro-op advances one cycle and opens the Micro-op Pipeline tab. "
          "Reset returns the CPU to the start of the program."},
         Action::None},
        {"TeachingProgramExecution", nullptr,
         {"Která instrukce je na řadě?", "Which instruction is next?"},
         {"Tady vidíte instrukce načtené v paměti. Zelená šipka ukazuje, které instrukci "
          "odpovídá čítač programu. Při krokování sledujte, kam se šipka posune.",
          "This list shows the instructions loaded in memory. The green arrow marks the "
          "instruction at the program counter. Watch where the arrow moves as you step."},
         Action::None},
        {"TeachingRegisters", nullptr,
         {"Výsledek v registrech", "Results in the registers"},
         {"Registry ukazují hodnoty šestnáctkově i desítkově. Po instrukci ADD "
          "najdete v cílovém registru ukázky výsledek 8.",
          "The register table shows hexadecimal and decimal values. After ADD, "
          "the destination register in the sample contains 8."},
         Action::None},
        {"TeachingSchematic", nullptr,
         {"Schéma systému", "System schematic"},
         {"Barevné sběrnice ukazují pohyb dat, adres a instrukcí. Pro paměť, zásobník "
          "a mikrooperace přepněte po prohlídce na „Pokročilé“.",
          "The coloured buses show the movement of data, addresses and instructions. "
          "After the tour, switch to Advanced to inspect memory, the stack and micro-operations."},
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
         {"Sem patří program v assembleru. „Přeložit a načíst program“ ho přeloží na strojový kód "
          "a nahraje do paměti. Které instrukce existují, určuje konfigurace procesoru, ne "
          "simulátor.\n\n"
          "Tlačítko níže vloží krátký program a rovnou ho nahraje, ať máte co sledovat.",
          "Your assembly program goes here. \"Assemble & Load Program\" translates it to machine "
          "code and loads it into memory. Which instructions exist is defined by the processor "
          "configuration, not by the simulator.\n\n"
          "The button below inserts a short program and loads it, so you have something to watch."},
         Action::LoadSample},
        {"Control Tower", nullptr,
         {"2. Ovládání běhu", "2. Controlling execution"},
         {"SPUSTIT spustí program, POZASTAVIT ho zastaví. KROK INSTR. provede jednu instrukci, KROK "
          "MIKROOP. jednu mikrooperaci. KROK ZPĚT vrací čas o krok zpět, posuvník Časová osa skočí "
          "na libovolný okamžik, OBNOVIT začne od začátku.\n\n"
          "Zkuste teď několikrát kliknout na KROK MIKROOP. a sledujte ostatní okna. Pod tím je volba "
          "režimu (po instrukcích / po mikrooperacích), rychlost a statistiky (počet cyklů, CPI, "
          "čtení a zápisy do paměti).",
          "RUN starts the program, PAUSE stops it. STEP INST executes one instruction, STEP UOP "
          "one micro-operation. STEP BACK moves time one step back, the Timeline slider jumps to "
          "any moment, RESET starts over.\n\n"
          "Try clicking STEP UOP a few times now and watch the other windows. Below are the "
          "execution mode (per instruction / per micro-op), the speed and statistics (cycles, "
          "CPI, memory reads and writes)."},
         Action::None},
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
         {"Stavové příznaky z registru FLAGS (třeba Z = nula, C = přenos, O = přetečení, "
          "N = záporné). Po aritmetické instrukci se rozsvítí podle výsledku.",
          "Status flags from the FLAGS register (for example Z = zero, C = carry, O = overflow, "
          "N = negative). They light up according to the result of an arithmetic instruction."},
         Action::None},
        {"Memory Explorer", nullptr,
         {"7. Paměť", "7. Memory"},
         {"Obsah paměti po bajtech; zeleně je bajt, na který ukazuje PC. Pole „Adresa sledování“ "
          "s volbou Čtení/Zápis zastaví běh, jakmile program na danou adresu čte nebo zapisuje.",
          "Memory contents byte by byte; the byte the PC points to is green. The "
          "\"Watchpoint address\" field with the Read/Write options stops execution as soon as "
          "the program reads or writes that address."},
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
         {"Obsah zásobníku od ukazatele SP a hloubka volání funkcí. Hodí se při ladění volání "
          "podprogramů.",
          "Stack contents from the SP pointer and the call depth. Handy when debugging "
          "subroutine calls."},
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
