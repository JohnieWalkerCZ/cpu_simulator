# Grafický konfigurátor: ovládání

[English](configurator-guide.md) · [Ovládání simulátoru](simulator-guide.cs.md)

Konfigurátor upravuje JSON definici procesoru. Podrobný význam konfiguračních polí popisuje [česká příručka konfigurace](../CONFIGURATION.cs.md) a [úplná anglická reference](../CONFIGURATION.md). Postup při tvorbě architektury najdete v [průvodci konfigurací](configurator-workflow.cs.md).

## Spuštění

Z kořene projektu sestavte a spusťte editor:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target cpu_configurator
./build/cpu_configurator
./build/cpu_configurator configs/8bit.json
```

Bez argumentu se otevře nová šablona. Cesta jako argument otevře existující konfiguraci. Požadavky na sestavení jsou v [README](../README.cs.md).

## Soubor a hlavní panel

- **Nový** vytvoří šablonu; tlačítka předloh načtou dodané konfigurace.
- **Otevřít** otevře soubor z cesty na liště; pod ní jsou dostupné poslední soubory. Pro vlastní soubor ve webové verzi použijte **Nahrát JSON...**.
- **Uložit** zapíše dokument do zobrazené cesty. Chcete-li kopii, zadejte do pole **Soubor:** jinou cestu a pak zvolte **Uložit jako**. Ve webové verzi se JSON stáhne.
- **Spustit simulátor s konfigurací** ověří model a spustí ho v simulátoru. Desktop nejdřív uloží soubor na zadanou cestu; cíl `cpu_sim` musí být sestaven vedle konfigurátoru. Web předá samostatnou kopii, ale neuloží zdrojový dokument ani nezruší upozornění na neuložené změny. Když prohlížeč předání zablokuje, nechte zdrojovou kartu otevřenou a povolte vyskakovací okna nebo stáhněte konfiguraci tlačítkem **Uložit**. V simulátoru otevře konfiguraci zpět tlačítko **Upravit v konfigurátoru**.
- **Zpět** a **Znovu** vracejí a opakují změny, maximálně 50 kroků. Mazání a opuštění neuložených změn vyžadují potvrzení.
- **Prohlídka** ukazuje ovládání a lze ji přehrát znovu. **Navrhnout procesor krok za krokem** je samostatný průvodce, který otvírá karty podle pořadí návrhu a upozorňuje na související problémy. Návrh za vás nemění.
- Vpravo na liště jsou volby **Motiv**, **Jazyk** (čeština / angličtina, platí pro celou aplikaci) a **Měřítko UI**.

| Zkratka | Akce |
| --- | --- |
| Ctrl+S | Uložit |
| Ctrl+Z | Vrátit změnu |
| Ctrl+Shift+Z nebo Ctrl+Y | Opakovat změnu |
| Ctrl+D | Duplikovat vybranou položku aktivní karty |

Zkratky se nespouštějí při úpravě textového pole. Měřítko rozhraní lze změnit v horním panelu; nastavení a poslední soubory se ukládají do `~/.config/cpu_configurator/settings.txt`.

## Karty

- **Systém**: název a šířky sběrnic.
- **Registry**: fyzické registry a jejich podregistry. Barevný přehled bitů ukazuje obsazení i překryvy. Seznam lze filtrovat a položky duplikovat.
- **Paměť**: architektura paměti, pořadí bajtů a segmenty s oprávněními.
- **ALU**: příznaky a operace definované výrazem nebo programem; operace mají vlastní latenci. Příznak může mít vlastní výraz (viz [Vlastní příznaky](#vlastní-příznaky)). **+ Přidat příznak** vybere první volný bit a nepoužité jméno.
- **Instrukce**: instrukce, jejich kódování a mikrooperace. Náhled ukazuje assemblerový tvar, operandy a výslednou latenci.
- **Problémy**: diagnostika celé konfigurace. Kliknutí na problém přejde na příslušnou položku.
- **Periferie**: periferie, registry, stav a chování při čtení, zápisu a tiku.
- **JSON**: přímá úprava dokumentu. **Použít JSON** použije koncept. **Načíst znovu z dokumentu** se nejprve zeptá, zda ho má zahodit. Nepoužitý koncept se počítá jako neuložená práce a blokuje uložení, spuštění i vrácení změn dokumentu, dokud ho nepoužijete nebo nezahodíte. Pokud mají pole nepodporovaný tvar, najdete je přes kartu **Problémy** a opravíte na kartě JSON.

U složitějších polí zobrazí symbol `(?)` krátkou nápovědu. Stavový řádek shrnuje platnost konfigurace. Export a spuštění simulátoru jsou při neplatné konfiguraci zablokované.

Uložením se JSON znovu naformátuje s odsazením dvou mezer; pořadí klíčů a zalomení se mohou změnit.

## Prohlídka rozhraní nebo průvodce návrhem

- **Prohlídka** slouží k seznámení s ovládáním. Otevřete předvolbu, podívejte se na lištu a projděte karty. Prohlídku ukončíte klávesou Esc.
- **Navrhnout procesor krok za krokem** pomáhá s úpravou konfigurace. Spusťte průvodce z horní lišty po skončení prohlídky. Ve webové verzi otevře tlačítko **Návrh s průvodcem** na úvodní stránce rovnou Mini8. Volby **Předchozí krok**, **Pokračovat** a **Zobrazit tento krok** nepřepisují vaše úpravy. Tlačítko **Zavřít průvodce** jej skryje. Co zkontrolovat na každé kartě, ukazuje [postup návrhu](configurator-workflow.cs.md).
- Navigace na webu jen otevře nebo vybere pracovní prostředí; rozpracovaný JSON nepřenáší. K přenosu slouží **Spustit simulátor s konfigurací**. Než tím nahradíte aktuální běh simulátoru, uschovejte si případný rozpracovaný program.

## Vlastní příznaky

Kromě vestavěných pravidel (`result_zero`, `result_negative`, `carry_add`, `carry_sub`, `overflow_add`, `overflow_sub`) lze příznak definovat výrazem. Na záložce **ALU** přidejte příznak a vyplňte **Výraz**; v JSON je to klíč `expression` u příznaku:

```json
"alu": {
  "flags": [
    { "name": "Z", "bit": 0, "type": "zero" },
    { "name": "P", "bit": 4, "type": "parity",  "expression": "(res & 1) == 0" },
    { "name": "G", "bit": 5, "type": "greater", "expression": "res > a" },
    { "name": "H", "bit": 6, "type": "half",    "expression": "((a & 15) + (b & 15)) > 15" }
  ],
  "operations": [
    { "name": "ADD", "code": 1, "expression": "a + b", "latency": 1,
      "flag_rules": { "Z": "result_zero", "P": "x", "G": "x", "H": "x" } }
  ]
}
```

- Výraz smí používat `a`, `b`, `c` (vstupy ALU), `res` (výsledek) a `max_val` (samé jedničky v šířce operandu), čísla a operátory `+ - * / & | ^ ~ << >> == != < <= > >= && || !`. Příznak se nastaví, když je výraz nenulový.
- Operace mění příznak jen tehdy, když ho uvádí v `flag_rules`. Pokud má příznak vlastní výraz, hodnota pravidla se ignoruje (`"x"` výše je zástupná). Hodnotou pravidla může být i výraz, takže jeden příznak lze v každé operaci počítat jinak.
- Příznak je jeden bit registru s rolí `status_flags`, takže `bit` se musí vejít do jeho šířky a nesmí se opakovat. Neznámé jméno ve výrazu udělá konfiguraci neplatnou (viz **Problémy**).
- Skok může testovat libovolný příznak podle `name` nebo `type`, s `!` pro negaci: `"condition": "G"`, `"condition": "!parity"`.
