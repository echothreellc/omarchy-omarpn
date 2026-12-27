"""Independent Phase 4 references and bounded workload probes. No model."""
from decimal import Decimal, localcontext, ROUND_HALF_UP
from fractions import Fraction
from itertools import count
from statistics import median
import sys
from time import monotonic, sleep
from types import SimpleNamespace

from mcp_approved import SCALARS
from mcp_harness import client_for, invoke


def references():
    with localcontext() as ctx:
        ctx.prec = 100
        rate = Decimal("0.0625") / 12
        payment = 350000 * rate / (1 - (1 + rate) ** -360)
        assert payment.quantize(Decimal(".01"), rounding=ROUND_HALF_UP) == Decimal("2155.01")
        speed = Decimal("1609.344") * 65 / 3600
        assert speed == Decimal("29.0576") and speed * 12 == Decimal("348.6912")
        pressure = 32 * Decimal("0.45359237") * Decimal("9.80665") / Decimal("0.0254")**2 / 1000
        assert pressure.quantize(Decimal("1e-10")) == Decimal("220.6322333814")
        assert Fraction(1, 7) + Fraction(2, 13) + Fraction(5, 17) == Fraction(914, 1547)


def baseline(call):
    tokens = ["1"] + ["1", "+"] * 63 + ["sqrt"]
    assert call("calculate", tokens + ["sqrt"])["error"]["code"] == "TOKEN_LIMIT"
    times = []
    for _ in range(20):
        start = monotonic()
        assert call("calculate", tokens)["result"]["value"] == "8"
        times.append(1000 * (monotonic() - start))
    print(f"128 tokens ms median={median(times):.2f} max={max(times):.2f}")


def verify(client):
    serial = count(1)

    def call(tool, tokens, **options):
        result = invoke(client, serial, "tools/call", name=tool, arguments=dict(tokens=tokens, **options))
        data = result["structuredContent"]
        assert result["isError"] is (not data["ok"])
        return data

    baseline(call)
    def search(**args):
        return invoke(client, serial, "tools/call", name="list_operations",
                      arguments=args)["structuredContent"]

    operations = search()["operations"]
    assert [op["token"] for op in operations if op["tool"] == "calculate"] == SCALARS
    assert [op["token"] for op in search(query="compound interest")["operations"]] == ["^"]
    assert search(query=".*")["operations"] == []
    assert not search(query="x"*65)["ok"] and not search(profile="Story")["ok"]
    for op in operations:
        args = {"angleUnit": "deg"} if op["token"] in ("sin", "cos", "tan") else {}
        assert call(op["tool"], op["example"], **args)["ok"], op

    def scalar(text, **args):
        return call("calculate", text.split(), **args)

    assert scalar("2 10 ^")["result"]["value"] == "1024"
    assert scalar("1 -4096 ^")["result"]["value"] == "1"
    assert scalar("1 4096 1 + ^")["error"]["code"] == "MAGNITUDE_LIMIT"
    assert scalar("2 -4097 ^")["error"]["tokenIndex"] == 2
    assert scalar("1 ln")["result"]["value"] == "0"
    assert scalar("100 log")["result"]["value"] == "2"
    for text in ("0 ln", "-1 log", "-2 0.5 ^"):
        assert scalar(text)["error"]["code"] == "DOMAIN_ERROR"
    assert scalar("pi")["result"]["value"].startswith("3.141592653589793238462643383279502884")
    assert scalar("euler")["result"]["value"].startswith("2.71828182845904523536028747135266249")
    for token in ("pi", "euler"):
        assert scalar("1 " + token)["error"]["code"] == "RESULT_COUNT"
    for token in ("sin", "cos", "tan"):
        assert scalar("0 " + token)["error"]["code"] == "INVALID_ARGUMENT"
    assert scalar("30 sin", angleUnit="deg")["result"]["value"] == "0.5"
    assert scalar("200 cos", angleUnit="grad")["result"]["value"] == "-1"
    assert scalar("pi cos", angleUnit="rad")["result"]["value"] == "-1"
    assert scalar("90 tan", angleUnit="deg")["error"]["code"] == "DOMAIN_ERROR"
    assert scalar("45 tan", angleUnit="deg")["result"]["value"] == "1"
    assert not scalar("0 sin", angleUnit="degrees")["ok"]
    error = scalar("1 +")["error"]
    assert (error["tokenIndex"], error["required"], error["available"]) == (1, 2, 1)
    loan = "350000 0.0625 12 / * 1 1 0.0625 12 / + -360 ^ - /"
    assert scalar(loan, significantDigits=6)["result"]["display"] == "2155.01"

    def quantity(*tokens):
        return call("calculate_quantity", list(tokens))

    def q(number, unit):
        return {"value": number, "unit": unit}

    speed = [q("65", "mph"), q("1", "m/s"), "convert"]
    assert quantity(*speed)["result"] == dict(type="quantity", **q("29.0576", "m/s"))
    distance = quantity(*speed, q("12", "s"), "*")["result"]
    assert distance == dict(type="quantity", **q("348.6912", "m"))
    assert quantity(q("1", "s"), q("2", "m/s"), "*")["result"]["value"] == "2"
    pressure = quantity(q("32", "psi"), q("1", "kPa"), "convert")["result"]
    assert pressure["unit"] == "kPa" and Decimal(pressure["value"]).quantize(Decimal("1e-10")) == Decimal("220.6322333814")
    for value, source, dest, expected in [("32", "degF", "degC", "0"), ("18", "deltaF", "deltaC", "10"),
                                          ("-273.15", "degC", "K", "0"), ("-10", "deltaK", "deltaF", "-18")]:
        assert quantity(q(value, source), q("1", dest), "convert")["result"]["value"] == expected
    for source, dest in [("s", "m"), ("deltaC", "K"), ("degF", "deltaF")]:
        assert quantity(q("1", source), q("1", dest), "convert")["error"]["code"] == "INCOMPATIBLE_UNITS"
    assert not quantity(q("1", "degC"), q("1", "s"), "*")["ok"]
    assert not quantity(q("1", "m"), q("2", "cm"), "convert")["ok"]
    assert not quantity(q("-0.1", "K"))["ok"]
    assert not quantity(q("1", "m/degC"))["ok"]
    assert not quantity(q("1"*65, "s"))["ok"]
    assert not quantity(*([q("1", "m")] * 33))["ok"]
    assert quantity(q("0", "K"))["ok"]

    def exact(tokens, expected):
        output = call("calculate_exact", tokens)
        assert output["result"] == {"type": "fraction", "numerator": str(expected.numerator),
                                    "denominator": str(expected.denominator)}, output

    exact(["1/7", "2/13", "+", "5/17", "+"], Fraction(914, 1547))
    exact(["-2/4", "5/10", "+"], Fraction(0))
    exact(["-1/3", "1/4", "-"], Fraction(-7, 12))
    exact(["3/5", "-6/7", "/"], Fraction(-7, 10))
    large = "9" * 64
    for operand in (large, "1/" + large):
        limit = [operand] + [operand, "*"] * 3
        exact(limit, Fraction(operand)**4)
        assert call("calculate_exact", limit+[operand, "*"])["error"]["code"] == "MAGNITUDE_LIMIT"
    for bad in ["1/0", "1/-2", "1.2", "π", "1/02", "9"*65, "1/"+"9"*65, "1\n", 1]:
        assert call("calculate_exact", [bad])["error"]["code"] == "INVALID_TOKEN"
    for op in "+-*/":
        assert call("calculate_exact", ["1", op])["error"]["available"] == 1
    assert call("calculate_exact", ["1", "0", "/"])["error"]["code"] == "DIVISION_BY_ZERO"
    exact(["-2", "-3", "*"], Fraction(6))

    def vector(*tokens):
        return call("calculate_vector", list(tokens))

    full = [str(i) for i in range(32)]
    assert vector(full, full, "dot")["result"]["value"] == str(sum(i*i for i in range(32)))
    assert vector(["0"]*32, "abs")["result"]["value"] == "0"
    assert vector(["-3", "+4"], "abs")["result"]["value"] == "5"
    assert vector([large, "1", large], [large, "1", "-"+large], "dot")["result"]["value"] == "1"
    for bad in ([], ["1"]*33, ["9"*65], [1], ["1e2"], [["1"]]):
        assert vector(bad, "abs")["error"]["tokenIndex"] == 0
    assert vector(["1"], full, "dot")["error"]["code"] == "SHAPE_MISMATCH"
    assert not vector(["1"], [], "dot")["ok"]
    assert not vector(["1"], "dot")["ok"]
    assert not vector(["1"], ["1"], "abs")["ok"]
    assert not vector(["1"], "cross")["ok"]
    assert vector(["0.1", "0.2"], ["2", "3"], "dot")["result"]["value"] == "0.8"

    def matrix(*tokens):
        return call("calculate_matrix", list(tokens))

    left = [["1", "2", "3"], ["-4", "5", "6"]]
    right = [["2", "0"], ["0", "3"], ["1", "1"]]
    for a, b in ((left, right), (right, left)):
        expected = [[str(sum(int(x)*int(y) for x, y in zip(row, col, strict=True)))
                     for col in zip(*b)] for row in a]
        assert matrix(a, b, "*")["result"] == {"type": "matrix", "value": expected}
    limit = [[large]*4]*4
    with localcontext() as ctx:
        ctx.prec = 64
        reference = +Decimal(4 * int(large)**2)
        product = matrix(limit, limit, "*")["result"]["value"]
        assert [[Decimal(v) for v in row] for row in product] == [[reference]*4]*4
    assert matrix([["0.1", "0.2"], ["0.3", "0.4"]], "det")["result"]["value"] == "-0.02"
    assert matrix(left, "det")["error"]["code"] == "SHAPE_MISMATCH"
    assert matrix(left, left, "*")["error"]["code"] == "SHAPE_MISMATCH"
    for bad in ([], [[]], [["1"], ["1", "2"]], [["1"]]*5, [["1"]*5], [["NaN"]], [[1]]):
        assert not matrix(bad, "det")["ok"]
        assert not matrix(right, bad, "*")["ok"]
    assert not matrix(left, "trn")["ok"]
    assert matrix([["1"]], [["2"]], "*")["result"]["value"] == [["2"]]

    def roots(values):
        result = matrix(values, "egvl")["result"]
        assert result["type"] == "vector"
        return sorted(map(Decimal, result["value"]))

    assert roots([["2", "1"], ["1.0", "2"]]) == [1, 3]
    assert roots([["-2", "0"], ["0", "-2"]]) == [-2, -2]
    assert roots([["0", "-1"], ["-1", "0"]]) == [-1, 1]
    with localcontext() as ctx:
        ctx.prec = 120
        # Independent characteristic polynomial x² - 3x + 1.
        reference = [(3 + sign*Decimal(5).sqrt())/2 for sign in (-1, 1)]
        ctx.prec = 64
        assert roots([["2", "1"], ["1", "1"]]) == [+v for v in reference]
    tiny = "0."+"0"*62+"1"
    assert matrix([[large, tiny], [tiny, large]], "egvl")["error"]["code"] == "UNRESOLVED_SPECTRUM"
    assert matrix([["0", "-1"], ["1", "0"]], "egvl")["error"]["code"] == "DOMAIN_ERROR"
    assert matrix([["0"]*3]*3, "egvl")["error"]["code"] == "SHAPE_MISMATCH"
    assert roots([["1", "1"], ["1", "1"]]) == [0, 2]


if __name__ == "__main__":
    references()
    opts = SimpleNamespace(url=None, unix=None, spawn=sys.argv[1], transport=sys.argv[2], token_file=None)
    with client_for(opts) as client:
        # Preserve the HTTP listener's burst and 32 connections/s refill limits.
        requests = count()

        def paced(request):
            if opts.transport == "http" and next(requests) >= 40:
                sleep(0.04)
            return client(request)

        verify(paced)
