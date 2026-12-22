# Grafický konfigurátor: postup tvorby procesoru

[English](configurator-workflow.md)

Tento postup navazuje na [ovládání konfigurátoru](configurator-guide.cs.md). Pro první seznámení otevřete `configs/8bit.json` nebo na webu otevřete Mini8 přes **Návrh s průvodcem**. Zvolte **Navrhnout procesor krok za krokem**. Připravte si kopii, aby původní konfigurace zůstala beze změny.

Průvodce prochází sedm zastávek: **Systém → Registry → Paměť → ALU → Instrukce → Periferie → Problémy**. Přechod na další krok neznamená, že je předchozí krok hotový.

## 1. Systém, registry a paměť

Na kartě **Systém** nastavte název a šířky datové a adresové sběrnice. Na kartě **Registry** přidejte registry a přiřaďte odpovídající role programovému čítači, zásobníku a příznakům. Podregistry mohou vybírat souvislý rozsah pomocí offsetu nebo jednotlivé bity pomocí masky. Překryvy zkontrolujte na bitovém přehledu.

Na kartě **Paměť** zvolte společnou nebo oddělenou instrukční a datovou paměť, pořadí bajtů a segmenty. Šířka adresy určuje velikost adresního prostoru, nikoli množství přidělené paměti. U každého segmentu nastavte rozsah a oprávnění R, W a X. Podrobnosti a omezení polí jsou v [referenci konfigurace](../CONFIGURATION.cs.md).

## 2. ALU a instrukce

Na kartě **ALU** definujte příznaky a operace. Operace může používat výraz nebo program; její latence určuje počet taktů operace. Vstupy `a`, `b` a `c` se připojí argumenty mikrooperace instrukce. Vlastní příznak (například paritu) přidáte tlačítkem **+ Přidat příznak**, zadáte mu Výraz jako `(res & 1) == 0`, uvedete ho v pravidlech příznaků operací, které ho mají měnit (`P = x`), a otestujete v mikrooperaci `branch`; viz [Vlastní příznaky](configurator-guide.cs.md#vlastní-příznaky).

Na kartě **Instrukce** přidejte instrukci, nastavte opcode a kódování a přidejte mikrooperace. Editor synchronizuje opcode s první položkou kódování. Po výběru akce nabízí odpovídající argumenty, registry a operandy; pro literál nebo vlastní hodnotu lze zvolit příslušnou možnost. Při změně akce se odstraní argumenty, které k nové akci nepatří.

Náhled instrukce zobrazuje zápis v assembleru, přeložené bajty, pokud lze ukázku sestavit, dále operandy, mikrooperace a časování. Režimy latence jsou `dynamic`, `strict`, `bottleneck` a `additive`. Bez nastavené instrukční latence se použije `dynamic`. Pro přesný význam polí a argumentů použijte [referenci mikrooperací](../CONFIGURATION.md#53-microop).

## 3. Periferie

Na kartě **Periferie** přidejte zařízení a jeho registry. Běžné paměťové segmenty se nesmějí překrývat. Pokud se záměrně překrývají rozsahy paměťově mapovaných periferií, datový přístup obslouží poslední zaregistrované zařízení v daném rozsahu. Simulátor má u přenosu ukázat právě toto zařízení, ne všechna zařízení na stejné adrese. Parametry a vnitřní stav se upravují jako řádky `key = value`. Chování `on_read`, `on_write` a `tick_behavior` lze upravit v režimu **Bloky** nebo **Text**.

V blokovém editoru vložte `if`, `assign` nebo `call` z palety; bloky lze přetahovat i přesouvat tlačítky. Podmínka může obsahovat větve then a else. Neznámé typy uzlů zůstávají zachované a zobrazují se šedě; upravit je lze v textovém režimu. Tlačítka příkladů vloží ukázkovou periferii nebo háček.

## 4. Kontrola a spuštění

Otevřete **Problémy**, projděte hlášené chyby a kliknutím přejděte na odpovídající pole. Po opravě použijte **Spustit simulátor s konfigurací**. Pro trvalou kopii použijte **Uložit**; spuštění na webu jen předá model a zdrojový soubor neuloží. Karta může obsahovat varování; pokud je konfigurace platná a varování rozumíte, seznam nemusí být prázdný. V simulátoru zkuste krátký program s ručně ověřitelným výsledkem a sledujte registry, paměť, mikrooperace a periferie. Viz [ovládání simulátoru](simulator-guide.cs.md) a [kontrolní seznam UX](ux-verification.cs.md).
