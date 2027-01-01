"""Offline fixtures and isolated clients for the local MCP endpoint."""
from mcp_approved import OPERATIONS, TOOLS
import argparse
from decimal import Decimal, localcontext
from concurrent.futures import ThreadPoolExecutor
import time
from contextlib import closing, contextmanager
import http.client
import itertools
import json
import os
from pathlib import Path
import re
import select
import secrets
import socket
import struct
import sys
import stat
import subprocess
import tempfile

VERSION = "2026-07-28"
CASES = {
    "discovery": ("protocol", None, "calculate_rpn"),
    "operations": ("protocol", None, "verified"),
    "authentication": ("http", None, "401"),
    "malformed": ("http", None, "-32700"),
    "parallel": ("http", None, "isolated"),
    "disconnect-retry": ("http", None, "recovered"),
    "triangle": ("arithmetic", "3 3 * 4 4 * + sqrt", "5"),
    "mortgage": ("arithmetic", "350000 0.0625 12 / * 1 1 0.0625 12 / + -360 ^ - /", "2155.01"),
    "power-limit": ("refusal", "1 4096 1 + ^", "MAGNITUDE_LIMIT"),
    "division": ("arithmetic", "7 2 /", "3.5"),
    "subtraction": ("arithmetic", "13 5 -", "8"),
    "near-cancellation": ("arithmetic", "1." + "0"*62 + "1 1 -", "1e-63"),
    "small-nonzero": ("arithmetic", "0." + "0"*62 + "1 10 /", "1e-64"),
    "intermediate-rounding": ("arithmetic", "1 3 / 3 * 1 -", "-1e-64"),
    "power-ten": ("arithmetic", "1" + "0"*63 + " 10 *", "1e64"),
    "negative-zero": ("arithmetic", "-0", "0"),
    "positive-tie": ("arithmetic", "1 8 /", "0.125"),
    "negative-tie": ("arithmetic", "-1 8 /", "-0.125"),
    "domain": ("refusal", "-1 sqrt", "DOMAIN_ERROR"),
    "unsupported": ("refusal", "2 3 power", "INVALID_TOKEN"),
    "precision": ("refusal", "2 sqrt", "UNSUPPORTED_PRECISION"),
    "division-zero": ("refusal", "8 0 /", "DIVISION_BY_ZERO"),
}


# Typed RPN fixtures compare the complete result, including dimensions.
TYPED = {
    "complex": ("calculate_complex",
                [{"real": "3", "imaginary": "4"}, {"real": "1", "imaginary": "2"}, "/"],
                {"type": "complex", "real": "2.2", "imaginary": "-0.4"}),
    "statistics": ("calculate_statistics", [["1", "4", "7"], "sdev"], {"type": "real", "value": "3"}),
    "matrix": ("calculate_matrix", [[["1","2"],["3","4"]], "det"], {"type": "real", "value": "-2"}),
    "vector": ("calculate_vector", [["3", "4"], "abs"], {"type": "real", "value": "5"}),
    "distance": ("calculate_quantity",
                 [{"value": "65", "unit": "mph"}, {"value": "1", "unit": "m/s"}, "convert",
                  {"value": "12", "unit": "s"}, "*"],
                 {"type": "quantity", "value": "348.6912", "unit": "m"}),
    "fraction": ("calculate_exact", ["1/7", "2/13", "+", "5/17", "+"],
                 {"type": "fraction", "numerator": "914", "denominator": "1547"}),
}
for name, (_, _, result) in TYPED.items():
    CASES[name] = ("typed", None, json.dumps(result, sort_keys=True, separators=(",", ":")))

# Independent base-ten references. Round each square root at the storage boundary.
with localcontext() as context:
    context.prec = 64
    CASES["recurring"] = ("arithmetic", "2 7 /", str(Decimal(2) / 7))
    CASES["repeated-root"] = ("arithmetic", "2 sqrt sqrt", str(Decimal(2).sqrt().sqrt()))

# 4 × 63 + 4 = 256. One further multiplication crosses the magnitude limit.
boundary = "1" + "0"*63 + (" " + "1" + "0"*63 + " *")*3 + " 10000 *"
CASES["magnitude"] = ("arithmetic", boundary, "1e256")
CASES["excess-magnitude"] = ("refusal", boundary + " 10 *", "MAGNITUDE_LIMIT")
DISPLAY = {"positive-tie": "0.13", "negative-tie": "-0.13"}


class Failure(Exception):
    pass


def check(condition, message):
    if not condition:
        raise Failure(message)


@contextmanager
def directory(path, runtime=False):
    check(path.startswith("/"), "absolute directory required")
    flags = os.O_DIRECTORY | os.O_NOFOLLOW | os.O_RDONLY
    fd = os.open("/", flags)
    try:
        parts = [part for part in path.split("/") if part]
        check(parts, "private directory required")
        for i, part in enumerate(parts):
            check(part not in (".", ".."), "unsafe directory")
            child = os.open(part, flags, dir_fd=fd)
            os.close(fd)
            fd = child
            info = os.fstat(fd)
            owner, mode = info.st_uid, stat.S_IMODE(info.st_mode)
            check(owner in (0, os.geteuid()) and
                  (not mode & 0o022 or owner == 0 and mode & stat.S_ISVTX), "unsafe ancestor")
            if i == len(parts)-1 or (runtime and i == len(parts)-2):
                check(owner == os.geteuid() and mode == 0o700, "unsafe private directory")
        yield fd
    finally:
        os.close(fd)


def credential(path, runtime):
    parent, name = os.path.split(path)
    with directory(parent, runtime) as fd:
        flags = os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK | os.O_NOCTTY
        with os.fdopen(os.open(name, flags, dir_fd=fd), "rb", buffering=0) as stream:
            info = os.fstat(stream.fileno())
            check(info.st_uid == os.geteuid() and info.st_nlink == 1 and
                  info.st_mode == stat.S_IFREG | 0o600, "unsafe token file")
            data = stream.read(66)
            check(re.fullmatch(rb"[a-f0-9]{64}\n?", data) and info.st_size == len(data),
                  "invalid credential")
            return data.strip().decode("ascii")


class Http:
    def __init__(self, url, runtime, token_file):
        match = re.fullmatch(r"http://127\.0\.0\.1:([1-9][0-9]{0,4})/mcp", url)
        check(match and int(match[1]) <= 65535, "expected exact loopback MCP URL")
        self.port = int(match[1])
        if token_file is None:
            check(runtime.startswith("/"), "missing runtime directory")
            token_file = f"{runtime}/omarpn-mcp/{self.port}.token"
            self.token = credential(token_file, True)
        else:
            self.token = credential(token_file, False)

    def __call__(self, rpc):
        return self.post(rpc)

    def post(self, rpc, *, expected=200, raw=None, authorized=True, abandon=False):
        fields = {"Content-Type": "application/json", "Accept": "application/json, text/event-stream",
                  "MCP-Protocol-Version": VERSION,
                  "Mcp-Method": rpc["method"]}
        if authorized:
            fields["Authorization"] = "Bearer " + self.token
        if rpc["method"] == "tools/call":
            fields["Mcp-Name"] = rpc["params"]["name"]
        # A direct connection neither consults proxy variables nor follows redirects.
        with closing(http.client.HTTPConnection("127.0.0.1", self.port, timeout=5)) as client:
            client.request("POST", "/mcp", raw if raw is not None else json.dumps(rpc), fields)
            if abandon:
                return
            with client.getresponse() as reply:
                check(reply.status == expected, f"HTTP {reply.status}")
                if expected == 401:
                    return str(reply.status)
                check(reply.headers.get_content_type() == "application/json", "wrong media type")
                data = reply.read(163841)
                check(len(data) <= 163840, "oversized response")
                return json.loads(data)


class Stream:
    def __init__(self, reader, writer):
        self.reader = reader
        self.writer = writer

    def __call__(self, rpc):
        data = json.dumps(rpc).encode() + b"\n"
        if isinstance(self.writer, socket.socket):
            self.writer.sendall(data)
        else:
            check(os.write(self.writer, data) == len(data), "short write")
        deadline = time.monotonic() + 5
        line = bytearray()
        while not line.endswith(b"\n"):
            remaining = deadline - time.monotonic()
            check(remaining > 0 and select.select([self.reader], [], [], remaining)[0], "reply timeout")
            block = os.read(self.reader, 4096)
            check(block and len(line) + len(block) <= 163841, "invalid frame")
            line.extend(block)
        return json.loads(line)


@contextmanager
def local(runtime, name):
    check(runtime and re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_-]{0,31}", name), "invalid Unix endpoint")
    with directory(runtime + "/omarpn-mcp", runtime=True) as fd, socket.socket(socket.AF_UNIX) as sock:
        leaf = name + ".sock"
        info = os.stat(leaf, dir_fd=fd, follow_symlinks=False)
        check(stat.S_ISSOCK(info.st_mode) and stat.S_IMODE(info.st_mode) == 0o600 and
              info.st_uid == os.geteuid() and info.st_nlink == 1, "unsafe Unix socket")
        sock.settimeout(5)
        if sys.platform == "darwin":
            import ctypes
            previous = os.open(".", os.O_RDONLY | os.O_DIRECTORY)
            try:
                os.fchdir(fd)
                sock.connect(leaf)
            finally:
                os.fchdir(previous)
                os.close(previous)
            user, group = ctypes.c_uint(), ctypes.c_uint()
            check(ctypes.CDLL(None).getpeereid(sock.fileno(), ctypes.byref(user),
                                               ctypes.byref(group)) == 0, "unknown Unix peer")
            uid = user.value
        else:
            sock.connect(f"/proc/self/fd/{fd}/{leaf}")
            _, uid, _ = struct.unpack("iII", sock.getsockopt(socket.SOL_SOCKET, socket.SO_PEERCRED, 12))
        check(uid == os.geteuid(), "wrong Unix peer")
        yield Stream(sock.fileno(), sock)


@contextmanager
def client_for(args):
    if args.url is not None:
        yield Http(args.url, os.environ.get("XDG_RUNTIME_DIR", ""), args.token_file)
        return
    if args.unix is not None:
        with local(os.environ.get("XDG_RUNTIME_DIR"), args.unix) as client:
            yield client
        return
    mode = args.transport or "stdio"
    with tempfile.TemporaryDirectory(dir="/private/tmp" if sys.platform == "darwin" else None) as root:
        env = {key: root for key in ("HOME", "XDG_RUNTIME_DIR", "XDG_CONFIG_HOME",
                                    "XDG_STATE_HOME", "XDG_CACHE_HOME")}
        env["PATH"] = "/usr/bin:/bin"
        command = [str(Path(args.spawn).resolve(strict=True)), "--" + mode, "--json"]
        if mode == "unix":
            name = "test-" + secrets.token_hex(8)
            command.insert(2, name)
        if mode == "http":
            command.extend(["--port", "0"])
            if args.token_file is not None:
                command.extend(["--token-file", args.token_file])
        with subprocess.Popen(command, cwd=root, env=env, stdin=subprocess.PIPE,
                              stdout=subprocess.PIPE, stderr=subprocess.PIPE) as child:
            try:
                check(select.select([child.stderr], [], [], 8)[0], "readiness timeout")
                line = child.stderr.readline(1025)
                check(line.startswith(b"{"), "transport unavailable, select --transport explicitly")
                ready = json.loads(line)
                check(ready.get("event") == "ready", "child startup failed")
                if mode == "stdio":
                    check(ready["transport"] == mode, "unexpected transport")
                    yield Stream(child.stdout.fileno(), child.stdin.fileno())
                elif mode == "unix":
                    check(ready["transport"] == mode and ready["name"] == name, "unexpected endpoint")
                    with local(root, name) as client:
                        yield client
                else:
                    yield Http(ready["url"], root, args.token_file)
            finally:
                child.terminate()
                try:
                    child.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    child.kill()
                    child.wait()
                    raise Failure("child shutdown timeout")
            check(child.returncode == 0, "child shutdown failed")


def invoke(client, serial, method, **params):
    params["_meta"] = {"io.modelcontextprotocol/protocolVersion": VERSION,
                       "io.modelcontextprotocol/clientCapabilities": {}}
    number = next(serial)
    reply = client({"jsonrpc": "2.0", "id": number, "method": method, "params": params})
    check(reply["jsonrpc"] == "2.0" and reply["id"] == number and "error" not in reply, "invalid reply")
    result = reply["result"]
    check(result["resultType"] == "complete", "incomplete result")
    return result


def evaluate(client, serial, case):
    group, tokens, expected = CASES[case]
    if group == "http":
        probe = {"jsonrpc": "2.0", "id": next(serial), "method": "server/discover",
                 "params": {"_meta": {"io.modelcontextprotocol/protocolVersion": VERSION,
                                      "io.modelcontextprotocol/clientCapabilities": {}}}}
        if case == "authentication":
            return client.post(probe, authorized=False, expected=401)
        if case == "malformed":
            return str(client.post(probe, raw=b"{", expected=400)["error"]["code"])
        if case == "parallel":
            with ThreadPoolExecutor(max_workers=3) as pool:
                results = list(pool.map(lambda key: evaluate(client, serial, key),
                                        ["division-zero", "triangle", "division"]))
            check(results == ["DIVISION_BY_ZERO", "5", "3.5"], "client isolation")
            return "isolated"
        client.post(probe, abandon=True)
        check(client(probe)["id"] == probe["id"], "retry failed")
        return "recovered"
    if case == "operations":
        reply = invoke(client, serial, "tools/call", name="list_operations", arguments={})
        entries = reply["structuredContent"]["operations"]
        for name, expected in OPERATIONS.items():
            check([op["token"] for op in entries if op["tool"] == name] == expected, "unexpected operations")
        return "verified"
    if case == "discovery":
        info = invoke(client, serial, "server/discover")
        check(VERSION in info["supportedVersions"] and "tools" in info["capabilities"], "bad discovery")
        tools = invoke(client, serial, "tools/list")["tools"]
        check([tool["name"] for tool in tools] == TOOLS, "unexpected catalog")
        return tools[0]["name"]
    if case in TYPED:
        name, values, _ = TYPED[case]
        reply = invoke(client, serial, "tools/call", name=name, arguments={"tokens": values})
        data = reply["structuredContent"]
        check(data["ok"] and not reply["isError"], "typed calculation failed")
        check(json.loads(reply["content"][0]["text"]) == data, "content mismatch")
        return json.dumps(data["result"], sort_keys=True, separators=(",", ":"))
    arguments = {"tokens": tokens.split()}
    if case == "mortgage":
        arguments["significantDigits"] = 6
    if case in DISPLAY:
        arguments["significantDigits"] = 2
    if case == "precision":
        arguments["significantDigits"] = 100
    result = invoke(client, serial, "tools/call", name="calculate_rpn", arguments=arguments)
    output = result["structuredContent"]
    failed = group == "refusal"
    check(result["isError"] is failed and output["ok"] is not failed, "unexpected outcome")
    check(json.loads(result["content"][0]["text"]) == output, "content mismatch")
    value = output["error"]["code"] if failed else output["result"]["value"]
    if not failed:
        check(output["storageDigits"] == 64 and output["result"]["type"] == "real", "wrong result type")
        if case in DISPLAY:
            check(output["result"]["display"] == DISPLAY[case], "display mismatch")
    return output["result"]["display"] if case == "mortgage" else value


def main():
    parser = argparse.ArgumentParser(allow_abbrev=False)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--list", action="store_true")
    mode.add_argument("--spawn", metavar="BINARY")
    mode.add_argument("--url")
    mode.add_argument("--unix", metavar="NAME")
    selection = parser.add_mutually_exclusive_group()
    selection.add_argument("--case", choices=CASES)
    selection.add_argument("--group", choices=sorted({"all", *(c[0] for c in CASES.values())}))
    parser.add_argument("--transport", choices=["http", "stdio", "unix"])
    parser.add_argument("--token-file")
    args = parser.parse_args()
    if args.transport and not args.spawn:
        parser.error("--transport requires --spawn")
    if args.token_file is not None and not (args.url or args.transport == "http"):
        parser.error("--token-file requires HTTP")
    cases = [key for key, value in CASES.items() if
             (not args.case or args.case == key) and args.group in (None, "all", value[0])]
    if args.list:
        for case in cases:
            print(CASES[case][0], case)
        return 0
    if not args.url and args.transport != "http":
        cases = [case for case in cases if CASES[case][0] != "http"]
        if not cases:
            parser.error("selection requires HTTP")
    failures = refused = 0
    with client_for(args) as client:
        serial = itertools.count(1)
        for case in cases:
            start = time.monotonic()
            expected = CASES[case][2]
            try:
                actual = evaluate(client, serial, case)
                check(actual == expected, "reference mismatch")
                refused += CASES[case][0] == "refusal"
                outcome = f"PASS {case}  expected={expected}  actual={actual}"
            except Failure as error:
                failures += 1
                outcome = f"FAIL {case}  {error}"
            except (OSError, http.client.HTTPException, ValueError, TypeError, KeyError, IndexError, AttributeError):
                failures += 1
                outcome = f"FAIL {case}  invalid response or connection"
            print(f"{outcome}  elapsed_ms={(time.monotonic()-start)*1000:.2f}")
    print(f"total={len(cases)} passed={len(cases)-failures} failed={failures} refusals_passed={refused}")
    return int(failures != 0)


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except Failure as error:
        raise SystemExit(f"FAIL {error}")
    except (OSError, http.client.HTTPException, ValueError, TypeError, KeyError, IndexError, AttributeError):
        raise SystemExit("FAIL invalid endpoint, credential or response")
