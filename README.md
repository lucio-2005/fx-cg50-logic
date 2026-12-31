# Logic simulator for the fx-CG 50

A simulator of gates, flip-flops and latches, as a module for Python on the CASIO fx-CG 50 (Graph 90+E). It's only the engine, for circuits drawn on the calculator or written in a list: your program shows the results.

It works with [PythonExtra+](https://github.com/lucio-2005/PythonExtra-Plus) 1.0.0 or later, but not with the original PythonExtra or CASIO's own Python app.

## Quick start

1. Back up your calculator and install PythonExtra+.
2. Download `logic.mpy` and `examples.zip` from the [latest release](../../releases/latest), or from the bottom of a run's page in the **Actions** tab. You can also [build it](#building).
3. Unzip the examples. Copy `logic.mpy` and `logic_demo.py` to the calculator by USB, and open `logic_demo.py` in PythonExtra+. It draws the timing diagram of a counter.
4. For circuits that are also analog, copy `mixed.py`, `mixed_demo.py` and [`spice.mpy`](https://github.com/lucio-2005/fx-cg50-spice) too, and open `mixed_demo.py`.

## Using it

```python
import logic

# A counter from 0 to 3
c = logic.Circuit([
    ("dff", 5, ["n0", "clk"], ["q0", "n0"]),
    ("xor", 3, ["q0", "q1"], ["d1"]),
    ("dff", 5, ["d1", "clk"], ["q1"]),
])
r = c.run({"clk": (50, 100)}, 1000)
print(r["q1"])      # [(0, 0), (155, 1), (355, 0), (555, 1), ...]
```

A part is `(type, delay, inputs, outputs)`. Inputs and outputs are names, and parts that use the same name are connected.

| Type | Inputs | Outputs |
| ---- | ------ | ------- |
| `and`, `nand`, `or`, `nor`, `xor`, `xnor` | 2 to 6 | 1 |
| `not`, `buf` | 1 | 1 |
| `mux` | a, b, select: b if select is 1 | 1 |
| `dff`, `tff` | d or t, clock, reset, set | q, opposite of q |
| `jkff` | j, k, clock, reset, set | q, opposite of q |
| `dlatch` | d, enable, reset, set | q, opposite of q |
| `srlatch` | set, reset | q, opposite of q |

Reset, set and the opposite output can be left out, or be `None`.

| Call | What it does |
| ---- | ------------ |
| `logic.Circuit(parts, start=0)` | Makes a circuit. With `start=None`, flip-flops and latches start as unknown |
| `c.run(inputs, until)` | Runs it from time 0 and returns the result |
| `c.inputs()` | Names that no part drives |
| `c.set(name, value)` | Changes an input, at the next `advance()` |
| `c.advance(time)` | Moves to a time. Returns the changes on the way: `[(time, name, value), ...]` |
| `c.next()` | Time of the next change, or `None` |
| `c.value(name)`, `c.time` | A value and the time now |
| `c.reset()` | Goes back to time 0, with every input unknown |
| `r[name]` | A signal: `[(time, value), ...]` |
| `r.at(name, time)`, `r.names()` | One value, and the names |
| `r.end`, `r.full` | Time of the end, and `True` if it stopped early because there were too many changes |

- Values are 0, 1, or `None` for unknown. Times are whole numbers up to 1,000,000,000, in the unit you like.
- In `run()`, `inputs` is a dictionary. Each input is a value, a list of `(time, value)`, or a clock as a tuple: `(first rise, period)`. Inputs that aren't there stay unknown.
- `run()` also takes `progress`, a function called with the percentage and `"Logic"`; `signals`, a list of the names to store; and `limit`, about how many changes to store. The default is 50000, which takes 400 kB.
- `progress` can raise an exception to stop. AC/ON raises `KeyboardInterrupt`.
- Mistakes in a circuit raise `ValueError` with the number of the part, from 0.

## With SPICE

[`examples/mixed.py`](examples/mixed.py) runs a circuit that is partly analog. It needs a [`spice.mpy`](https://github.com/lucio-2005/fx-cg50-spice) whose `run()` has `sync`, newer than 30 December 2026.

```python
import mixed

# An oscillator: a NOT gate and an RC filter
r = mixed.run("""Analog part
Vn n 0 0
R1 n a 10k
C1 a 0 1n
.tran 0.5u 100u
""",
    [("not", 10, ["a"], ["n"])],
    to_logic={"a": ("v(a)", 1, 2)},     # 0 under 1 V, 1 over 2 V
    to_spice={"n": "vn"},               # the gate moves this source
    high=3)
r.analog["v(a)"]    # as from spice.run()
r.signals["n"]      # [(time in seconds, value), ...]
```

- A unit of the delays is 1 ns, unless you change `unit`.
- `inputs` has the other inputs of the gates, as in `run()`. `low`, `high` and `rise` are the voltages of the sources and the seconds they take to change.
- SPICE stops at every change of a gate, so a fast clock makes a long run slow.
- If the times drift, give `.tran` a shorter maximum step, such as `.tran 0.5u 100u 0 0.1u`.

On a computer, a comparator, a flip-flop and an RC filter in a loop switch 44 times within 5 ns of the exact times, over 200 µs, with steps of at most 0.1 µs.

## How it simulates

- A signal is 0, 1 or unknown. Flip-flops and latches start at 0, and everything else as unknown.
- Each part has its own delay, a whole number from 1. Pulses shorter than it disappear.
- Reset and set act at once, when they're 1, and reset wins.
- Loops of gates work, such as a latch made of two NANDs.
- If the input of a flip-flop changes at the same time as its clock, it takes the new value.
- If a clock or reset is unknown, the output becomes unknown when it could have changed.
- Each name can only be the output of one part. There are no three-state outputs.

A circuit of 1000 parts uses about 80 kB.

## Building

With [Docker](https://docs.docker.com/get-started/get-docker/) installed, on Linux or macOS:

```bash
./build.sh
```

This makes `logic.mpy`. If you have the [fxSDK](https://git.planet-casio.com/Lephenixnoir/fxsdk) and the Python packages `pyelftools` and `ar`, run `make` instead.

GitHub also builds the module after every push to `main` and every pull request. `logic.mpy` and `examples.zip` are at the bottom of the run's page, in the **Actions** tab. When you publish a release, they're attached to it.

## Using the engine in C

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

On the calculator, open [`tests/test_logic.py`](tests/test_logic.py). [`tests/test_mixed.py`](tests/test_mixed.py) also needs `mixed.py` and `spice.mpy`.

On a computer, with GCC, make, Git, Python and [Icarus Verilog](https://github.com/steveicarus/iverilog) installed:

```bash
tests/pc/run.sh
```

It makes 300 random circuits, writes each one in Verilog too, and checks that every signal changes at the same times in Icarus Verilog. `tests/pc/run.sh 5000` makes more of them. Then it runs the module inside MicroPython, with checks for memory errors.

## Files

| File | |
|-|-|
| [`module.c`](module.c) | The Python interface |
| [`src/logic.c`](src/logic.c), [`src/logic.h`](src/logic.h) | The engine |
| [`examples/logic_demo.py`](examples/logic_demo.py) | Draws a timing diagram |
| [`examples/mixed.py`](examples/mixed.py), [`examples/mixed_demo.py`](examples/mixed_demo.py) | Gates together with SPICE, and a staircase made by a counter |
| [`tests/test_logic.py`](tests/test_logic.py), [`tests/test_mixed.py`](tests/test_mixed.py) | Tests, to run on the calculator |
| [`tests/pc/run.sh`](tests/pc/run.sh) | Runs the tests |
| [`tests/pc/test.py`](tests/pc/test.py) | Random and known circuits |
| [`tests/pc/run.c`](tests/pc/run.c) | Runs a circuit from a file |
| [`tests/pc/test_memory.py`](tests/pc/test_memory.py) | Runs out of memory at each step |
| [`tests/pc/modules`](tests/pc/modules), [`tests/pc/variant`](tests/pc/variant) | The module inside MicroPython |
| [`Makefile`](Makefile) | The source files and the PythonExtra+ version |
| [`build.sh`](build.sh) | Builds it with Docker |
| [`AGENTS.md`](AGENTS.md) | Instructions for AI tools |

This repository is based on the [PythonExtra+ module template](https://github.com/lucio-2005/PythonExtra-Plus-Module).

## Licence

[MIT](LICENSE)
