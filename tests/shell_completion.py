"""Drive a clean interactive shell, using stub functions to check the argv after Tab."""
import fcntl
import os
from pathlib import Path
import pty
import select
import shutil
import struct
import subprocess
import sys
import tempfile
import termios
import time

shell, share, *clients = sys.argv[1:]
if not shutil.which(shell):
    print("Missing", shell)
    sys.exit(77)
adapter = {"bash": "bash-completion/completions/{}", "zsh": "zsh/site-functions/_{}",
           "fish": "fish/vendor_completions.d/{}.fish"}[shell]
tmp = tempfile.TemporaryDirectory(dir=Path.cwd())
home = Path(tmp.name)
for binary in clients:
    client = Path(binary).name
    (home / client).symlink_to(Path(binary).resolve())
    source = Path(share).resolve() / adapter.format(client)
    assert source.is_file(), source
    name = "_" + client if shell == "zsh" else client + ".completion"
    (home / name).symlink_to(source)

(home / "two words.rpn").touch()
(home / "two-other.txt").touch()
(home / "δοκιμή.rpn").touch()
(home / "wild*card.rpn").touch()
(home / "quote's.rpn").touch()
(home / ".hidden.rpn").touch()
(home / "subdir").mkdir()
(home / "subdir/test.rpn").touch()
(home / "x$(touch BAD).rpn").touch()
(home / "state/omarpn-cli/sessions/engineering").mkdir(parents=True)
env = dict(os.environ, HOME=str(home), PATH=str(home) + ":" + os.environ["PATH"],
           XDG_CONFIG_HOME=str(home / "config"), XDG_STATE_HOME=str(home / "state"),
           XDG_CACHE_HOME=str(home / "cache"), LC_ALL="en_US.UTF-8" if sys.platform == "darwin" else "C.UTF-8",
           TERM="xterm", PS1="READY> ", INPUTRC="/dev/null", HISTFILE="/dev/null")
setup = ""
args = [shell, "--noprofile", "--norc", "-i"]
if shell == "fish":
    result = subprocess.run([shell, "-N", "-c",
        'source ./omarpn-cli.completion; complete -C "omarpn-cli 49 sq"'],
        cwd=home, env=env, check=True, capture_output=True, text=True)
    assert "sqrt\t" in result.stdout and "square\t" in result.stdout, result
    args = [shell, "-N", "-i", "-C", "function fish_prompt; printf 'READY> '; end; set -g fish_greeting ''"]
if shell == "zsh":
    args = [shell, "-f", "-i"]
    setup = "fpath=(\"$PWD\" $fpath); autoload -Uz compinit; compinit -D -u; setopt completeinword; bindkey -e\n"
for binary in clients:
    client = Path(binary).name
    if shell in ("bash", "fish"):
        setup += f"source ./{client}.completion\n"
    if shell == "fish":
        setup += f"function {client}; printf '{{%s}}' $argv; echo; end\n"
        continue
    setup += f"{client}() {{ printf '{{%s}}' \"$@\"; echo; }}\n"

pid, fd = pty.fork()
if not pid:
    os.chdir(home)
    fcntl.ioctl(0, termios.TIOCSWINSZ, struct.pack("HHHH", 30, 200, 0, 0))
    os.execvpe(shell, args, env)


def until(token):
    output = b""
    deadline = time.monotonic() + 5
    while token not in output:
        if not select.select([fd], [], [], max(0, deadline - time.monotonic()))[0]:
            raise AssertionError((token, output[-800:]))
        chunk = os.read(fd, 65536)
        output += chunk
        if b"\033[0c" in chunk:
            os.write(fd, b"\033[?1;2c")
    return output


def check(line, expected):
    os.write(fd, (line + "\r").encode())
    out = until(b"READY> ")
    assert expected.encode() in out, (line, expected, out[-600:])


try:
    until(b"READY> ")
    for line in setup.splitlines():
        os.write(fd, (line + "\r").encode())
        until(b"READY> ")
    for binary in clients:
        client = Path(binary).name
        check(client + " --ver\t", "{--version}")
        check(client + " --no-col\t", "{--no-color}")
        check(client + " --mode fu\t", "{--mode}{fun}")
        check(client + " --session eng\t", "{--session}{engineering}")
    check("omarpn-cli 49 sqr\t", "{49}{sqrt}")
    if shell != "fish":  # Fish completes at the end of the token.
        check("omarpn-cli --no-cor\033[D\t\005", "{--no-color}")
    check("omarpn-cli '49 sqr\t", "{49 sqrt}")
    check("omarpn-cli -f ~/two\t", "{-f}{" + str(home / "two words.rpn") + "}")
    check("omarpn-cli -f two\t", "{-f}{two words.rpn}")
    check("omarpn-cli -f subd\tte\t", "{-f}{subdir/test.rpn}")
    check("omarpn-cli -f x\t", "{-f}{x$(touch BAD).rpn}")
    check("omarpn-cli -f wild\t", "{-f}{wild*card.rpn}")
    check("omarpn-cli -f quote\t", "{-f}{quote's.rpn}")
    check("omarpn-cli -f .hid\t", "{-f}{.hidden.rpn}")
    check("omarpn-cli -f δοκ\t", "{-f}{δοκιμή.rpn}")
    assert not (home / "BAD").exists()
finally:
    os.close(fd)
    os.waitpid(pid, 0)
