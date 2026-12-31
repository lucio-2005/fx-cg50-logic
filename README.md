# Logic simulator for the fx-CG 50

A simulator of gates, flip-flops and latches, written in C for a Python module on the CASIO fx-CG 50 (Graph 90+E). It's for circuits drawn on the calculator, with a timing diagram as the result.

**There's no module to install yet.** The engine works on a computer, and hasn't run on a calculator. Next comes `logic.mpy`, for [PythonExtra+](https://github.com/lucio-2005/PythonExtra-Plus).

## What it simulates

| Parts | |
| ----- | - |
| Gates | AND, NAND, OR, NOR, XOR, XNOR with 2 to 6 inputs, NOT, buffer |
| Multiplexer | 2 inputs |
| Flip-flops | D, T, JK, with optional reset and set |
| Latches | D, with optional reset and set, and SR |

- A net is 0, 1 or unknown. Everything starts unknown, so flip-flops need a reset.
- Each part has its own delay, a whole number from 1. Pulses shorter than it disappear.
- Reset and set act at once, when they're 1, and reset wins.
- Loops of gates work, such as a latch made of two NANDs.
- If the input of a flip-flop changes at the same time as its clock, it takes the new value.
- If a clock or reset is unknown, the output becomes unknown when it could have changed.
- Each net can only have one output on it. There are no three-state outputs.

An 8-bit counter of 15 parts uses about 900 bytes, and a circuit of 1000 parts about 50 kB.

## Using it in C

[`src/logic.h`](src/logic.h) has all the functions. The engine never allocates memory, and has no global variables.

```c
logic_part parts[] = {
    { LOGIC_NAND, 2, { 0, 3 }, 2, LOGIC_NONE, 1 },
    { LOGIC_NAND, 2, { 1, 2 }, 3, LOGIC_NONE, 1 },
};
int bad;
size_t size = logic_size(parts, 2, 4, &bad);
logic_sim *s = logic_init(malloc(size), parts, 2, 4, changed, NULL);

logic_set(s, 0, 0);
logic_set(s, 1, 1);
logic_step(s, 0);
while(logic_next(s) >= 0)
    logic_step(s, logic_next(s));
```

This loop never ends for a circuit that never settles, such as a ring of three NOT gates, so stop at some time.

## Tests

With GCC, Python and [Icarus Verilog](https://github.com/steveicarus/iverilog) installed:

```bash
tests/pc/run.sh
```

It makes 300 random circuits, writes each one in Verilog too, and checks that every signal changes at the same times in Icarus Verilog. `tests/pc/run.sh 5000` makes more of them. GitHub runs the tests after every push to `main` and every pull request.

## Files

| File | |
|-|-|
| [`src/logic.c`](src/logic.c), [`src/logic.h`](src/logic.h) | The engine |
| [`tests/pc/run.sh`](tests/pc/run.sh) | Runs the tests |
| [`tests/pc/test.py`](tests/pc/test.py) | Random and known circuits |
| [`tests/pc/run.c`](tests/pc/run.c) | Runs a circuit from a file |
| [`AGENTS.md`](AGENTS.md) | Instructions for AI tools |

## Licence

[MIT](LICENSE)
