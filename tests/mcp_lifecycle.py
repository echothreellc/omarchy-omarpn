"""MCP-T003/T014. Isolate credentials and clients from the login session."""
from contextlib import contextmanager
import fcntl
import json
import os
from pathlib import Path
import re
import signal
import subprocess
import sys
import tempfile

from mcp_admission import connect


def environment(root):
    return dict(os.environ, HOME=root, XDG_RUNTIME_DIR=root, XDG_CONFIG_HOME=root,
                XDG_STATE_HOME=root, XDG_CACHE_HOME=root)


def fails(root, *args):
    result = subprocess.run([sys.argv[1], "--http", *args], env=environment(root),
                            capture_output=True, timeout=5)
    assert result.returncode == 1 and not result.stdout, result
    assert b"ready" not in result.stderr and b"canary" not in result.stderr
    return result.stderr


@contextmanager
def running(root, *args, port=0):
    with subprocess.Popen([sys.argv[1], "--http", "--port", str(port), *args],
                          env=environment(root), stdout=subprocess.PIPE, stderr=subprocess.PIPE) as proc:
        try:
            ready = proc.stderr.readline()
            if "--json" in args:
                event = json.loads(ready)
                assert event["event"] == "ready"
                warning = event["warning"]
            else:
                warning = ready.decode().split("warning=", 1)[-1]
            assert warning.startswith("Plain HTTP does not verify server identity.")
            match = re.search(rb"127\.0\.0\.1:(\d+)/mcp", ready)
            assert match, ready
            yield proc, int(match[1])
        finally:
            if proc.poll() is None:
                proc.send_signal(signal.SIGINT)
                try:
                    assert proc.wait(timeout=5) == 0
                finally:
                    proc.kill()
            assert not proc.stdout.read()


def ephemeral(root):
    folder = root / "omarpn-mcp"
    with running(root) as (proc, port):
        path = folder / f"{port}.token"
        first = path.read_bytes()
        assert re.fullmatch(b"[0-9a-f]{64}", first)
        assert path.stat().st_mode & 0o7777 == 0o600
        assert folder.stat().st_mode & 0o7777 == 0o700
        fails(root, "--port", str(port))
        assert path.read_bytes() == first
        idle = connect(port)
    idle.close()
    assert not path.exists()
    with (folder / f"{port}.lock").open("rb") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        fails(root, "--port", str(port))
        assert not path.exists()
    with running(root, port=port):
        assert path.read_bytes() != first
        path.rename(folder / "moved")
        path.write_bytes(b"replacement")
    assert path.read_bytes() == b"replacement"
    path.unlink()
    with running(root, port=port) as (proc, _):
        proc.kill()
        proc.wait()
    stale = path.read_bytes()
    fails(root, "--port", str(port))
    assert path.read_bytes() == stale
    path.unlink()
    path.symlink_to(folder / "moved")
    fails(root, "--port", str(port))
    assert path.is_symlink()
    folder.chmod(0o755)
    fails(root, "--port", "0")
    folder.rename(root / "unsafe")
    folder.symlink_to(root / "unsafe")
    fails(root, "--port", "0")
    fails(root / "missing", "--port", "0")
    fails("relative", "--port", "0")
    fails("", "--port", "0")


def persistent(root):
    path = root / "canary.token"
    args = "--port", "0", "--token-file", str(path)
    fails(root, *args)
    os.mkfifo(path, 0o600)
    fails(root, *args)
    path.unlink()
    path.touch(mode=0o600)
    for data in (b"", b"a" * 63, b"F" * 64, b"x" * 64, b"a" * 65, b"a" * 64 + b"\n\n"):
        path.write_bytes(data)
        assert b"a" * 32 not in fails(root, *args)
    token = os.urandom(32).hex().encode()
    path.write_bytes(token)
    path.chmod(0o644)
    fails(root, *args)
    path.chmod(0o600)
    root.chmod(0o755)
    fails(root, *args)
    root.chmod(0o700)
    link = root / "link"
    link.symlink_to(path)
    fails(root, *args[:-1], str(link))
    link.unlink()
    link.symlink_to(root)
    fails(root, *args[:-1], str(link / path.name))
    for data in (token, token, token + b"\n", os.urandom(32).hex().encode()):
        replacement = root / "next"
        replacement.touch(mode=0o600)
        replacement.write_bytes(data)
        replacement.replace(path)
        with running(root, *args[2:]):
            assert not (root / "omarpn-mcp").exists()
        assert path.read_bytes() == data


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        ephemeral(Path(tmp))
    with tempfile.TemporaryDirectory() as tmp:
        persistent(Path(tmp))
