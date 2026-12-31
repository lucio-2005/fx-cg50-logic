# Copy this file, mixed.py, logic.mpy and spice.mpy to the calculator, then
# open this one.
#
# A NOT gate and an RC filter make an oscillator. It's the clock of a 3-bit
# counter, and resistors turn the number into a voltage: a staircase.
import mixed
import gint

END = 125e-6
NETLIST = """RC oscillator and R-2R ladder
Vn n 0 0
R1 n a 10k
C1 a 0 1n
V0 q0 0 0
V1 q1 0 0
V2 q2 0 0
R2 0 x 20k
R3 q0 x 20k
R4 x y 10k
R5 q1 y 20k
R6 y out 10k
R7 q2 out 20k
C2 out 0 100p
.tran 0.5u 125u
"""
PARTS = [
    # type, delay in ns, inputs, outputs
    ("not", 10, ["a"], ["clk"]),
    ("dff", 20, ["d0", "clk"], ["q0", "d0"]),
    ("dff", 20, ["d1", "d0"], ["q1", "d1"]),
    ("dff", 20, ["d2", "d1"], ["q2", "d2"]),
]
result = mixed.run(NETLIST, PARTS,
    to_logic={"a": ("v(a)", 1, 2)},     # 0 under 1 V, 1 over 2 V
    to_spice={"clk": "vn", "q0": "v0", "q1": "v1", "q2": "v2"},
    high=3, rise=10e-9)

LEFT, WIDTH = 40, 350

def x(time):
    return LEFT + int(time / END * WIDTH)

def draw_analog(name, label, top, color):
    # 3 V are 50 pixels
    bottom = top + 50
    gint.dline(LEFT, bottom, LEFT + WIDTH, bottom, gint.C_LIGHT)
    gint.dtext(4, top + 20, color, label)
    times, volts = result.analog["time"], result.analog[name]
    old = None
    for i in range(len(times)):
        new = x(times[i]), bottom - int(volts[i] / 3 * 50 + 0.5)
        if old:
            gint.dline(old[0], old[1], new[0], new[1], color)
        old = new

def draw_digital(name, top):
    bottom = top + 14
    gint.dtext(4, top + 3, gint.C_BLACK, name)
    signal = result.signals[name] + [(END, None)]
    for i in range(len(signal) - 1):
        time, value = signal[i]
        if value is None:
            continue
        y = top if value else bottom
        gint.dline(x(time), y, x(signal[i + 1][0]), y, gint.C_BLUE)
        if i and signal[i - 1][1] is not None:
            gint.dline(x(time), top, x(time), bottom, gint.C_BLUE)

gint.dclear(gint.C_WHITE)
gint.dtext(4, 4, gint.C_BLACK, "Oscillator, counter and staircase")
draw_analog("v(a)", "v(a)", 18, gint.C_RED)
for i, name in enumerate(["clk", "q0", "q1", "q2"]):
    draw_digital(name, 76 + 20 * i)
draw_analog("v(out)", "v(out)", 164, gint.C_RED)
gint.dupdate()
gint.getkey()
