# Copy this file and logic.mpy to the calculator, then open this one. It draws
# the timing diagram of a counter from 0 to 5.
import logic
import gint

END = 1500
circuit = logic.Circuit([
    # type, delay, inputs, outputs
    ("dff", 8, ["d0", "clk", "rst"], ["q0", "d0"]),
    ("xor", 5, ["q0", "q1"], ["x1"]),
    ("and", 5, ["x1", "not5"], ["d1"]),
    ("and", 5, ["q0", "q1"], ["a2"]),
    ("xor", 5, ["a2", "q2"], ["x2"]),
    ("and", 5, ["x2", "not5"], ["d2"]),
    ("nand", 5, ["q0", "q2"], ["not5"]),
    ("dff", 8, ["d1", "clk", "rst"], ["q1"]),
    ("dff", 8, ["d2", "clk", "rst"], ["q2"]),
])
result = circuit.run({
    "clk": (50, 100),               # a clock: first rise, period
    "rst": [(0, 0), (1130, 1), (1170, 0)],
}, END)

LEFT, WIDTH, HEIGHT = 40, 350, 24

def x(time):
    return LEFT + time * WIDTH // END

def draw(name, top):
    bottom = top + HEIGHT
    gint.dtext(4, top + 8, gint.C_BLACK, name)
    changes = result[name]
    for i, (time, value) in enumerate(changes):
        end = changes[i + 1][0] if i + 1 < len(changes) else END
        if value is None:           # unknown
            gint.drect(x(time), top, x(end), bottom, gint.C_LIGHT)
            continue
        y = top if value else bottom
        gint.dline(x(time), y, x(end), y, gint.C_BLUE)
        if i and changes[i - 1][1] is not None:
            gint.dline(x(time), top, x(time), bottom, gint.C_BLUE)

gint.dclear(gint.C_WHITE)
gint.dtext(4, 6, gint.C_BLACK, "Counter from 0 to 5, with a reset")
for i, name in enumerate(["clk", "rst", "q0", "q1", "q2"]):
    draw(name, 26 + 34 * i)
for time in range(80, END, 100):    # the number, after each clock
    n = sum(result.at("q" + str(i), time) << i for i in range(3))
    gint.dtext(x(time), 200, gint.C_RED, str(n))
gint.dupdate()
gint.getkey()
