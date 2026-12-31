#!/usr/bin/env python3
"""Compares random circuits with Icarus Verilog, then checks a few known ones.

    test.py run_program [circuits] [first_seed]
"""
import os, random, subprocess, sys, tempfile

RUN = os.path.abspath(sys.argv[1])
COUNT = int(sys.argv[2]) if len(sys.argv) > 2 else 300
FIRST = int(sys.argv[3]) if len(sys.argv) > 3 else 0

TYPES = ("and nand or nor xor xnor not buf mux dff tff jkff dlatch "
         "srlatch").split()
CLOCK, RESET, SET, ENABLE, INPUTS = 0, 1, 2, 3, 8


def simulate(nets, parts, inputs, end, start_at_0=False):
    """parts: (type, delay, out, out_n, ins); inputs: (time, net, value)"""
    lines = [f"{nets} {len(parts)} {len(inputs)} {end}"]
    for kind, delay, out, out_n, ins in parts:
        row = [TYPES.index(kind), len(ins), delay, out, out_n, *ins]
        lines.append(" ".join(map(str, row)))
    lines += ["%d %d %d" % i for i in inputs]
    with open("c.txt", "w") as f:
        f.write("\n".join(lines))
    r = subprocess.run([RUN, "c.txt"] + ["0"] * start_at_0,
                       capture_output=True, text=True)
    if r.stderr or r.returncode not in (0, 2):
        sys.exit("run: " + r.stderr[:2000])
    return r.stdout.splitlines()


def verilog(nets, parts, inputs, end, start_at_0=False):
    v = ["module t;"]
    driven = {n for p in parts for n in (p[2], p[3])}
    v += [f"{'wire' if n in driven else 'reg'} n{n};" for n in range(nets)]
    for i, (kind, delay, out, out_n, ins) in enumerate(parts):
        w = [f"n{n}" for n in ins]
        if kind == "mux":
            v.append(f"assign #{delay} n{out} = {w[2]} ? {w[1]} : {w[0]};")
        elif TYPES.index(kind) < TYPES.index("mux"):
            v.append(f"{kind} #{delay} (n{out}, {', '.join(w)});")
        else:
            q = f"q{i}"
            v.append(f"reg {q};" + f" initial {q} = 0;" * start_at_0)
            if kind == "srlatch":
                s, r = w
                v.append(f"always @* case ({{{s},{r}}}) 2'b00: ; 2'b10: {q} = 1;"
                         f" 2'b01: {q} = 0; 2'b0x: if ({q} !== 0) {q} = 1'bx;"
                         f" 2'bx0: if ({q} !== 1) {q} = 1'bx;"
                         f" default: {q} = 1'bx; endcase")
            elif kind == "dlatch":
                v.append(f"always @* if ({w[2]}) {q} = 0; else if ({w[3]}) "
                         f"{q} = 1; else if ({w[1]}) {q} = {w[0]};")
            else:
                new = {"dff": w[0],
                       "tff": f"{w[0]} === 0 ? {q} : {w[0]} ^ {q}",
                       "jkff": f"(^{{{w[0]},{w[1]}}}) === 1'bx ? 1'bx : "
                               f"({w[0]} & {w[1]}) ? ~{q} : {w[0]} ? 1'b1 : "
                               f"{w[1]} ? 1'b0 : {q}"}[kind]
                v.append(f"always @(posedge n{CLOCK} or posedge n{RESET} or "
                         f"posedge n{SET}) if (n{RESET}) {q} <= 0; else if "
                         f"(n{SET}) {q} <= 1; else {q} <= {new};")
            # A single delay for both outputs
            v.append(f"wire d{i}; assign #{delay} d{i} = {q};")
            v.append(f"assign n{out} = d{i};")
            if out_n >= 0:
                v.append(f"assign n{out_n} = ~d{i};")
    v.append("initial begin")
    now = 0
    for time, net, value in inputs:
        v.append(f"#{time - now} n{net} = {value};" if time > now else
                 f"n{net} = {value};")
        now = time
    v.append(f"#{end - now} $finish(0); end")
    v += [f'always @(n{n}) $strobe("%0d {n} %b", $time, n{n});'
          for n in range(nets)]
    v.append("endmodule")
    with open("c.v", "w") as f:
        f.write("\n".join(v))
    subprocess.run(["iverilog", "-g2005", "-o", "c.vvp", "c.v"], check=True)
    r = subprocess.run(["vvp", "-n", "c.vvp"], capture_output=True, text=True)
    return [l for l in r.stdout.splitlines() if l[:1].isdigit()]


def random_circuit(seed):
    """The clock, reset, set and enable change when everything else has
    settled. Verilog doesn't define the order of changes at the same time."""
    r = random.Random(seed)
    count = r.randint(5, 60)
    kinds = [r.choice(TYPES) for _ in range(count)]
    out = [INPUTS + i for i in range(count)]
    nets = INPUTS + count
    # Only flip-flops can feed parts that come before them
    held = [out[i] for i, k in enumerate(kinds) if k in ("dff", "tff", "jkff")]
    parts = []
    for i, kind in enumerate(kinds):
        def pick():
            return r.choice(list(range(1, INPUTS + i)) + held)
        out_n = -1
        if kind in ("not", "buf"):
            ins = [pick()]
        elif kind == "mux":
            ins = [pick(), pick(), pick()]
        elif TYPES.index(kind) < TYPES.index("not"):
            ins = [pick() for _ in range(r.randint(2, 6))]
        else:
            if r.random() < .5:
                out_n = nets
                nets += 1
            if kind == "dlatch":
                ins = [pick(), ENABLE, RESET, SET]
            elif kind == "srlatch":
                ins = [SET, RESET]
            else:
                ins = [pick() for _ in range(2 if kind == "jkff" else 1)]
                ins += [CLOCK, RESET, SET]
        parts.append((kind, r.randint(1, 4), out[i], out_n, ins))
    data = range(ENABLE + 1, INPUTS)
    start_at_0 = r.random() < .5    # then there's no reset
    inputs = [(0, CLOCK, 0), (0, RESET, int(not start_at_0)), (0, SET, 0), (0, ENABLE, 0)]
    inputs += [(0, n, r.randint(0, 1)) for n in data] + [(500, RESET, 0)]
    for t in range(1000, 16000, 1000):
        inputs += [(t + n * 9, n, r.randint(0, 1)) for n in data]
        inputs += [(t + 400, CLOCK, 1), (t + 800, CLOCK, 0)]
        if r.random() < .3:
            inputs += [(t + 500, ENABLE, 1), (t + 600, ENABLE, 0)]
        if r.random() < .2:
            n = r.choice((RESET, SET))
            inputs += [(t + 700, n, 1), (t + 750, n, 0)]
    return (nets, parts, sorted(inputs, key=lambda i: i[0]), 17000,
            start_at_0)


def compare():
    changes = 0
    for seed in range(FIRST, FIRST + COUNT):
        c = random_circuit(seed)
        ours, theirs = simulate(*c), verilog(*c)
        if c[4]:
            # In Verilog, the outputs only become 0 after the first delay
            ours, theirs = ([l for l in x if int(l.split()[0]) >= 900]
                            for x in (ours, theirs))
        ours, theirs = sorted(set(ours)), sorted(set(theirs))
        if ours != theirs:
            wrong = sorted(set(ours) ^ set(theirs),
                           key=lambda l: int(l.split()[0]))
            sys.exit(f"circuit {seed} is different: {wrong[:6]}")
        changes += len(ours)
    print(f"{COUNT} random circuits, {changes} changes: same as Icarus")


def final(lines):
    return {int(n): v for _, n, v in (l.split() for l in lines)}


def known():
    def clock(n, net=CLOCK):
        return [e for i in range(n) for e in
                ((100 * i + 50, net, 1), (100 * i + 100, net, 0))]

    # 8-bit counter from T flip-flops and ANDs. Nets: 2 to 9 are the bits
    parts, carry, net = [], 10, 11
    for i in range(8):
        parts.append(("tff", 2, 2 + i, -1, [carry, 0, 1, -1]))
        if i < 7:
            parts.append(("and", 1, net, -1, [carry, 2 + i]))
            carry, net = net, net + 1
    start = [(0, 0, 0), (0, 1, 1), (0, 10, 1), (4, 1, 0)]
    v = final(simulate(net, parts, start + clock(2000), 10 ** 6))
    assert sum(int(v[2 + i]) << i for i in range(8)) == 2000 % 256

    # The same with each bit as the clock of the next one, through out_n
    parts = [("dff", 2, 2 + i, 6 + i, [6 + i, 0 if i == 0 else 5 + i, 1, -1])
             for i in range(4)]
    v = final(simulate(10, parts, [(0, 0, 0), (0, 1, 1), (4, 1, 0)] +
                       clock(1005), 10 ** 6))
    assert sum(int(v[2 + i]) << i for i in range(4)) == 1005 % 16

    # Latch from two NANDs, set and reset with a 0
    parts = [("nand", 1, 2, -1, [0, 3]), ("nand", 1, 3, -1, [1, 2])]
    v = simulate(4, parts, [(0, 0, 0), (0, 1, 1), (10, 0, 1), (20, 1, 0),
                            (30, 1, 1)], 100)
    assert "1 2 1" in v and "2 3 0" in v and "21 3 1" in v and "22 2 0" in v
    assert final(v)[2] == "0"

    # A ring that never stops: 3 gates of delay 5, so a period of 30
    parts = [("nand", 5, 1, -1, [0, 3]), ("not", 5, 2, -1, [1]),
             ("not", 5, 3, -1, [2])]
    v = simulate(4, parts, [(0, 0, 0), (50, 0, 1)], 1000)
    falls = [int(l.split()[0]) for l in v if l.endswith(" 1 0")]
    assert falls[0] == 55 and {b - a for a, b in zip(falls, falls[1:])} == {30}

    # A pulse shorter than the delay disappears
    v = simulate(2, [("buf", 5, 1, -1, [0])],
                 [(0, 0, 0), (20, 0, 1), (24, 0, 0), (40, 0, 1), (46, 0, 0)],
                 100)
    assert [l for l in v if l.split()[1] == "1"] == ["5 1 0", "45 1 1",
                                                     "51 1 0"]

    # An unknown clock or reset makes the output unknown, not wrong
    parts = [("dff", 1, 3, -1, [0, 1, 2, -1])]
    v = final(simulate(4, parts, [(0, 0, 1), (0, 2, 1), (5, 2, 0), (9, 1, 1)],
                       100))
    assert v[3] == "x"
    v = final(simulate(4, parts, [(0, 0, 1), (0, 1, 0), (5, 1, 1)], 100))
    assert v.get(3, "x") == "x"

    # Latches with an unknown input (2) keep a value that can't change
    def latch(kind, *steps):
        ins = [0, 1] if kind == "srlatch" else [0, 1, -1, -1]
        inputs = [(10 * i, n, v) for i, s in enumerate(steps)
                  for n, v in enumerate(s)]
        return final(simulate(3, [(kind, 1, 2, -1, ins)], inputs, 1000))[2]
    assert latch("srlatch", (0, 1), (0, 2)) == "0"
    assert latch("srlatch", (1, 0), (0, 2)) == "x"
    assert latch("srlatch", (1, 0), (2, 0)) == "1"
    assert latch("srlatch", (0, 1), (2, 0)) == "x"
    assert latch("srlatch", (1, 0), (1, 1)) == "x"
    assert latch("dlatch", (1, 1), (1, 2)) == "1"
    assert latch("dlatch", (1, 1), (0, 2)) == "x"
    assert latch("dlatch", (1, 1), (1, 0), (0, 0)) == "1"

    # Starting at 0, with a clock, reset and set that come through a NOT. The
    # clock is 1 after the first delay, which isn't an edge.
    parts = [("not", 3, 2, -1, [0]), ("not", 3, 3, -1, [1]),
             ("dff", 1, 4, 5, [5, 2, 3, 3])]
    steps = [(0, 0, 0), (0, 1, 1), (20, 0, 1), (30, 0, 0)]
    v = [l for l in simulate(6, parts, steps, 100, True) if " 4 " in l]
    assert v == ["0 4 0", "34 4 1"], v
    # An input that becomes unknown later still counts
    v = simulate(4, [("dff", 1, 3, -1, [0, 1, 2, -1])],
                 [(0, 0, 1), (0, 1, 0), (0, 2, 0), (9, 1, 2)], 100, True)
    assert "10 3 x" in v

    # Circuits that aren't valid
    ok = ("and", 1, 2, -1, [0, 1])
    for bad in (("and", 0, 3, -1, [0, 1]), ("and", 1, 3, -1, [0]),
                ("and", 1, 3, -1, [0, 9]), ("and", 1, 3, -1, [0, -1]),
                ("buf", 1, 2, -1, [0]), ("dff", 1, 3, 2, [0, 1, -1, -1]),
                ("dff", 1, 3, -1, [0, -1, -1, -1]), ("not", 1, 4, -1, [0])):
        assert simulate(4, [ok, bad], [], 10) == ["bad part 1"], bad
    print("known circuits: ok")


with tempfile.TemporaryDirectory() as folder:
    os.chdir(folder)
    known()
    compare()
