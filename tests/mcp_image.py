"""Exercise a preloaded local image. No credentials, ports, volumes or pulls."""
import argparse
import itertools
import json
import secrets
import subprocess
import time

from mcp_stdio import calculate, frame
from mcp_harness import CASES, Stream, evaluate


def command(runtime, image, *, cpus="1", memory="256m", pids=64, options=()):
    args = [runtime, "run", "--rm", "-i", "--pull=never", "--network=none",
            "--read-only", "--cap-drop=ALL", "--security-opt=no-new-privileges",
            "--cpus=" + cpus, "--memory=" + memory, "--pids-limit=" + str(pids)]
    if runtime == "podman":
        args += ["--read-only-tmpfs=false", "--http-proxy=false"]
    return [*args, *options, image]


def removed(runtime, name):
    for _ in range(50):
        names = subprocess.check_output([runtime, "ps", "-a", "--format", "{{.Names}}"], text=True)
        if name not in names.splitlines():
            return
        time.sleep(.1)
    raise AssertionError(f"container {name} still exists")


def isolation(runtime, image):
    # Read the effective kernel controls, including the cgroup v2 limits.
    probe = command(runtime, image, cpus="0.5", memory="128m", pids=32,
                    options=["--entrypoint=/bin/sh"])
    subprocess.run([*probe, "-ec", r"""
        test "$(id -u)" = 65532
        test "$(id -g)" = 65532
        grep -Eq '^CapBnd:[[:space:]]+0+$' /proc/self/status
        grep -Eq '^NoNewPrivs:[[:space:]]+1$' /proc/self/status
        grep -Eq ' / [^ ]+ ro[, ]' /proc/mounts
        test "$(ls /sys/class/net)" = lo
        cd /sys/fs/cgroup
        test "$(cat pids.max)" = 32
        test "$(cat memory.max)" = 134217728
        read quota period < cpu.max
        test $((quota * 2)) = "$period"
        test ! -e /var/run/docker.sock
        test ! -e /usr/bin/cmake
        test ! -e /usr/bin/omarpn-cli
        test ! -e /usr/bin/omarpn-mcp-probe
    """], check=True, timeout=20)
    name = "omarpn-" + secrets.token_hex(8)
    args = command(runtime, image, options=["--name=" + name])
    with subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE) as child:
        try:
            client = Stream(child.stdout.fileno(), child.stdin.fileno())
            serial = itertools.count(1)
            assert evaluate(client, serial, "discovery") == CASES["discovery"][2]
            # Exhaust the sibling's process allowance without stressing the host.
            sibling = command(runtime, image, pids=1, options=["--entrypoint=/bin/sh"])
            result = subprocess.run([*sibling, "-c", "sleep 1 & wait"], capture_output=True, timeout=10)
            assert b"fork" in result.stderr.lower(), result
            assert evaluate(client, serial, "fraction") == CASES["fraction"][2]
            subprocess.run([runtime, "stop", "--time", "5", name], timeout=12, check=True)
            assert child.wait(8) == 0
        finally:
            child.stdin.close()
            if child.poll() is None:
                child.wait(10)
    removed(runtime, name)
    fresh = subprocess.run(command(runtime, image), input=calculate(1), capture_output=True,
                           check=True, timeout=15)
    assert json.loads(fresh.stdout)["result"]["structuredContent"]["result"]["value"] == "5"


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("runtime", choices=["docker", "podman"])
    parser.add_argument("image")
    args = parser.parse_args()
    isolation(args.runtime, args.image)
    print("Isolation, termination and recovery passed")
