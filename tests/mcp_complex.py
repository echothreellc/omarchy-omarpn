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


if __name__ == "__main__":
    prototype()
