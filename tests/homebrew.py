"""Run from outside the checkout with an isolated profile across a brew upgrade."""
import os
from pathlib import Path
import pty
import select
import subprocess
import sys
import termios
import time
from pty_helpers import finish

phase, prefix, profile = sys.argv[1:]
home = Path(profile).resolve()
env = dict(os.environ, HOME=str(home), XDG_CONFIG_HOME=str(home), XDG_STATE_HOME=str(home),
           XDG_CACHE_HOME=str(home), TERM="xterm-256color", SSH_CONNECTION="isolated",
           LC_ALL="en_US.UTF-8" if sys.platform == "darwin" else "C.UTF-8")
assert phase in ("save", "resume")
save = phase == "save"
binary = Path(prefix).resolve() / "bin" / ("omarpn-cli" if save else "omarpn-tui")
master, slave = pty.openpty()
termios.tcsetwinsize(slave, (30, 120))
with subprocess.Popen([binary, "--no-color", "--no-config"], cwd=home, env=env,
                      stdin=slave, stdout=slave, stderr=slave) as proc:
    try:
        pending = bytearray()

        def expect(token):
            deadline = time.monotonic() + 8
            while token not in pending:
                if not select.select([master], [], [], max(0, deadline - time.monotonic()))[0]:
                    raise AssertionError((token, pending[-500:]))
                pending.extend(os.read(master, 65536))
            del pending[:pending.index(token) + len(token)]

        if save:
            expect(b"omarpn>")
            os.write(master, b"1/3\r")
            expect(b"X 1  1/3")
            expect(b"omarpn>")
            os.write(master, b"/llm retrieval status\r")
            expect(b"backend = sqlite-vec\r\n")
            expect(b"omarpn>")
            os.write(master, b"/quit\r")
        else:
            expect(b"1/3")
            os.write(master, b"3 *\r\x0c")
            expect(b"Stack [1]")
            os.write(master, b"\x04")
        assert finish(proc, master, 6) == 0
    finally:
        if proc.poll() is None:
            proc.kill()
        os.close(master)
        os.close(slave)
