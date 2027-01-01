"""MCP-T006/T009. Check both directions of the local trace boundary."""
import errno
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import threading

from mcp_admission import exchange
from mcp_auth import headers, message, request
from mcp_calculate import call
from mcp_lifecycle import environment, running


def cases(port, token):
    extra = headers("tools/call") + b"Mcp-Name: calculate_rpn\r\nX-Trace: canary\r\n"
    rpc = message("tools/call", id="canary", name="calculate_rpn",
                  arguments={"tokens": ["831726", "2", "*"]})
    body = json.dumps(rpc).encode()
    assert exchange(port, request(port, token, body, extra)) == 200
    assert exchange(port, request(port, b"canary", body, extra)) == 401
    for name, args in (("list_operations", {"query": "canary"}),
                       ("calculate_exact", {"tokens": ["932165/7"]})):
        extra = headers("tools/call") + b"Mcp-Name: " + name.encode() + b"\r\n"
        body = json.dumps(message("tools/call", name=name, arguments=args)).encode()
        assert exchange(port, request(port, token, body, extra)) == 200
    assert not call(port, token, tokens=["canary", "\x1b[2J"])["ok"]
    assert not call(port, token, tokens=["345612"], trace=True)["ok"]
    assert not call(port, token, tokens=["567123", "0", "/"])["ok"]


def redacted(logs, token):
    for private in (token, b"canary", b"\x1b", b"345612", b"567123", b"932165", b"Authorization"):
        assert private not in logs
    assert b"DIVISION_BY_ZERO" in logs and b"INVALID_TOKEN" in logs
    assert all(len(line) <= 1024 for line in logs.splitlines())


def terminal(root):
    master, slave = os.openpty()
    with os.fdopen(master, "rb", buffering=0) as output, os.fdopen(slave, "wb") as terminal:
        args = [sys.argv[1], "--http", "--port", "0", "--trace"]
        for conflict in (["--json"], ["--trace"], ["--token-file", str(root / "canary")]):
            result = subprocess.run(args + conflict, env=environment(root), stderr=terminal, timeout=5)
            assert result.returncode == 2 and b"Usage:" in output.readline()
        with subprocess.Popen(args, env=environment(root), stderr=terminal,
                              stdout=subprocess.PIPE) as proc:
            terminal.close()
            try:
                warning = output.readline()
                assert b"synthetic data only" in warning, warning
                ready = output.readline()
                port = int(re.search(rb"127\.0\.0\.1:(\d+)/mcp", ready)[1])
                token = (root / "omarpn-mcp" / f"{port}.token").read_bytes()
                # Drain while the slave is open. Darwin may discard queued
                # terminal output when the last slave descriptor closes.
                lines = []

                def drain():
                    while True:
                        try:
                            line = output.readline()
                        except OSError as e:
                            if e.errno == errno.EIO:
                                break
                            raise
                        if not line:
                            break
                        lines.append(line)

                reader = threading.Thread(target=drain)
                reader.start()
                cases(port, token)
                long_input = ["0"] + ["0" * 64, "+"] * 12
                assert call(port, token, tokens=long_input)["ok"]
                proc.terminate()
                assert proc.wait(timeout=5) == 0
                reader.join(timeout=3)
                assert not reader.is_alive()
                logs = warning + ready + b"".join(lines)
                redacted(logs, token)
                assert logs.count(b"rpn=") == 2 and b"831726 2 * = 1663452" in logs
                assert b"... = 0" in logs
                assert not proc.stdout.read()
            finally:
                proc.kill()


with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    for args in ([], ["--json"]):
        with running(root, *args) as (proc, port):
            token = (root / "omarpn-mcp" / f"{port}.token").read_bytes()
            cases(port, token)
            proc.terminate()
            assert proc.wait(timeout=5) == 0
            logs = proc.stderr.read()
            redacted(logs, token)
            assert b"831726" not in logs and b"1663452" not in logs
            if args:
                summary = json.loads(logs.splitlines()[-1])
                assert summary["ok"] == 3 and summary["failed"] == 3 and summary["rejected"] == 1
    terminal(root)
