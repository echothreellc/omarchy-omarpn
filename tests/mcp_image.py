"""Exercise a preloaded local image. No credentials, ports, volumes or pulls."""
import argparse
import itertools
import json
import re
import tomllib
from pathlib import Path
import secrets
import subprocess
import time

from mcp_approved import TOOLS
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


def agent(runtime, image):
    manual = Path(__file__).resolve().parents[1] / "docs/manual/mcp.md"
    text = manual.read_text()
    repo = "ghcr.io/echothreellc/omarpn-mcp"
    quick_start = repo + ":latest"
    lines = {line.strip() for line in text.splitlines()}
    assert f"{runtime} pull {quick_start}" in lines
    assert f"repo={repo}" in lines
    assert 'digest=$(crane digest "$repo:${tag#v}")' in lines
    assert 'image="$repo@$digest"' in lines
    blocks = re.findall(r"```toml\n\[mcp_servers.omarpn_isolated\]\n(.*?)\n```", text, re.S)
    (entry,) = [v for v in map(tomllib.loads, blocks) if v["command"] == runtime]
    assert [runtime, *entry["args"]] == [
        *command(runtime, quick_start), "--stdio", "--protocol", "2025-06-18"]
    # Run the candidate built by this job, never a previously published image.
    args = [runtime, *(image if a == quick_start else a for a in entry["args"])]
    requests = [
        {"method": "initialize", "id": 1, "params": {"protocolVersion": "2025-06-18",
         "capabilities": {}, "clientInfo": {"name": "image-check", "version": "1"}}},
        {"method": "notifications/initialized"},
        {"method": "tools/list", "id": 2},
        {"method": "tools/call", "id": 3, "params": {"name": "calculate_rpn",
         "arguments": {"tokens": ["3", "4", "+"]}}},
    ]
    wire = "".join(json.dumps(dict(r, jsonrpc="2.0")) + "\n" for r in requests)
    result = subprocess.run(args, input=wire, text=True, capture_output=True, timeout=15, check=True)
    responses = [json.loads(line) for line in result.stdout.splitlines()]
    assert [r["id"] for r in responses] == [1, 2, 3]
    assert [tool["name"] for tool in responses[1]["result"]["tools"]] == TOOLS
    assert responses[2]["result"]["structuredContent"]["result"]["value"] == "7"


def protocol(runtime, image):
    args = command(runtime, image)
    for option in (["--http"], ["--unix", "demo"]):
        refused = subprocess.run([*args, *option], input=b"", capture_output=True, timeout=15)
        assert refused.returncode == 2 and not refused.stdout
    name = "omarpn-" + secrets.token_hex(8)
    named = command(runtime, image, options=["--name=" + name])
    with subprocess.Popen(named, stdin=subprocess.PIPE, stdout=subprocess.PIPE) as child:
        try:
            client = Stream(child.stdout.fileno(), child.stdin.fileno())
            serial = itertools.count(1)
            for case, (group, _, expected) in CASES.items():
                if group != "http":
                    assert evaluate(client, serial, case) == expected, case
        finally:
            child.stdin.close()
            assert child.wait(10) == 0
            assert not child.stdout.read()
    removed(runtime, name)
    cancel = frame("notifications/cancelled", requestId=1, reason="canary")
    result = subprocess.run([*args, "--stdio", "--json"], input=calculate(1) + cancel + calculate(2),
                            timeout=15, capture_output=True, check=True)
    assert json.loads(result.stdout)["id"] == 2
    assert b"canary" not in result.stderr
    shutdown = json.loads(result.stderr.splitlines()[-1])
    assert shutdown["event"] == "shutdown" and shutdown["cancelled"] == shutdown["ok"] == 1


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("runtime", choices=["docker", "podman"])
    parser.add_argument("image")
    args = parser.parse_args()
    isolation(args.runtime, args.image)
    protocol(args.runtime, args.image)
    agent(args.runtime, args.image)
    print("Isolation, termination, recovery and stdio protocol passed")
