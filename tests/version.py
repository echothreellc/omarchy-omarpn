"""Version queries work without a display, interactive terminal or profile."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

binary = Path(sys.argv[1])
with tempfile.TemporaryDirectory(dir=Path.cwd()) as home:
    env = dict(os.environ, HOME=home, XDG_CONFIG_HOME=home, XDG_STATE_HOME=home, XDG_CACHE_HOME=home,
               QT_QPA_PLATFORM="offscreen", TERM="dumb")
    for key in ("DISPLAY", "WAYLAND_DISPLAY", "OMARCHY_LOOK_SCREENSHOT"):
        env.pop(key, None)
    for flag in ("--version", "-v"):
        for args in ([flag], [flag, "5"], [flag, "--session", "ignored"],
                     ["-f", "5", flag], ["--fresh", flag, "--", "5"], ["--session", flag]):
            result = subprocess.run([binary, *args], env=env, input=b"1 2 +\n",
                                    capture_output=True, timeout=5, check=True)
            assert result.stdout == f"{binary.name} {sys.argv[2]}\n".encode(), result
            assert not result.stderr, result
    assert not list(Path(home).iterdir())
