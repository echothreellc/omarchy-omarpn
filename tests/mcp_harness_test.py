"""Independent CLI behavior, credential policies and operator ownership."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from mcp_lifecycle import running, environment

harness = Path(__file__).resolve().parents[1] / "bin/mcp-test"


def run(*args, success=True):
    result = subprocess.run([harness, *args], env=env, timeout=15, capture_output=True)
    assert (result.returncode == 0) == success, (args, result.stdout, result.stderr)
    assert token not in result.stdout + result.stderr
    return result.stdout


with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    env = environment(root)
    token = os.urandom(32).hex().encode()
    assert b"triangle" in run("--list")
    for args in ([], ["--list", "--url", "bad"], ["--unix", "demo", "--spawn", sys.argv[1]],
                 ["--transport", "http"], ["--spawn", sys.argv[1], "--token-file", "/x"],
                 ["--url", "http://localhost:4848/mcp"], ["--url", "http://127.0.0.1:1/mcp?a"]):
        run(*args, success=False)
    assert not list(root.iterdir())
    run("--spawn", sys.argv[1], success=sys.argv[2] == "ON")
    path = root / "secret"
    path.touch(mode=0o600)
    path.write_bytes(token)
    for options in ([], ["--token-file", str(path)]):
        with running(root, *options) as (server, port):
            endpoint = ["--url", f"http://127.0.0.1:{port}/mcp"]
            output = run(*endpoint, *options, "--case", "triangle")
            assert b"PASS triangle  expected=5  actual=5" in output
            run(*endpoint, *options, "--group", "arithmetic")
            assert server.poll() is None
            if options:
                path.chmod(0o644)
                run(*endpoint, *options, success=False)
                path.chmod(0o600)
                link = root / "link"
                link.symlink_to(path)
                run(*endpoint, "--token-file", str(link), success=False)
    run("--spawn", sys.argv[1], "--transport", "http", "--token-file", str(path))
    assert path.read_bytes() == token

    # A local redirect must never forward a credential to a second listener.
    from http.server import BaseHTTPRequestHandler, HTTPServer
    from threading import Thread

    class Redirect(BaseHTTPRequestHandler):
        def log_message(self, *_):
            pass

        def do_POST(self):
            self.server.contacts += 1
            self.send_response(307)
            self.send_header("Location", self.server.destination)
            self.end_headers()

        do_GET = do_POST

    with HTTPServer(("127.0.0.1", 0), Redirect) as trap:
        trap.contacts = 0
        trap.destination = f"http://127.0.0.1:{trap.server_port}/mcp"
        worker = Thread(target=trap.serve_forever, daemon=True)
        worker.start()
        try:
            result = run("--url", trap.destination, "--token-file", str(path),
                         "--case", "triangle", success=False)
            assert b"HTTP 307" in result and b"failed=1" in result
            assert trap.contacts == 1
            env.update(http_proxy=trap.destination, HTTP_PROXY=trap.destination, NO_PROXY="", no_proxy="")
            for _ in range(2):
                with running(root, "--token-file", str(path)) as (server, port):
                    result = run("--url", f"http://127.0.0.1:{port}/mcp", "--token-file", str(path),
                                 "--group", "all")
                    assert b"failed=0" in result and b"elapsed_ms=" in result
                    server.terminate()
                    assert server.wait(timeout=5) == 0
                    logs = server.stderr.read()
                    assert token not in logs and b"Authorization" not in logs
            assert trap.contacts == 1
        finally:
            trap.shutdown()
            worker.join()
