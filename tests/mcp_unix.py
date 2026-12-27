"""T019. Named sockets, attached clients and one private adapter per connection."""
from contextlib import contextmanager
import json
import os
from pathlib import Path
import socket
import stat
import subprocess
import sys
import tempfile

from mcp_lifecycle import environment
from mcp_stdio import calculate, frame

exe = sys.argv[1]
harness = Path(__file__).resolve().parents[1] / "bin/mcp-test"
listener = [exe, "--unix", "demo", "--json"]
adapter = [exe, "connect", "--unix", "demo"]


def invoke(command, data=b"", success=True):
    result = subprocess.run(command, env=env, input=data, capture_output=True, timeout=8)
    assert (result.returncode == 0) == success, (command, result)
    if not success:
        assert not result.stdout
    return result.stdout


@contextmanager
def running():
    with subprocess.Popen(listener, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as proc:
        try:
            ready = json.loads(proc.stderr.readline())
            assert ready["event"] == "ready" and ready["name"] == "demo"
            yield proc
        finally:
            proc.terminate()
            out, err = proc.communicate(timeout=5)
            assert proc.returncode == 0 and not out and b"canary" not in err


with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    env = environment(root)
    private = root / "omarpn-mcp"
    path = private / "demo.sock"
    invoke(adapter, success=False)
    assert not private.exists()
    root.chmod(0o755)
    invoke(listener, success=False)
    root.chmod(0o700)
    private.symlink_to(root)
    invoke(listener, success=False)
    private.unlink()
    private.mkdir(mode=0o700)
    private.chmod(0o755)
    invoke(listener, success=False)
    private.chmod(0o700)
    path.symlink_to(root / "target")
    invoke(listener, success=False)
    invoke(adapter, success=False)
    assert path.is_symlink()
    path.unlink()
    with running() as server:
        assert stat.S_IMODE(path.stat().st_mode) == 0o600 and path.is_socket()
        assert [item.name for item in private.iterdir()] == ["demo.sock"]
        invoke(listener, success=False)
        path.chmod(0o666)
        invoke(adapter, success=False)
        invoke([harness, "--unix", "demo"], success=False)
        path.chmod(0o600)
        assert b"PASS triangle" in invoke([harness, "--unix", "demo"])
        assert server.poll() is None
        invoke(adapter, b"x" * 65537 + b"\n", success=False)
        invoke(adapter, b"truncated", success=False)
        with socket.socket(socket.AF_UNIX) as client:
            client.settimeout(5)
            client.connect(str(path))
            client.sendall(b"x" * 65537)
            assert not client.recv(1)
        with socket.socket(socket.AF_UNIX) as partial:
            partial.settimeout(8)
            partial.connect(str(path))
            partial.sendall(b"{")
            assert not partial.recv(1)
        for number in range(3):
            replies = invoke(adapter, b"{\xff}\n" + calculate(number))
            bad, ok = map(json.loads, replies.splitlines())
            assert "error" in bad and ok["id"] == number
            assert ok["result"]["structuredContent"]["result"]["value"] == "5"
        cancel = frame("notifications/cancelled", requestId=1, reason="canary")
        reply = invoke(adapter, calculate(1) + cancel + frame("tools/list", 2))
        assert json.loads(reply)["id"] == 2
        # Shut down with multiple active channels and an attached adapter.
        attached = subprocess.Popen(adapter, env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        attached.stdin.write(calculate(10))
        attached.stdin.flush()
        assert json.loads(attached.stdout.readline())["id"] == 10
        idle = socket.socket(socket.AF_UNIX)
        idle.connect(str(path))
        idle.sendall(b"{")
    assert attached.wait(timeout=5) == 0
    attached.stdin.close()
    attached.stdout.close()
    idle.close()
    assert not path.exists()
    with running():
        path.rename(private / "moved")
        with socket.socket(socket.AF_UNIX) as other:
            other.bind(str(path))
            path.chmod(0o600)
    assert path.is_socket()
