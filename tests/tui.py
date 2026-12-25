"""Exercise the installed or built TUI on a real pseudo-terminal."""
import os
from pathlib import Path
import pty
import re
import select
import signal
import subprocess
import sys
import tempfile
import termios
import time
from contextlib import contextmanager

binary = str(Path(sys.argv[1]).resolve())


class Terminal:
    def __init__(self, master, process):
        self.master = master
        self.process = process
        self.buffer = b""

    def send(self, data):
        os.write(self.master, data)

    def expect(self, token):
        deadline = time.monotonic() + 4
        while token not in self.buffer:
            if not select.select([self.master], [], [], max(0, deadline - time.monotonic()))[0]:
                raise AssertionError((token, self.buffer[-500:], self.process.poll()))
            self.buffer += os.read(self.master, 65536)
        before, _, self.buffer = self.buffer.partition(token)
        return before

    def resize(self, cols, rows):
        termios.tcsetwinsize(self.master, (rows, cols))
        self.process.send_signal(signal.SIGWINCH)


@contextmanager
def launch(*args, term="xterm-256color", flow=True, status=0):
    master, slave = pty.openpty()
    termios.tcsetwinsize(slave, (24, 80))
    modes = termios.tcgetattr(slave)
    if not flow:
        modes[0] &= ~termios.IXON
        termios.tcsetattr(slave, termios.TCSANOW, modes)
    before = termios.tcgetattr(slave)
    proc = subprocess.Popen([binary, *args], stdin=slave, stdout=slave, stderr=slave,
                            env=dict(os.environ, TERM=term), start_new_session=True)
    try:
        yield Terminal(master, proc)
        assert proc.wait(timeout=4) == status
        assert termios.tcgetattr(slave) == before, "shell modes changed"
    finally:
        if proc.poll() is None:
            proc.kill()
            proc.wait()
        os.close(slave)
        os.close(master)


with tempfile.TemporaryDirectory(dir=os.getcwd()) as root:
    os.environ.update(HOME=root, XDG_STATE_HOME=root, XDG_CONFIG_HOME=root, LC_ALL="C.UTF-8")
    os.environ.pop("NO_COLOR", None)
    state = Path(root, "omarpn-cli")
    pipe = subprocess.run([binary], capture_output=True, input=b"1 2 +\n")
    assert pipe.returncode and not pipe.stdout and b"omarpn-cli" in pipe.stderr
    for term in ("dumb", "invalid-omarpn-terminal", "unknown"):
        with launch(term=term, status=1) as t:
            t.expect(b"omarpn-cli")
    for args in [("--json",), ("--keys",), ("--file", "x"), ("--list-sessions",),
                 ("--session", "work", "--fresh"), ("1", "2", "+")]:
        with launch(*args, status=1) as t:
            t.expect(b"omarpn-cli")
    assert not state.exists()

    with launch("--fresh", "--no-config", "--no-color") as t:
        t.expect(b"\033[?1049h")
        startup = t.expect(b"Ctrl+D")
        assert b"(fresh)" in startup and not re.search(rb"\033\[[0-9;]*3[0-7]m", startup)
        t.send(b"12")
        t.expect(b"U  Clear")
        t.expect(b"2")
        t.resize(30, 8)
        t.expect(b"40 x 10")
        t.resize(60, 16)
        t.expect(b"60x16")
        t.expect(b"12")
        t.send(b"\x0c")
        t.expect(b"OmaRPN")
        t.process.send_signal(signal.SIGTSTP)
        t.expect(b"\033[?2004l")
        t.expect(b"\033[?1049l")
        assert os.waitid(os.P_PID, t.process.pid, os.WSTOPPED).si_status == signal.SIGSTOP
        assert termios.tcgetattr(t.master)[3] & termios.ICANON
        t.process.send_signal(signal.SIGCONT)
        t.expect(b"\033[?1049h")
        t.expect(b"12")
        t.send(b" 34 +\r")
        t.expect(b"46")
        t.send(b"quit\r")
        t.expect(b"\033[?1049l")
    assert not state.exists()

    for flow in (False, True):
        with launch("--fresh", flow=flow) as t:
            t.expect(b"OmaRPN")
            assert bool(termios.tcgetattr(t.master)[0] & termios.IXON) == flow
            t.send(b"\x04" if flow else b"\x11")
            t.expect(b"\033[?1049l")

    history = state / "sessions/work/history"
    with launch("--session", "work") as t:
        t.expect(b"OmaRPN")
        with launch("--session", "work", status=1) as locked:
            locked.expect(b"\033[?1049l")
            locked.expect(b"Session already open")
        t.send(b"\033[200~1200\n34 +\n\033[201~")
        t.expect(b"34 +")
        t.resize(100, 24)
        t.expect(b"100x24")
        assert not history.exists()
        t.send(b"\r")
        t.expect(b"1234")
        t.process.send_signal(signal.SIGTERM)
        t.expect(b"\033[?1049l")
    assert history.read_bytes() == b"1200 34 +\n"
    with launch("--session", "work") as t:
        t.expect(b"1234")
        t.send(b"\x04")

    # Check startup and config precedence using only the test profile.
    (state / "config").write_text("default_session = chosen\nprecision = 4\ncolor = never\n")
    (state / "startup.rpn").write_text("1 3 /\n")
    with launch() as t:
        t.expect(b"chosen")
        t.expect(b"0.3333")
        t.send(b"\x04")
    with launch("--fresh", "--full") as t:
        t.expect(b"(fresh)")
        t.expect(b"0." + b"3" * 64)
        t.send(b"\x04")
    with launch("--session", "work", "--no-startup") as t:
        t.expect(b"work")
        t.expect(b"1234")
        t.send(b"\x04")
    with launch("--no-config", "--fresh") as t:
        t.expect(b"Empty stack")
        # Move within the draft using the application-mode left arrow.
        t.send(b"23 4 +\033OD\033OD\033OD\033OD5\r")
        t.expect(b"239")
        t.send(b"\033[200~" + "« 界 »".encode() + b"\033[201~")
        t.expect("« 界 »".encode())
        t.send(b"\x04\x0c")
        t.expect("« 界 »".encode())
        t.send(b"\x15\x04")

    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.resize(40, 10)
        t.expect(b"OmaRPN")
        t.send(b"9")
        t.expect(b"U  Clear")
        t.process.send_signal(signal.SIGINT)
        t.expect(b"D  Quit")
        t.resize(39, 10)
        t.expect(b"40 x 10")
        t.send(b"\x04")
        t.expect(b"\033[?1049l")

    # Closing the master drops the terminal without delivering a keyboard EOF.
    master, slave = pty.openpty()
    proc = subprocess.Popen([binary, "--fresh", "--no-config"], stdin=slave, stdout=slave,
                            stderr=slave, env=dict(os.environ, TERM="xterm"), start_new_session=True)
    try:
        Terminal(master, proc).expect(b"OmaRPN")
        os.close(master)
        master = None
        assert proc.wait(timeout=4) == 0
    finally:
        if master is not None:
            os.close(master)
        os.close(slave)
        if proc.poll() is None:
            proc.kill()
            proc.wait()

    with launch("--session", "workspace", "--no-config") as t:
        t.expect(b"STACK")
        t.expect(b"RESULTS")
        t.resize(100, 24)
        t.expect(b"MEMORY")
        t.send(b"3 4 +\r\x10\x7f*\r\x0c")
        t.expect(b"[2]")
        t.expect(b"Y 2")
        t.expect(b"X 1")
        t.expect("3 4 *  →  12".encode())
        t.send(b"undo\rredo\r7 0 /\r")
        t.expect(b"Completed: 7 0")
        t.send(b"clear\r<< 2\r")
        t.expect(b"Line 2")
        t.send(b":show\r")
        t.expect(b"Back")
        t.send(b"\r:back\r\x7f3 * >> triple sto\r17 triple\r\x0c")
        t.expect(b"OmaRPN")
        t.expect(b"51")
        t.send(b"clear\r\033[200~" + b"1 " * 100 + b"\033[201~\r")
        t.expect(b"more")
        t.resize(120, 40)
        t.expect(b"120x40")
        t.expect(b"76 more")
        t.expect(b"RESULTS")
        t.resize(40, 10)
        t.expect(b"98 more")
        t.expect(b"X 1")
        t.send(b"stack\r")
        t.expect(b"100  1")
        t.send(b"\033[6~\rquit\r")
    lines = (state / "sessions/workspace/history").read_bytes().splitlines()
    assert lines[:4] == [b"3 4 +", b"3 4 *", b"undo", b"redo"]
    assert lines[6] == b"<< 3 * >> triple sto" and len(lines) == 11

    examples = Path(__file__).resolve().parents[1] / "docs/examples"
    game = b":run " + os.fsencode(examples / "echohunt.rpn")
    with launch("--session", "games", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(game + b"\r")
        t.expect(b"ECHO HUNT")
        t.expect(b"0 Scan")
        t.send(b"0")
        t.expect(b"Signal: rooms")
        t.resize(40, 10)
        t.expect(b"Light 12")
        t.send(b"0")
        t.resize(100, 24)
        t.send(b"\x0c")
        t.expect(b"Light 10")
        t.send(b"q")
        t.expect(b"Hunt abandoned")
        t.send(b"21 2 *\x0c")
        t.expect(b"Hunt abandoned")
        t.expect(b"21 2 *")
        t.send(b"\r")
        t.expect(b"42")
        t.send(b":run " + os.fsencode(examples / "blackjack.rpn") + b"\r")
        t.expect(b"Bet + Enter")
        t.send(b"q")
        t.expect(b"Cashed out")
        t.send(b"\x04")
    lines = (state / "sessions/games/history").read_bytes().splitlines()
    assert len(lines) == 3 and lines[:2] == [game, b"21 2 *"]

    with launch("--session", "prompts", "--no-config", "--no-color") as t:
        t.expect(b"OmaRPN")
        t.send(b'"Move?" { "5" -1 v } input\r')
        t.expect(b"Ctrl+G")
        t.send(b"1.2.3\r")
        t.expect(b"Invalid syntax")
        t.send(b"\x159\r")
        t.expect(b'"9"')
        t.send(b'"Ready" msgbox\r')
        t.expect(b"Press Enter to continue")
        t.send(b'\r"Cancel?" "abc" input\r')
        t.expect(b"Ctrl+G")
        t.send(b"\x07")
        t.expect(b"Program cancelled")
        t.send(b'0 wait\r')
        t.expect(b"Ctrl+G")
        t.send(b"1")
        t.expect(b"82.1")
        t.send(b'0.1 wait key\rA')
        t.send(b'\x0c')
        t.expect(b"OmaRPN")
        t.expect(b"Y 2")
        t.expect(b"11")
        t.expect(b"X 1")
        t.send(b'"First frame" 1 disp 0.4 wait cllcd "Last frame" 2 disp 1 freeze\r')
        t.expect(b"Ctrl+G")
        t.resize(60, 16)
        t.expect(b"First frame")
        t.expect(b"Last frame")
        t.send(b"\x04")
    lines = (state / "sessions/prompts/history").read_bytes().splitlines()
    assert len(lines) == 6 and b"9" not in lines and b"1.2.3" not in lines


    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b'"Replace?" { "abc" { -1 2 } alg alpha } input\r')
        t.expect(b"Ctrl+G")
        t.send(b"Z\r")
        t.expect(b'"aZc"')
        t.send(b'0 wait\r')
        t.expect(b"Ctrl+G")
        t.send(b"\x07")
        t.expect(b"Program cancelled")
        t.send(b"3 4 +\r\x0c")
        t.expect("3 4 +  →  7".encode())
        t.send(b"\x04")
