# Kontrolní seznam UX

[English](ux-verification.md) · [Ovládání simulátoru](simulator-guide.cs.md) · [Postup návrhu](configurator-workflow.cs.md)

Seznam pokrývá sedm oblastí, které byly hlášeny jako zbývající po čtyřech etapách úprav. Původní audit s prioritami tu není, proto splnění tohoto seznamu samo o sobě neznamená uzavření celého auditu. Pracujte s kopiemi konfigurací a programů. Zapište commit, operační systém či prohlížeč, rozměry okna a jazyk; neprovedenou kontrolu tak výslovně označte.

## Automatické testy

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j2
ctest --test-dir build --output-on-failure
```

Pro cílenou kontrolu začněte testy `test_learning`, `test_i18n`, `test_history`, `test_memory`, `test_config_parser` a `test_config_diagnostics`. Test `test_configurator_recovery` kontroluje zachování dokumentu při chybném načtení. Test `test_web_shell` (vyžaduje Node.js) ověřuje chybové stavy vstupní webové stránky a předávání konfigurace bez skutečného prohlížeče. Ověřují jednotlivé případy chování, nikoli běh v prohlížeči, čitelnost přeložených obrazovek ani každou podporovanou architekturu.

## Ruční scénáře

| Oblast | Příprava a postup | Co ověřit |
| --- | --- | --- |
| 1. První spuštění | V čistém profilu prohlížeče zvolte **Spustit lekci**. Projděte lekci a zopakujte ji přes **Prohlídka**. Zvlášť vyzkoušejte **Otevřít editor**. | Lekce začne vestavěným příkladem; po vykrokování je `R0 = 8`, `R1 = 3`. Samostatný editor se otevře bez předem načteného příkladu. |
| 2. Vlastní procesory | Spusťte **Návrh s průvodcem**, uložte kopii Mini8 a spusťte [program z tutoriálu](tutorial-first-cpu.cs.md#krok-7-spuštění-programu). V jiné kopii zkuste 9bitovou datovou sběrnici a běžný registr, 12bitovou adresovou sběrnici a paměť menší než 4096 adres. Samostatně vyzkoušejte 8-Bit Harvard a 16-Bit RISC Lab. | Mini8 skončí s `A = 15`, `C = 0`. U 9bitového registru je rozsah bez znaménka 0–511; 12bitová adresová sběrnice nabízí 4096 možných adres, ne nutně 4096 přidělených bajtů. Harvard má samostatnou instrukční a datovou paměť; v laboratorní předvolbě je vidět přístup k zařízení. |
| 3. Čeština a angličtina | Přepněte **Jazyk** v základním a pokročilém pohledu. Navštivte úvodní stránku i všechny karty konfigurátoru včetně průvodce, problémů, dialogů a dostupných panelů zařízení. Změňte jazyk během vykonaného programu. | Popisky, nápověda, chyby a navazující akce jsou srozumitelné a konzistentní. Kód, klíče JSON, názvy registrů a další identifikátory se nepřekládají. Změna jazyka nezruší stav simulace. |
| 4. Pokročilá vysvětlení | V pokročilém pohledu prohlédněte stav přerušení a režimu, a pak popis mikrooperace v konfiguraci s portem nebo registrem koprocesoru. Viz [pokročilé pojmy](simulator-guide.cs.md#pokročilé-pojmy). | Popisy uvádějí příslušný režim nebo adresní prostor, rozlišují čekající a obsloužené přerušení a nezaměňují adresu zařízení, port a ID koprocesoru. |
| 5. Stav a chyby | Vykrokujte sčítání a zvolte **Krok zpět**. Upravte text bez nové přípravy a pak začněte znovu. Zrušte přepnutí předvolby; následně uschovejte zdroj a změnu potvrďte. V konfigurátoru zkuste neplatný operační kód nebo překryv segmentů. Záměrný překryv MMIO zkoušejte zvlášť. | Krok zpět obnoví předchozí zaznamenaný stav. Nový začátek ponechá text, ale smaže historii. Zrušení zachová běh; potvrzení vytvoří běh bez staré historie. Vadný zápis JSON nebo dokument typu `[]` ponechá aktivní dokument beze změny. Chybná použitá konfigurace se nespustí. U záměrného překryvu MMIO přehled označí zařízení, které čtení či zápis skutečně obsloužilo. |
| 6. Čitelnost | Při rozměrech např. 1280 × 800 a 1024 × 768 přečtěte delší nápovědy v obou jazycích a zkuste změnit velikost panelů. Požádejte nového uživatele, aby našel výsledek od úvodní stránky bez pomoci. | Hlavní ovládací prvky zůstávají použitelné, dlouhé texty se zalamují a nezakrývají trvale hlavní úlohu. Výsledek, čas a nápovědu zapisujte odděleně od interních testů; jeden průchod nedokazuje výukový přínos. |
| 7. Dokumentace | Projděte [ovládání simulátoru](simulator-guide.cs.md), [ovládání konfigurátoru](configurator-guide.cs.md) a [postup návrhu](configurator-workflow.cs.md) v obou jazycích. | Popsané ovládací prvky existují v odpovídajícím pohledu a příklady mají uvedený výsledek. Pokud v prohlížeči selže grafický kontext, zaznamenejte chybu a spusťte desktop zvlášť; desktopový průchod není úspěšný webový test. |

Pro **přenos na webu** si připravte dvě platné konfigurace s odlišným názvem. První spusťte z konfigurátoru, v simulátoru upravte assembler a potom z konfigurátoru spusťte druhou. Pokud prohlížeč vyžádá potvrzení přepsání, zrušte ho a ověřte, že zůstal první procesor i jeho běh. Zdroj nejprve uschovejte a pak obnovte starou kartu: má se načíst první procesor, po obnovení stránky se ale nezaručuje zachování rozpracovaného běhu. Přenos zopakujte a přijměte jej; má se načíst druhý procesor. Po otevření zkopírovaného odkazu přenosu v novém čistém profilu má aplikace oznámit chybějící konfiguraci místo tichého spuštění 8-Bit. Technické podrobnosti a odkazy u chybějícího WebGL zkontrolujte zvlášť.

Zablokujte vyskakovací okna a pokus zopakujte po úpravě zdrojové konfigurace: adresa zdrojové karty, její dokument i příznak neuložené práce musí zůstat beze změny. Zkuste otevřít dokument obsahující jen název a dokument s příznaky ALU ve tvaru objektu místo pole; oba mají zůstat otevřené pro diagnostiku a opravu v JSON. Napište koncept, nepoužívejte ho a zkuste dokument nahradit nebo zavřít. Po zrušení musí zůstat přesně stejný koncept. Na desktopu zkuste nahradit běh s vlastním programem nebo zaznamenanými kroky. První pokus má varovat, ne ukončit běh. Potvrzením je až zopakování stejného požadavku pro stejný cílový proces.
