"""Offline single-client wire costs. Run with the path to omarpn-mcp."""
from fractions import Fraction
from itertools import count
import json
from pathlib import Path
from statistics import median
import subprocess
import sys
import tempfile
from time import monotonic

from mcp_stdio import frame


def mixed_inverse(child):
    # Match the native mixed-inv fixture in mcp_bench.cpp.
    cells = []
    for i in range(1024):
        digits = str(10000000 + i * 7919)
        cells.append("90000000" if i % 33 == 0 else digits if i % 3 else "0." + digits[1:])
    matrix = [cells[i:i+32] for i in range(0, 1024, 32)]
    for number in range(3):
        request = frame("tools/call", number, name="calculate_matrix", arguments={"tokens": [matrix, "inv"]})
        start = monotonic()
        child.stdin.write(request)
        child.stdin.flush()
        line = child.stdout.readline(163842)
        elapsed = 1000*(monotonic()-start)
        reply = json.loads(line)
        assert reply["id"] == number
        result = reply["result"]["structuredContent"]
        assert result["ok"], result
        inverse = result["result"]["value"]
        assert len(inverse) == 32 and all(len(row) == 32 for row in inverse)
        for j, col in enumerate(zip(*inverse)):
            product = sum(Fraction(a)*Fraction(b) for a, b in zip(matrix[0], col))
            assert abs(product - int(j == 0)) < Fraction(1, 10**60)
        print(f"mixed-inv bytes={len(request)}/{len(line)} elapsed_ms={elapsed:.2f}")


def probe(child):
    serial = count(1)
    for tool, tokens, expected in [
        ("calculate_rpn", ["1"] + ["sqrt"]*1023, "1"),
        ("calculate_vector", [["1"]*4096, ["2"]*4096, "dot"], "8192"),
        ("calculate_matrix", [[["1"]*64]*64, [["2"]*64]*64, "+"], [["3"]*64]*64),
        ("calculate_matrix", [[["1"]*32]*32, [["2"]*32]*32, "*"], [["64"]*32]*32),
    ]:
        times = []
        for _ in range(6):
            number = next(serial)
            request = frame("tools/call", number, name=tool, arguments={"tokens": tokens})
            start = monotonic()
            child.stdin.write(request)
            child.stdin.flush()
            line = child.stdout.readline(163842)
            times.append(1000*(monotonic()-start))
            reply = json.loads(line)
            assert reply["id"] == number
            assert reply["result"]["structuredContent"]["result"]["value"] == expected
        print(f"{tokens[-1]} bytes={len(request)}/{len(line)} "
              f"first={times[0]:.2f} median={median(times[1:]):.2f} max={max(times[1:]):.2f}")
    print(next(line for line in Path(f"/proc/{child.pid}/status").read_text().splitlines()
               if line.startswith("VmHWM:")))


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp, subprocess.Popen(
            [sys.argv[1], "--stdio"], env={"HOME": tmp}, stdin=subprocess.PIPE,
            stdout=subprocess.PIPE, stderr=subprocess.DEVNULL) as child:
        if sys.argv[2:] == ["--mixed"]:
            mixed_inverse(child)
        else:
            probe(child)
        child.stdin.close()
        assert child.wait(timeout=5) == 0
