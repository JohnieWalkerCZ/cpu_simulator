# Srovnání s existujícími nástroji (pracovní podklad pro SOČ)

Účel: ukázat, kam cpu_sim zapadá a co je jeho vlastní přínos. Údaje o cizích nástrojích jsou z veřejných zdrojů uvedených na konci a krátkého průzkumu. **Před použitím v práci je ověřte u každého nástroje samostatně** (stáhnout, vyzkoušet, ocitovat dokumentaci). Údaje o cpu_sim jsou ověřeny v kódu a dokumentaci tohoto repozitáře.

## Tři skupiny nástrojů

1. **Simulátory pevné instrukční sady**: QtRvSim (RISC-V, předchůdce QtMips pro MIPS; ČVUT), MARS (MIPS, Java) a jeho port RARS (RISC-V), Ripes a Venus (RISC-V), CPUlator (v prohlížeči). Student programuje v assembleru, ale procesor sám nenavrhuje.
2. **Návrh na úrovni hradel**: Logisim-evolution, Digital. Student procesor skládá z logických členů a registrů. Výsledek je blízko hardwaru, ale i jednoduchý procesor je velká práce.
3. **Návrh na úrovni mikrokódu a instrukční sady**: **CPU Sim** (Dale Skrien) a MikroSim. Student definuje registry, mikroinstrukce a strojové instrukce.

cpu_sim patří do třetí skupiny.

## Nejbližší konkurent: CPU Sim

Podle dostupných zdrojů je CPU Sim Java aplikace (GPLv3+), ve které lze vytvořit vlastní virtuální procesor včetně registrů, paměti RAM, mikroinstrukcí a strojových instrukcí, a v programu lze krokovat vpřed i zpět. To je téměř stejný cíl jako cpu_sim, takže **tvrzení „takový nástroj neexistuje“ v práci nepoužívejte**. Přínos je třeba formulovat přesněji (viz níže) a každé tvrzení u CPU Sim ověřit osobně.

## Co cpu_sim dělá (ověřeno v repozitáři)

| Vlastnost | cpu_sim |
| --- | --- |
| Definice procesoru | Deklarativně v JSON, plus grafický konfigurátor s Undo/Redo a záložkou Problems (diagnostika) |
| Šířky sběrnic | Libovolný násobek 4 bitů od 4 do 128 (ne jen mocniny dvou) |
| Registry | Hierarchické podregistry, výřez posunem nebo maskou bitů, role PC/SP/FLAGS |
| Paměť | Von Neumann nebo Harvard, endianita, segmenty s oprávněním R/W/X, líně alokované stránky |
| ALU | Operace jako výrazy nebo malé programy (proměnné, podmínky, cykly); pravidla příznaků |
| Řadič | Mikrokód s mikrooperacemi, čtyři režimy latence (dynamic, strict, bottleneck, additive), vektorová přerušení |
| Periferie | MMIO zařízení definovaná v JSON (stav, registry, AST hooky na čtení, zápis a takt), UART, časovač, koprocesor |
| Assembler | Víceprůchodový, štítky, `.equ`, `.db`, `.dw`, `.ascii`, `.string`; instrukce podle definice v JSON |
| Vizualizace | Okna Řízení, Registry, Paměť, mikrokrokování (KROK MIKROOP., KROK ZPĚT), časová osa s návratem na libovolný z posledních 1000 stavů a zpět, schéma systému se sběrnicemi a animací přenosů, průzkumník rámců zásobníku, statistiky (cykly, CPI, přístupy do paměti) |
| Prohlížeč | Simulátor i konfigurátor běží ve WebAssembly bez instalace (GitHub Pages), konfigurace se předává mezi záložkami |
| Rozhraní | Celé česky i anglicky (přepínač za běhu), průvodce aplikací při první návštěvě |
| Výuka a ověřování | Autograder studentských programů (`cpu_grade`), šablona zadání zamykající část konfigurace, porovnání záznamů vykonávání (`cpu_validate --compare`), benchmarky na více konfiguracích a režimech latence |
| Ověření | 49 registrovaných testů CTest (jádro, konfigurátor, překlady, validační programy, trace, benchmarky, autograder), test tutoriálu, CI na třech platformách |
| Licence a distribuce | Zdrojový kód, release z CI (nutný překladač podporující C++26 při vlastním překladu) |

## Kde cpu_sim může být odlišný (hypotézy k ověření)

Každý bod je nutné ověřit u CPU Sim a ostatních, než půjde do práce:

- **Celý procesor jako jeden textový soubor**, který lze verzovat, porovnávat a sdílet (`git diff` mezi dvěma architekturami).
- **Široké a nestandardní šířky** (4–128 bitů, násobky 4).
- **Programovatelná ALU** (výrazy a mini-jazyk místo pevné sady operací).
- **Paměťový model** s oprávněními segmentů a chybami (Protection Fault) i **periferie jako deklarativní AST**, ne kód v hostitelském jazyce.
- **Diagnostika konfigurace** (záložka Problémy) a kontrola konzistence kódování.
- **Moderní vzhled a nasazení** (ImGui, balíčky z CI, verze v prohlížeči bez instalace).
- **Podpora výuky**: autograder a režim zadání, porovnání záznamů vykonávání, česká lokalizace.

## Co je třeba doplnit pro práci

- [ ] Stáhnout a vyzkoušet CPU Sim, MikroSim, QtRvSim, Ripes a Logisim-evolution a poznamenat konkrétní rozdíly (ne z doslechu).
- [ ] Postavit ve stejném zadání jednoduchý procesor (např. Mini8 z [tutoriálu](tutorial-first-cpu.cs.md)) v cpu_sim a v CPU Sim a porovnat práci: čas, počet kroků, srozumitelnost chyb.
- [ ] Uvést, pro koho je cpu_sim určen: studenti předmětu architektury počítačů, nikoli úplní začátečníci. Cílová skupina patří do úvodu práce.
- [ ] Získat zpětnou vazbu od učitele nebo studentů (viz poznámky v pracovním plánu).

## Zdroje

- [QtRvSim / QtMips, ČVUT](https://github.com/cvut/QtMips/) a [README QtRvSim](https://github.com/cvut/qtrvsim/blob/4301da72f41c692ce3986dcaae8d9a217d62489e/README.md)
- [CodeAPeel: Layered Learning Technology For Computer Architecture Courses (arXiv 2104.09502)](https://arxiv.org/pdf/2104.09502): přehled výukových simulátorů a jejich slabin
- [RARS: překlad MARS pro výuku RISC-V](https://groups.google.com/a/groups.riscv.org/g/riscv-teach/c/qlSRgS_nyks)
- [CPUlator](https://ecse324.ece.mcgill.ca/simulator/), simulátor v prohlížeči
- [CPU Sim (Wikipedie)](https://Www.Wikipedia.org/wiki/CPU_Sim)
- [MikroSim (Wikipedie)](https://en.wikipedia.org/wiki/MikroSim)
- [A Microprogramming Simulator for Instructional Use](https://www.academia.edu/30024090/A_Microprogramming_Simulator_for_Instructional_Use)
- [Digital (hneemann)](https://github.com/hneemann/digital) a [Logisim-evolution](https://github.com/sderrien/logisim-evolution)
