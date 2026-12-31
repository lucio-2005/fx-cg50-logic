# Copy this file, mixed.py, logic.mpy and spice.mpy to the calculator, then
# open this one. It ends with "all passed".
import mixed, spice, time

def near(a, b, tol):
    assert abs(a - b) <= tol, (a, b)

# A comparator with hysteresis clocks a flip-flop that divides by two, and both
# charge a capacitor. The times are from the formula of the circuit, 44 changes
# in 200 us: tests/pc/loop.py in the fx-cg50-spice repository.
LOOP = """loop
Vp p 0 0
Vz z 0 0
R1 p c 10k
R2 z c 47k
C1 c 0 1n
.tran 0.1u 200u 0 %s
"""
PARTS = [("buf", 100, ["c"], ["l"]), ("not", 100, ["c"], ["p"]),
    ("dff", 100, ["n", "l"], ["z", "n"])]
TIMES = {1: 1.074009072e-05, 2: 1.601057567e-05, 10: 5.058341373e-05,
    20: 9.189138447e-05, 44: 1.956098987e-04}
for step, limit in (("0.5u", 5e-7), ("0.1u", 1e-8)):
    t = time.ticks_ms()
    r = mixed.run(LOOP % step, PARTS, {"c": ("v(c)", 2, 3)},
        {"p": "vp", "z": "vz"}, unit=1e-10, rise=1e-8)
    t = time.ticks_diff(time.ticks_ms(), t)
    s = r.signals["l"]
    # The first is (0, None), or 0 after the first delay
    changes = [a for a, v in s if a > 2e-8]
    worst = max(abs(changes[i - 1] - TIMES[i]) for i in TIMES)
    print("loop, step", step + ":", len(changes), "changes,", len(r.analog),
        "points,", r.calls, "calls,", t, "ms, error", worst)
    assert len(changes) == 44 and worst < limit, (len(changes), worst)
    # Both outputs of the flip-flop are opposite, and it divides by two
    assert len([a for a, v in r.signals["z"] if v == 1]) == 11

# Inputs: a clock, a list and a value. The filter follows q
r = mixed.run("""filter
Vq q 0 0
R1 q a 1k
C1 a 0 1n
.tran 0.1u 40u
""", [("dff", 5, ["d", "clk", "rst"], ["q"]), ("and", 5, ["a", "on"],
    ["seen"])], {"a": ("v(a)", 1, 4)}, {"q": "vq"},
    {"clk": (1000, 2000), "d": [(0, 0), (10000, 1), (20000, 0)], "rst": 0,
    "on": 1})
q = [(a, v) for a, v in r.signals["q"] if v is not None and a > 0]
near(q[0][0], 11.005e-6, 1e-12)
near(q[1][0], 21.005e-6, 1e-12)
assert [v for a, v in q] == [1, 0], q
near(r.analog.at("v(q)", 20e-6), 5, 1e-3)
near(r.analog.at("v(a)", 40e-6), 0, 1e-3)
# 1 - exp(-t / 1 us) is 4/5 after 1.609 us, and exp(-t / 1 us) is 1/5 too
seen = [a for a, v in r.signals["seen"] if a > 1e-6]
near(seen[0], 12.615e-6, 5e-8)
near(seen[1], 22.615e-6, 5e-8)

# Mistakes come through
for error, change in ((KeyError, {"to_spice": {"q": "vnone"}}),
        (RuntimeError, {"to_logic": {"a": ("v(none)", 1, 2)}}),
        (ValueError, {"inputs": {"q": 1}}),
        (KeyError, {"inputs": {"nothing": 1}})):
    arguments = {"to_logic": {"a": ("v(q)", 1, 2)}, "to_spice": {"q": "vq"}}
    arguments.update(change)
    try:
        mixed.run("x\nVq q 0 0\nR1 q 0 1k\n.tran 1u 9u\n",
            [("not", 5, ["a"], ["q"])], **arguments)
    except error as e:
        print("ok:", error.__name__, str(e)[:40].replace("\n", " "))
    else:
        raise AssertionError(error)
print("all passed")
