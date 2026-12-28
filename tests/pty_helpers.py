"""Drain PTY output so terminal restoration can finish on Darwin."""
import fcntl
import os
import select
import sys
import termios
import time


def shell_modes(slave):
    # Darwin sets PENDIN when ICANON is restored. FIONREAD calls ttnread()
    # to process that pending state without consuming the shell's input.
    if sys.platform == "darwin":
        fcntl.ioctl(slave, termios.FIONREAD, bytearray(4))
    return termios.tcgetattr(slave)


def finish(proc, master, timeout):
    deadline = time.monotonic() + timeout
    output = bytearray()
    while proc.poll() is None:
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            raise AssertionError(("terminal exit timeout", output[-500:]))
        if select.select([master], [], [], min(.02, remaining))[0]:
            output.extend(os.read(master, 65536))
    return proc.returncode
