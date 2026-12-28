"""Drain PTY output so terminal restoration can finish on Darwin."""
import select
import time


def finish(proc, master, timeout):
    import os
    deadline = time.monotonic() + timeout
    output = bytearray()
    while proc.poll() is None:
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            raise AssertionError(("terminal exit timeout", output[-500:]))
        if select.select([master], [], [], min(.02, remaining))[0]:
            output.extend(os.read(master, 65536))
    return proc.returncode
