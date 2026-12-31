# Every request for memory fails once: it must raise MemoryError, and the next
# try must work.
import logic, gc

ring = [("nand", 5, ["on", "c"], ["a"]), ("not", 5, ["a"], ["b"]),
    ("not", 5, ["b"], ["c"])]
inputs = {"on": [(0, 0), (50, 1)]}

def everything():
    c = logic.Circuit(ring)
    r = c.run(inputs, 20000, signals=["a", "b"])
    c.reset()
    c.set("on", 0)
    return c, r, c.advance(9)

n = failed = 0
while True:
    n += 1
    logic.no_memory(n)
    try:
        c, r, changes = everything()
        assert changes == [(0, "on", 0), (5, "a", 1)], changes
        # With no memory for more changes, a run keeps the first ones
        assert r.full == (r.end < 20000)
        assert r["a"][:3] == [(0, None), (5, 1), (55, 0)], r["a"][:3]
        failed += r.full
    except MemoryError:
        failed += 1
    if logic.no_memory(0):
        break
print("memory failures:", failed)
assert failed == n - 1 and failed > 5
