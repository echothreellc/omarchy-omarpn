"""Non-gating terminal timings. Run from build with paths to both clients."""
from contextlib import contextmanager
import os
from pathlib import Path
import pty
import select
import statistics
import subprocess
import sys
import tempfile
import termios
import time

cli, tui = (Path(path).resolve() for path in sys.argv[1:])
samples = {}


@contextmanager
def measure(label):
    start = time.monotonic()
    yield
    samples.setdefault(label, []).append((time.monotonic() - start) * 1000)


@contextmanager
def terminal(*args):
    master, slave = pty.openpty()
    termios.tcsetwinsize(slave, (24, 90))
    proc = None

    def expect(token, keys=b""):
        if keys:
            os.write(master, keys)
        output = b""
        deadline = time.monotonic() + 15
        while token not in output:
            if not select.select([master], [], [], max(0, deadline - time.monotonic()))[0]:
                raise AssertionError((token, output[-200:]))
            output += os.read(master, 65536)

    try:
        start = time.monotonic()
        proc = subprocess.Popen([tui, "--no-color", *args], env=env, stdin=slave,
                                stdout=slave, stderr=slave, start_new_session=True)
        expect(b"Actions")
        label = "TUI first screen" if args else "TUI with 10000 history entries"
        samples.setdefault(label, []).append((time.monotonic() - start) * 1000)
        yield expect
        os.write(master, b"\x15/quit\r")
        assert proc.wait(timeout=5) == 0
    finally:
        if proc and proc.poll() is None:
            proc.kill()
            proc.wait()
        os.close(master)
        os.close(slave)


with tempfile.TemporaryDirectory(dir=Path.cwd()) as tmp:
    env = dict(os.environ, TERM="xterm-256color", LC_ALL="C.UTF-8", HOME=tmp,
               XDG_CONFIG_HOME=tmp, XDG_STATE_HOME=tmp)
    root = Path(tmp, "omarpn-cli")
    root.mkdir()
    (root / "config").write_text("history_size = 10000\n")
    # A history file without a saved session triggers the recovery prompt.
    with terminal() as expect:
        expect(b"Stack [1]", b"42\r\x0c")
    samples.clear()
    history = "49 sqrt\n" + "".join(f"{i} sq\n" for i in range(1, 10000))
    (root / "history").write_text(history)
    for _ in range(11):
        with measure("CLI process and calculation"):
            result = subprocess.check_output([cli, "6", "7", "*"], env=env, timeout=10)
            assert result.strip() == b"42"
        with terminal("--fresh", "--no-config") as expect:
            with measure("Enter 100 stack values"):
                expect(b"Stack [100]", b"\033[200~" + b"1 " * 100 + b"\033[201~\r\x0c")
            expect(b"Stack [1]", b"clear 32 idn\r\x0c")
            with measure("Inspect 32x32 identity"):
                expect(b"Cell [1,1]", b"\033[23~ \x0c")
            expect(b"Actions", b"\033\033\x0c")
        with terminal() as expect:
            with measure("Search 10000 entries for oldest match"):
                expect(b"49 sqrt", b"\x12sqrt\x0c")
            expect(b"Actions", b"\x07\x0c")
            with measure("Complete /qu with Tab"):
                expect(b"/quit", b"/qu\t\x0c")

for name, times in samples.items():
    print(f"{name}: first {times[0]:.1f} ms, median {statistics.median(times[1:]):.1f} ms")
