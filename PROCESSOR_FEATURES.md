# Funkce procesorového simulátoru

Dokument rozlišuje funkce, které jsou již v simulátoru implementované, a
rozšíření vhodná pro další vývoj. U nových funkcí je navržen výchozí stav tak,
aby zachovaly jednoduché chování současného simulátoru. Náročnější modely by
měly být volitelné v konfiguraci JSON.

## Existující funkce

| Oblast | Funkce | Popis současné podpory |
|---|---|---|
| Konfigurace | Datově řízená architektura | Architektura procesoru se načítá z JSON; instrukční sada není pevně zapsaná ve zdrojovém kódu. |
| Konfigurace | Parametrizované šířky | Datová a adresová sběrnice lze nastavit pro různé šířky podporované konfigurací. |
| Konfigurace | Validace konfigurace | Kontrolují se registry, opakované názvy, opcodes, šířky polí, segmenty a mikroprogramy. |
| Registry | Fyzické registry | Registry mají nastavitelnou šířku, počáteční hodnotu a roli, například `PC`, `SP` nebo `FLAGS`. |
| Registry | Aliasování a bitové řezy | Podregistry lze vytvářet pomocí offsetů, masek a hierarchického mapování bitů. |
| ALU | Výrazově definované operace | ALU operace se zapisují jako matematické a bitové výrazy v JSON. |
| ALU | Parser výrazů | Výrazy se tokenizují a vyhodnocují pomocí parseru a RPN reprezentace. |
| ALU | Stavové příznaky | Podporovány jsou například příznaky nulového výsledku, záporného výsledku, carry a overflow. |
| ALU | Vlastní příznaky výrazem | Příznak může mít jednořádkový výraz nad `a`, `b`, `c`, `res`, `max_val` (např. parita); podmínka skoku ho najde podle jména nebo typu. |
| Instrukce | Dekódování instrukcí | Instrukce mohou mít konfigurovatelné opcode, registry, immediate hodnoty a různé délky. |
| Instrukce | Immediate hodnoty | Assembler podporuje desetinné, hexadecimální (`0x`) a binární (`0b`) hodnoty. |
| Instrukce | Mikroprogramování | Instrukce se vykonávají pomocí mikrooperací jako `copy`, `alu`, `mem_read`, `mem_write`, `branch` a `halt`. |
| Instrukce | `STOREI` | Konfigurace `8bit.json` obsahuje zápis do paměti pomocí 16bitové adresy, například `STOREI R0, 0x2000`. |
| Časování | Mikrooperační krokování | Procesor lze krokovat po celých instrukcích nebo po jednotlivých mikrooperacích. |
| Časování | Latence ALU a instrukcí | Podporováno je dynamické, strict, bottleneck a additive časování. |
| Paměť | Von Neumannova architektura | Instrukce a data sdílejí jeden adresový prostor. |
| Paměť | Harvardova architektura | Instrukční a datová paměť mohou být oddělené. |
| Paměť | Segmentová ochrana | Segmenty mají oprávnění ke čtení, zápisu a vykonávání (`R/W/X`). |
| Paměť | Endianness | Lze nastavit little-endian nebo big-endian pořadí bajtů. |
| Paměť | Stránkovaná interní reprezentace | Paměť používá lazy alokaci dotčených stránek, takže nemusí alokovat celý adresový prostor. |
| Paměť | MMIO | Paměťové adresy lze mapovat na periferní zařízení. |
| Paměť | Port-mapped I/O | Periferie mohou být přístupné také prostřednictvím samostatných portů. |
| Přerušení | Vektorizovaná přerušení | Executor uloží návratovou adresu na zásobník a skočí na obslužnou adresu. |
| Periferie | Deklarativní periferie | Zařízení lze definovat pomocí registrů, stavových proměnných, podmínek a akcí v JSON. |
| Periferie | Periferní události | Podporovány jsou reakce na čtení, zápis a hodinový tick. |
| Assembler | Víceprůchodový assembler | Podporuje labely, `.equ`, `.db`, `.dw`, `.byte`, `.word`, `.ascii` a `.string`. |
| Assembler | Živé sestavování | Grafické rozhraní umožňuje upravovat a znovu sestavovat program za běhu. |
| GUI | Řízení běhu | K dispozici jsou `RUN`, `PAUSE`, `RESET`, `STEP INST`, `STEP UOP` a nastavení rychlosti. |
| GUI | Systémové schéma | Blokové schéma registrů, ALU, paměti, řídicí jednotky, sběrnic a periferií; aktivní cesta se rozsvítí a postupně doznívá, přiblížení a posun, legenda. |
| GUI | Čeština a angličtina | Celé rozhraní (simulátor, konfigurátor, diagnostika) lze za běhu přepnout mezi češtinou a angličtinou. |
| GUI | Prohlídka aplikace | Průvodce okny simulátoru a kartami konfigurátoru (česky i anglicky); přeskočení se pamatuje, jde spustit znovu. |
| GUI | Jedno okno od každého programu | Spuštění simulátoru z konfigurátoru (a naopak) nahradí předchozí okno stejného typu; neuložené změny konfigurátoru vyvolají varování. |
| Web | Verze pro prohlížeč | Simulátor i konfigurátor se kompilují do WebAssembly (Emscripten), běží ve statickém hostingu a předávají si konfiguraci přes localStorage. |
| GUI | Zobrazení registrů a paměti | Registry lze zobrazit hexadecimálně, desítkově i bitově; paměť má prohlížeč a zvýraznění PC. |
| Debugging | Breakpointy | V programovém pohledu lze nastavit breakpoint na adrese instrukce. |
| Debugging | Krokování zpět | Snapshoty registrů, paměti, executoru a periferií umožňují návrat až o 1000 kroků. |
| Debugging | Watchpointy | Lze sledovat čtení a zápisy na zadanou adresu a při zásahu zastavit běh. |
| Debugging | Execution trace | Uchovává se omezená historie posledních hodinových cyklů s PC, stavem a mikrooperací. |
| Statistiky | Statistiky vykonávání | GUI zobrazuje počet instrukcí, mikrooperací, čtení a zápisů do paměti, CPI a celkový počet cyklů. |
| Ověřování | Porovnání trace | `cpu_validate --compare` najde první rozdíl mezi dvěma záznamy vykonávání (po krocích i po instrukcích). |
| Ověřování | Benchmarky | `benchmarks/run_benchmarks.py` spouští stejné programy na více konfiguracích a režimech latence a vypisuje tabulky cyklů a CPI. |
| Výuka | Autograder a režim zadání | `cpu_grade` hodnotí studentské programy podle zadání v JSON; šablona zadání může v konfigurátoru zamknout část konfigurace. |
| Testování | Automatické testy | Každý hlavní subsystém má testy spouštěné přes CTest. |

## Doporučená nová rozšíření

| Nová funkce | Co bude dělat | Výchozí hodnota | Možnost vypnout | Pokročilost do práce | Efekt pro porotu |
|---|---|---|---|---|---|
| Konfigurovatelné feature flags | Umožní zapínat a vypínat volitelné části simulace přímo v JSON. | `false` pro nové modely | Ano, každou funkci samostatně | Nízká | Vysoký – ukáže promyšlený návrh a zpětnou kompatibilitu. |
| Zarovnání přístupů | Ověří, zda adresa odpovídá velikosti přístupu; chybné zarovnání vyvolá výjimku. | `disabled` | Ano | Nízká | Střední – realistický detail s malou implementací. |
| Procesorové výjimky | Rozliší neplatnou instrukci, ochranu paměti, neplatnou adresu a chybu zarovnání. | `enabled` | Ano, kromě základní ochrany paměti | Nízká až střední | Vysoký – simulátor bude reagovat jako skutečný procesor. |
| Tabulka vektorů | Přesměruje jednotlivé typy přerušení a výjimek na různé handler adresy. | `enabled` s výchozí tabulkou | Ano, lze použít pevné adresy | Střední | Vysoký – názorná ukázka systémového chování. |
| Priorita a maskování přerušení | Umožní nastavit prioritu přerušení a dočasně některé zdroje blokovat. | Priorita podle ID, maskování `false` | Ano | Střední | Vysoký – výrazně rozšíří existující interrupt model. |
| Programovatelný timer | Periferie bude odpočítávat cykly, nastavovat příznak a případně vyvolávat přerušení. | `disabled` | Ano | Nízká až střední | Vysoký – snadno se předvede živou ukázkou. |
| Jednoduchý MMU a stránkování | Přeloží virtuální adresu na fyzickou pomocí tabulky stránek a zkontroluje oprávnění. | `disabled` | Ano | Vysoká | Velmi vysoký – jedna z nejpůsobivějších systémových funkcí. |
| TLB | Urychlí překlad často používaných virtuálních adres a umožní sledovat hit/miss. | `disabled`, pokud není MMU aktivní | Ano | Střední až vysoká | Velmi vysoký – dobře se kombinuje s vizualizací a statistikami. |
| Jednoduchá cache | Simuluje cache line, hit, miss, latenci a počet přístupů do hlavní paměti. | `disabled` | Ano | Střední | Velmi vysoký – porota uvidí měřitelný dopad architektury. |
| Cache statistiky | Zobrazí počet hitů, missů, evikcí a průměrnou latenci. | `enabled` s cache | Ano | Nízká | Vysoký – z mála kódu vznikne názorné měření. |
| Pipeline stalls | Zastaví vykonávání při datovém nebo řídicím hazardu a započítá stall cykly. | `disabled` | Ano | Střední až vysoká | Velmi vysoký – ukáže rozdíl mezi ISA a mikroarchitekturou. |
| Forwarding | Předá výsledek mezi pipeline fázemi bez čekání na zápis do registru. | `disabled` | Ano | Vysoká | Velmi vysoký – působivé, ale vyžaduje pečlivé testy. |
| Flush po skoku | Zruší instrukce načtené za skokem a započítá ztracené cykly. | `enabled` v pipeline režimu | Ano | Střední | Vysoký – názorně ukáže cenu větvení. |
| Jednoduchá predikce skoků | Použije strategii `taken` nebo `not-taken` a sleduje úspěšnost predikce. | `not-taken` | Ano | Střední | Vysoký – vhodné pro graf statistik. |
| DMA řadič | Přenese blok dat mezi periferií a pamětí bez vykonávání instrukce pro každý bajt. | `disabled` | Ano | Střední | Velmi vysoký – dobře demonstruje spolupráci CPU a periferie. |
| Programovatelné řídicí registry | Přidá registry pro režim procesoru, maskování přerušení, stav MMU a řízení cache. | `disabled`, pokud nejsou v konfiguraci | Ano | Střední | Vysoký – přiblíží simulátor architekturám RISC-V nebo ARM. |
| Uživatelský a privilegovaný režim | Zakáže privilegované operace z uživatelského režimu a vyvolá výjimku. | Jeden privilegovaný režim | Ano | Střední až vysoká | Velmi vysoký – důležitý základ pro simulaci operačního systému. |
| Atomické instrukce | Umožní bezpečné operace typu compare-and-swap nebo atomic add. | `disabled` | Ano | Střední | Střední až vysoký – užitečné hlavně pro vícevláknové modely. |
| UART s FIFO | Přidá frontu pro příjem a vysílání dat a možnost přerušení při změně stavu. | `disabled`, současný UART beze změny | Ano | Nízká až střední | Vysoký – snadno viditelné při demonstraci terminálu. |
| Export trace a statistik | Uloží historii vykonávání a statistiky do JSON nebo CSV pro další analýzu. | `disabled` | Ano | Nízká | Vysoký – zlepší reprodukovatelnost a odbornou prezentaci výsledků. |

## Doporučená minimální sada

Pro rozšíření simulátoru bez přílišného nárůstu složitosti bych zvolil:

1. konfigurovatelné feature flags,
2. procesorové výjimky,
3. programovatelný timer,
4. jednoduchou cache se statistikami,
5. export trace a statistik,
6. jednoduché pipeline stalls,
7. volitelnou podporu stránkování jako pokročilý modul.

Stránkování, TLB a forwarding bych implementoval až po stabilizaci základního
modelu. Všechny nové funkce by měly mít výchozí hodnotu `false`, pokud by jejich
zapnutí měnilo chování existujících konfigurací. Díky tomu zůstane zachována
jednoduchá demonstrace současného simulátoru a zároveň bude možné předvést
realističtější režim.

## Aktuální stav této branch

Pokročilé prvky jsou volitelné a načítají se výhradně z objektu `features` v
JSON. Bez jejich zapnutí se původní konfigurace chovají stejně.

| Prvek | JSON klíče | Aktuální model |
|---|---|---|
| Zarovnání | `alignment_check` | Kontrola přirozeného zarovnání vícebajtového přístupu. |
| MMU/TLB | `mmu`, `tlb`, `page_bits`, `tlb_entries`, `page_table` | Překlad po stránkách, oprávnění R/W/X, TLB hit/miss. |
| Cache | `cache.enabled`, `line_size`, `line_count`, `hit_latency`, `miss_latency` | Direct-mapped cache s write-through zápisem a statistikami. |
| Pipeline | `pipeline.*` | Hazard stalls, volitelné forwarding, branch flush a predikce taken/not-taken. |
| Přerušení | `interrupts`, `interrupts_masked`, `interrupt_vectors` | Maskování, priorita a vektorová cílová adresa. |
| DMA | `dma` | Deklarativní periferie může volat `dma_copy(source, destination, count)`. |
| Atomics | `atomics` | Mikrooperace `atomic_cas` provádí compare-and-swap. |
| Export | `export.enabled`, `path`, `format` | Po zastavení CPU exportuje trace a statistiky do JSON/CSV. |

Timer a UART lze nadále skládat přes existující deklarativní periferie a její
`tick_behavior`; není kvůli nim potřeba další pevně zabudovaný hardware.
