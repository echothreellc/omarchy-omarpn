"""MCP-T004, T010. Probe wire budgets before enabling calculator dispatch."""
import socket
import subprocess
import sys
import time
from contextlib import ExitStack
from pathlib import Path


def memory_report(pid):
    if sys.platform == "darwin":
        rss = subprocess.check_output(["/bin/ps", "-o", "rss=", "-p", str(pid)], text=True)
        return f"RSS: {rss.strip()} KiB"
    return next(line for line in Path(f"/proc/{pid}/status").read_text().splitlines()
                if line.startswith("VmHWM:"))


def connect(port):
    return socket.create_connection(("127.0.0.1", port), timeout=10)


def status(client):
    with client.makefile("rb") as response:
        return int(response.readline().split()[1])


def exchange(port, request):
    with connect(port) as client:
        client.sendall(request)
        return status(client)


def probe(proc):
    port = int(proc.stdout.readline())
    start = b"POST /mcp HTTP/1.1\r\n"
    empty = start + b"\r\n"
    size = start + b"Content-Length: "
    assert exchange(port, size + b"65536\r\n\r\n" + b"x" * 65536) == 204
    before = time.monotonic()
    assert exchange(port, size + b"65537\r\n\r\n") == 413
    rejected = time.monotonic() - before
    assert exchange(port, start + b"X: " + b"x" * 4096) == 431
    assert exchange(port, start + b"".join(b"X%d: v\r\n" % i for i in range(65)) + b"\r\n") == 431
    assert exchange(port, start + b"".join(b"X%d: " % i + b"x" * 4000 + b"\r\n" for i in range(5))) == 431
    assert exchange(port, b"GET /" + b"x" * 1024 + b" HTTP/1.1\r\n\r\n") == 414
    chunks = start + b"Transfer-Encoding: chunked\r\n\r\n"
    assert exchange(port, chunks + b"1\r\na\r\n0\r\n\r\n") == 204
    assert exchange(port, chunks + b"10000\r\n" + b"x" * 65536 + b"\r\n1\r\ny\r\n0\r\n\r\n") == 413
    with ExitStack() as stack:
        idle = stack.enter_context(connect(port))
        clients = [stack.enter_context(connect(port)) for _ in range(30)]
        start_time = time.monotonic()
        for client in clients:
            client.sendall(size + b"65536\r\n\r\n" + b"x" * 16000)
        before = time.monotonic()
        assert exchange(port, empty) == 204
        latency = time.monotonic() - before
        assert latency < 2
        with stack.enter_context(connect(port)) as last:
            last.sendall(b"POST ")
            with connect(port) as overflow:
                assert overflow.recv(1) == b""
            time.sleep(1)
            last.sendall(b"/")
            assert status(last) == 408
        elapsed = time.monotonic() - start_time
        assert 4.9 <= elapsed < 6.5, elapsed
        assert all(status(client) == 408 for client in clients)
        assert exchange(port, empty) == 204
        idle.settimeout(13)
        assert idle.recv(1) == b""
        assert 14.8 <= time.monotonic() - start_time < 18
    before = time.monotonic()
    codes = [exchange(port, empty) for _ in range(96)]
    duration = time.monotonic() - before
    assert set(codes) == {204, 429}, codes
    time.sleep(.1)
    assert exchange(port, empty) == 204
    memory = memory_report(proc.pid)
    print(f"{memory}, reject={rejected*1000:.2f}ms healthy={latency*1000:.2f}ms "
          f"timeout={elapsed:.2f}s burst={codes.count(204)}/96 in {duration:.3f}s")


if __name__ == "__main__":
    with subprocess.Popen([sys.argv[1]], stdout=subprocess.PIPE) as server:
        try:
            probe(server)
        finally:
            server.terminate()
