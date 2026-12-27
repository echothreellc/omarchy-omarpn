"""Offline single-client wire costs. Run with the path to omarpn-mcp."""
from itertools import count
import json
from pathlib import Path
from statistics import median
import subprocess
import sys
import tempfile
from time import monotonic

from mcp_stdio import frame


def probe(child):
    serial = count(1)
    for tool, tokens, expected in [
        ("calculate", ["1"] + ["sqrt"]*1023, "1"),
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
            line = child.stdout.readline(131074)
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
        probe(child)
        child.stdin.close()
        assert child.wait(timeout=5) == 0
