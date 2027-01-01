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
env = dict(os.environ, HOME=str(home), XDG_STATE_HOME=str(state),
           XDG_CONFIG_HOME=str(home / "config"), XDG_CACHE_HOME=str(home / "cache"))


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

assert complete("--ver") == ["--version"]
assert complete("--fresh", "--ver") == ["--version"]
if not tui:
    assert complete("-f", "5", "--v") == ["--version"]
assert "-v" in complete("-")
for flag in ("--version", "-v"):
    assert not complete(flag, "")
    assert flag not in complete("--fresh", "-")
assert complete("--mo") == ["--mode"]
assert complete("--mode", "") == ["alg", "fun", "rpn"]
assert complete("--mode", "fu") == ["fun"]
assert "--mode" not in complete("--mode", "fun", "--")
if not tui:
    assert not complete("--mode", "fun", "sq")
    assert "sqrt" in complete("--mode", "rpn", "sq")
    assert "--mode" in complete("--json", "--")
assert complete("--s", suffix="ion") == ["--session"]
assert "--session" not in complete("--fresh", "--")
assert "--fresh" not in complete("--", after=["--session", "work"])
assert "--no-startup" not in complete("--no-config", "")
assert not complete("--", "--ver")
if not tui:
    assert "sqrt" in complete("--", "sq")
    assert "1_mi" in complete("-f", "file", "--", "1_m")
    assert not complete("-f", "file", "--", "sq")
    assert "--json" in complete("--j", after=["--", "--full"])
assert not complete("--session", "")
assert not state.exists()
sessions = state / "omarpn-cli/sessions"
for name in ("engineering", "science", ".hidden", "a b"):
    (sessions / name).mkdir(parents=True)
(sessions / "unsafe").symlink_to(sessions / "science")
assert complete("--session", "") == ["engineering", "science"]
assert complete("--session", "ENG") == ["engineering"]
assert "engineering" not in complete("--", "--session", "eng")
assert "--full" in complete("--session", "science", "--")
assert not list((sessions / "science").iterdir())
if tui:
    assert not set(complete("")) & {"--json", "--file", "--keys", "--list-sessions"}
    assert not complete("3", "")
else:
    assert query(1, b"-f\0a b\0\0") == "script-path\t\t\n"
    assert query(1, b"--import-hp48\0\0\0") == "path\t\t\n"
    for option in (b"--import-hp48", b"--export-hp48"):
        assert query(2, option + b"\0--\0\0\0") == "path\t\t\n"
        assert not query(3, option + b"\0x\0--\0\0\0")
        assert not query(3, option + b"\0--\0x\0\0\0")
        assert not query(2, option + b"\0--\0\0\0x\0")
    assert not complete("--keys", "")
    assert not complete("--export-hp48", "x", "")
    assert not complete("-f", "a b", "3", "")
    assert complete("--file", "x", "--") == ["--full", "--json"]
    assert set(complete("--list-sessions", "")) == {"--json", "--no-config"}
    assert "--json" not in complete("--full", "--")
    assert "--full" not in complete("--json", "--")

if not tui:
    words = complete("49", "sq")
    assert words[0] == "sq" and {"square", "sqrt"} <= set(words)
    assert "49 sqrt" in complete("49 sq")
    assert "sqrt" in complete("49", "SQ", suffix="rt")
    assert "sqrt" in complete("qrt")
    assert "100_km" in complete("100_k") and "100_kg" in complete("100_k")
    assert "-2e3_km" in complete("-2e3_k")
    assert "1_mi" in complete("-f", "file", "1_m")
    assert not complete("-f", "file", "sq")
    assert not complete("bad_k")
    assert {"A", "stoF", "mean", "egvl", "pi", "stack"} <= set(complete("3", ""))
    assert "/quit" not in complete("3", "")
    for flag in ("help", "--help", "-h", "/help"):
        assert "sqrt" in complete(flag, "sq")
        assert not complete(flag, "sqrt", "")
    assert "sqrt" in complete("help", "square root")
    assert not complete("--session", "engineering", "sq")

# A broken startup script, locked session and history must never affect Tab.
config = home / "config/omarpn-cli"
config.mkdir(parents=True)
(config / "startup.rpn").write_text("something-invalid\n")
(sessions / "science/session.lock").write_text("busy")
(state / "omarpn-cli/history").write_text("private-command")
before = {p: p.read_bytes() for p in home.rglob("*") if p.is_file()}
assert "science" in complete("--session", "")
assert "--json" not in complete("--session", "science", "--")
if not tui:
    assert not complete("private-command")
    assert not complete("--keys", "--session", "")
    assert not complete("--json", "--session", "")
    assert not complete("--session", "", after=["--fresh"])
    assert not complete("--json", "-f", "script", "--")
    assert not complete("--file", "script", "--full", "--")
    assert query(1, b"--export-hp48\0a\0\0") == "path\t\t\n"
    assert "sqrt" in complete("49", "sq", after=["2", "+"])
    assert complete("sq") == list(dict.fromkeys(complete("sq")))
assert before == {p: p.read_bytes() for p in home.rglob("*") if p.is_file()}
