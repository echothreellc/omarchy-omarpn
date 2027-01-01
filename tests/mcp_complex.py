"""Offline comparison of two complex-array interfaces using one evaluator."""
from copy import deepcopy
from itertools import count
import json
import sys
from types import SimpleNamespace

from mcp_harness import client_for, invoke


def encode(shape, operands, op, wrapped):
    if wrapped:
        return "calculate_" + shape, [{"complex": a} for a in operands] + [op]
    return "calculate_complex_" + shape, [*operands, op]


def route(name, tokens):
    # A wrapper is explicit even for an all-real first operand. Never
    # infer the array domain from a component or a later operand.
    if name in ("calculate_vector", "calculate_matrix") and tokens and isinstance(tokens[0], dict):
        if any(not isinstance(a, dict) or set(a) != {"complex"} for a in tokens[:-1]):
            raise ValueError("Each operand must have exactly one complex wrapper")
        name = name.replace("calculate_", "calculate_complex_")
        tokens = [a["complex"] for a in tokens[:-1]] + tokens[-1:]
    return name, tokens


def wrapped_catalog(tools):
    catalog = {t["name"]: deepcopy(t) for t in tools}
    for shape in ("matrix", "vector"):
        old = catalog["calculate_" + shape]
        new = catalog.pop("calculate_complex_" + shape)
        old["description"] += " Wrap each complex operand in {complex: array}. " + new["description"]
        schema = old["inputSchema"]["properties"]["tokens"]["items"]["oneOf"]
        literal, ops = new["inputSchema"]["properties"]["tokens"]["items"]["oneOf"]
        schema.insert(1, {"type": "object", "additionalProperties": False,
                          "required": ["complex"], "properties": {"complex": literal}})
        schema[-1]["enum"].extend(k for k in ops["enum"] if k not in schema[-1]["enum"])
        # Success and refusal branches can overlap, so use anyOf.
        old["outputSchema"] = {"type": "object", "anyOf": [old["outputSchema"], new["outputSchema"]]}
    return list(catalog.values())


def examples():
    z = {"real": "1", "imaginary": "2"}
    yield "vector", [["1", z]], "abs"
    yield "vector", [["1"], [z]], "dot"
    yield "matrix", [[[z, "1"]]], "trn"
    yield "matrix", [[["1"], ["2"]], [[z, "0"], ["0", "1"]]], "/"
    yield "matrix", [[["1"], []]], "det"


def prototype():
    for shape, args, op in examples():
        direct = encode(shape, args, op, False)
        assert route(*encode(shape, args, op, True)) == direct
        assert route(*direct) == direct
    original = ("calculate_vector", [["3", "4"], "abs"])
    assert route(*original) == original
    for bad in ({"complex": [], "extra": 1}, {"unknown": []}, ["1"]):
        try:
            route("calculate_vector", [{"complex": ["1"]}, bad, "+"])
        except ValueError:
            continue
        raise AssertionError("mixed wrapper syntax accepted")


def pair(r, i="0"):
    return {"real": str(r), "imaginary": str(i)}


def vectors(call):
    def run(*tokens):
        return call("calculate_complex_vector", tokens)

    i = pair(0, 1)
    assert run(["3", pair(0, 4)], "abs")["result"] == {"type": "real", "value": "5"}
    assert run([pair(1, 2)], [pair(3, 4)], "dot")["result"] == dict(pair(-5, 10), type="complex")
    assert run([i, "0", "0"], ["0", "1", "0"], "cross")["result"]["value"] == [pair(0), pair(0), i]
    assert run([i], "conj")["result"]["value"] == [pair(0, -1)]
    assert run(["+2"], [i], "-")["result"]["value"] == [pair(2, -1)]
    assert run(["1E-90"], [i], "+")["result"]["value"] == [pair("1e-90", 1)]
    assert run(["1e90", "1", "-1e90"], ["1"]*3, "dot")["result"]["real"] == "1"
    for cell in (None, 1, "(1,2)", "1e999", "9"*65, "NaN", "1\n", {}, {"real":"1"}, dict(i, extra="x")):
        assert run(["1"], [cell], "+")["error"]["tokenIndex"] == 1
    assert run([i], [i], "cross")["error"]["code"] == "SHAPE_MISMATCH"
    assert run([i], ["1", "2"], "dot")["error"]["code"] == "SHAPE_MISMATCH"
    assert run([i], [i], "dot")["result"]["real"] == "-1"


def matrices(call):
    def run(*tokens):
        return call("calculate_complex_matrix", tokens)

    a = [[pair(1, 2), "3"]]
    t = run(a, "trn")["result"]["value"]
    assert t == [[pair(1, -2)], [pair(3)]]
    assert run(t, "conj")["result"]["value"] == [[pair(1, 2)], [pair(3)]]
    assert run(a, a, "-")["result"]["value"] == [[pair(0), pair(0)]]
    assert run(a, a, "+")["result"]["value"] == [[pair(2, 4), pair(6)]]
    for invalid in ([], [[]], [["1"], ["2", "3"]], [["0"]*17], [["1"]]*17):
        assert run(invalid, "trn")["error"]["tokenIndex"] == 0
    assert run(a, t, "+")["error"]["code"] == "SHAPE_MISMATCH"
    assert run(a, a, "*")["error"]["code"] == "SHAPE_MISMATCH"
    assert run(a, [["1"], ["2"]], "*")["result"]["value"] == [[pair(7, 2)]]


def systems(call):
    def run(*tokens):
        return call("calculate_complex_matrix", tokens)

    a = [[pair(1, 1), "2"], ["3", pair(4, -1)]]
    b = [[pair(5, 1)], [pair(11, -2)]]
    x = run(b, a, "/")["result"]["value"]
    assert x == [[pair(1)], [pair(2)]]
    assert run(a, x, "*")["result"]["value"] == b
    assert run(a, "det")["result"] == dict(pair(-1, 3), type="complex")
    singular = [["1", pair(0, 1)], ["2", pair(0, 2)]]
    assert run(singular, "det")["result"]["real"] == "0"
    for args in ((singular, "inv"), (b, singular, "/")):
        assert run(*args)["error"]["code"] == "SINGULAR_MATRIX"
    assert run(b, "inv")["error"]["code"] == "SHAPE_MISMATCH"
    assert run(a, b, "/")["error"]["tokenIndex"] == 2
    assert run(b, [["1"]], "lsq")["error"]["code"] == "SHAPE_MISMATCH"
    assert run([["2"], ["4"]], singular, "lsq")["result"]["value"] == [[pair(1)], [pair(0,-1)]]
    assert run([["1"]*5]*5, "inv")["error"]["code"] == "WORK_LIMIT"
    assert run([[pair(0, 1)]], "inv")["result"]["value"] == [[pair(0, -1)]]


def verify(binary):
    opts = SimpleNamespace(url=None, unix=None, spawn=binary, transport="stdio", token_file=None)
    with client_for(opts) as client:
        serial = count(1)

        def call(name, tokens):
            reply = invoke(client, serial, "tools/call", name=name, arguments={"tokens": tokens})
            return reply["structuredContent"]

        vectors(call)
        matrices(call)
        systems(call)


if __name__ == "__main__":
    prototype()
    if len(sys.argv) > 1:
        verify(sys.argv[1])
