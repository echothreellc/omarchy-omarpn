"""MCP-T006/T009/T017. Stderr is private, bounded and optional for progress."""
import fcntl
import json
from pathlib import Path
import signal
import tempfile
import threading

from mcp_admission import connect, exchange
from mcp_auth import discover, request
from mcp_lifecycle import running, fails


def stop(proc):
    proc.send_signal(signal.SIGTERM)
    assert proc.wait(timeout=4) == 0
    return proc.stderr.read()


def verify(root, args):
    with running(root, *args) as (proc, port):
        secret = (root / "omarpn-mcp" / f"{port}.token").read_bytes()
        with connect(port) as idle:
            extra = b"X-Client-Label: canary\r\n"
            assert exchange(port, request(port, b"canary", extra=extra)) == 401
            assert exchange(port, discover(port, secret, extra)) == 200
            logs = stop(proc)
            assert idle.recv(1) == b""
        assert secret not in logs and b"canary" not in logs and bytes(root) not in logs
        assert all(len(line) < 1024 for line in logs.splitlines())
        if args:
            events = [json.loads(line) for line in logs.splitlines()]
            assert any(e["event"] == "discovery" for e in events)
            summary = events[-1]
            assert summary["event"] == "shutdown"
            assert summary["connections"] == 3 and summary["rejected"] == summary["authenticated"] == 1
            assert len({e["request"] for e in events if e["event"] == "disconnected"}) == 3
            refused = next(e for e in events if e["event"] == "rejected")
            assert refused["status"] == "unauthorized" and refused["http"] == 401
        else:
            assert b"shutdown " in logs and b"rejected=1" in logs
        assert not (root / "omarpn-mcp" / f"{port}.token").exists()


with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    for args in ([], ["--json"]):
        verify(root, args)
    failure = json.loads(fails(root, "--json", "--port", "0", "--token-file", str(root / "canary")))
    assert failure["status"] == "credential_unavailable"
    with running(root, "--json") as (proc, port):
        # Fill an unread stderr pipe, then exercise a valid request and shutdown.
        if hasattr(fcntl, "F_SETPIPE_SZ"):
            fcntl.fcntl(proc.stderr, fcntl.F_SETPIPE_SZ, 4096)
        secret = (root / "omarpn-mcp" / f"{port}.token").read_bytes()
        for _ in range(60):
            assert exchange(port, request(port)) == 401
        assert exchange(port, discover(port, secret)) == 200
        stop(proc)
    with running(root, "--json") as (proc, port):
        proc.stderr.close()
        assert exchange(port, request(port)) == 401
    with running(root, "--json") as (proc, port):
        lines = []
        drain = threading.Thread(target=lambda: lines.extend(proc.stderr))
        drain.start()
        try:
            for _ in range(60):
                assert exchange(port, request(port)) == 401
            proc.send_signal(signal.SIGINT)
            assert proc.wait(timeout=5) == 0
        finally:
            proc.kill()
            drain.join(timeout=5)
        summary = json.loads(lines[-1])
        assert summary["rejected"] == summary["connections"] == 60
        assert summary["dropped"] == 180 - (len(lines) - 1)
        assert summary["dropped"] > 0
