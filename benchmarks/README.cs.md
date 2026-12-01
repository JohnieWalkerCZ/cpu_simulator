# Benchmarky

[English](README.md)

Stejné algoritmy na několika dodávaných konfiguracích a ve všech režimech latence.

```bash
python3 benchmarks/run_benchmarks.py            # latence L = 4
python3 benchmarks/run_benchmarks.py --latency 8
```

Potřebuje sestavený `build/cpu_validate` a Python 3 (jen standardní knihovna). Zapisuje `build/benchmark-results/benchmarks.csv` a `benchmarks.md`.

## Co se spouští

| Program | Co počítá | Očekávaný výsledek |
| --- | --- | --- |
| `mul_loop` | 5 × 3 opakovaným sčítáním | 15 |
| `sum_n` | 1 + 2 + … + 20 | 210 |
| `fib` | Fibonacciho F(10) iterativně (potřebuje 4 registry, na mini8 neběží) | 55 |
| `mul_native` | 5 × 3 instrukcí `MUL` (jen 16bit) | 15 |

Konfigurace: `8bit`, `8bit_harvard`, `16bit` (programy v `programs/r/`) a `mini8` (`programs/mini8/`). Vynecháno: `16bit_lab`, jejíž watchdog přeruší každý program běžící déle než 200 taktů bez jeho obsluhy; `tiny4` a konfigurace `*_realistic`, které nemají podmíněný skok.

Režimy: `dynamic` je konfigurace tak, jak je dodávána (žádná instrukce nenastavuje latenci). `strict`, `bottleneck` a `additive` dají každé instrukci stejnou latenci L pomocí `cpu_validate --latency L --latency-mode REŽIM`.

Každý běh ověřuje výsledek přes `--expect` a očekávané hodnoty jsou prostá aritmetika, takže chybný výsledek skript zastaví. CTest spouští tytéž kontroly (`bench_*`) a jednu časovou kontrolu: v režimu strict trvá každá instrukce načtení + dekódování + L + dokončení cyklů a `HLT` se zastaví po 3, takže `sum_n` (63 instrukcí) musí trvat 62 × (3 + 4) + 3 = 437 cyklů.

## Jak číst výsledky (L = 4)

- **Stejný program, jiná šířka ISA.** `sum_n` trvá na `8bit` 291 cyklů a na `16bit` 251 v režimu dynamic. Rozdíl dělá ALU: `8bit` dává `SUB` (používané instrukcí `SUBI`) latenci 3 cykly.
- **Von Neumann vs Harvard.** Shodné počty cyklů. Model nesimuluje souběh o sdílený paměťový port, takže topologie mění izolaci a ochranu, ne časování.
- **Načtené jednotky.** `sum_n` načte na `8bit` 167 bajtů, ale na `16bit` 105 slov. Načtení stojí jeden cyklus bez ohledu na počet načtených jednotek, takže širší instrukce zde nestojí čas; je to zjednodušení modelu.
- **Režimy latence.** `strict` a `bottleneck` splývají, dokud je každá latence ALU nejvýše L; `additive` je vždy nejpomalejší, protože L přidává až po mikrooperacích.
- **Nativní instrukce vs smyčka.** Na `16bit` trvá 5 × 3 s `MUL` 18 cyklů a se smyčkou 51.

Počty cyklů popisují řadič tohoto simulátoru, ne fyzický procesor.
