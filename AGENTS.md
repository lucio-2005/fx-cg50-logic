# Instructions for AI tools

This is a logic simulator as a native MicroPython module, written in C for PythonExtra+ on the CASIO fx-CG 50 calculator (SH4 processor without FPU, big-endian, 16 kB of stack).

- `src/logic.c` is the engine, and `src/logic.h` describes its functions.
- `module.c` is the Python interface.
- Build with `./build.sh` (Docker), or `make` with the fxSDK. This makes `logic.mpy`. Warnings are errors.
- Test with `tests/pc/run.sh`. It compares random circuits with Icarus Verilog, then runs `tests/test_logic.py` in MicroPython on a computer.
- `examples/mixed.py` joins the module to `spice.mpy`, from the fx-cg50-spice repository. `tests/pc/run.sh` doesn't test it: ask the user to open `tests/test_mixed.py` on the calculator.
- That isn't the calculator, so ask the user to open `tests/test_logic.py` there. Don't say that it works because it compiles.

## Read first

The first build downloads PythonExtra+ to `.pythonextra/<version>/`. There, `docs/sh/mpy-en.md` is the guide to native modules, `ports/sh/native_api.h` has the calculator's functions and `py/dynruntime.h` MicroPython's.

## Rules

- The module is only the engine. It must not draw or read keys. Put anything with an interface in `examples`.
- In `module.c`, `static` variables that aren't `const` can't have an initial value. `mp_obj_get_int()` is unsigned.
- Get memory with `get_memory()` or `try_memory()`, which fill it with zeros. Old contents can look like addresses to the garbage collector.
- `delay_ms()` and `progress()` can leave with an exception. Call them only between two steps, when the circuit is in a valid state.
- A new function of the calculator also has to be in `tests/pc/modules/logic`.

- The engine must not draw, read keys, allocate memory or use the C library. It has no global variables, so several circuits can exist at once.
- Whole numbers only: the processor has no FPU.
- When you add a type of part, add it to `valid_part()`, to `types` in `module.c`, to `TYPES` and `verilog()` in `tests/pc/test.py`, and to the README.
- In the random circuits, the clock, reset, set and enable change alone. Verilog doesn't define the order of changes at the same time, so results could differ without a mistake.
- Unknown values must never become a wrong 0 or 1. Test them in `known()`.
