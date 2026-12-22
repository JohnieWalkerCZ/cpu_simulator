# Simulátor: sledujte průběh instrukce

[English](simulator-guide.md) · [Ovládání konfigurátoru](configurator-guide.cs.md)

## První program

Na úvodní stránce pod nadpisem **Můj první program** zvolte **Spustit lekci**. Vestavěný procesor **8-Bit** načte pozastavenou ukázku sčítání 5 + 3. Tlačítko **Prohlídka** spustí prohlídku aktuálního pohledu znovu; klávesou Esc ji ukončíte. V původní ukázce sledujte:

| Provedený krok | Co zkontrolovat |
| --- | --- |
| První instrukce | `R0 = 5` |
| Druhá instrukce | `R1 = 3` |
| Sčítání | `R0 = 8`, `R1 = 3` |
| Zastavení | Běh se zastaví a obě hodnoty zůstanou vidět. |

Používejte **Další instrukce** a porovnávejte zvýrazněný řádek zdroje, registry a panel **Co se právě stalo?**. Kliknutí na prvek schématu otevře jeho vysvětlení. Kliknutí na hodnotu registru ukáže binární a šestnáctkový zápis i interpretaci se znaménkem. Ukázka se automaticky nenačítá u všech procesorů: vlastní konfigurace může mít jiné registry, instrukce i syntaxi. Volba **Otevřít editor** spustí vestavěný procesor bez předem načteného sčítání.

## Běh a krokování zpět

| Akce | Co dělá |
| --- | --- |
| **Připravit program** | Přeloží aktuální text, nahraje výsledek a začne nový běh. Použijte znovu po úpravě zdrojového kódu. |
| **Spustit program** / **Pozastavit program** | Spustí nebo pozastaví automatické vykonávání. U vestavěného příkladu se na začátku může zobrazit **Spustit ukázku**. |
| **Další instrukce** | Dokončí jednu instrukci. |
| **Další mikrooperace** | Posune procesor o jeden hodinový cyklus. V cyklu se může načítat či dekódovat instrukce, vykonávat operace, čekat nebo provést více mikrooperací podle časování. |
| **Krok zpět** | Obnoví předchozí zaznamenaný stav procesoru a pozastaví běh. Nejde nutně o celou instrukci ani o jediný cyklus. Úpravy textu se tím nevracejí. |
| **Začít znovu** | Vrátí načtený program na začátek a vymaže historii; text v editoru zůstane. Nenahrazuje přípravu upraveného zdroje. |

Přepínač **Základní / Pokročilý** mění rozložení, nikoli procesor. V pokročilém pohledu najdete časovou osu v panelu **Řízení**, hodnoty v panelu **Registry**, paměť a sledování adres v panelu **Paměť**, příznaky v panelu ALU a mapovaná zařízení v panelu **Periferie (I/O)**. Časová osa obsahuje jen zaznamenané stavy. Když pokračujete ze staršího stavu, pozdější zaznamenané stavy se zahodí. Chcete-li zastavit u vybrané instrukce nebo při přístupu k adrese, nastavte před spuštěním bod zastavení nebo sledování adresy.

Před výběrem jiné předvolby program zkopírujte nebo stáhněte. Volba **Zrušit** v potvrzení ponechá aktuální běh. Potvrzením se procesor vymění a historie běhu se smaže; předchozí program nemusí být pro nový procesor platný. V prohlížeči samotná navigace **Simulátor** nebo **Konfigurátor** model nepřenáší. Chcete-li spustit právě upravený JSON, použijte v editoru **Spustit simulátor s konfigurací**. Tím se může nahradit již otevřená relace simulátoru; nejprve si uschovejte zdrojový kód, který chcete zachovat. Viz [kontrola a spuštění konfigurace](configurator-workflow.cs.md#4-kontrola-a-spuštění).

Přenos modelu v prohlížeči je dočasný. Uložte si JSON, místo abyste spoléhali na záložku s odkazem přenosu. Pokud data už nejsou dostupná, vraťte se na úvod nebo otevřete soubor v konfigurátoru a spusťte ho znovu. Bez WebGL 2 vás oznámení při spuštění odkáže na verze pro počítač.

## Pokročilé pojmy

- **Přerušení.** Zařízení může požádat procesor o pozornost. V tomto modelu se čekající přerušení zpracuje na konci instrukce. Rozhodují nastavené vektory, priority a maskování. Při vstupu do obsluhy se změní programový čítač a procesor s ukazatelem zásobníku uloží návratovou adresu. Před dalším krokem zkontrolujte čítač a zásobník. Příklad pole `features.interrupt_vectors` je v předvolbě [8-Bit Realistic](../configs/8bit_realistic.json).
- **Režim procesoru.** Pokud architektura zapíná kontrolu oprávnění, může být privilegovaná instrukce nebo přístup k registru v uživatelském režimu odmítnut. Jde o pravidlo navrženého procesoru, ne omezení rozhraní. Mikrooperace nemůže uživatelskému kódu libovolně vrátit privilegovaný režim.
- **Portový vstup a výstup.** `port_read` a `port_write` pracují s čísly portů v samostatném prostoru, ne s běžnými adresami paměti. Paměťově mapovaný vstup/výstup (MMIO) naopak používá běžné datové čtení či zápis na adresu zařízení. Stejné číslo portu a adresy neznamená stejný cíl přístupu.
- **Registry koprocesoru.** `coproc_read` a `coproc_write` vybírají jednotku a registr v této jednotce. Konfigurace registr označí jako koprocesorový a uvede obě ID; nejde o přesný časový model samostatného čipu.
- **Časování.** Počet taktů určuje konfigurace a simulované čekání, ne rychlost počítače nebo prohlížeče. Čekání označené jako závislost v pipeline nedokazuje hardwarově věrný souběh více instrukcí.

Přesná pole konfigurace jsou v [referenci mikrooperací](../CONFIGURATION.md#53-microop) a [referenci periferií](../CONFIGURATION.md#6-declarative-mmio-peripherals).
