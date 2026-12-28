"""Exercise native CLI sessions with a PTY on both Darwin and Linux."""
from contextlib import contextmanager
import errno
import fcntl
import json
import os
from pathlib import Path
import pty
import re
import select
import struct
import subprocess
import sys
import tempfile
import termios
import time

cli = Path(sys.argv[1]).resolve()


@contextmanager
def terminal(*args, **options):
    master, slave = pty.openpty()
    try:
        fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", 30, 160, 0, 0))
        with subprocess.Popen([cli, "--no-config", *args], stdin=slave, stdout=slave,
                              stderr=slave, cwd=home, env={**env, **options}) as proc:
            os.close(slave)
            slave = None

            def exchange(keys="", expected=rb"(?:^|\n)(?:omarpn(?:\[\w+\])?|\.\.\.)?> $"):
                if keys:
                    os.write(master, keys.encode())
                output = b""
                deadline = time.monotonic() + 8
                # Keep consuming echo through exit. Darwin can block terminal
                # restoration until the master drains the final characters.
                while expected is None or not re.search(expected, output):
                    if not select.select([master], [], [], max(0, deadline - time.monotonic()))[0]:
                        raise AssertionError((keys, expected, output))
                    try:
                        chunk = os.read(master, 65536)
                    except OSError as error:
                        if error.errno != errno.EIO:  # Linux PTY hangup
                            raise
                        chunk = b""
                    if not chunk:
                        assert expected is None and proc.wait(timeout=8) == 0, (keys, output)
                        break
                    output += chunk
                return output

            try:
                yield exchange
                assert proc.wait(timeout=8) == 0
            finally:
                if proc.poll() is None:
                    proc.kill()
    finally:
        if slave is not None:
            os.close(slave)
        os.close(master)


def snapshot():
    return {p.relative_to(state): (p.stat().st_mtime_ns, p.read_bytes())
            for p in state.rglob("*") if p.is_file()}


def batch(*args, data=""):
    result = subprocess.run(args, input=data, env=env, cwd=home, text=True,
                            capture_output=True, check=True, timeout=8)
    assert not result.stderr and "\033" not in result.stdout, result
    return result.stdout


with tempfile.TemporaryDirectory(dir=Path.cwd()) as tmp:
    home = Path(tmp)
    state = home / "state"
    env = dict(os.environ, HOME=str(home), XDG_STATE_HOME=str(state),
               XDG_CONFIG_HOME=str(home / "config"), XDG_CACHE_HOME=str(home / "cache"),
               TERM="xterm", LC_ALL="en_US.UTF-8" if sys.platform == "darwin" else "C.UTF-8")
    env.pop("NO_COLOR", None)
    path = home / "Δ data.omarpn"
    with terminal("--no-color", "--session", "Lab") as lab:
        lab()
        assert b"omarpn[Lab]>" in lab("+\n")
        assert b"...>" in lab("<< 2\n")
        lab("* >> twice sto\n")
        assert b"X 1  42" in lab("21 twice\n")
        assert b"X 1  7" in lab("49 sqr\t\n")
        lab("/export object twice Δ data.omarpn\n")
        assert path.is_file() and not path.stat().st_mode & 0o077
        alias = home / "Δ DATA.omarpn"
        insensitive = alias.exists()
        if sys.platform == "darwin" and os.getenv("GITHUB_ACTIONS"):
            assert insensitive, "Use a case-insensitive macOS test volume"
        with terminal("--session", "Other", NO_COLOR="1") as other:
            other()
            assert b"\033[" not in other("+\n")
            target = "lab" if insensitive else "Lab"
            assert b"already open" in other(f"/session use {target}\n")
            other(f"/import object {(alias if insensitive else path).name}\n")
            assert b"X 1  18" in other("9 twice\n")
            other("/quit\n", None)
        assert b"X 1  7" in lab("stack\n")
        lab("\x04", None)

    history = state / "omarpn-cli/sessions/Lab/history"
    assert b"\033" not in history.read_bytes()
    before = snapshot()
    assert batch("zsh", "-f", "-c", '"$1" 6 7 "*"', "test", cli) == "42\n"
    assert batch(cli, data="15 4 -\n") == "11\n"
    assert json.loads(batch(cli, "--json", "20", "4", "/"))["rows"] == ["5"]
    rows = [json.loads(line)["rows"] for line in batch(cli, "--keys", data="3\nenter\n4\n+\n").splitlines()]
    assert rows[-1] == ["7"] and len(rows) == 4, rows
    assert before == snapshot()
    with terminal("--no-color", "--session", "Lab") as lab:
        lab()
        assert b"X 1  7" in lab("stack\n")
        assert b"already exists" in lab("/session rename Other\n")
        assert b"Renamed session" in lab("/session rename Bench\n")
        lab("/quit\n", None)
    with terminal("--fresh") as color:
        assert b"\033[1;36m" in color(expected=rb">\x1b\[0m $")
        color("/quit\n", None)
    with terminal("--fresh", TERM="dumb") as plain:
        assert b"\033[" not in plain()
        plain("/quit\n", None)
