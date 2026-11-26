# Autograder (`cpu_grade`)

Grade many student submissions against one assignment, headless, with points
per test. [Česky](autograder.cs.md)

```bash
./build/cpu_grade assignment.json submissions/                  # table on screen
./build/cpu_grade assignment.json submissions/ --out grades.csv # CSV to a file
./build/cpu_grade assignment.json submissions/alice             # one submission
```

`submissions/` holds one folder per student (the folder name is the student
name in the table). A folder that itself contains the program file is graded
as a single submission.

A worked example with five submissions (correct, too slow, forgets to store,
assembly error, infinite loop) is in
[`examples/autograder/multiply`](../examples/autograder/multiply/assignment.json):

```bash
./build/cpu_grade examples/autograder/multiply/assignment.json examples/autograder/multiply/submissions
```

## Assignment file

```json
{
  "title": "Multiply R1 x R2 on the 8-bit CPU",
  "config": "../../../configs/8bit.json",
  "submission": { "program": "solution.asm", "config": "cpu.json" },
  "max_uops": 5000,
  "tests": [
    { "name": "5 x 3", "points": 2,
      "registers": { "R1": 5, "R2": 3 },
      "memory": { "0x2000": [255] },
      "expect": { "registers": { "R0": 15 }, "memory": { "0x2000": [15] } },
      "max_cycles": 100 }
  ]
}
```

| Field | Meaning |
| --- | --- |
| `title`, `description` | Shown in the output; free text. |
| `config` | CPU every student's program runs on, relative to the assignment file. Leave it out when students design the CPU themselves: then each folder must contain `submission.config`. |
| `submission.program` | Assembly file name in each student folder (default `solution.asm`). |
| `submission.config` | CPU file name in each student folder when `config` is not set (default `cpu.json`). |
| `max_uops` | Simulation steps before a run counts as "did not halt" (default 10000). A test can override it. |
| `tests[].registers` | Inputs: registers set after reset, before the program runs. |
| `tests[].memory` | Inputs: bytes written from the given address (data memory, permissions apply). |
| `tests[].expect.registers` / `.memory` | Required values after `HLT`. |
| `tests[].points` | Points for passing (default 1). |
| `tests[].max_cycles` | Optional efficiency limit: a correct result that takes more cycles fails. |

Numbers may be JSON numbers or strings such as `"0x2A"` or `"0b101"`. Memory
values are bytes.

**Pre-fill result cells.** Memory starts at zero, so a test that expects `0`
in memory passes even if the program never stores anything. Write a different
value there first (the example writes 255), as with `0x2000` above.

## Output

Per student: total points, and for each failed test the reason, for example
`memory[0x2000] = 0xFF, expected 0xF`, `correct, but took 3595 cycles (limit
100)`, `did not halt within 5000 steps (infinite loop?)` or the assembler
error. The CSV has one row per student and test:
`student,test,points,max_points,passed,cycles,message`.

A missing file, an invalid CPU or an assembly error fails all tests of that
student; a runtime fault (memory protection, invalid opcode) fails only the
test where it happened. Exit code 0 means grading ran (whatever the scores);
2 means the assignment or the submissions folder could not be read.
