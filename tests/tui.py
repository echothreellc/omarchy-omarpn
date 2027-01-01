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
from pty_helpers import finish, shell_modes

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
    modes = shell_modes(slave)
    if not flow:
        modes[0] &= ~termios.IXON
        termios.tcsetattr(slave, termios.TCSANOW, modes)
    before = shell_modes(slave)
    proc = subprocess.Popen([binary, *args], stdin=slave, stdout=slave, stderr=slave,
                            env=dict(os.environ, TERM=term), start_new_session=True)
    try:
        term_session = Terminal(master, proc)
        if "--session" in args and status == 0:
            name = args[args.index("--session") + 1]
            if not (Path(os.environ["XDG_STATE_HOME"]) / "omarpn-cli/sessions" / name).exists():
                term_session.expect(b"+ Create")
                term_session.send(b"+\r")
        yield term_session
        assert finish(proc, master, 4) == status
        after = shell_modes(slave)
        assert after == before, ("shell modes changed", before, after)
    finally:
        if proc.poll() is None:
            proc.kill()
            proc.wait()
        os.close(slave)
        os.close(master)


with tempfile.TemporaryDirectory(dir=os.getcwd()) as root:
    os.environ.update(HOME=root, XDG_STATE_HOME=root, XDG_CONFIG_HOME=root, XDG_CACHE_HOME=root, LC_ALL="en_US.UTF-8" if sys.platform == "darwin" else "C.UTF-8")
    os.environ.pop("NO_COLOR", None)
    os.environ.pop("WAYLAND_DISPLAY", None)
    os.environ["SSH_CONNECTION"] = "isolated"
    state = Path(root, "omarpn-cli")
    pipe = subprocess.run([binary], capture_output=True, input=b"1 2 +\n")
    assert pipe.returncode and not pipe.stdout and b"omarpn-cli" in pipe.stderr
    for term in ("dumb", "invalid-omarpn-terminal", "unknown"):
        with launch(term=term, status=1) as t:
            t.expect(b"omarpn-cli")
    for args in [("--json",), ("--keys",), ("--file", "x"), ("--list-sessions",),
                 ("--session", "work", "--fresh"), ("--", "-v"), ("--", "--version"),
                 ("--session", "one", "--session", "two"), ("1", "2", "+")]:
        with launch(*args, status=1) as t:
            t.expect(b"omarpn-cli")
    assert not state.exists()

    with launch("--fresh", "--no-config", "--no-color") as t:
        t.expect(b"\033[?1049h")
        startup = t.expect(b"Ctrl+D")
        version = re.search(rb"v\d+\.\d+\.\d+", startup)
        assert version and startup.index(b"(fresh)") < version.start() < startup.index(b"Stack")
        assert b"(fresh)" in startup and not re.search(rb"\033\[[0-9;]*3[0-7]m", startup)
        # Synchronize on a redraw after both digits. A bare 2 can also
        # match a cursor position before the second key is processed.
        t.send(b"12\x0c")
        t.expect(b"OmaRPN")
        t.expect(b"Clear")
        t.resize(30, 8)
        t.expect(b"40 x 10")
        t.resize(60, 16)
        t.expect(version.group())
        t.expect(b"Stack")
        t.expect(b"12")
        t.send(b"\x0c")
        t.expect(b"OmaRPN")
        t.process.send_signal(signal.SIGTSTP)
        t.expect(b"\033[?2004l")
        t.expect(b"\033[?1049l")
        _, status = os.waitpid(t.process.pid, os.WUNTRACED)
        assert os.WIFSTOPPED(status) and os.WSTOPSIG(status) == signal.SIGSTOP
        assert termios.tcgetattr(t.master)[3] & termios.ICANON
        t.process.send_signal(signal.SIGCONT)
        t.expect(b"\033[?1049h")
        t.expect(b"12")
        # Extended tty controls must not steal Ctrl+O or Ctrl+Y after resume.
        t.send(b"\x0fzzzzzz\x0c")
        t.expect(b"No matches")
        t.send(b"\x07\x07\x15\x19 34 +\r\x0c")
        t.expect(b"Stack [1]")
        t.expect(b"46")
        t.send(b"/quit\r")
        t.expect(b"\033[?1049l")
    assert not state.exists()

    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"/config set CiSi")
        t.expect(b"precision")
        t.send(b"\t16\r")
        t.expect(b"--no-config")
        t.send(b"\x04")

    with launch("--fresh") as t:
        t.expect(b"OmaRPN")
        t.send(b"\033[24~\tprecision\x0c")
        t.expect(b"Preferences")
        t.expect(b"Built-in")
        t.send(b"\r15\r")
        t.expect(b"precision = 15")
        t.send(b"\033[24~\tprecision\033[3~")
        t.expect(b"Restore precision?")
        t.send(b"y\r")
        t.expect(b"precision = 10")
        t.send(b"\x04")

    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"/llm status\r")
        t.expect(b"llm = off")
        t.send(b"\033")
        time.sleep(0.1)
        t.send(b"\x04")

    with launch("--fresh", "--no-config", "--no-color") as t:
        t.expect(b"OmaRPN")
        t.send(b"/llm retr\tsta\tX\x0c")
        t.expect(b"/llm retrieval statusX")
        t.send(b"\x15/llm insp\ton\x0c")
        t.expect(b"/llm inspect on")
        t.send(b"\x15\x04")

    # Completion describes each diagnostic without submitting it.
    for menu, descriptions in [
        (b"/llm ", [b"Show local readiness", b"Show session requests", b"Fetch models",
                    b"Send 2 + 2 to the solver", b"Show known model capabilities",
                    b"Review the last captured", b"Manage search indexes"]),
        (b"/llm capabilities ", [b"Contact the provider to test all configured roles"]),
        (b"/llm inspect ", [b"Capture the next request", b"Stop inspection"]),
        (b"/llm retrieval ", [b"Show local index", b"Index missing examples", b"Regenerate all",
                              b"Remove cached", b"Check the embedding", b"Check the local cache",
                              b"Restore missing", b"Apply cache age", b"Search examples and functions"]),
    ]:
        with launch("--fresh", "--no-config", "--no-color") as t:
            t.expect(b"OmaRPN")
            # Tab inserts a single match immediately. Pause to inspect that popup.
            t.send(menu if len(descriptions) == 1 else menu + b"\t")
            for description in descriptions:
                t.expect(description)
            t.send(b"\033\x15\x04")

    # Phase 4B
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"8\r\033ORs\x0c")
        t.expect(b"STWS")
        t.expect(b"8 bit")
        t.send(b"\r\033ORh\r\x0c")
        t.expect(b"HEX")
        t.expect(b"8 bit")
        t.send(b"\033ORr\r\x0c")
        t.expect(b"Stack")
        t.send(b"\x04")

    # Phase 4C
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"draft\033OSr\r\x0c")
        t.expect(b"RAD")
        t.expect(b"draft")
        t.send(b"\033[17~e\r")
        t.expect(b"Real part")
        t.send(b"3\r4\r\x0c")
        t.expect(b"(3,4)")
        t.send(b"\033[17~p\r\x0c")
        t.expect("∠".encode())
        t.send(b"\x15\x04")

    # Phase 4D
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"42 stoA 7 speed sto\r\033msPeEd\x0c")
        t.expect(b"RCL")
        t.expect(b"speed")
        t.expect(b"Decimal value")
        t.send(b"\r\033m\tA\r")
        t.expect(b"Replace A?")
        t.send(b"y\r\033m\t\tspeed\r")
        t.expect(b"Delete speed?")
        t.send(b"n\r\033")
        t.expect(b"Stack")
        t.send(b"\x04")

    # Phase 4E
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"65_mph\r\033[15~m/s\x0c")
        t.expect(b"29.0576_m/s")
        t.send(b"\033")
        t.expect(b"Stack")
        t.send(b"\033[15~kg\r\x0c")
        t.expect(b"Incompatible units")
        t.send(b"\033")
        t.expect(b"Stack")
        t.send(b"\033[15~m/s\r\x0c")
        t.expect(b"Stack")
        t.expect(b"29.0576_m/s")
        t.send(b"undo\r\x0c")
        t.expect(b"65_mph")
        t.send(b"\x04")

    # Phase 4F
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"[[1 65][2 70][3 75][4 85][5 90]] stosig\r\033[19~\x0c")
        t.expect(b"X=1 Y=2")
        t.expect(b"[3 77]")
        t.send(b"\t\033OC\033OB\x0c")
        t.expect(b"[2,2]  70")
        t.send(b"\tlR\x0c")
        t.expect(b"Y  57.5   X  6.5")
        t.send(b"\r\x0c")
        t.expect(b"Stack")
        t.expect(b"57.5")
        t.expect(b"6.5")
        t.send(b"undo\r6\r\033[19~predy\x0c")
        t.expect(b"96.5")
        t.send(b"\033")
        t.expect(b"Stack")
        t.send(b"\x04")

    # Phase 4G
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"1 3 /\r\033[24~significant\033OD\x0c")
        t.expect(b"This launch")
        t.expect(b"0.333333333")
        t.send(b"\r\x0c")
        t.expect(b"Stack")
        t.expect(b"0.333333333")
        t.send(b"3 *\r\033[24~config\x0c")
        t.expect(b"precision=10")
        t.send(b"\033")
        t.expect(b"Stack")
        t.send(b"\x04")

    # Phase 4H
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"[[1 2][1 3]] stosig\rkeep\x0fstatistics\rLR\r\x0c")
        t.expect(b"Singular fit")
        t.resize(40, 10)
        t.expect(b"X=1 Y=2")
        t.expect(b"Singular fit")
        t.send(b"\033")
        t.expect(b"keep")
        t.send(b"\x15[[1 3][2 5]] stosig\r" + b"1 " * 99 + b"\r\033[19~lr\r\x0c")
        t.expect(b"Stack full")
        t.send(b"\033")
        t.expect(b"[99]")
        t.send(b"\x04")

    # Phase 5E
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"49 sqrt\r2 *\rdraft\033hQrT\x0c")
        t.expect(b"History [2]")
        t.expect(b"49 sqrt")
        t.expect(b"Type to filter")
        footer = t.expect(b"Oldest")
        plain = re.sub(rb"\x1b(?:\(B|\[[0-9;]*m)", b"", footer)
        assert "Enter/→ Edit • Tab Results • Esc Back".encode() in plain, footer
        assert "Ctrl+Y Copy • Alt+Y Expression • ↑↓ Scroll".encode() in plain, footer
        assert "Home Newest • End".encode() in plain, footer
        t.send(b"\033")
        t.expect(b"draft")
        t.send(b"\x0fhistory\rqrt\r\x0c")
        t.expect(b"49 sqrt")
        t.expect(b"Submit")
        t.send(b"\x15\x04")

    # Phase 5F
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"1/3_m\r[[1 2][3 4]]\rclear\r\033r\x0c")
        t.expect(b"Results [2]")
        t.send(b" \x0c")
        t.expect(b"Cell [1,1]")
        t.send(b"\033\x0c")
        t.expect(b"Results [2]")
        t.send(b"\t\x0c")
        t.expect(b"History [3]")
        t.send(b"\t1/3\r\x0c")
        t.expect(b"Stack [1]")
        t.expect(b"1/3_m")
        t.send(b"\x04")

    with launch("--fresh", "--no-config", "--no-color") as t:
        t.expect(b"OmaRPN")
        t.resize(40, 10)
        t.expect(b"OmaRPN")
        t.send(b"49 sqrt\r\033r\x0c")
        t.expect(b"Results [1]")
        t.expect(b"Type to filter")
        for hint in (b"Recall", b"Edit", b"Inspect", b"History", b"Back", b"Copy", b"Expression"):
            t.expect(hint)
        t.send(b"\t\x0c")
        t.expect(b"History [1]")
        t.expect(b"Type to filter")
        for hint in (b"Edit", b"Results", b"Back", b"Copy", b"Expression", b"Scroll", b"Newest", b"Oldest"):
            t.expect(hint)
        t.send(b"\033\x04")

    # Phase 6A
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"\033p")
        t.expect(b"No matches")
        t.send(b"\033")
        time.sleep(.08)
        t.send(b"<< 3 ^ >> cube sto 'diff(a,b)=a-b' define\r12\033pUb\x0c")
        t.expect(b"Programs")
        t.expect(b"cube")
        t.send(b"\033")
        time.sleep(.08)
        t.send(b" 2 +\r")
        t.expect(b"14")
        t.send(b"\x04")
    # Phase 6B
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"<< 3 ^ >> cube sto 3\r\033pcube\r\x0c")
        t.expect(b"Run saved")
        t.send(b"r")
        t.expect(b"27")
        t.send(b"undo\r\x0c")
        t.expect(b"X 1")
        t.expect(b"3")
        t.send(b"\x04")
    # Phase 6C
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.resize(110, 24)
        t.send(b"<< 2 * >> twice sto\r\033ptwice\re\x05\r123\x0c")
        t.expect(b"Indent")
        t.resize(42, 12)
        t.expect(b"123")
        t.send(b"\033")
        t.expect(b"D Discard")
        t.send(b"d\r\033")
        time.sleep(.08)
        t.send(b"4 twice\r")
        t.expect(b"X 1")
        t.expect(b"8")
        t.send(b"\x04")
    # Phase 6D
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"\033p\tn")
        t.expect(b"New name")
        t.send(b"cube\r<< 3 ^ >>\x0f")
        t.expect(b"(fresh)")
        t.send(b"\033")
        t.expect(b"Programs")
        t.send(b"\tc")
        t.expect(b"New name")
        t.send(b"backup\r")
        t.expect(b"backup")
        t.send(b"\033")
        time.sleep(.08)
        t.send(b"3 backup\r")
        t.expect(b"27")
        t.send(b"\x04")
    # Phase 6E
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"\033p\tn")
        t.expect(b"New name")
        t.send(b"bad\r<< 4\rend >>\x0f")
        t.expect(b"Line 2")
        t.expect(b"Invalid program")
        t.send(b"2\x0f")
        t.expect(b"(fresh)")
        t.send(b"\033")
        t.expect(b"Programs")
        t.send(b"\033")
        time.sleep(.08)
        t.send(b"bad +\r")
        t.expect(b"X 1")
        t.expect(b"6")
        t.send(b"\x04")
    # Phase 6F
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"3\r\033p\tn")
        t.expect(b"New name")
        t.send(b"quad\r<< 4 ^ >>\x12")
        t.expect(b"Test stack")
        t.expect(b"81")
        t.resize(110, 26)
        t.expect(b"Test stack")
        t.send(b"\r\033")
        t.expect(b"D Discard")
        t.send(b"d\r\033")
        time.sleep(.08)
        t.send(b"2 +\r")
        t.expect(b"X 1")
        t.expect(b"5")
        t.send(b"\x04")
    # Imported text stays in the source buffer until explicitly saved.
    with launch("--fresh", "--no-config", "--no-color") as t:
        t.expect(b"OmaRPN")
        t.send(b"\033p\tn")
        t.expect(b"New name")
        t.send(b"sample\r\033[200~<<\n  if 1 then \"a  b\" else 0 end\n>>\033[201~\x0c")
        t.expect(b"a  b")
        t.send(b"x\x1f\x0f")
        t.expect(b"(fresh)")
        t.send(b"\033")
        t.expect(b"Programs")
        t.send(b"\r\x0c")
        t.expect(b"a  b")
        t.expect(b"Run saved")
        t.send(b"r")
        t.expect(b"a  b")
        t.send(b"\x04")

    # Phase 6G. Save on switch, cancel an edit, and reopen from libedit.
    with launch("--session", "author", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"9 4\r\033p\tn")
        t.expect(b"New name")
        t.send(b"diff\r'diff(a,b)=a-b'\033s")
        t.expect(b"D Discard")
        t.send(b"\r\x0c")
        t.expect(b"diff")
        t.send(b"\033s")
        t.expect(b"D Discard")
        t.send(b"s\r")
        t.expect(b"Sessions")
        t.send(b"\033")
        time.sleep(.08)
        t.send(b"\x04")
    author = state / "sessions/author"
    assert (author / "history").read_bytes() == b"9 4\n"
    before = (author / "session").read_bytes()
    with launch("--session", "author", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"\033pdiff\r\x12")
        t.expect(b"Test stack")
        t.expect(b"X 1  5")
        t.send(b"\r\033")
        t.expect(b"Programs")
        t.send(b"\033")
        time.sleep(.08)
        t.send(b"\x04")
    assert before == (author / "session").read_bytes()
    assert (author / "history").read_bytes() == b"9 4\n"
    def cli_input(data, *args):
        master, slave = pty.openpty()
        try:
            termios.tcsetwinsize(slave, (24, 100))
            cli = Path(binary).with_name("omarpn-cli")
            with subprocess.Popen([cli, "--no-color", *args], stdin=slave, stdout=slave,
                                  stderr=slave, env=dict(os.environ, TERM="xterm")) as proc:
                try:
                    terminal = Terminal(master, proc)
                    output = b""
                    for line in (data + b"/quit\n").splitlines():
                        output += terminal.expect(b"> ") + b"> "
                        terminal.send(line + b"\n")
                    assert finish(proc, master, 5) == 0
                    return output
                finally:
                    if proc.poll() is None:
                        proc.kill()
        finally:
            os.close(master)
            os.close(slave)

    assert b"X 1  5" in cli_input(b"diff\n", "--session", "author", "--no-config")

    # Phase 7C
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"<< 3 ^ >> cube sto << cube 2 * >> twice sto 3\r\033ptwice\r\x14\x0c")
        t.expect(b"Debug")
        t.expect(b"twice")
        t.expect(b"Step")
        t.expect("•".encode())
        t.expect(b"Over")
        t.send(b"s\x0c")
        t.expect(b"cube")
        t.send(b"o\x0c")
        t.expect(b"twice")
        t.send(b"c")
        t.expect(b"Test stack")
        t.expect(b"54")
        t.send(b"\r\033")
        t.expect(b"Programs")
        t.send(b"\033")
        time.sleep(.08)
        t.send(b"1 +\r")
        t.expect(b"X 1")
        t.expect(b"4")
        t.send(b"\x04")
    # Phase 7C breakpoints
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"<< 1 2 for i i drop next >> loopTest sto\r\033ploopTest\r\x02")
        t.expect(b"No instruction")
        t.send(b"\033OB\033OB\033OB\x02")
        t.expect(b"Breakpoint")
        t.send(b"\x14\x0c")
        t.expect(b"Step")
        for _ in range(2):
            t.send(b"c\x0c")
            t.expect(b"Line 4")
        t.send(b"c")
        t.expect(b"Test stack")
        t.send(b"\r\033")
        t.expect(b"Programs")
        t.send(b"\033")
        time.sleep(.08)
        t.send(b"\x04")
    # Phase 7D
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"<< -> a << a >> >> localTest sto [4 5]  \r\033plocalTest\r\x14")
        t.expect(b"Step")
        t.send(b"s\t")
        t.expect(b"Test stack")
        t.send(b"\t")
        t.expect(b"Locals")
        t.expect(b"a [1]")
        t.send(b"\r")
        t.expect(b"Cell [1]")
        t.resize(50, 16)
        t.expect(b"Cell [1]")
        t.send(b"\033OC\x0c")
        t.expect(b"Cell [2]")
        t.send(b"\r\t")
        t.expect(b"Call frames")
        t.send(b"\t")
        t.expect(b"LCD")
        t.send(b"\tc")
        t.expect(b"Test stack")
        t.send(b"\r\033")
        t.expect(b"Programs")
        t.send(b"\033")
        time.sleep(.08)
        t.send(b"\x04")
    # Phase 7E errors
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"<< 0 inv >> failer sto << iferr failer then 42 end >> recover sto\r\033precover\r\x14")
        t.expect(b"Step")
        t.send(b"c\x0c")
        t.expect(b"iferr")
        t.expect(b"Division by zero")
        t.send(b"\t\t\t")
        t.expect(b"Call frames")
        t.send(b"\033OB\r\x0c")
        t.expect(b"Caller")
        t.send(b"\r\x0c")
        t.expect(b"Division by zero")
        t.send(b"c")
        t.expect(b"Test stack")
        t.expect(b"42")
        t.send(b"\r\033")
        t.expect(b"Programs")
        t.send(b"\033")
        time.sleep(.08)
        t.send(b"\x04")
    # Pausing and closing the terminal must not persist test state.
    with launch("--session", "debugging", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b'<< "demo" 1 disp 7 stoA 3 >> demo sto 13\r\033pdemo\r\x14')
        t.expect(b"Step")
        files = [state / "sessions/debugging" / file for file in ("session", "history")]
        checkpoint = [file.read_bytes() for file in files]
        t.send(b"sss\t\t\t\t")
        t.expect(b"LCD")
        t.expect(b"demo")
        t.send(b"\tss\x0c")
        t.expect(b"Step")
        t.process.send_signal(signal.SIGHUP)
    assert [file.read_bytes() for file in files] == checkpoint
    # Phase 8B Matrix Writer
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"[[1/3 2][3 4]]\r\033[18~edit\r\x0c")
        t.expect(b"[1,1]")
        t.expect(b"1/3")
        t.send(b"\t\033[Z\x0c")
        t.expect(b"[1,1]")
        t.send(b"\t17\x0f\033[18~edit\r\t\x0c")
        t.expect(b"[1,2]")
        t.expect(b"17")
        t.send(b"\033")
        time.sleep(.08)
        t.send(b"undo\r\033[18~edit\r\t\x0c")
        t.expect(b"[1,2]")
        t.expect(b"2")
        t.send(b"\033\x04")
        t.expect(b"\033[?1049l")
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"polar [[1 2]]\r\033[18~edit\r(3,4)\x0f\033[18~edit\r\x0c")
        t.expect(b"(3,4)")
        t.send(b"\033\x04")
        t.expect(b"\033[?1049l")
    # Phase 8C resize and structural edits
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"\033[18~matrix\rz3x4\r\x0c")
        t.expect("3 × 4".encode())
        t.send(b"rc\x0c")
        t.expect(b"[2,2]")
        t.resize(40, 10)
        t.send(b"\x0c")
        t.expect(b"[2,2]")
        t.send(b"RC\x0c")
        t.expect("3 × 4".encode())
        t.send(b"\033\x04")
        t.expect(b"\033[?1049l")
    # Phase 8D bracketed paste
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"\033[18~matrix\r\033[200~1,2\n3,4\033[201~\x0c")
        t.expect("2 × 2".encode())
        t.send(b"\033[200~7\t8\n9\tbad\033[201~\x0c")
        t.expect(b"Invalid cell (2, 2)")
        t.send(b"\x0f\033[18~det\r\x0c")
        t.expect(b"X 1")
        t.expect(b"-2")
        t.send(b"\x04")
        t.expect(b"\033[?1049l")
    # Phase 8E statistical observations
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"77 [[1 3][2 5]] stosig 2 1 colsig expfit\r\033[19~edit\r\x0c")
        t.expect(b"Edit data")
        t.expect(b"[1,1]")
        t.send(b"\033[200~5\t6\n7\t8\033[201~\033")
        time.sleep(.08)
        t.send(b"\033[19~edit\r\x0c")
        t.expect(b"[1,1]")
        t.expect(b"1")
        t.send(b"\033[200~5\t6\n7\t8\033[201~\x0f\x0c")
        t.expect(b"X 1")
        t.expect(b"77")
        t.send(b"\033[19~\x0c")
        t.expect(b"X=2 Y=1  expfit")
        t.send(b"edit\r\x0c")
        t.expect(b"[1,1]")
        t.expect(b"5")
        t.send(b"\033")
        time.sleep(.08)
        t.send(b"undo\r\033[19~edit\r\x0c")
        t.expect(b"[1,1]")
        t.expect(b"1")
        t.send(b"\033\x04")
        t.expect(b"\033[?1049l")
    # Phase 8F: save a vector while preserving the pending command. An
    # interrupted edit must not change the saved value or its undo history.
    with launch("--session", "gridtest", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"42\r77777\033[18~vector\r\033[200~1/3,2,3\033[201~\x0f\x0c")
        t.expect(b"New vector")
        t.expect(b"77777")
        t.send(b"\x15\033[18~edit\r\x0c")
        t.expect(b"[1,1]")
        t.expect(b"1/3")
        t.send(b"1/0\x0f")
        t.expect(b"Invalid cell (1, 1)")
        t.process.send_signal(signal.SIGHUP)
    with launch("--session", "gridtest", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"\033[18~edit\r\x0c")
        t.expect(b"[1,1]")
        t.expect(b"1/3")
        t.send(b"\033")
        time.sleep(.08)
        t.send(b"undo\r\x0c")
        t.expect(b"X 1")
        t.expect(b"42")
        t.send(b"\x04")
        t.expect(b"\033[?1049l")
    with launch("--fresh", "--no-config", "--no-color") as t:
        t.expect(b"OmaRPN")
        t.send(b"\033[19~edit\r\033[200~1\t3\n2\t5\033[201~\x0f\033[19~lr\x0c")
        t.expect(b"Y  1   X  2")
        t.send(b"\033\x04")
        t.expect(b"\033[?1049l")
    # Phase 9A contextual hints
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.resize(130, 25)
        t.send(b"\x0c")
        t.expect(b"Ctrl+D")
        t.send(b"123\x0c")
        t.expect(b"Enter")
        t.expect(b"Run")
        t.expect(b"Ctrl+O")
        t.expect(b"Actions")
        assert b"Redraw" not in t.expect(b"Shift+Enter")
        t.expect(b"Insert newline")
        t.send(b"\x0fzzzzzz\x0c")
        t.expect(b"No matches")
        assert b"Select" not in t.expect(b"Back")
        t.send(b"\033")
        t.expect(b"Keyboard shortcuts")
        t.send(b"\033\x15\x04")
        t.expect(b"\033[?1049l")
    # Phase 9B navigation
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"\033m\033[Z\x0c")
        t.expect(b"PURG")
        t.send(b"\t\x0c")
        t.expect(b"RCL")
        t.send(b"\033")
        t.expect(b"Stack")
        t.send(b"\033OP\033OF\x0c")
        t.expect(b"Close")
        t.send(b"\033OH\x0c")
        t.expect(b"F1")
        t.send(b"\033[Z\x0c")
        t.expect(b"Actions")
        t.send(b"\033\x04")
        t.expect(b"\033[?1049l")
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        for menu in (b"\033OP", b"\x0f"):
            t.send(menu + b"mode\x0c")
            for name, example in (("alg", "sqrt(25)"), ("fun", "Sqrt[25]"), ("rpn", "25 sqrt")):
                t.expect(b"/mode " + name.encode())
                t.expect(example.encode())
        t.send(b"\033OB\r\x0c")
        t.expect(b"FUN RAD")
        t.send(b"Sqrt[49]\r\x0c")
        t.expect("Sqrt[49]  →  7".encode())
        t.send(b"\x0fpostfix\r\x0c")
        t.expect(b"RPN DEG")
        for draft in (b"3 4 +", b"\x12Sqrt[\r"):
            t.send(draft + b"\x0fmode\x0c")
            t.expect(b"No matches")
            t.send(b"\tmode\x0c")
            t.expect(b"/mode alg")
            t.send(b"\tmode\x0c")
            t.expect(b"No matches")
            t.send(b"\x07\x07\r\x0c")
            t.expect(("3 4 +  →  7" if draft == b"3 4 +" else "Sqrt[49]  →  7").encode())
        t.send(b"\x04")

    # Phase 9C compact monochrome navigation
    with launch("--fresh", "--no-config", "--no-color") as t:
        t.expect(b"OmaRPN")
        t.resize(40, 10)
        t.send(b"\033OPmatrix writer\x0c")
        t.expect(b"Next cell")
        t.expect(b"Matrix Writer")
        t.resize(90, 24)
        t.send(b"\x0c")
        t.expect(b"Next cell")
        t.send(b"\033")
        t.expect(b"Type to filter")
        t.send(b"\033")
        t.expect(b"Stack")
        t.resize(40, 10)
        t.send(b"\033[18~" + "界".encode() * 20 + b"lastpart\x0c")
        t.expect(b"lastpart")
        t.send(b"\033\x04")
        t.expect(b"\033[?1049l")
    # Phase 9D matrix menu parity
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        cli = str(Path(binary).with_name("omarpn-cli"))
        for expression, key in ((b"[3 4]", b"abs"), (b"[[1 2][3 4]] 1 2", b"cswp")):
            expected = subprocess.check_output([cli, "--no-config", expression, key]).strip()
            t.send(expression + b"\r\033[18~" + key + b"\r\x0c")
            t.expect(b"X 1")
            t.expect(expected)
        t.send(b"\x04")
        t.expect(b"\033[?1049l")
    # Phase 9E shortcut search
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"\033OPshift+tab\x0c")
        t.expect(b"Previous tab")
        t.expect(b"Previous view")
        t.expect(b"Previous cell")
        t.send(b"\033")
        t.expect(b"Type to filter")
        t.send(b"\033\x04")
        t.expect(b"\033[?1049l")
    for flow in (False, True):
        with launch("--fresh", flow=flow) as t:
            t.expect(b"OmaRPN")
            assert bool(termios.tcgetattr(t.master)[0] & termios.IXON) == flow
            if not flow:
                t.send(b"\x11\x0c")
                t.expect(b"OmaRPN")
            t.send(b"\x04")
            t.expect(b"\033[?1049l")

    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"quit\r42\x04\r\x0c")
        t.expect(b"Stack [1]")
        t.expect(b"42")
        t.send(b"/qu\t\x0c")
        t.expect(b"/quit")
        t.send(b"\r")
        t.expect(b"\033[?1049l")

    with launch("--fresh", "--no-config", "--no-color") as t:
        t.expect(b"OmaRPN")
        t.send(b"[3 4]\r/export vector ~/points.tsv\r")
        t.expect(b"Saved")
        t.send(b"[5 6]\r/export vector ~/points.tsv\r")
        t.expect(b"Replace")
        t.send(b"n\r\x0c")
        t.expect(b"OmaRPN")
        assert Path(root, "points.tsv").read_text() == "3\t4\n"
        # A pending affirmative answer must be discarded on interrupt, even
        # while the terminal is too small to display the confirmation.
        t.send(b"/export vector ~/points.tsv\r")
        t.expect(b"Replace")
        t.send(b"yes")
        t.expect(b"yes")
        t.resize(30, 8)
        t.expect(b"40 x 10")
        t.process.send_signal(signal.SIGINT)
        t.resize(90, 24)
        t.send(b"\x0c")
        t.expect(b"Stack")
        assert Path(root, "points.tsv").read_text() == "3\t4\n"
        t.send(b"/import vec\t")
        t.expect(b"vector")
        t.send(b"\r~/points.tsv\rabs\r\x0c")
        t.expect(b"OmaRPN")
        t.expect(b"5")
        t.send(b"/quit\r")

    # A quick division must never flash the palette. Idle slash starts with
    # Division, and choosing a command only edits the draft.
    with launch("--fresh", "--no-config", "--no-color") as t:
        t.expect(b"OmaRPN")
        t.send(b"48 2\r/\r\x0c")
        assert b"Commands" not in t.expect(b"/  ")
        t.expect(b"24")
        t.send(b"3\r\x0c")
        t.expect(b"Stack [2]")
        started = time.monotonic()
        t.send(b"/")
        t.expect(b"Commands")
        assert 0.48 <= time.monotonic() - started < 1.0
        t.expect(b"Division")
        t.expect(b"/ask")
        t.expect(b"/full")
        t.expect(b"/help")
        t.expect(b"/history")
        t.expect(b"/llm")
        t.expect(b"/quit")
        t.expect(b"/results")
        t.expect(b"/run")
        t.expect(b"/session")
        t.send(b"\r\x0c")
        t.expect(b"Stack [1]")
        t.expect(b"X 1")
        t.expect(b"8")
        t.send(b"/")
        time.sleep(0.25)
        started = time.monotonic()
        t.send(b"h")
        t.expect(b"Commands")
        assert 0.48 <= time.monotonic() - started < 1.0
        t.expect(b"/help")
        t.expect(b"/history")
        t.send(b"\033OB\r\x0c")
        t.expect(b"/history")
        t.send(b"\r\x0c")
        t.expect(b"History")
        t.send(b"\r/\t")
        t.expect(b"Division")
        t.send(b"q\r\x0c")
        t.expect(b"OmaRPN")
        t.expect(b"/quit")
        t.send(b"\r")
        t.expect(b"\033[?1049l")

    scripts = Path(root, "sample scripts")
    scripts.mkdir()
    (scripts / "add two.rpn").write_text("2 +\n")
    (scripts / "add three.rpn").write_text("3 +\n")
    with launch("--fresh", "--no-config", "--no-color") as t:
        t.expect(b"OmaRPN")
        t.send(b"40\r/run ~/MpLe")
        started = time.monotonic()
        t.expect(b"Files")
        assert time.monotonic() - started >= 0.48
        t.expect(b"sample scripts/")
        t.send(b"\r")
        t.expect(b"add three.rpn")
        t.expect(b"add two.rpn")
        t.send(b"TwO\r\x0c")
        t.expect(b"Stack [1]")
        t.expect(b"40")
        t.expect(b"/run ~/sample scripts/add two.rpn")
        t.send(b"\r\x0c")
        t.expect(b"X 1")
        t.expect(b"42")
        t.send(b"/run ~/sam\tadd t\t")
        t.expect(b"Files")
        t.send(b"\033\x0c")
        t.expect(b"/run ~/sample scripts/add t")
        t.send(b"\x15\x04")

    with launch("--fresh", "--no-config", "--no-color") as t:
        t.expect(b"OmaRPN")
        t.send(b"/sess\t")
        t.expect(b"Session commands")
        assert b"delete" not in t.expect(b"help")
        t.send(b"\r\x0c")
        t.expect(b"/session help")
        t.send(b"\x15\x04")

    with launch("--fresh", "--no-config", "--no-color") as t:
        t.expect(b"OmaRPN")
        t.send(b"1 3 /\r/full ")
        t.expect(b"Full precision")
        for target in (b"regs", b"results", b"stack", b"vars"):
            t.expect(target)
        t.send(b"AcK\r\x0c")
        t.expect(b"/full stack")
        t.send(b"\r\x0c")
        t.expect(b"0." + b"3" * 64)
        t.send(b"\r/full 1")
        time.sleep(0.65)
        t.send(b"\x0c")
        frame = t.expect(b"/full 1")
        assert b"Full precision" not in frame and b"No matches" not in frame
        t.send(b"\x15/help ")
        t.expect(b"Help topics")
        t.send(b"sq\x0c")
        t.expect(b"sqrt")
        t.expect(b"Take the principal square root.")
        t.send(b"rt\r\x0c")
        t.expect(b"49 sqrt")
        t.send(b"\r/help /q\t\x0c")
        t.expect(b"/quit")
        t.expect(b"Exit the interactive calculator.")
        t.expect(b"toq")
        t.send(b"\r\x0c")
        t.expect(b"/help /quit")
        t.send(b"\x15/help du")
        t.expect("x dup → x x".encode())
        t.send(b"\033\x15<< 3 ^ >> 'cubecheck' sto\r/help cubec")
        t.expect(b"cubecheck")
        t.expect(b"Saved program")
        t.send(b"\033\x15\x04")

    with launch("--fresh", "--no-config", "--no-color") as t:
        t.expect(b"OmaRPN")
        t.send(b"/eLp\tSiN")
        t.expect(b"Help topics")
        t.expect(b"sin")
        t.expect(b"sinh")
        t.expect(b"asin")
        t.send(b"\r\x0c")
        t.expect(b"/help sin")
        t.send(b"\x15/help sQuArE RoOt")
        t.expect(b"Help topics")
        t.expect(b"sqrt")
        t.send(b"\r\x0c")
        t.expect(b"/help sqrt")
        t.send(b"\r")
        t.expect(b"49 sqrt")
        t.send(b"\r\x04")

    with launch("--session", "palette", "--no-config", "--no-color") as t:
        t.expect(b"OmaRPN")
        t.send(b"/session copy demo1\r/session copy demo2\r/session ")
        started = time.monotonic()
        t.expect(b"Session commands")
        assert time.monotonic() - started >= 0.48
        for command in (b"list", b"new", b"use", b"-", b"copy", b"rename", b"delete", b"help"):
            t.expect(command)
        t.send(b"Se\r\x0c")
        t.expect(b"/session use")
        t.send(b"EmO")
        started = time.monotonic()
        t.expect(b"Sessions")
        assert time.monotonic() - started >= 0.48
        t.expect(b"demo1")
        t.expect(b"demo2")
        t.send(b"\033OB\r\x0c")
        t.expect(b"palette")
        t.expect(b"/session use demo2")
        t.send(b"\r")
        t.expect(b"Switched to session demo2")
        t.send(b"/session delete dem\t")
        t.expect(b"Sessions")
        t.send(b"\033\x0c")
        t.expect(b"/session delete dem")
        t.send(b"o1")
        t.expect(b"Sessions")
        t.send(b"\r")
        t.expect(b"Delete session 'demo1'")
        t.send(b"n\r\x04")
    assert (state / "sessions/demo1").is_dir()

    with launch("--session", "idle", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"\r1/3_m\r  \r<<\r/cancel\r\r\x0c")
        t.expect(b"Stack [2]")
        t.expect(b"Y 2")
        t.expect(b"1/3_m")
        t.expect(b"X 1")
        t.expect(b"1/3_m")
        t.expect(b"Duplicate X")
        t.send(b"test" + b"\x7f" * 12)
        for _ in range(4):
            time.sleep(0.22)
            t.send(b"\x08")
        t.send(b"\x0c")
        t.expect(b"Stack [2]")
        time.sleep(0.85)
        t.send(b"\x7f\x0c")
        t.expect(b"Stack [1]")
        t.send(b"undo\r\x0c")
        t.expect(b"Stack [2]")
        t.send(b"\x08\x0c")
        t.expect(b"Stack [1]")
        t.send(b"\x04")
    assert (state / "sessions/idle/history").read_bytes().splitlines() == [b"1/3_m", b"undo"]

    history = state / "sessions/work/history"
    with launch("--session", "work", "--no-color") as t:
        t.expect(b"OmaRPN")
        with launch("--session", "work", status=1) as locked:
            locked.expect(b"--fresh")
            locked.send(b"\033")
            locked.expect(b"\033[?1049l")
            locked.expect(b"Session already open")
        t.send(b"\033[200~1200\n34 +\n\033[201~")
        t.expect(b"34 +")
        t.resize(100, 24)
        t.expect(b"Memory")
        assert not history.exists()
        t.send(b"\r")
        t.expect(b"1234")
        t.process.send_signal(signal.SIGTERM)
        t.expect(b"\033[?1049l")
    assert history.read_bytes() == b"1200 34 +\n"
    with launch("--session", "work", "--no-color") as t:
        t.expect(b"1234")
        t.send(b"\x04")

    (state / "config").write_text("entry_mode = fun\n")
    (state / "startup.rpn").write_text("123 2 *\n")
    with launch("--fresh", "--mode", "alg") as t:
        t.expect(b"ALG DEG")
        t.expect(b"246")
        t.send(b"sqrt(81)\r\x0c")
        t.expect("sqrt(81)  →  9".encode())
        t.send(b"\x04")
    with launch("--fresh") as t:
        t.expect(b"FUN RAD")
        t.expect(b"246")
        t.send(b"Sqrt[625]\r\x0c")
        t.expect(b"25")
        t.send(b"\x04")
    with launch("--fresh", "--no-config") as t:
        t.expect(b"RPN")
        t.send(b"\x04")

    # Check startup and config precedence using only the test profile.
    (state / "config").write_text("default_session = chosen\nprecision = 4\ncolor = never\n")
    (state / "startup.rpn").write_text("1 3 /\n")
    with launch() as t:
        t.expect(b"+ Create")
        t.send(b"+\r")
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
    with launch("--no-config", "--fresh", "--no-color") as t:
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
        t.expect(b"Clear")
        t.process.send_signal(signal.SIGINT)
        t.expect(b"Quit")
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
        t.expect(b"Stack")
        t.expect(b"Results")
        t.expect("╰─".encode())
        t.expect("╭─".encode())
        t.expect("›".encode())
        t.expect("╰─".encode())
        t.resize(100, 24)
        t.expect(b"Memory")
        t.send(b"3 4 +\r\x10\x7f*\r\x0c")
        t.expect(b"Stack [2]")
        t.expect(b"DEG   DEC  64 bit")
        t.expect(b"Y 2")
        t.expect(b"X 1")
        t.expect("3 4 *  →  12".encode())
        t.send(b"undo\rredo\r7 0 /\r")
        t.expect(b"Completed: 7 0")
        t.send(b"clear\r[[1 2]\r")
        t.expect(b"Line 2")
        t.send(b"[3 4]] det\r\x0c")
        t.expect(b"OmaRPN")
        t.expect(b"-2")
        t.send(b"clear\r<< 2\r")
        t.expect(b"Line 2")
        t.send(b"/show\r")
        t.expect(b"Back")
        t.send(b"\r/back\r\x7f3 * >> triple sto\r17 triple\r\x0c")
        t.expect(b"OmaRPN")
        t.expect(b"51")
        t.send(b"clear\r\033[200~" + b"1 " * 100 + b"\033[201~\r")
        t.expect(b"more")
        t.resize(120, 40)
        t.expect(b"Stack [100]")
        t.expect(b"DEG   DEC  64 bit")
        t.expect(b"79 more")
        t.expect(b"Results")
        t.resize(40, 10)
        t.expect(b"98 more")
        t.expect(b"X 1")
        t.send(b"stack\r\x0c")
        t.expect(b"OmaRPN")
        t.expect(b"Stack")
        t.expect(b"100  1")
        t.expect("╰─".encode())
        t.send(b"\033[6~\r/quit\r")
    lines = (state / "sessions/workspace/history").read_bytes().splitlines()
    assert lines[:4] == [b"3 4 +", b"3 4 *", b"undo", b"redo"]
    assert lines[6:9] == [b"[[1 2] [3 4]] det", b"clear", b"<< 3 * >> triple sto"]
    assert len(lines) == 13

    with launch("--fresh", "--no-config", "--no-color") as t:
        t.expect(b"OmaRPN")
        t.send(b"/help /llm\r")
        t.expect(b"Local checks")
        t.expect(b"Public diagnostics")
        t.expect(b"/llm capabilities test")
        t.resize(40, 10)
        t.expect(b"Local checks")
        t.send(b"\033OB\x0c")
        t.expect(b"Show local readiness and settings")
        t.send(b"\033OF\x0c")
        t.expect(b"Remote HTTP sends text and any API")
        t.expect(b"key without encryption")
        t.expect(b"/help /ask")
        t.send(b"\033[5~\x0c")
        t.expect(b"Retrieval test sends TEXT")
        t.send(b"\r/help /ask\r\x0c")
        t.expect(b"/ask QUESTION")
        t.expect(b"/llm status.")
        t.send(b"\033OF\x0c")
        t.expect(b"Accept to put the result on the")
        t.expect(b"180 miles")
        t.send(b"\r\x04")

    # The frame counts rendered rows and leaves the full viewport available.
    with launch("--fresh", "--no-config", "--no-color") as t:
        t.expect(b"OmaRPN")
        t.send(b"1 " * 30 + b"\rstack\r\x0c")
        t.expect("1–19 of 30".encode())
        t.expect("↓ 11 more".encode())
        t.resize(40, 10)
        t.expect("1–6/30".encode())
        t.send(b"\033[6~\x0c")
        t.expect("↑ 6 more".encode())
        t.expect("7–12/30".encode())
        t.expect("↓ 18 more".encode())
        t.send(b"\033OF\x0c")
        t.expect("↑ 24 more".encode())
        t.expect("25–30/30".encode())
        t.send(b"\033OH\x0c")
        t.expect("1–6/30".encode())
        t.resize(80, 40)
        t.expect(b"Stack")
        screen = t.expect(b"X 1")
        assert b"more" not in screen and b"of 30" not in screen
        t.send(b"\r\x04")

    examples = Path(__file__).resolve().parents[1] / "docs/examples"
    with launch("--fresh", "--no-config", "--no-color") as t:
        t.expect(b"OmaRPN")
        t.send(b"/run " + os.fsencode(examples / "watch.rpn") + b"\r")
        t.expect(b"NINE FATHOM WATCH")
        t.send(b"1\x0c")
        t.expect(b"Bat 17 Lock 2/6")
        t.expect(b"Fix ")
        t.send(b"5")
        t.expect(b"Fire: col")
        t.send(b"5")
        t.expect(b"Col 5 Row")
        t.send(b"0")
        t.expect(b"Shot cancelled")
        t.send(b"q")
        t.expect(b"Patrol abandoned")
        t.send(b"5 6 *\r\x0c")
        t.expect(b"30")
        t.send(b"\x04")

    game = b"/run " + os.fsencode(examples / "echohunt.rpn")
    with launch("--session", "games", "--no-config", "--no-color") as t:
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
        t.send(b"/run " + os.fsencode(examples / "blackjack.rpn") + b"\r")
        t.expect(b"Bet + Enter")
        t.send(b"q")
        t.expect(b"Cashed out")
        t.send(b"\x04")
    lines = (state / "sessions/games/history").read_bytes().splitlines()
    assert len(lines) == 3 and lines[:2] == [game, b"21 2 *"]

    with launch("--session", "prompts", "--no-config", "--no-color") as t:
        t.expect(b"OmaRPN")
        t.send(b'"Move?" { "5" -1 v } input\r')
        t.expect(b"Prompt")
        t.expect(b"Move?")
        t.expect("╰─".encode())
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
        t.send(b'"Formula?" { v fun } input\r')
        t.expect(b"[FUN] Formula?")
        t.send(b"sqrt[9]\r")
        t.expect(b"Invalid syntax")
        t.send(b"\x15Sqrt[-1]\r")
        t.expect(b'"Sqrt[-1]"')
        t.send(b'"Typed?" { fun obj v } input\r')
        t.expect(b"[FUN] Typed?")
        t.send(b"Sqrt[25]\r")
        t.expect(b"fun'Sqrt[25]'")
        t.send(b"eval\r\x0c")
        t.expect(b"X 1")
        t.expect(b"5")
        t.send(b"fun'Sqrt[144]' eval\r\x0c")
        t.expect("fun'Sqrt[144]' eval  →  12".encode())
        t.send(b'"Evaluate?" { fun v obj } input eval\r')
        t.expect(b"[FUN] Evaluate?")
        t.send(b"Sqrt[25]\r\x0c")
        t.expect(b"X 1")
        t.expect(b"5")
        t.send(b'"Sum?" { alg v } input\r')
        t.expect(b"[ALG] Sum?")
        t.send(b"2+3\r")
        t.expect(b'"2+3"')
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

    with launch("--session", "help", "--no-config", "--no-color") as t:
        t.expect(b"OmaRPN")
        t.send(b"49 sqrt\033OP")
        t.expect(b"Help")
        t.expect(b"principal square root")
        t.expect("╰─".encode())
        t.send(b"\t\x0c")
        t.expect(b"Keyboard shortcuts")
        t.expect("╰─".encode())
        t.expect("╭─".encode())
        t.expect(b"Type to filter")
        t.send(b"^P\r\x0c")
        t.expect(b"Previous command")
        t.send(b"\033")
        t.expect(b"Type to filter")
        t.send(b"nonsense")
        t.expect(b"No matches")
        t.send(b"\033")
        t.expect(b"Type to filter")
        t.send(b"StAcK\x0c")
        t.expect(b"stack")
        t.expect(b"Stack Inspector")
        t.send(b"\033")
        t.expect(b"Type to filter")
        t.send(b"Enter\x0c")
        t.expect(b"Enter")
        t.expect(b"Run")
        t.expect(b"Enter")
        t.expect(b"Close")
        t.send(b"\033")
        t.expect(b"Type to filter")
        t.send(b"\t\x0c")
        t.expect(b"Actions")
        t.expect(b"Select")
        t.expect("•".encode())
        t.expect(b"Esc")
        t.send(b"\033")
        t.expect(b"49 sqrt")
        t.send(b"\033OQ\033[21~\r\x0c")
        t.expect("49 sqrt  →  7".encode())
        t.send(b"2 +\x0f")
        t.expect(b"Select")
        t.expect("•".encode())
        t.expect(b"Esc")
        t.send(b"shortcuts\r\x0c")
        t.expect(b"Keyboard shortcuts")
        t.send(b"\033")
        t.expect(b"2 +")
        t.send(b"\x0fquit\r")
        t.expect(b"Discard draft?")
        t.send(b"\r")
        t.expect(b"2 +")
        t.send(b"\r\x0fundo\r\x0c")
        t.expect(b"OmaRPN")
        t.expect(b"Y 2")
        t.expect(b"X 1")
        t.send(b"\x0fredo\r\x0c")
        t.expect(b"[1]")
        t.send(b"\x0fquit\r")
    assert (state / "sessions/help/history").read_bytes().splitlines() == [b"49 sqrt", b"2 +", b"undo", b"redo"]

    with launch("--session", "work", "--no-config") as t:
        t.expect(b"OmaRPN")
        with launch("--session", "work", "--no-config") as other:
            other.expect(b"--fresh")
            other.send(b"--fresh\r")
            other.expect(b"(fresh)")
            other.send(b"\x04")
        t.send(b"/session copy scratch\r/session delete scratch\r")
        t.expect(b"Delete session 'scratch'")
        t.send(b"\r")
        t.expect(b"Stack")
        assert (state / "sessions/scratch").is_dir()
        t.send(b"/session delete scratch\r")
        t.expect(b"Delete session 'scratch'")
        t.send(b"y\r")
        t.expect(b"Deleted session")
        assert not (state / "sessions/scratch").exists()
        t.send(b"\x04")

    with launch("--session", "work", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"\033sWoRk\x0c")
        t.expect(b"Sessions")
        t.expect(b"Active")
        t.expect(b"Variables")
        t.send(b"\033\x04")

    with launch("--session", "work", "--no-startup") as t:
        t.expect(b"OmaRPN")
        t.send(b"/session copy scratch\r\033sscratch\tdefault\r\x0c")
        t.expect(b"default_session = scratch")
        t.expect(b"Default")
        t.send(b"\033\x0c")
        t.expect(b"work")
        t.send(b"\033sscratch\r\x0c")
        t.expect(b"scratch")
        t.send(b"\x04")
    assert b"default_session = scratch" in (state / "config").read_bytes()
    def cli_default(data):
        return cli_input(data, "--no-startup")

    assert b"RPN[scratch]>" in cli_default(b"/config unset default_session\n")
    assert b"default_session" not in (state / "config").read_bytes()
    assert b"RPN>" in cli_default(b"")

    with launch("--session", "vanished", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"9876\r")
        t.expect(b"9876")
        t.send(b"\x0c")
        t.expect(b"OmaRPN")
        snapshot = state / "sessions/vanished/session"
        snapshot.unlink()
        t.send(b"\x04")
        t.expect(b"Save failed")
        t.send(b"\033")
        time.sleep(.12)
        assert t.process.poll() is None
        t.send(b"recovered\r")
    assert not snapshot.exists()
    with launch("--session", "recovered", "--no-config") as t:
        t.expect(b"9876")
        t.send(b"\x04")

    # Cross the actual CLI/TUI boundary in both directions. A hidden digit,
    # saved observations and undo state must survive process changes.
    def cli_session(data):
        return cli_input(data, "--session", "shared", "--no-config")

    precision = b"1." + b"0" * 62 + b"1"
    cli_session(b"+\n[[1 65][2 70][3 75][4 85][5 90]] stosig 1 2 colsig linfit\n" + precision + b"\n")
    shared = state / "sessions/shared/session"
    before = shared.read_bytes()
    with launch("--session", "shared", "--no-config") as t:
        t.expect(b"shared")
        t.send(b"\033[19~lr\x0c")
        t.expect(b"Y  57.5   X  6.5")
        t.send(b"\033")
        t.expect(b"Stack")
        t.send(b"\033[19~xcol\033OC\x0c")
        t.expect(b"X=2 Y=2")
        t.send(b"\033")
        t.expect(b"Stack")
        t.send(b"\033[19~expfit\x0c")
        t.expect(b"X=1 Y=2  expfit")
        t.send(b"\033")
        t.expect(b"Stack")
        t.send(b"\x04")
    assert shared.read_bytes() == before
    with launch("--session", "shared", "--no-config") as t:
        t.expect(b"shared")
        t.send(b"1 -\r")
        t.expect(b"1e-63")
        t.send(b"mean\r\033[19~lr\r6 predy\r\x0c")
        t.expect(b"OmaRPN")
        t.expect(b"[3 77]")
        t.expect(b"57.5")
        t.expect(b"6.5")
        t.expect(b"96.5")
        t.send(b"/quit\r")
    restored = cli_session(b"undo\nredo\n/full stack\n/history\n")
    assert b"X 1  96.5" in restored and b"1e-63" in restored and b"6 predy" in restored

    with launch("--session", "edits", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"2 3 +\r123\033[1;2D9\x1f\x0fredo edit\r\x0c")
        t.expect(b"129")
        t.send(b"\x17\x19 2 *\r\x0c")
        t.expect(b"258")
        t.send(b"undo\r/quit\r")
    assert (state / "sessions/edits/history").read_bytes().splitlines() == [b"2 3 +", b"129 2 *", b"undo"]

    with launch("--fresh", "--no-config", "--no-color") as t:
        t.expect(b"OmaRPN")
        t.send(b"/mode\r")
        t.expect(b"Current mode: RPN")
        t.expect(b"Available modes: RPN, ALG, FUN")
        t.send(b"\r/mode \t\x0c")
        for label in ("Algebraic · sqrt(25)", "Functional · Sqrt[25]", "Postfix · 25 sqrt"):
            t.expect(label.encode())
        t.send(b"\033\x15/mode al\t\rsqrt(81)\r\x0c")
        t.expect(b"ALG")
        t.expect(b"9")
        t.send(b"/mode fun\rSq\t144]\r\x0c")
        t.expect(b"FUN RAD")
        t.expect(b"12")
        t.send(b"/mode rpn\rclear\r7\r'2+3\r+\r\x0c")
        t.expect(b"12")
        t.send(b"drop\r7\r'2+\r")
        t.expect(b"Invalid expression")
        t.send(b"\x15'2+3' eval +\r\x0c")
        t.expect(b"12")
        t.send(b"/quit\r")

    with launch("--session", "multiline", "--no-config", "--no-color") as t:
        t.expect(b"OmaRPN")
        t.send(b"42\r7\033[200~8\n99\n\033[201~\x0c")
        t.expect(b"Line 3")
        assert (state / "sessions/multiline/history").read_bytes() == b"42\n"
        # Undo one paste, then edit a prior logical row and browse history.
        t.send(b"\x1f\033[13;2u2 +\033OA\x10\x0e3\r\x0c")
        t.expect(b"75")
        t.send(b"4\x0finsert newline\r5 *\x0c")
        t.expect(b"Line 2")
        t.resize(40, 10)
        t.expect(b"5 *")
        t.send(b"\r\x0c")
        t.expect(b"20")
        t.send(b"1 " * 19 + b"\033OA9\r/quit\r")
    lines = (state / "sessions/multiline/history").read_bytes().splitlines()
    assert lines == [b"42", b"73 2 +", b"4 5 *", b"1 91 " + b"1 " * 16 + b"1"], lines

    sample = '"😀" drop 3_m 4_badunit'.encode()
    for name, config, args in [("color", "highlight = on", []),
                               ("plain", "highlight = off", []),
                               ("mono", "highlight = on", ["--no-color"])]:
        (state / "config").write_text(config + "\n")
        with launch("--session", name, "--no-startup", *args) as t:
            t.expect(b"OmaRPN")
            t.send(b"\033[200~" + sample + b"\033[201~\x0c")
            t.expect(b"OmaRPN")
            frame = t.expect(b"_badunit")
            if name == "color":
                for role in (33, 36, 32, 35, 31):
                    assert f"\033[{role}m".encode() in frame, frame
            else:
                assert b"\033[35m" not in frame and b"\033[31m" not in frame
            t.send(b"\r\x0c")
            t.expect(b"Completed:")
            t.send(b"/quit\r")
        assert (state / f"sessions/{name}/history").read_bytes() == sample + b"\n"

    with launch("--session", "completion", "--no-config", "--no-color") as t:
        t.expect(b"OmaRPN")
        t.send(b"49 sq\t")
        t.expect(b"Complete word")
        t.expect(b"Select")
        t.send(b"\033")
        t.expect(b"Clear")
        t.send(b"r\t\r2 radi_us sto\r'radi_\trcl\r60_mp\t1_m/s conv\t\r")
        t.send(b"<< 3 * >> tripler sto\r2 tripl\t\r49 sq\t\033OB\r\x0c")
        t.expect(b"49 sqrt")
        assert b"49 sq\n" not in (state / "sessions/completion/history").read_bytes()
        t.send(b"\r/quit\r")
    assert (state / "sessions/completion/history").read_bytes().splitlines() == [
        b"49 sqrt", b"2 radi_us sto", b"'radi_us' rcl", b"60_mph 1_m/s convert",
        b"<< 3 * >> tripler sto", b"2 tripler", b"49 sqrt"]

    with launch("--session", "cancel", "--no-config", "--no-color") as t:
        t.expect(b"OmaRPN")
        t.send(b"99\03349 sqrt\r\x0c")
        t.expect("49 sqrt  →  7".encode())
        t.send(b"88\x0781 sqrt\r\x0c")
        t.expect("81 sqrt  →  9".encode())
        t.send(b"1\033[13;2u2 +\x07")
        t.expect(b"Discard draft?")
        t.send(b"\x07\x0c")
        t.expect(b"2 +")
        t.send(b"\033")
        t.expect(b"Discard draft?")
        t.send(b"y\r\x0f")
        t.expect(b"Actions")
        t.send(b"\x07\x0c")
        t.expect(b"X 1")
        t.send(b"\x04")
    assert (state / "sessions/cancel/history").read_bytes().splitlines() == [b"49 sqrt", b"81 sqrt"]

    with launch("--session", "search", "--no-config", "--no-color") as t:
        t.expect(b"OmaRPN")
        t.send(b"49 sqrt\r81 sqrt\r1\033[13;2u2 +\x01\x12nothing")
        t.expect(b"No matches")
        t.send(b"\x07")
        t.expect(b"Line 2")
        t.send(b"3\r\x0c")
        t.expect(b"33")
        t.send(b"\x12SQR\x0c")
        t.expect(b"History")
        t.expect(b"81 sqrt")
        t.expect(b"Review")
        t.send(b"\x12\x0c")
        t.expect(b"49 sqrt")
        t.resize(60, 16)
        t.expect(b"49 sqrt")
        t.send(b"\r\x0c")
        t.expect(b"Submit")
        assert (state / "sessions/search/history").read_bytes().splitlines() == [
            b"49 sqrt", b"81 sqrt", b"1 32 +"]
        t.send(b" 2 *\r\x0c")
        t.expect(b"14")
        t.send(b"/quit\r")
    assert (state / "sessions/search/history").read_bytes().endswith(b"49 sqrt 2 *\n")

    editor = Path(root, "test editor.py")
    editor.write_text(r"""
import os, pathlib, stat, sys, termios
mode, filename = sys.argv[1:]
path = pathlib.Path(filename)
assert termios.tcgetattr(0)[3] & termios.ICANON
assert termios.tcgetattr(0)[3] & termios.ECHO
assert stat.S_IMODE(path.stat().st_mode) == 0o600
assert stat.S_IMODE(path.parent.stat().st_mode) == 0o700
pathlib.Path(os.environ['HOME'], 'path').write_text(filename)
if mode == 'program':
    assert path.read_bytes() == b'<<\n2 *\n>> twice sto'
    termios.tcsetwinsize(0, (16, 60))
    path.write_bytes(b'<<\n3 *\n>> triple sto\n')
elif mode == 'missing':
    path.unlink()
elif mode == 'link':
    path.unlink()
    path.symlink_to(pathlib.Path(os.environ['HOME'], 'path'))
elif mode == 'fifo':
    path.unlink()
    os.mkfifo(path)
elif mode == 'invalid':
    path.write_bytes(b'\xff')
else:
    path.write_text('1234')
    if mode == 'fail':
        sys.exit(7)
""")
    tool = f'python3 "{editor}"'
    os.environ.update(VISUAL=tool + " program", EDITOR=tool + " fail")
    with launch("--session", "external", "--no-config", "--no-color") as t:
        t.expect(b"OmaRPN")
        t.send(b"<<\r2 *\r>> twice sto\033e")
        t.expect(b"\033[?2004l")
        t.expect(b"\033[?1049l")
        t.expect(b"\033[?1049h")
        t.expect(b"Stack")
        t.expect(b"triple sto")
        t.expect(b"Submit")
        assert not Path(Path(root, "path").read_text()).parent.exists()
        assert not (state / "sessions/external/history").exists()
        t.send(b"\x1f\x0c")
        t.expect(b"twice sto")
        t.send(b"\x0fredo edit\r\r17 triple\r\x0c")
        t.expect(b"51")
        t.send(b"\x12triple sto\r\x0c")
        t.expect(b"<< 3 * >> triple sto")
        t.send(b"\x7f\x0c")
        t.expect(b"triple st")
        t.send(b"\x15/quit\r")
    assert (state / "sessions/external/history").read_bytes().splitlines() == [
        b"<< 3 * >> triple sto", b"17 triple"]

    del os.environ["VISUAL"]
    for mode in ("ok", "fail", "missing", "invalid", "link", "fifo", "absent", "unset"):
        os.environ["EDITOR"] = tool + " " + mode
        if mode == "absent":
            os.environ["EDITOR"] = str(Path(root, "no-such-editor"))
        if mode == "unset":
            del os.environ["EDITOR"]
        with launch("--fresh", "--no-config", "--no-color") as t:
            t.expect(b"OmaRPN")
            t.send(b"13\033OD\033e")
            if mode == "ok":
                t.expect(b"1234")
                t.send(b"\x1f")
            elif mode == "unset":
                t.expect(b"Set VISUAL")
            elif mode in ("missing", "invalid", "link", "fifo"):
                t.expect(b"Cannot read edited draft")
            else:
                t.expect(b"Editor failed")
            t.send(b"2\r\x0c")
            t.expect("123  →  123".encode())
            t.send(b"/quit\r")
        assert not Path(Path(root, "path").read_text()).parent.exists()

    with launch("--fresh", "--no-config", "--no-color") as t:
        t.expect(b"OmaRPN")
        t.send(b"/help /mode\r")
        for example in ("RPN 25 sqrt → 5", "ALG sqrt(25) → 5", "FUN Sqrt[25] → 5"):
            t.expect(example.encode())
        t.send(b"\r\x04")

    # Results retain their own notation even when command history is unavailable.
    with launch("--session", "resultmodes", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"9 sqrt\r25 side sto\r/mode alg\rsqrt(side)\r/mode fun\rSqrt[49]\r")
        t.send(b"/mode rpn\r81 side sto\rclear\r\x04")
    (state / "sessions/resultmodes/history.modes").unlink()
    with launch("--session", "resultmodes", "--no-config") as t:
        t.expect(b"OmaRPN")
        # Enter recalls 5, even though the variable now contains 81.
        t.send(b"\033rsqrt(side)\r\x0c")
        t.expect(b"X 1")
        t.expect(b"5")
        t.send(b"\033rsqrt(side)\033OC\x0c")
        t.expect(b"ALG DEG")
        t.expect(b"sqrt(side)")
        t.send(b"\r\x0c")
        t.expect("sqrt(side)  →  9".encode())
        t.send(b"\033rSqrt[49]\033OC\x0c")
        t.expect(b"FUN RAD")
        t.send(b"\r\x0c")
        t.expect("Sqrt[49]  →  7".encode())
        t.send(b"2 *\r\x0c")
        t.expect("2 *  →  14".encode())
        t.send(b"/mode fun\r\033r1\033OC\x0c")
        t.expect(b"RPN DEG")
        t.send(b"\x07\x0c")
        t.expect(b"FUN RAD")
        t.send(b"\x04")

    with launch("--session", "modehistory", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"/mode alg\rsqrt(81)\r/mode fun\rSqrt[25]\r/mode rpn\r\x04")
    saved = state / "sessions/modehistory"
    assert (saved / "history").read_bytes() == b"sqrt(81)\nSqrt[25]\n"
    assert (saved / "history.modes").stat().st_mode & 0o077 == 0
    with launch("--session", "modehistory", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"\x12Sqrt[\x0c")
        t.expect(b"[FUN] Sqrt[25]")
        t.send(b"\x07\x0c")
        t.expect(b"RPN DEG")
        t.send(b"\x12Sqrt[\r\x0c")
        t.expect(b"FUN RAD")
        t.send(b"\r\x0c")
        t.expect("Sqrt[25]  →  5".encode())
        t.send(b"2 *\r\x0c")
        t.expect("2 *  →  10".encode())
        t.send(b"\033hSqrt[\033OC\x0c")
        t.expect(b"FUN RAD")
        t.send(b"\x07\x0c")
        t.expect(b"RPN DEG")
        t.send(b"\033hsqrt(\x0c")
        t.expect(b"[ALG] sqrt(81)")
        t.send(b"\r\x0c")
        t.expect(b"ALG DEG")
        t.send(b"\r\x0c")
        t.expect("sqrt(81)  →  9".encode())
        t.send(b"\x0c")
        t.expect(b"RPN DEG")
        t.send(b"\x10\x0c")
        t.expect(b"ALG DEG")
        t.send(b"\x0e\x0c")
        t.expect(b"RPN DEG")
        t.send(b"\x04")
    # External edits invalidate the metadata. Never infer notation from text.
    (saved / "history").write_bytes(b"3 4 +\n")
    with launch("--session", "modehistory", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"\x10\r\x0c")
        t.expect("3 4 +  →  7".encode())
        t.send(b"\x04")

    with launch("--session", "notations", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"deg 'sin(30)' algangle sto fun'Sin[Pi/2]' funangle sto\r")
        t.send(b"/mode alg\rsqrt(25)\r/mode fun\rSqrt[49]\r\x0c")
        t.expect("Sqrt[49]  →  7".encode())
        t.send(b"\x04")
    with launch("--session", "notations", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"/mode fun\r/mode alg\r/mode rpn\rclear\rfunangle rcl\r\x0c")
        t.expect(b"fun'Sin[Pi/2]'")
        t.send(b"eval\r\x0c")
        t.expect("eval  →  1".encode())
        t.send(b"algangle rcl\r\x0c")
        t.expect(b"'sin(30)'")
        t.send(b"eval\r\x0c")
        t.expect("eval  →  0.5".encode())
        t.send(b"\x04")

    f11 = b"\033[23~"
    for literal, label in [(b"fun'Sin[1]'", "FUN expression · eval in radians"),
                           (b"'sin(1)'", "ALG expression · eval in session angle mode")]:
        with launch("--fresh", "--no-config") as t:
            t.expect(b"OmaRPN")
            t.send(literal + b"\r" + f11 + b" \x0c")
            t.expect(label.encode())
            t.expect(b"Stored")
            t.expect(literal)
            t.send(b"\033\033\x04")

    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"32 idn\r" + f11 + b" \x0c")
        t.expect(b"Cell [1,1]")
        t.resize(40, 10)
        t.send(b"\033OB" * 32 + b"\033OC" * 32 + b"\x0c")
        t.expect(b"Cell [32,32]")
        t.resize(100, 30)
        t.send(b"\x0c")
        t.expect(b"Cell [32,32]")
        t.send(b"\033\033[1/3 2 3]\r" + f11 + b" \033OC\x0c")
        t.expect(b"Cell [2]")
        t.send(b"\033\033undo\r\x0c")
        t.expect(b"Stack [1]")
        t.expect("32 × 32".encode())
        t.send(b"\x04")

    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"[[1 2][3 1/3]]\r42" + f11 + b"\x0c")
        t.expect(b"Matrix (2")
        t.send(b" \033OB\033OCrd\r\x0c")
        t.expect(b"Cell [2,2]")
        t.expect(b"Fraction")
        t.expect(b"0.333333333333")
        t.resize(40, 10)
        t.send(b"\x0c")
        t.expect(b"Cell [2,2]")
        t.send(b"\033[6~\x0c")
        t.expect(b"Cell [2,2]")
        t.expect(b"0." + b"3" * 34)
        t.expect(b"3" * 30)
        t.send(b"\033[5~\x0c")
        t.expect(b"Fraction")
        t.send(b"\033\x0c")
        t.expect(b"Stack Inspector")
        t.send(b"\033\r\x0c")
        t.expect(b"Stack [2]")
        t.expect(b"42")
        t.send(b"\x04")

    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.expect(b"Ctrl+D")
        t.send(b"\033[20~\x0c")  # F9 is reserved.
        t.expect(b"Ctrl+D")
        t.send(f11 + b"\x0c")
        t.expect(b"Stack Inspector")
        t.expect(b"Empty stack")
        t.send(b"\033" + b"1 " * 29 + b"30\r42\033OD" + f11 + b"\x0c")
        t.expect(b"1/30")
        t.send(b"\033OA\x0c")
        t.expect(b"2/30")
        t.resize(40, 10)
        t.expect(b"2/30")
        for key, level in [(b"\033[5~", 8), (b"\033OH", 30), (b"\033[6~", 24), (b"\033OF", 1)]:
            t.send(key + b"\x0c")
            t.expect(f" {level}/30".encode())
        t.send(b"\0339\x0c")
        t.expect(b"492")
        t.send(b"\x0finspector\r\x0c")
        t.expect(b"Stack Inspector")
        t.send(b"\033\x05\x15\x04")

    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"1/3_m 1 3 /\r" + f11 + b"\x0c")
        t.expect(b"Stack Inspector")
        t.expect(b"0.3333333333")
        t.expect(b"Stored")
        t.expect(b"0." + b"3" * 64)
        t.send(b" \x0c")
        t.expect(b"Level 1")
        t.expect(b"Displayed")
        t.expect(b"0.3333333333")
        t.expect(b"Stored")
        t.expect(b"0." + b"3" * 64)
        t.send(b" \033OA \x0c")
        t.expect(b"Level 2")
        t.expect(b"Fraction")
        t.expect(b"Unit  m")
        t.expect(b"1/3_m")
        t.send(b"\033\x0c")
        t.expect(b"Stack")
        t.send(b"hex #FFh 4 stws\r" + f11 + b" \x0c")
        t.expect(b"Word  HEX  4 bit")
        t.expect(b"Stored")
        t.expect(b"#FF")
        t.send(b"\033\x04")

    with launch("--session", "indexed", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"1/3_m 9\r" + f11 + b"\033OA\r\x0c")
        t.expect(b"Stack [3]")
        t.expect(b"X 1")
        t.expect(b"1/3_m")
        t.send(b"undo\r" + f11 + b"\033OAr\x0c")
        t.expect(b"Stack [2]")
        t.expect(b"X 1")
        t.expect(b"1/3_m")
        t.send(f11 + b"d")
        t.expect(b"Delete level 1?")
        marker = re.sub(rb"\x1b(?:\(B|\[[0-9;]*m)", b"", t.expect(b"?"))
        assert marker.endswith(b"[y/N]"), marker
        t.send(b"n\r\x0c")
        t.expect(b"Stack Inspector")
        t.send(b"dy\r\x0c")
        t.expect(b"Stack [1]")
        t.send(b"undo\r\x0c")
        t.expect(b"Stack [2]")
        t.send(b"clear\r" + b"1 " * 100 + b"\r" + f11 + b"\r")
        t.expect(b"Stack full")
        t.send(b"\033\x04")
    assert (state / "sessions/indexed/history").read_bytes().splitlines()[:3] == [b"1/3_m 9", b"undo", b"clear"]

    # Always isolate the user's clipboard, including on a live Wayland desktop.
    clipboard = Path(root, "copied")
    writer = Path(root, "pbcopy" if sys.platform == "darwin" else "wl-copy")
    writer.write_text('#!/bin/sh\ncat > "$HOME/copied"\n')
    writer.chmod(0o700)
    for name in ("SSH_CONNECTION", "SSH_CLIENT", "SSH_TTY"):
        os.environ.pop(name, None)
    os.environ.update(WAYLAND_DISPLAY=str(writer), PATH=root + os.pathsep + os.environ["PATH"])
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"1 3 / 2\r" + f11 + b"\033OAy")
        t.expect(b"Copied")
        assert clipboard.read_bytes() == b"0." + b"3" * 64
        t.send(b"\033\x04")

    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"/mode fun\rSqrt[ 25 ]\r/mode rpn\rdraft\033hSqrt[ 25\x0c")
        t.expect(b"[FUN] Sqrt[ 25 ]")
        t.send(b"\x19")
        t.expect(b"Copied")
        assert clipboard.read_bytes() == b"Sqrt[ 25 ]"
        clipboard.write_bytes(b"reset")
        t.send(b"\033y\x0c")
        t.expect(b"History [1]")
        assert clipboard.read_bytes() == b"Sqrt[ 25 ]"
        t.send(b"\x07\x0c")
        t.expect(b"draft")
        t.send(b"\x15\x04")

    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"49 sqrt\r\033r\x0c")
        t.expect(b"Results [1]")
        t.expect(b"Type to filter")
        footer = t.expect(b"Expression")
        plain = re.sub(rb"\x1b(?:\(B|\[[0-9;]*m)", b"", footer)
        assert "Enter Recall • → Edit • Space Inspect • Tab History • Esc Back".encode() in plain, footer
        assert "Ctrl+Y Copy • Alt+Y".encode() in plain, footer
        t.send(b"\x19")
        t.expect(b"Copied")
        assert clipboard.read_bytes() == b"7"
        t.send(b"\033y\x0c")
        t.expect(b"Results [1]")
        assert clipboard.read_bytes() == b"49 sqrt"
        t.send(b"\x07\x0c")
        t.expect(b"X 1")
        t.send(b"\x04")

    def mouse(x, y=22, button=0, release=False):
        t.send(f"\033[<{button};{x};{y}".encode() + (b"m" if release else b"M"))
        # Separate terminal reports so ncurses does not coalesce a burst.
        time.sleep(0.035)

    def click(x, y=22):
        mouse(x, y)
        mouse(x, y, release=True)

    def copied(value):
        deadline = time.monotonic() + 2
        # Keep reading redraws while the child handles the copy. A full PTY
        # output queue can block ncurses before it reaches the clipboard key.
        while clipboard.read_bytes() != value and time.monotonic() < deadline:
            if select.select([t.master], [], [], .01)[0]:
                t.buffer += os.read(t.master, 65536)
        assert clipboard.read_bytes() == value, (value, clipboard.read_bytes(), t.buffer[-500:])

    with launch("--fresh", "--no-config") as t:
        t.expect(b"\033[?1002h")
        t.send(b"1 " * 30 + b"\rstack\r")
        t.expect("↓ 11 more".encode())
        mouse(5, 5, button=65)
        t.send(b"\x0c")
        t.expect("2–20 of 30".encode())
        mouse(5, 5, button=64)
        t.send(b"\x0c")
        t.expect("1–19 of 30".encode())
        t.send(b"\rclear\r")
        matrix = b"[[1.234567890123456789 1/3][4 5]]"
        t.send(matrix + b"\r" + f11 + b" \033OCy")
        copied(b"1/3")
        t.send(b"a")
        copied(matrix)
        t.send(b"t")
        copied(b"1.234567890123456789\t1/3\n4\t5")
        t.send(b"\033\x0c")
        t.expect(b"Stack Inspector")
        t.send(b"y")
        copied(matrix)
        t.send(b"\033\x04")

    with launch("--fresh", "--no-config") as t:
        t.expect(b"\033[?1002h")
        t.send(b"1 3 /\r-2.5e-12 42\x0c")
        t.expect(b"42")
        click(72, 12)
        click(72, 12)
        t.expect(b"Copied")
        copied(b"0.3333333333")
        click(6)
        click(6)
        copied(b"-2.5e-12")
        click(6)
        copied(b"-2.5e-12 42")
        mouse(13)
        mouse(14, button=32)
        mouse(14, release=True)
        copied(b"42")
        mouse(24)
        mouse(25, release=True)
        assert clipboard.read_bytes() == b"42"
        click(7)
        mouse(8)
        mouse(4, button=32)
        t.send(b"\033")
        time.sleep(0.08)
        mouse(4, release=True)
        t.send(b"\x15" + "界x".encode() + b"\x0c")
        t.expect("界x".encode())
        assert clipboard.read_bytes() == b"42"
        mouse(6)
        mouse(5, button=32)
        mouse(5, release=True)
        copied("界x".encode())
        t.send(b"\x0fnative selection\r")
        t.expect(b"\033[?1002l")
        t.send(b"\x15\x04")

    os.environ["SSH_CONNECTION"] = "remote"
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"49 sqrt\rclear\r\033hsqrt\x19\x0c")
        t.expect(b"49 sqrt")
        t.expect(b"Clipboard unavailable")
        t.send(b"\033\x0c")
        t.expect(b"History [2]")
        t.send(b"\033\x04")
    with launch("--fresh", "--no-config") as t:
        assert b"\033[?1002h" not in t.expect(b"OmaRPN")
        t.send(b"[[1 2][3 4]]\r" + f11 + b" t\x0c")
        t.expect(b"1 2")
        t.expect(b"3 4")
        t.expect(b"Clipboard unavailable")
        t.send(b"\033\x0c")
        t.expect(b"Cell [1,1]")
        t.send(b"\033\03342\r" + f11 + b"y")
        t.expect(b"Clipboard unavailable")
        assert clipboard.read_bytes() == "界x".encode()
        t.send(b"\033\033\x04")
    del os.environ["SSH_CONNECTION"]
    writer.write_text("#!/bin/sh\nexit 1\n")
    with launch("--fresh", "--no-config") as t:
        t.expect(b"OmaRPN")
        t.send(b"1/3_m\r" + f11 + b"y\x0c")
        t.expect(b"OmaRPN")
        t.expect(b"1/3_m")
        assert b"Copied" not in t.expect(b"Clipboard unavailable")
        t.send(b"\033\033\x04")
    with launch("--fresh", "--no-config") as t:
        t.expect(b"\033[?1002h")
        t.send(b"123\x0c")
        t.expect(b"123")
        mouse(4)
        mouse(6, release=True)
        t.expect(b"\033[?1002l")
        assert b"Copied" not in t.expect(b"Clipboard unavailable")
        t.send(b"\x15\x04")
    os.environ.pop("WAYLAND_DISPLAY")
    os.environ["SSH_CONNECTION"] = "isolated"

    language = Path(root, ".config/omarchy/language")
    language.parent.mkdir(parents=True)
    language.write_text("en\n")
    with launch("--fresh", "--no-config", "--no-color") as t:
        t.expect(b"Quit")
        t.send(b"123")
        t.expect(b"Clear")
        language.write_text("de\n")
        t.expect(b"Stapel")
        t.expect("Löschen".encode())
        t.send(b"\x15\x0c")
        t.expect(b"Beenden")
        t.send(b"\x04")
        t.expect(b"\033[?1049l")
    with launch("--fresh", "--no-config", "--no-color") as t:
        t.expect(b"Stapel")
        t.resize(40, 10)
        t.expect(b"Stapel")
        t.send(b"grad hex 8 stws\r\x0c")
        t.expect(b"OmaRPN")
        t.expect(b"Stapel [0]")
        t.expect(b"GRAD  HEX   8 bit")
        t.send(b"\033[200~" + b"1 " * 100 + b"\033[201~\r\x0c")
        t.expect(b"OmaRPN")
        t.expect(b"Stapel [100]")
        t.expect(b"GRAD  HEX   8 bit")
        t.send(b"\033OP")
        t.expect("Tastenkürzel".encode())
        t.send(b"shift+tab\x0c")
        t.expect(b"Vorherige Zelle")
        t.send(b"\033")
        t.expect(b"F1")
        t.send(b"\033")
        t.expect(b"Stapel")
        t.send(b"\x04")
