"""Run a TUI smoke test in a private tmux server, with no user configuration."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
import time

binary = Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory(dir=Path.cwd()) as tmp:
    env = dict(os.environ, HOME=tmp, XDG_STATE_HOME=tmp, XDG_CONFIG_HOME=tmp,
               LC_ALL="C.UTF-8", TERM="xterm-256color")
    for name in ("TMUX", "WAYLAND_DISPLAY", "DISPLAY"):
        env.pop(name, None)

    def tmux(*args, check=True):
        return subprocess.run(["tmux", "-f", "/dev/null", "-S", tmp + "/socket", *args],
                              env=env, capture_output=True, text=True, check=check, timeout=5)

    def expect(text):
        deadline = time.monotonic() + 5
        while True:
            screen = tmux("capture-pane", "-p").stdout
            if text in screen:
                return
            if time.monotonic() >= deadline:
                raise AssertionError((text, screen))
            time.sleep(.05)

    try:
        tmux("new-session", "-d", "-x", "90", "-y", "24", str(binary),
             "--fresh", "--no-color", "--no-config")
        tmux("set-option", "-w", "remain-on-exit", "on")
        expect("OmaRPN")
        tmux("set-buffer", "« 6 7 * » eval")
        tmux("paste-buffer", "-p")
        expect("« 6 7 * » eval")
        tmux("send-keys", "Enter")
        expect("42")
        tmux("send-keys", "F11")
        expect("Stack Inspector")
        tmux("resize-window", "-x", "30", "-y", "8")
        expect("40 x 10")
        tmux("resize-window", "-x", "90", "-y", "24")
        expect("Stack Inspector")
        tmux("send-keys", "y")
        expect("Clipboard unavailable")
        tmux("send-keys", "Escape", "Escape", "C-d")
        for _ in range(100):
            status = tmux("display-message", "-p", "#{pane_dead}:#{pane_dead_status}").stdout.strip()
            if status.startswith("1:"):
                assert status == "1:0", status
                break
            time.sleep(.05)
        else:
            raise AssertionError("TUI failed to exit")
    finally:
        tmux("kill-server", check=False)
