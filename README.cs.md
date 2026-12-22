# Přizpůsobitelný simulátor mikroprogramovaného procesoru

Datově řízené prostředí v C++ pro návrh a simulaci vlastních procesorových architektur. Architekturu, instrukční sadu, mikroprogramy i periferní zařízení lze definovat v souborech JSON. Projekt obsahuje assembler, vykonávací jádro a grafické rozhraní založené na Dear ImGui.

**Dokumentace:** [Konfigurace procesoru](CONFIGURATION.cs.md) · [Configuration reference (English)](CONFIGURATION.md) · [README (English)](README.md)

## Funkce

- Šířka datové i adresové sběrnice od 4 do 128 bitů po násobcích čtyř.
- Fyzické registry s hierarchickými podregistry, bitovými posuny a maskami.
- Von Neumannova i Harvardská paměť, nastavitelné pořadí bajtů a ochrana segmentů pro čtení (`R`), zápis (`W`) a vykonávání (`X`).
- ALU definovaná výrazy nebo krátkými programy; konfigurovatelná pravidla příznaků.
- Mikroprogramované instrukce, režimy latence, vícenásobné operace a vektorizovaná přerušení.
- Periferie mapované do paměti (MMIO), jejich registry, stav a reakce na čtení, zápis nebo tik hodin.
- Grafický simulátor se systémovým schématem sběrnic, assembler a editor konfigurací; vlastní příznaky ALU zadané výrazem (např. parita).
- Celé rozhraní česky i anglicky (přepínač **Jazyk**) a průvodce aplikací (**Prohlídka**).
- Verze pro prohlížeč (WebAssembly): simulátor i editor běží bez instalace ze statického hostingu.
- Výuka a ověřování: automatický hodnotitel studentských programů (`cpu_grade`, [návod](docs/autograder.cs.md)), porovnání záznamů vykonávání ([VALIDATION.cs.md](VALIDATION.cs.md)), [benchmarky](benchmarks/README.cs.md) a režim zadání, který zamkne část konfigurace.

## Požadavky a sestavení

Je potřeba CMake 3.20+, kompilátor a CMake toolchain s podporou nastaveného standardu C++26, vývojové knihovny SDL2, OpenGL a přístup k síti pro stažení `nlohmann/json` a Dear ImGui při první konfiguraci.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Hlavní programy `cpu_sim` a `cpu_configurator` se vytvoří ve výstupním adresáři sestavení; vedle nich `cpu_validate` (běh bez grafiky a porovnání záznamů, [VALIDATION.cs.md](VALIDATION.cs.md)) a `cpu_grade` (hodnotitel, [docs/autograder.cs.md](docs/autograder.cs.md)). Konkrétní umístění závisí na generátoru CMake.

### Verze pro prohlížeč

Obě aplikace jdou přeložit pomocí [Emscripten](https://emscripten.org/):

```bash
emcmake cmake -S . -B build-web -DCMAKE_BUILD_TYPE=Release
cmake --build build-web --target cpu_sim cpu_configurator
python3 -m http.server 8000 --directory build-web
```

Úvodní stránka je na `http://localhost:8000/`. Konfiguraci předávají aplikace přes localStorage a každá si pojmenuje svou záložku, takže **Spustit simulátor** a **Upravit v konfigurátoru** znovu použijí už otevřenou záložku. Workflow `.github/workflows/pages.yml` ho publikuje na GitHub Pages (nutné jednou zapnout Settings → Pages → Source: GitHub Actions). Podrobnosti jsou v [README.md](README.md#browser-build-webassembly).

## Jazyk a prohlídka

Jazyk (čeština/angličtina) se přepíná v poli **Jazyk** (okno Řízení, lišta konfigurátoru); první spuštění se řídí jazykem prohlížeče nebo systému. Překlady jsou v `src/ui/i18n/cs_*.hpp`. Při první návštěvě se spustí průvodce okny a kartami (přeskočení se pamatuje); znovu ho spustí tlačítko **Prohlídka** nebo `?tour=1` v prohlížeči.

## Grafický editor konfigurací

Poprvé tady? Postavte si první procesor za 30 minut podle [tutoriálu](docs/tutorial-first-cpu.cs.md). Samostatné návody: [ovládání konfigurátoru](docs/configurator-guide.cs.md) a [postup tvorby procesoru](docs/configurator-workflow.cs.md). K vykonávání a ladění programů slouží [návod k simulátoru](docs/simulator-guide.cs.md); postup ruční kontroly je v [seznamu UX testů](docs/ux-verification.cs.md).

Editor otevře prázdnou šablonu nebo existující soubor:

```bash
./build/cpu_configurator
./build/cpu_configurator configs/8bit.json
```

Karty pokrývají systém, registry, paměť, ALU, instrukce a periferie. Editor kontroluje konfiguraci průběžně podle pravidel simulátoru. Nabízí také surový JSON, náhled instrukcí, mikrooperací a diagnostiku s návrhy oprav. Úpravy podporují vrácení a opakování (`Ctrl+Z`, `Ctrl+Shift+Z` nebo `Ctrl+Y`); neuložené změny a mazání vyžadují potvrzení.

Tlačítko **Spustit simulátor** uloží konfiguraci a spustí simulátor. V simulátoru lze tlačítkem **Upravit v konfigurátoru** otevřít právě načtený soubor v editoru. Na desktopu běží nejvýše jedno okno každého programu: nové spuštění ukončí předchozí a má-li konfigurátor neuložené změny, první kliknutí jen varuje.

Podrobnosti o polích editoru, blocích periferních háčků, latenci a dalších funkcích jsou v [příručce editoru a konfigurace](CONFIGURATION.cs.md#7-grafický-editor-konfigurací).

## Spuštění simulátoru

Předejte programu cestu ke konfiguraci procesoru:

```bash
./build/cpu_sim configs/8bit.json
```

Ovládací panel (okno Řízení) umožňuje spouštět procesor po instrukcích nebo po taktech, vracet se v čase a ukazuje statistiky. Další panely zobrazují systémové schéma, mikrooperace, assembler, registry, paměť, zásobník a periferie. Předpřipravené konfigurace jsou ve složce `configs/`.

## Testy

Testovací sada pokrývá konfigurace, ALU, assembler, dekodér, registry, paměť, integraci procesoru, editor a diagnostiku, překladové tabulky, historii a statistiky, validační programy, benchmarky a hodnotitel. Po sestavení ji lze spustit z kořene projektu:

```bash
ctest --test-dir build --output-on-failure
```

## Diagramy

Zdrojové diagramy ve formátu Mermaid jsou ve složce `diagrams/`: celkový přehled (`complete`), třídy, automat řadiče, mikrooperace a české diagramy jednotlivých témat (datová cesta, přístup do paměti, přerušení, MMIO, okna a vlákna GUI, nástroje `cpu_validate` / `cpu_grade`, přenos konfigurace ve webové verzi). PNG lze vygenerovat pomocí Mermaid CLI (PNG se v repozitáři neukládají):

```bash
npm install -g @mermaid-js/mermaid-cli
./diagrams/generate_images.sh
```
