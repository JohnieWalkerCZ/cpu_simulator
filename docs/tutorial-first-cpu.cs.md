# Tutoriál: první procesor za 30 minut

Vyjdete z malé 4bitové předvolby `tiny4`, rozšíříte ho na 8 bitů, přidáte registr a čtyři instrukce a spustíte na něm skutečný program (5 × 3 opakovaným sčítáním). Nepotřebujete znát mikrokód, stačí vědět, co je registr a instrukce. [English](tutorial-first-cpu.md)

Hotový procesor je v souboru [`configs/mini8.json`](../configs/mini8.json). Když se zaseknete, otevřete ho a porovnejte. Test (`tests/test_tutorial.cpp`) spouští přesně programy z tohoto návodu, takže uvedené výsledky jsou ověřené.

## Co potřebujete

- Přeložený `cpu_configurator` a `cpu_sim` (viz [README](../README.cs.md)) nebo binárky z vydání (release).
- 30 minut.

```bash
./build/cpu_configurator
```

## Celkový obraz

Procesor je zde soubor JSON o pěti částech. Konfigurátor ho upravuje za vás.

| Část | Na co odpovídá | Záložka konfigurátoru |
| --- | --- | --- |
| Sběrnice a paměť | Jak jsou široká data a adresy? Co lze zapisovat? | Systém, Paměť |
| Registry | Kam procesor ukládá hodnoty? | Registry |
| ALU | Jaké výpočty existují a jaké nastavují příznaky? | ALU |
| Instrukce | Jak vypadá instrukce v paměti a co dělá? | Instrukce |
| Periferie | Co je připojeno k paměti? (dnes nepotřeba) | Periferie |

Instrukce je dána **kódováním** (co znamenají jednotlivé bity) a **mikrokódem** (krátký seznam kroků jako „copy“, „alu“, „branch“).

## Krok 1: začněte od `tiny4`

1. V horní liště klikněte na předvolbu **tiny4**.
2. Do pole **Soubor:** zadejte `my_cpu.json` a zvolte **Uložit jako**; zachováte tím původní předvolbu.

`tiny4` má dva 4bitové registry `A` a `B`, čítač instrukcí `PC`, registr `FLAGS` a tři instrukce: `MOV`, `ADD`, `HLT`. Na záložce **Instrukce** vyberte `ADD`. Kódování je `1, dest, src`: operační kód 1 a dvě pole pro registry. Jediná mikrooperace je krok `alu`: spočítej `ADD_OP` z `@dest` a `@src`, výsledek ulož do `@dest` a aktualizuj příznaky. `@dest` a `@src` znamenají „registr, který instrukce uvádí“.

## Krok 2: rozšíření na 8 bitů

1. Záložka **Systém**: název `Mini8`, šířka datové sběrnice `8`, šířka adresní sběrnice `8`.
2. Záložka **Paměť**: velikost paměti `256`. Seznam segmentů nechte prázdný: vznikne jedna plochá oblast pro čtení, zápis i spouštění.
3. Záložka **Registry**: šířku `A`, `B`, `PC` a `FLAGS` nastavte na `8`.

## Krok 3: přidejte registr C

Na záložce **Registry** klikněte na **+ Přidat registr** a vytvořte univerzální registr `C`, šířka `8`, počáteční hodnota `0`.

Proč `C`? Program níže odpočítává v `C` a přitom přičítá `B` do `A`.

## Krok 4: podívejte se na ALU

Otevřete záložku **ALU**. Jsou tam dvě operace a dva příznaky:

- `ADD_OP` (`a + b`) a `SUB_OP` (`a - b`).
- Příznak `Z` (nula) a `C` (přenos), nastavované pravidly jako `result_zero`.

Nic neměníte. Všimněte si, že `SUB_OP` nastaví `Z`, když je výsledek nula. Využijeme to k ukončení smyčky.

## Krok 5: přidejte čtyři instrukce

Na záložce **Instrukce** čtyřikrát klikněte na **+ Přidat instrukci**. Editor každé přidělí první volný operační kód (2, 3, 4, 5). Nastavte je takto. Kroky přidáte tlačítkem **+ Přidat mikrooperaci**.

| Název | Kódování | Mikrooperace |
| --- | --- | --- |
| `SUB` | `2, dest, src` | `alu`: op `SUB_OP`, a `@dest`, b `@src`, out `@dest`, update flags |
| `LDI` | `3, dest, imm8` | `copy`: source `@imm8`, dest `@dest` |
| `SUBI` | `4, dest, imm8` | `alu`: op `SUB_OP`, a `@dest`, b `@imm8`, out `@dest`, update flags |
| `JNZ` | `5, address` | `branch`: condition `!Z`, target `@address` |

Slovy: `LDI` nahraje konstantu do registru, `SUBI` odečte konstantu a nastaví `Z`, `JNZ` skočí, pokud poslední výsledek nebyl nula.

Náhled pod instrukcí ukazuje její zápis v assembleru, např. `LDI dest, imm8`.

## Krok 6: kontrola a spuštění

Otevřete **Problémy** a opravte případné chyby. Kliknutím na problém přejdete na příslušné pole. Projděte varování a zvolte **Spustit simulátor s konfigurací** (nejdřív konfiguraci uloží).

## Krok 7: spuštění programu

V simulátoru otevřete okno **Assembler**, vložte program a klikněte na **Připravit program**:

```asm
LDI A, 0        ; A = 0 (součet)
LDI B, 5        ; B = 5
LDI C, 3        ; C = 3 (čítač smyčky)
loop:
ADD A, B        ; A = A + B
SUBI C, 1       ; C = C - 1, nastaví Z, když C dojde na 0
JNZ loop        ; opakuj, dokud C není 0
HLT
```

**Další instrukce** provede jednu instrukci, **Další mikrooperace** posune simulaci o jeden takt a **Spustit program** zahájí souvislý běh. V okně **Registry** uvidíte `A`: 0, 5, 10, 15 a `C`: 3, 2, 1, 0. Program skončí po 13 instrukcích (3 přípravné, 3 průchody smyčkou po 3 instrukcích, 1 zastavení) s hodnotou `A = 15`.

Co si všimnout:

- Assembler přeložil `loop` na adresu 9: před ním jsou tři 3bajtové instrukce `LDI`. Bajty uvidíte v **Paměť**.
- `LDI` má 3 bajty a `ADD` 2. Pole registru je tak široké, aby se vešlo 5 registrů (3 bity), takže `LDI` má `8 + 3 + 8 = 19` bitů.
- Po `HLT` je v `FLAGS` hodnota `1`: bit 0 je `Z`, nastavený posledním `SUBI`.

## Úkoly

1. **Násobička.** Na záložce **ALU** přidejte operaci `MUL_OP`, výraz `a * b`, kód `2`. Přidejte instrukci `MUL` (`6, dest, src`), jejíž krok `alu` ji používá. `LDI A, 6` / `LDI B, 7` / `MUL A, B` / `HLT` nechá v `A` hodnotu `42`. (Ověřuje test.)
2. **Spočítejte cenu.** Nastavte `MUL_OP` latenci `3` a porovnejte počítadlo **Cyklů celkem** v okně Řízení u násobičky a u smyčky. Režimy latence jsou v [popisu konfigurace](../CONFIGURATION.cs.md).
3. **Hledání chyby.** U `JNZ` změňte podmínku na `Z`. Odhadněte, co program udělá, a spusťte ho.
4. **Ochrana paměti.** Přidejte segmenty: ROM jen pro čtení a spouštění (`R`, `X`) na `0x00-0x7F` a RAM (`R`, `W`) na `0x80-0xFF`. Co se stane při zápisu do ROM? (Nejdřív potřebujete instrukci pro zápis, viz `STORE` v `configs/8bit.json`.)
5. **Dál.** Otevřete `configs/8bit.json` a přečtěte si, jak jsou definovány `CALL`, `RET`, zásobník a periferie UART.

## Když se něco pokazí

- **Unknown instruction** v assembleru: název instrukce nebo druhy operandů (registr, nebo číslo) neodpovídají žádné definici. `LDI A, B` selže, protože `LDI` čeká na konci číslo.
- **Memory Protection Fault** při běhu: segment zakazuje čtení, zápis nebo spuštění, nebo adresa nepatří žádnému segmentu. Adresa za velikostí paměti dá místo toho *Memory Access Violation*.
- **Simulátor se nespustí**: karta **Problémy** vypíše, co je neplatné. Viz také [ovládání simulátoru](simulator-guide.cs.md).
