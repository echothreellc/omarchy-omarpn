"""Invalid options must fail before touching runtime storage or reading stdin."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory(dir=Path.cwd()) as root:
    env = dict(os.environ, HOME=root, XDG_RUNTIME_DIR=root, XDG_CONFIG_HOME=root,
               XDG_CACHE_HOME=root, XDG_STATE_HOME=root)
    for args in ("", "--stdio --port 0", "--stdio --trace", "--stdio --token-file /a", "--unix ..",
                 "--unix /tmp/demo", "--unix a/b", "--unix -demo", "--unix " + "a"*33,
                 "--unix demo --stdio", "--unix demo --port 0", "connect --unix demo --json",
                 "connect --unix ../demo", "--unix demo --trace", "--http --http", "--http --stdio",
                 "--http --unix demo", "--port 0", "--bind 127.0.0.1", "--json",
                 "--http --port 0 --port 0", "--http --port 1x", "--http --port 65536",
                 "--http --port -1", "--http --bind 0.0.0.0", "--http --bind ::1",
                 "--http --bind localhost", "--http --token-file", "--http --token-file relative",
                 "--http --token-file /a --token-file /b", "--http --json --json",
                 "--http --protocol other", "--http --protocol 2025-06-18 --protocol 2026-07-28",
                 "--http --trace", "--http --unknown canary"):
        with subprocess.Popen([sys.argv[1], *args.split()], env=env, stdin=subprocess.PIPE,
                              stdout=subprocess.PIPE, stderr=subprocess.PIPE) as proc:
            try:
                assert proc.wait(timeout=5) == 2, args
                assert not proc.stdout.read()
                assert proc.stderr.read().startswith(b"Usage:")
            finally:
                proc.kill()
    help_text = subprocess.check_output([sys.argv[1], "--http", "--help"], env=env)
    for option, value in zip((b"--http", b"--stdio", b"--unix"), sys.argv[2:], strict=True):
        assert (option in help_text) == (value == "ON")
    assert not list(Path(root).iterdir())
