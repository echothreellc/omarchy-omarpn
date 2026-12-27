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
    run("--spawn", sys.argv[1], success=False)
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
