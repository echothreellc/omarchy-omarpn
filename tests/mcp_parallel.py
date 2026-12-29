"""MCP-T004, T007, T008. Bound the queue and isolate reused client IDs."""
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack
from http.client import HTTPResponse
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from mcp_admission import connect, exchange, status
from mcp_calculate import call
from mcp_lifecycle import running


def exercise_queue(port):
    work = b"POST /work HTTP/1.1\r\n\r\n"

    def counts():
        with connect(port) as client:
            client.sendall(b"GET /counts HTTP/1.1\r\n\r\n")
            with HTTPResponse(client) as reply:
                reply.begin()
                return json.loads(reply.read())

    def expect_counts(expected):
        deadline = time.monotonic() + .5
        while (actual := counts()) != expected:
            assert time.monotonic() < deadline, (expected, actual)
            time.sleep(.005)

    with ExitStack() as stack:
        sockets = [stack.enter_context(connect(port)) for _ in range(20)]
        before = time.monotonic()
        # Readiness across sockets is unordered. Cancel a known running job.
        sockets[0].sendall(work)
        expect_counts([1, 0])
        for client in sockets[1:]:
            client.sendall(work)
        assert exchange(port, work) == 503
        expect_counts([4, 0])
        sockets[0].close()
        expect_counts([4, 1])  # cancellation frees a worker for the queue
        assert all(status(client) == 408 for client in sockets[1:])
        assert 1.95 <= time.monotonic() - before < 3.2
        expect_counts([0, 5])  # expired queued requests never start
        assert exchange(port, work) == 408


with subprocess.Popen([sys.argv[2]], stdout=subprocess.PIPE) as server:
    try:
        exercise_queue(int(server.stdout.readline()))
    finally:
        server.terminate()

with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    with running(root) as (_, port):
        token = (root / "omarpn-mcp" / f"{port}.token").read_bytes()

        def calculation(i):
            # The shared client always sends ID 1 on separate connections.
            result = call(port, token, tokens=[str(i), str(i % 3), "/"])
            if i % 3:
                assert result["result"]["value"] == str(i / (i % 3)).removesuffix(".0")
            else:
                assert result["error"]["code"] == "DIVISION_BY_ZERO"

        with ThreadPoolExecutor(max_workers=8) as clients:
            list(clients.map(calculation, range(32)))
        assert call(port, token, tokens=["1"] + ["sqrt"]*127)["result"]["value"] == "1"
