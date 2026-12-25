"""Exercise the private completion protocol without starting a terminal."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

client = Path(sys.argv[1]).resolve()
tui = client.name == "omarpn-tui"
tmp = tempfile.TemporaryDirectory(dir=Path.cwd())
home = Path(tmp.name)
state = home / "state"
env = dict(os.environ, HOME=str(home), XDG_STATE_HOME=str(state), XDG_CONFIG_HOME=str(home / "config"))


def query(index, data, valid=True, version="--complete-v1"):
    result = subprocess.run([client, version, str(index)], input=data, capture_output=True,
                            env=env, timeout=3)
    assert result.returncode == (0 if valid else 2) and not result.stderr, result
    assert valid or not result.stdout
    return result.stdout.decode()


def complete(*words, suffix="", after=()):
    fields = [*words, suffix, *after]
    response = query(len(words) - 1, ("\0".join(fields) + "\0").encode())
    records = [line.split("\t") for line in response.splitlines()]
    assert all(len(r) == 3 for r in records)
    return [r[1] for r in records]


for index, data in [(0, b""), (0, b"a\0"), (1, b"\0\0"), (-1, b"\0\0"),
                    ("a", b"\0\0"), (0, b"\xff\0\0"), (0, b"\0" * 1025),
                    (0, b"a" * 65535 + b"\0\0")]:
    query(index, data, False)
query(0, b"\0\0", False, "--complete-v2")
complete("")
complete("é", suffix="Ω", after=[""])
assert not state.exists()
