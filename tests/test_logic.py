# Copy this file and logic.mpy to the calculator, then open this one. It ends
# with "all passed". Lines with "ok:" are mistakes made on purpose.
import logic, gc, time

def counter(bits, start=0):
    parts, carry = [], "one"
    for i in range(bits):
        q = "q" + str(i)
        parts.append(("tff", 2, [carry, "clk", "rst"], [q]))
        if i < bits - 1:
            parts.append(("and", 1, [carry, q], ["c" + str(i)]))
            carry = "c" + str(i)
    return logic.Circuit(parts, start)

def number(get, bits):
    return sum(get("q" + str(i)) << i for i in range(bits))

# Speed
c = counter(8)
assert c.inputs() == ["one", "clk", "rst"], c.inputs()
print(c)
t = time.ticks_ms()
r = c.run({"one": 1, "rst": 0, "clk": (50, 100)}, 200000, signals=["q7"])
t = time.ticks_diff(time.ticks_ms(), t)
print("counter: 2000 clocks in", t, "ms")
assert number(c.value, 8) == 2000 % 256
assert r["q7"][:3] == [(0, 0), (12752, 1), (25552, 0)], r["q7"][:3]
assert r.end == 200000 and not r.full and r.names() == ["q7"]

parts = []
for b in range(40):
    carry, n = "one", str(b) + "_"
    for i in range(8):
        parts.append(("tff", 2, [carry, "clk", "rst"], [n + "q" + str(i)]))
        if i < 7:
            parts.append(("and", 1, [carry, n + "q" + str(i)],
                [n + "c" + str(i)]))
            carry = n + "c" + str(i)
    for i in range(10):
        parts.append(("xor", 1, [n + "q" + str(i % 8),
            n + "q" + str((3 * i + 1) % 8)], [n + "x" + str(i)]))
gc.collect()
free = gc.mem_free()
t = time.ticks_ms()
c = logic.Circuit(parts)
t1 = time.ticks_diff(time.ticks_ms(), t)
gc.collect()
print(len(parts), "parts: made in", t1, "ms,", free - gc.mem_free(), "bytes")
t = time.ticks_ms()
r = c.run({"one": 1, "rst": 0, "clk": (50, 100)}, 10000)
print("100 clocks in", time.ticks_diff(time.ticks_ms(), t), "ms,", len(r),
    "changes")
assert c.value("39_q2") == 1 and c.value("39_q3") == 0
del parts, c, r

# Start: at 0 or unknown
c = counter(2, None)
r = c.run({"one": 1, "rst": 0, "clk": (5, 10)}, 100)
assert r["q0"] == [(0, None)]
r = c.run({"one": 1, "rst": [(0, 1), (8, 0)], "clk": (5, 10)}, 30)
assert r["q0"] == [(0, None), (2, 0), (17, 1), (27, 0)], r["q0"]
assert r["clk"][:3] == [(0, 0), (5, 1), (10, 0)] and r.at("q0", 16) == 0
assert r.at("q0", 17) == 1 and r.at("q0", 1) is None and r["one"] == [(0, 1)]

# Both outputs, inputs that are left out, and one that's never set
c = logic.Circuit([("dff", 1, ["d", "clk"], ["q", "n"]),
    ("dff", 1, ["d", "clk", None, "s"], ["p"]), ("not", 1, ["open"], ["x"])])
r = c.run({"d": [(0, 1), (12, 0)], "clk": (10, 20), "s": 0}, 40)
assert r["q"] == [(0, 0), (11, 1), (31, 0)] and r["p"] == r["q"]
assert r["n"] == [(0, 1), (11, 0), (31, 1)] and r["x"] == [(0, None)]

# One step at a time
c = logic.Circuit([("nand", 1, ["s", "b"], ["a"]), ("nand", 1, ["r", "a"],
    ["b"])])
c.set("s", 0); c.set("r", 1)
assert c.next() == 0
assert c.advance(5) == [(0, "s", 0), (0, "r", 1), (1, "a", 1), (2, "b", 0)]
assert c.time == 5 and c.next() is None and c.value("a") == 1
c.set("s", 1)
assert c.advance(5) == [(5, "s", 1)]
c.set("r", 0)
assert c.advance(6) == [(5, "r", 0), (6, "b", 1)] and c.next() == 7
c.advance(20)
assert c.value("a") == 0 and c.value("b") == 1
c.reset()
assert c.time == 0 and c.value("a") is None

# A ring never stops, so the changes fill the limit
ring = logic.Circuit([("nand", 5, ["on", "c"], ["a"]), ("not", 5, ["a"], ["b"]),
    ("not", 5, ["b"], ["c"])])
r = ring.run({"on": [(0, 0), (50, 1)]}, 1000000, limit=1000)
assert r.full and r.end < 1000000 and len(r) >= 1000
falls = [t for t, v in r["a"] if v == 0]
assert falls[0] == 55 and falls[1] == 85
seen = []
def stop(percent, what):
    seen.append(percent)
    if percent >= 50: raise ValueError("stop")
try: ring.run({"on": [(0, 0), (50, 1)]}, 1000000, stop, ["on"]); assert 0
except ValueError: assert seen[0] == 0 and seen[-1] == 50, seen

# Mistakes
def fails(error, f):
    try: f()
    except error as e: print("ok:", error.__name__, str(e)[:60])
    else: raise AssertionError(error)
C = logic.Circuit
good = ("and", 1, ["a", "b"], ["c"])
for bad in (("nor3", 1, ["a"], ["d"]), ("and", 0, ["a", "b"], ["d"]),
        ("and", 1, ["a"], ["d"]), ("and", 1, ["a", None], ["d"]),
        ("not", 1, ["a"], ["c"]), ("not", 1, ["a"], ["d", "e"]),
        ("dff", 1, ["a", "b"], ["d", "d"]), ("not", 1, [3], ["d"]),
        ("not", 1, "a", ["d"]), ("not", 1.5, ["a"], ["d"]), 7):
    fails(ValueError, lambda: C([good, bad]))
fails(ValueError, lambda: C([]))
fails(TypeError, lambda: C(5))
fails(ValueError, lambda: C([good], 1))
c = C([good])
fails(KeyError, lambda: c.value("z"))
fails(KeyError, lambda: c.run({"z": 1}, 9))
fails(ValueError, lambda: c.set("c", 1))
fails(ValueError, lambda: c.set("a", 2))
fails(TypeError, lambda: c.run([1], 9))
fails(ValueError, lambda: c.run({"c": 1}, 9))
fails(ValueError, lambda: c.run({"a": 1}, -1))
fails(ValueError, lambda: c.run({"a": 1}, 1 << 40))
fails(ValueError, lambda: c.run({"a": [(5, 1), (5, 0)]}, 9))
fails(ValueError, lambda: c.run({"a": [3]}, 9))
fails(ValueError, lambda: c.run({"a": (0, 1)}, 9))
fails(ValueError, lambda: c.run({"a": 1}, 9, limit=0))
fails(KeyError, lambda: c.run({"a": 1}, 9, signals=["c"])["a"])
c.reset(); c.advance(4)
fails(ValueError, lambda: c.advance(3))

# Memory: 100 runs, some of them stopped, and a result that outlives them
def many(n):
    for i in range(n):
        c = counter(4)
        c.run({"one": 1, "rst": 0, "clk": (5, 10)}, 2000)
        del seen[:]
        try: ring.run({"on": [(0, 0), (50, 1)]}, 100000, stop)
        except ValueError: pass
keep = counter(4).run({"one": 1, "rst": 0, "clk": (5, 10)}, 3000)
before = keep["q3"]
many(5); gc.collect(); free = gc.mem_free()
many(100); gc.collect()
print("memory lost:", free - gc.mem_free())
assert free - gc.mem_free() < 2000 and keep["q3"] == before
print("all passed")
