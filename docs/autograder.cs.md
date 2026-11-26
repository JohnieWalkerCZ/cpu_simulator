# Automatické hodnocení (`cpu_grade`)

Ohodnotí odevzdání celé třídy podle jednoho zadání, bez GUI, s body za každý
test. [English](autograder.md)

```bash
./build/cpu_grade zadani.json odevzdani/                  # tabulka na obrazovku
./build/cpu_grade zadani.json odevzdani/ --out body.csv   # CSV do souboru
./build/cpu_grade zadani.json odevzdani/novak             # jedno odevzdání
```

`odevzdani/` obsahuje jednu složku na studenta; název složky je jméno
v tabulce. Složka, ve které přímo leží soubor s programem, se hodnotí jako
jedno odevzdání.

Hotový příklad s pěti odevzdáními (správné, příliš pomalé, zapomene uložit
výsledek, chyba v assembleru, nekonečná smyčka) je
v [`examples/autograder/multiply`](../examples/autograder/multiply/assignment.json):

```bash
./build/cpu_grade examples/autograder/multiply/assignment.json examples/autograder/multiply/submissions
```

## Soubor se zadáním

Formát a všechna pole popisuje [anglická verze](autograder.md#assignment-file).
Stručně:

- `config`: procesor, na kterém běží programy všech studentů (cesta relativně
  k zadání). Když ho vynecháte, odevzdává procesor každý student sám
  (soubor `submission.config`, výchozí `cpu.json`).
- `submission.program`: jméno souboru s programem (výchozí `solution.asm`).
- `tests`: každý test má `registers` a `memory` jako vstupy, `expect` s
  očekávanými registry a pamětí po `HLT`, `points` a volitelně `max_cycles`
  (správný, ale pomalý program test nesplní).

Čísla mohou být JSON čísla nebo řetězce jako `"0x2A"` či `"0b101"`; hodnoty
paměti jsou bajty.

**Předvyplňte buňky s výsledkem.** Paměť začíná nulami, takže test, který
čeká v paměti `0`, projde i programu, který nic neuloží. Zapište tam předem
jinou hodnotu (příklad používá 255).

## Režim zadání: student upravuje jen část procesoru

Chcete-li, aby studenti doplnili jednu instrukci nebo ALU operaci daného
procesoru, dejte jim šablonu CPU s klíčem `assignment_lock` a v zadání místo
`config` nastavte `template` (tentýž soubor) a `program` (váš testovací
program). Student odevzdá upravený procesor jako `submission.config`.

```json
"assignment_lock": {
  "note": "Doplňte instrukci MUL. Měňte jen mikrokód MUL a výraz MUL_OP.",
  "editable_instructions": ["MUL/microcode"],
  "editable_alu_operations": ["MUL_OP/expression"]
}
```

U `editable_instructions` a `editable_alu_operations` se uvádí jméno,
případně s podcestou (`MUL` = celá instrukce, `MUL/microcode` = jen její
mikrokód); `editable` bere přímo JSON pointery. Vše ostatní včetně samotného
zámku musí zůstat jako v šabloně, jinak student nedostane žádné body a vidí
změněnou cestu, např. `changed a locked part of the CPU:
/alu/operations/0/latency`.

V `cpu_configurator` se u takové šablony zobrazí banner **ASSIGNMENT MODE**
s poznámkou a povolenými částmi a každá změna zamčené části se objeví
v záložce Problems. Rozhoduje ale kontrola autograderu proti vaší šabloně.

Příklad: [`examples/autograder/mul_instruction`](../examples/autograder/mul_instruction/assignment.json).

## Výstup

U každého studenta součet bodů a u každého nesplněného testu důvod, například
`memory[0x2000] = 0xFF, expected 0xF`, `correct, but took 3595 cycles (limit
100)` nebo `did not halt within 5000 steps (infinite loop?)`. CSV má řádek na
studenta a test: `student,test,points,max_points,passed,cycles,message`.

Chybějící soubor, neplatný procesor nebo chyba v assembleru znamená nula bodů
ze všech testů; chyba za běhu (ochrana paměti, neplatný opcode) shodí jen
test, ve kterém nastala.
