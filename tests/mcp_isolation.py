"""Linux development probe for isolated work. Never installed or given user input."""
import os
from pathlib import Path
import resource
import signal
import subprocess
import sys
import time


def limit():
    resource.setrlimit(resource.RLIMIT_AS, (64 << 20, 64 << 20))
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))


def run(source, timeout=1):
    start = time.monotonic()
    with subprocess.Popen([sys.executable, "-IS", "-c", source], preexec_fn=limit,
                          cwd="/", env={}, close_fds=True, stdin=subprocess.DEVNULL,
                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) as child:
        try:
            child.wait(timeout=timeout)
        except subprocess.TimeoutExpired:
            child.kill()
            child.wait()
        assert not Path(f"/proc/{child.pid}").exists()
        return child.returncode, (time.monotonic() - start)*1000


if __name__ == "__main__":
    descriptors = len(os.listdir("/proc/self/fd"))
    for _ in range(4):
        status, elapsed = run("while True: pass", .1)
        assert status == -signal.SIGKILL and 100 <= elapsed < 1000
        status, memory = run("try: bytearray(128<<20)\nexcept MemoryError: exit_code=42\n"
                             "else: exit_code=1\nraise SystemExit(exit_code)")
        assert status == 42
        status, recovery = run("assert 6*7 == 42")
        assert status == 0
        assert len(os.listdir("/proc/self/fd")) == descriptors
        print(f"kill/reap={elapsed:.2f}ms allocation refusal={memory:.2f}ms restart={recovery:.2f}ms")
