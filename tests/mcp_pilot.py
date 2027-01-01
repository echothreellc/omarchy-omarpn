"""Offline parity witnesses for the optional, stdio-only pilot."""
from decimal import Decimal, InvalidOperation
from hashlib import sha256
from itertools import count
import json
from pathlib import Path
import re
import subprocess
import sys
from types import SimpleNamespace

from mcp_approved import OPERATIONS, TOOLS
from mcp_harness import client_for, invoke
from mcp_stdio import frame, calculate

CORPUS = Path(__file__).with_suffix(".json").read_bytes()
DIGEST = sha256(CORPUS).hexdigest()
if DIGEST != "4b94f68f1d6e5748332db183ef250cad69baa479a1d02972da496c1789f648b4":
    raise SystemExit("Review changed pilot prompts before running")
DATA = json.loads(CORPUS)


def server(binary):
    return client_for(SimpleNamespace(url=None, unix=None, transport="stdio", spawn=binary))


def typed(name, tokens):
    if name.startswith("calculate_complex_"):
        return [{name.removeprefix("calculate_"): a} for a in tokens[:-1]] + tokens[-1:]
    if name != "calculate_exact":
        return tokens
    return [x if x in OPERATIONS[name] else {"fraction": x} for x in tokens]


def render(data):
    if not data["ok"]:
        return "UNSUPPORTED" if data["error"]["code"] == "UNSUPPORTED_PRECISION" else None
    result = data["result"]
    kind = result["type"]
    if kind == "complex":
        return result["real"] + "," + result["imaginary"]
    if kind == "fraction":
        return result["numerator"] + "/" + result["denominator"]
    if kind == "quantity":
        return result["value"] + " " + result["unit"]
    if kind == "vector":
        return ",".join(result["value"])
    if kind == "real":
        return result["value"]


def matches(key, value, expected):
    if not isinstance(value, str):
        return False
    text = value.strip()
    if key in ("control", "precision", "sum", "ratio"):
        return text == expected
    if " " in expected:
        expected, unit = expected.split()
        if not text.endswith(unit):
            return False
        text = text[:-len(unit)].strip()
    parts = [x.strip() for x in text.split(",")]
    if not all(re.fullmatch(r"[+-]?[0-9]+(?:[.][0-9]+)?(?:[Ee][+-]?[0-9]+)?", x) for x in parts):
        return False
    try:
        actual = list(map(Decimal, parts))
        target = list(map(Decimal, expected.split(",")))
        return sorted(actual) == sorted(target) if key == "eigen" else actual == target
    except InvalidOperation:
        return False


def check(a, b):
    for binary in (a, b):
        data = calculate(1) + frame("notifications/cancelled", requestId=1) + calculate(2)
        p = subprocess.run([binary, "--stdio", "--json"], input=data, capture_output=True, check=True, timeout=8)
        assert json.loads(p.stdout)["id"] == 2
        assert json.loads(p.stderr.splitlines()[-1])["cancelled"] == 1
    for flags in (["--http"], ["--unix", "pilot"], ["--stdio", "--trace"]):
        assert subprocess.run([b, *flags], capture_output=True, timeout=5).returncode == 2
    serial = count(1)
    with server(a) as left, server(b) as right:
        def run(client, name, tokens, **kwargs):
            return invoke(client, serial, "tools/call", name=name,
                          arguments=dict(tokens=tokens, **kwargs))["structuredContent"]

        def compare(name, tokens, **kwargs):
            first = run(left, name, tokens, **kwargs)
            second = run(right, "calculate_rpn", typed(name, tokens), **kwargs)
            assert first == second, (name, first, second)
            return first

        catalogs = []
        for client, names in ((left, TOOLS), (right, TOOLS[:2])):
            assert [t["name"] for t in invoke(client, serial, "tools/list")["tools"]] == names
            catalogs.append(invoke(client, serial, "tools/call", name="list_operations",
                                   arguments={})["structuredContent"]["operations"])
        assert len(catalogs[0]) == len(catalogs[1]) == sum(map(len, OPERATIONS.values()))
        for old, new in zip(*catalogs):
            name = old["tool"]
            assert new["tool"] == "calculate_rpn" and old["token"] == new["token"]
            assert new["example"] == typed(name, old["example"])
            opts = {"angleUnit": "deg"} if old["token"] in "sin cos tan asin acos atan".split() else {}
            assert compare(name, old["example"], **opts)["ok"]
        for key, _, _, steps in DATA["cases"]:
            for name, tokens, answer, *options in steps:
                data = compare(name, tokens, **(options[0] if options else {}))
                assert matches(key, render(data), answer), (key, data)
        exact = {"fraction": "1/2"}
        for bad in ([exact, "2", "*"], [{"fraction": "+"}], [dict(exact, unit="m")],
                    [exact, ["2"], "+"], ["1", exact, "+"], ["1/3"], ["eval"], ["sto"],
                    ["1", "2", "dup"], [["1"]*1025, "mean"], [["1"], ["2"], "dot", "square"],
                    [{"value":"2","unit":"m"}, {"real":"1","imaginary":"1"}, "*"]):
            assert not run(right, "calculate_rpn", bad)["ok"], bad
        assert not run(right, "calculate_rpn", [exact], angleUnit="deg")["ok"]
        assert compare("calculate_rpn", ["1"] + ["sin"]*512, angleUnit="rad")["error"]["code"] == "WORK_LIMIT"
        for name, tokens, code in [
                ("calculate_exact", ["9"*64] + ["9"*64, "*"]*4, "MAGNITUDE_LIMIT"),
                ("calculate_exact", ["1"]*33, "TOKEN_LIMIT"),
                ("calculate_matrix", [[["1"]*33]*33, "det"], "WORK_LIMIT"),
                ("calculate_rpn", ["1","0","/"], "DIVISION_BY_ZERO")]:
            assert compare(name, tokens).get("error", {}).get("code") == code, (name,code)
        assert compare("calculate_rpn", ["9","4","-"])["ok"]
    print("Pilot parity, corpus, limits, cancellation and recovery passed")


if __name__ == "__main__":
    check(*sys.argv[1:])
