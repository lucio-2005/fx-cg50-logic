# Simulates analog and digital parts together. It needs logic.mpy, and a
# spice.mpy with "sync": https://github.com/lucio-2005/fx-cg50-spice
#
# SPICE runs the analog part, and stops when a voltage crosses a threshold and
# when a gate changes. mixed_demo.py is an example.
import logic
import spice

class Result:
    # analog: what spice.run() returns for .tran, such as analog["v(a)"]
    # signals: {name: [(time in seconds, value), ...]}
    def __init__(self, analog, signals, calls):
        self.analog = analog
        self.signals = signals
        self.calls = calls

def _changes(source):
    # The changes of an input, as in circuit.run()
    if isinstance(source, tuple):       # clock: first rise, period
        time, period = source
        if period < 2:
            raise ValueError("the period must be 2 or more")
        if time > 0:
            yield 0, 0
        while True:
            yield time, 1
            yield time + period // 2, 0
            time += period
    elif isinstance(source, list):
        for change in source:
            yield change
    else:
        yield 0, source

def run(netlist, parts, to_logic, to_spice, inputs={}, unit=1e-9, low=0,
        high=5, rise=None, start=0, progress=None):
    # netlist: for SPICE, with one .tran
    # parts: for logic.Circuit, with their delays in units
    # to_logic: {input of a gate: (signal, low threshold, high threshold)}.
    #     Between the thresholds it keeps its value, which is 0 at first
    # to_spice: {output of a gate: name of a voltage source}
    # inputs: the other inputs of the gates, as in circuit.run()
    # unit: seconds in a unit of the logic circuit
    # low, high: voltages of the sources. Unknown is halfway between them
    # rise: seconds that they take to change, or None for one unit
    circuit = logic.Circuit(parts, start)
    names = list(to_logic)
    watch = [(to_logic[n][0], to_logic[n][1], to_logic[n][2]) for n in names]
    if rise is None:
        rise = unit
    signals = {}
    values = [None] * len(names)
    waiting = []                        # [time, value, name, next ones]
    for name, source in inputs.items():
        changes = _changes(source)
        for time, value in changes:
            waiting.append([time, value, name, changes])
            break
    calls = [0]

    def volts(value):
        return ((low + high) / 2 if value is None else
            high if value else low, rise)

    def move(time, sources):
        # Moves the gates to a time, and notes their changes
        for t, name, value in circuit.advance(time):
            signal = signals.setdefault(name, [])
            if not signal and t > 0:
                signal.append((0, None))
            signal.append((t * unit, value))
            if name in to_spice:
                sources[to_spice[name]] = volts(value)

    def sync(seconds, crossed):
        calls[0] += 1
        time = max(int(seconds / unit + 0.5), circuit.time)
        sources = {}
        if calls[0] == 1:
            for name in to_spice:
                sources[to_spice[name]] = volts(None)
        move(time, sources)
        for i in range(len(names)):
            if calls[0] == 1 or crossed[i] != values[i]:
                values[i] = crossed[i]
                circuit.set(names[i], crossed[i] or 0)
        for item in list(waiting):
            while item[0] <= time:
                circuit.set(item[2], item[1])
                for item[0], item[1] in item[3]:
                    break
                else:
                    waiting.remove(item)
                    break
        move(time, sources)
        following = circuit.next()
        for item in waiting:
            if following is None or item[0] < following:
                following = item[0]
        return sources, None if following is None else following * unit

    plots = spice.run(netlist, progress, sync, watch)
    return Result(plots[0], signals, calls[0])
