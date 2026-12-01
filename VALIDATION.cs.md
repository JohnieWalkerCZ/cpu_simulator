# Reprodukovatelné ověření simulátoru

[English](VALIDATION.md)

## Výzkumná otázka a tvrzení

**Výzkumná otázka:** Dokáže jedno simulační jádro provádět několik procesorových konfigurací zapsaných jako data, zachovat jejich očekávané architektonické výsledky a zpřístupnit vnitřní stav řadiče?

Ověření kontroluje tři omezená tvrzení:

1. Stejný program `cpu_validate` spouští přiložené 4bitové, 8bitové a 16bitové konfigurace a vrací nezávisle spočtené konečné hodnoty registrů.
2. Stejný 8bitový program dává shodné architektonické výsledky na přiložené Von Neumannově i Harvardské konfiguraci.
3. ALU, paměť, aliasy registrů, řízení toku, přerušení a MMIO se chovají podle specifikace ve vybraných hraničních a integračních případech.

Tvrzení se týkají konfigurací a případů uvedených níže. Neprokazují správnost pro každou architekturu, kterou lze v JSON zapsat. Simulátor je funkční model, ne model fyzického časování ani hradlové úrovně.

## Spuštění

```bash
./run_validation.sh
```

Příkaz sestaví projekt, spustí všechny kontroly CTest, provede validační matici a zapíše zprávy JSON do `build/validation-results/`. `run_demo.sh` zapíše odpovídající záznam pro ukázku 16bitového násobení.

`cpu_validate` přijme konfiguraci a zdrojový kód v assembleru, provádí simulaci po jednotlivých krocích a skončí nenulovým kódem, pokud nesedí některé tvrzení `--expect REGISTR=HODNOTA`. `--trace SOUBOR` zaznamená deterministický stav po každém kroku. `--repetitions N` poskytuje vzorek propustnosti závislý na počítači; používejte ho jen k porovnání běhů na stejném stroji a stejném sestavení.

Výsledek v JSON obsahuje také statistiky vykonávání: cykly, instrukce, CPI, mikrooperace, počty podle instrukcí, načtené paměťové jednotky, čtení a zápisy dat a počítadla cache a TLB (objekty `stats` a `memory`).

### Porovnání záznamů

```bash
./build/cpu_validate --compare a.json b.json                 # každý krok
./build/cpu_validate --compare a.json b.json --instructions  # hranice instrukcí
```

Každý záznam obsahuje hodnoty všech registrů. Při shodě `--compare` skončí kódem 0 a vypíše `"match": true`; jinak skončí kódem 1 a ohlásí první odlišný záznam a názvy polí, přičemž každý odlišný registr pojmenuje (například `registers.R1`). `--instructions` ponechá jen stav po každé dokončené instrukci a poslední krok a porovnává pouze PC, instrukci a registry, takže dva procesory s různým mikročasováním (například s jinými režimy latence) se shodují, pokud jejich programy vedou ke stejnému architektonickému stavu. Typické použití: porovnat procesor nebo program studenta s referenčním záznamem. CTest kontroluje, že záznamy 8bitové Von Neumannovy a Harvardské konfigurace téhož programu souhlasí a že odlišný program je ohlášen.

## Validační matice

Případ Tiny4 používá `validation/configs/tiny4_b4.json`, zmrazenou kopii původní předvolby `tiny4` (registr `B` začíná na 4). Dodávaná `configs/tiny4.json` nyní začíná `B` nulou, protože na ní staví tutoriál prvního procesoru, a její instrukční sada (`MOV`, `ADD`, `HLT`) neumí nahrát konstantu.

| Případ | Konfigurace | Vlastnost programu | Očekávaný výsledek |
| --- | --- | --- | --- |
| Tiny4 | 4bitová Von Neumann | sčítání registrů | `A = 4` |
| 8bit VN | 8bitová Von Neumann | 8bitové přetečení a přenos | `R0 = 4`, `FLAGS = 2` |
| 8bit Harvard | 8bitová Harvard | stejný program jako 8bit VN | `R0 = 4`, `FLAGS = 2` |
| 16bit RISC | 16bitová Von Neumann | vícetaktové násobení | `R0 = 42` |
| CALL/skok/zásobník | 8bitová Von Neumann | podprogram, návrat, podmíněný skok | `R0 = 0`, `R2 = 42`, `SP = 65535` |
| Deklarativní MMIO | 8bitová Von Neumann | násobení přes zařízení mapované do paměti | `R0 = 65` |

Očekávání u případů v assembleru se počítají z operací programů, ne ze simulátoru. Předávají se programu `cpu_validate`; nesoulad způsobí selhání příslušného případu. Případy 8bit VN a Harvard záměrně používají stejný přeložený zdroj, aby izolovaly nastavení topologie paměti.

Další automatické kontroly poskytují nezávislé reference pro konkrétní mechanismy:

| Mechanismus | Kontrola | Nezávislý očekávaný výsledek |
| --- | --- | --- |
| 8bitové ALU | všech 65 536 dvojic operandů pro ADD i SUB | výsledek nativní celočíselné aritmetiky plus samostatně odvozené příznaky přenosu, přetečení, nuly a záporného výsledku |
| Pořadí bajtů | zápis `0x1234` jako 16bitové hodnoty a kontrola každého bajtu | little endian: `34 12`; big endian: `12 34` |
| Aliasy registrů | zápis do rodiče a do maskovaných nebo výřezových aliasů | stávající testy registrů ověřují mapování bitů mezi rodičem a aliasem |
| Ochrana paměti | zápis do ROM a načtení instrukce z nespustitelné RAM | oba přístupy musí vyvolat chybu |
| Přerušení | provedení obsluhy a návrat přes uložené PC | vedlejší efekt obsluhy nastane a SP se obnoví |
| CALL/RET | validační program volá podprogram a kontroluje SP | dosáhne se návratové adresy a ukazatel zásobníku se vrátí na počáteční hodnotu |
| MMIO | assembler zapíše operandy a příkaz a přečte výsledek zařízení | `13 × 5 = 65` |

Stávající sady testů pokrývají také validaci JSON, návěští v assembleru, dekódování, izolaci instrukcí a dat v Harvardské architektuře a registry širší než 64 bitů. Strojově čitelné souhrny a záznam vznikají v `build/validation-results/` skriptem `run_validation.sh`.

## Interpretace a omezení

`cycles` a `simulation_steps` popisují řadič tohoto modelu včetně stavů načtení, dekódování, provedení a dokončení. Nejsou to nanosekundy a nesmí se porovnávat s hodinami fyzického procesoru. Záznam v JSON je důkaz pro konkrétní dvojici konfigurace a programu; není to důkaz správnosti pro každou možnou architekturu.

Srovnání rozlišuje úroveň modelování a způsob konfigurace. Ripes podporuje assembler RISC-V, modely mikroarchitektury procesoru, vstup a výstup mapovaný do paměti a telemetrii z příkazové řádky. Logisim-evolution simuluje obvody složené z komponent, nabízí komponenty systému na čipu a podporuje automatizované testovací vektory obvodů. Tento projekt zapisuje pole instrukcí, mikrokód, topologii paměti a deklarativní periferie v JSON a spouští je jedním jádrem v C++. Jde o srovnání rozsahu funkcí; netvrdí, že kterýkoli ze stávajících nástrojů nemá srovnatelné dílčí funkce, ani že je některý nástroj univerzálně lepší.

| Dimenze | Tento projekt | Ripes | Logisim-evolution |
| --- | --- | --- | --- |
| Hlavní model | ISA a mikrokód definované v JSON | ISA RISC-V s volitelnými modely procesoru | digitální obvod sestavený uživatelem; obsahuje komponenty SoC |
| Cíl konfigurace | formát instrukcí, registry, paměť, mikrokód, MMIO | podporovaná rozšíření RISC-V a model procesoru | struktura obvodu a parametry komponent |
| Automatizovaný důkaz | očekávané hodnoty registrů a JSON záznam po krocích | běhy z příkazové řádky a telemetrie procesoru | ověřování z příkazové řádky a testovací vektory |

Zdroje: [úvod do Ripes a poznámky k CLI](https://github.com/mortbopet/Ripes/blob/master/docs/introduction.md), [vydání Ripes](https://github.com/mortbopet/Ripes/releases), [příručka Logisim-evolution](https://mbaillif.github.io/Logisim-evolution-documentation/en/html/guide/index.html), [testovací vektory Logisim-evolution](https://mbaillif.github.io/Logisim-evolution-documentation/en/html/guide/verify/test.html), [knihovna SoC Logisim-evolution](https://mbaillif.github.io/Logisim-evolution-documentation/en/html/libs/soc/index.html).
