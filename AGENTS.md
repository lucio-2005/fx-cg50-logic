# Instructions for AI tools

This is a logic simulator in C, for a native MicroPython module on the CASIO fx-CG 50 calculator (SH4 processor without FPU, big-endian, 16 kB of stack). The module isn't written yet: for now there's only the engine, tested on a computer.

- `src/logic.c` is the engine, and `src/logic.h` describes its functions.
- Test with `tests/pc/run.sh`. It compares random circuits with Icarus Verilog.
- The module can only be run on a calculator, so ask the user to try it there. Don't say that it works because it compiles.

## Rules

- The engine must not draw, read keys, allocate memory or use the C library. It has no global variables, so several circuits can exist at once.
- Whole numbers only: the processor has no FPU.
- When you add a type of part, add it to `valid_part()`, to `TYPES` and `verilog()` in `tests/pc/test.py`, and to the README.
- In the random circuits, the clock, reset, set and enable change alone. Verilog doesn't define the order of changes at the same time, so results could differ without a mistake.
- Unknown values must never become a wrong 0 or 1. Test them in `known()`.
