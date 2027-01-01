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


def check_inverse(call):
    # Independent 90-digit multiplication catches rounding hidden by display text.
    from decimal import Decimal, localcontext

    a = [[pair(1, 1), pair(2)], [pair(3), pair(4, -1)]]
    inverse = call("calculate_complex_matrix", [a, "inv"])["result"]["value"]
    with localcontext() as context:
        context.prec = 90
        for i, row in enumerate(a):
            for j, column in enumerate(zip(*inverse, strict=True)):
                real = imag = Decimal(0)
                for x, y in zip(row, column, strict=True):
                    r, s = Decimal(x["real"]), Decimal(x["imaginary"])
                    u, v = Decimal(y["real"]), Decimal(y["imaginary"])
                    real += r*u - s*v
                    imag += r*v + s*u
                assert abs(real - int(i == j)) < Decimal("1e-62")
                assert abs(imag) < Decimal("1e-62")


def workloads(call):
    # The client includes both text and structured content in the wire reply.
    import random
    from time import monotonic

    rng = random.Random(490)
    def wide():
        return str(rng.randrange(10**63, 10**64)) + "e-64"

    dense = [[pair(wide(), wide()) for _ in range(4)] for _ in range(4)]
    rhs = [[pair(wide(), wide())] for _ in dense]
    large = [[pair("1.23456789012345678901234567890123456789", "2.25")]*16]*16
    cases = [
        ("vector", [["2"]*1024, ["1"]*1024, "dot"]),
        ("vector", [[pair(wide(), wide()) for _ in range(256)], "conj"]),
        ("matrix", [large, large, "*"]),
        ("matrix", [dense, "det"]),
        ("matrix", [dense, "inv"]),
        ("matrix", [rhs, dense, "/"]),
        ("matrix", [rhs, dense, "lsq"]),
    ]
    # Stress exact projections with widely separated coordinate scales.
    def extreme():
        return rng.choice(("1.", "-1.")) + str(
            rng.randrange(10**62, 10**63)) + rng.choice(("e-128", "e128"))
    mixed = [[pair(extreme(), extreme()) for _ in range(4)] for _ in range(4)]
    refused = call("calculate_complex_matrix", [rhs, mixed, "lsq"])
    assert refused["error"]["code"] == "WORK_LIMIT"
    edge = [[{k: value.replace("e128", "e16").replace("e-128", "e-16")
              for k, value in z.items()} for z in row] for row in mixed]
    cases.append(("matrix", [[[row[0]] for row in edge], edge, "lsq"]))
    for shape, tokens in cases:
        start = monotonic()
        answer = call("calculate_complex_" + shape, tokens)
        assert answer["ok"], (tokens[-1], answer)
        if tokens[-1] == "lsq" and tokens[1] is edge:
            assert answer["result"]["value"] == [[pair(x)] for x in (1, 0, 0, 0)]
        print(f"{shape} {tokens[-1]} {(monotonic()-start)*1000:.2f} ms")
    for shape, tokens in (("vector", [["1"]*257, "abs"]),
                          ("vector", [["1"]*1025, ["1"]*1025, "dot"]),
                          ("matrix", [[["1"]*5]*5, "inv"]),
                          ("matrix", [[["1e128"]], [["1e128"]], "*"])):
        assert not call("calculate_complex_" + shape, tokens)["ok"]
    assert call("calculate_complex_vector", [["3","4"],"abs"])["result"]["value"] == "5"


def cancellation(binary):
    import subprocess
    from mcp_stdio import frame

    matrix = [["1"]*16]*16
    name = "calculate_complex_matrix"
    first = frame("tools/call", 1, name=name, arguments={"tokens": [matrix, matrix, "*"]})
    cancel = frame("notifications/cancelled", requestId=1)
    next_call = frame("tools/call", 2, name=name, arguments={"tokens": [[["2"]], "det"]})
    process = subprocess.run([binary, "--stdio", "--json"], input=first + cancel + next_call,
                             capture_output=True, timeout=10, check=True)
    replies = [json.loads(line) for line in process.stdout.splitlines()]
    assert [r["id"] for r in replies] == [2]
    assert replies[0]["result"]["structuredContent"]["result"]["real"] == "2"
    assert json.loads(process.stderr.splitlines()[-1])["cancelled"] == 1


def compare(client, serial, call, baseline=None):
    tools = invoke(client, serial, "tools/list")["tools"]
    wrapped = wrapped_catalog(tools)
    if baseline:
        opts = SimpleNamespace(url=None, unix=None, spawn=baseline, transport="stdio", token_file=None)
        with client_for(opts) as previous:
            assert invoke(previous, serial, "tools/list")["tools"] == tools[:-2]
            # Replay all existing discovery examples against both binaries.
            operations = invoke(previous, serial, "tools/call", name="list_operations",
                                arguments={})["structuredContent"]["operations"]
            for entry in operations:
                args = {"tokens": entry["example"]}
                if entry["token"] in "sin cos tan asin acos atan".split():
                    args["angleUnit"] = "deg"
                params = {"name": entry["tool"], "arguments": args}
                before = invoke(previous, serial, "tools/call", **params)["structuredContent"]
                assert before["ok"]
                assert invoke(client, serial, "tools/call", **params)["structuredContent"] == before
            print(f"{len(operations)} unchanged examples")
    fixtures = list(examples())
    operations = invoke(client, serial, "tools/call", name="list_operations",
                        arguments={})["structuredContent"]["operations"]
    for item in operations:
        if item["tool"].startswith("calculate_complex_"):
            operands = item["example"][:-1]
            fixtures.append((item["tool"].split("_")[-1], operands, item["token"]))
    results = []
    for label, catalog, wrap in (("dedicated", tools, False), ("wrapped", wrapped, True)):
        requests, answers = [], []
        for shape, args, op in fixtures:
            name, tokens = encode(shape, args, op, wrap)
            requests.append({"name": name, "arguments": {"tokens": tokens}})
            answers.append(call(*route(name, tokens)))
        results.append(answers)
        print(label, "unchanged schemas", sum(a == b for a, b in zip(tools[:-2], catalog)))
        for what, value in (("catalog", catalog), ("requests", requests)):
            raw = json.dumps(value, separators=(",", ":"), ensure_ascii=False, sort_keys=True)
            print(what, len(raw.encode()), "bytes")
    assert results[0] == results[1]
    assert sum(not answer["ok"] for answer in results[0]) == 1
    print(f"{len(fixtures)} equivalent results including malformed input")


def verify(binary, baseline=None):
    opts = SimpleNamespace(url=None, unix=None, spawn=binary, transport="stdio", token_file=None)
    with client_for(opts) as client:
        serial = count(1)

        def call(name, tokens):
            reply = invoke(client, serial, "tools/call", name=name, arguments={"tokens": tokens})
            wire = len(json.dumps(reply, separators=(",", ":")).encode())
            if wire > 30000:
                print(f"{name} {tokens[-1]} reply payload {wire} bytes")
            return reply["structuredContent"]

        compare(client, serial, call, baseline)
        vectors(call)
        matrices(call)
        systems(call)
        check_inverse(call)
        workloads(call)
    cancellation(binary)


if __name__ == "__main__":
    prototype()
    if len(sys.argv) > 1:
        verify(*sys.argv[1:])
