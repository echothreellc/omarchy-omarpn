"""MCP T008, T013, T015, T016. Independent references and bounded workload probes."""
from decimal import Decimal, localcontext, ROUND_HALF_UP
from fractions import Fraction
from itertools import count
from math import isqrt
from statistics import median
import sys
from time import monotonic, sleep
from types import SimpleNamespace

import mcp_complex
from mcp_approved import OPERATIONS, TOOLS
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
    assert call("calculate_rpn", tokens + ["sqrt"]*897)["error"]["code"] == "TOKEN_LIMIT"
    times = []
    for _ in range(20):
        start = monotonic()
        assert call("calculate_rpn", tokens)["result"]["value"] == "8"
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
    mcp_complex.vectors(call)
    mcp_complex.matrices(call)
    mcp_complex.systems(call)
    def search(**args):
        return invoke(client, serial, "tools/call", name="list_operations",
                      arguments=args)["structuredContent"]

    catalog = search()
    operations = catalog["operations"]
    choices = catalog["notations"]
    assert [c["tool"] for c in choices] == ["calculate_rpn", "calculate_algebraic", "calculate_functional"]
    assert search(query="notation")["notations"] == choices
    for choice in choices:
        assert choice["use"]
        example = invoke(client, serial, "tools/call", name=choice["tool"], arguments=choice["arguments"])
        assert example["structuredContent"]["result"]["value"] == "5"
    tools = invoke(client, serial, "tools/list")["tools"]
    assert [tool["name"] for tool in tools] == TOOLS
    assert {op["tool"] for op in operations} == set(OPERATIONS)
    for tool in tools:
        name = tool["name"]
        if name in ("calculate_algebraic", "calculate_functional"):
            assert tool["inputSchema"]["required"] == ["expression"]
            def expr(text, **kwargs):
                args = dict(expression=text, **kwargs)
                return invoke(client, serial, "tools/call", name=name, arguments=args)["structuredContent"]
            if name == "calculate_functional":
                assert expr("Sqrt[Power[3,2]+4^2]") == call("calculate_rpn", ["5"])
                assert expr("Log[2,8]") == call("calculate_rpn", ["8", "2", "logx"])
                assert expr("Sin[Pi/2]", angleUnit="rad") == call("calculate_rpn", ["1"])
                assert not expr("Sin[90]", angleUnit="deg")["ok"]
                assert not expr("1", tokens=["2"])["ok"]
                for bad in ("Sin[0]", "Sqrt[9", "sqrt[9]", "Power[2]", "x", "f[1]", "Sqrt["*70+"1"+"]"*70):
                    assert not expr(bad)["ok"], bad
                continue
            assert expr("sqrt(3^2+4^2)") == call("calculate_rpn", ["5"])
            assert expr("-2^2") == call("calculate_rpn", ["-4"])
            assert expr("sin(90)", angleUnit="deg") == call("calculate_rpn", ["1"])
            for bad in ("sin(90)", "x", "foo(1)", "f(x)=x", "1/0", "dup", "1"*4097,
                        "("*70 + "1" + ")"*70, "+".join(["1"]*513)):
                assert not expr(bad)["ok"], bad
            assert not expr("5", tokens=["1"])["ok"]
            assert not expr("5", profile="Story")["ok"]
            continue
        if name == "list_operations":
            continue
        assert [op["token"] for op in operations if op["tool"] == name] == OPERATIONS[name]
        alternatives = tool["inputSchema"]["properties"]["tokens"]["items"]["oneOf"]
        assert [a["enum"] for a in alternatives if "enum" in a] == [OPERATIONS[name]]
        for forbidden in (["/save"], ["sto"], ["'+'"], ["eval"], ["dup"]):
            assert not call(name, forbidden)["ok"]
        assert not call(name, [], profile="Story")["ok"]
    assert [op["token"] for op in search(query="compound interest")["operations"]] == ["^"]
    assert {op["token"] for op in search(query="trigonometry")["operations"]} == {"sin","cos","tan","asin","acos","atan"}
    assert [op["token"] for op in search(query="psi")["operations"]] == ["convert"]
    assert search(query=".*")["operations"] == []
    assert not search(query="x"*65)["ok"] and not search(profile="Story")["ok"]
    for op in operations:
        assert op.get("storageDigits") == (None if op["result"] == "fraction" else 64)
        args = {"angleUnit": "deg"} if op["token"] in ("sin", "cos", "tan", "asin", "acos", "atan") else {}
        assert call(op["tool"], op["example"], **args)["ok"], op
        # Remove an operand at each operation's arity boundary. Constants
        # consume none, so exercise the extra-result boundary instead.
        example = op["example"]
        invalid = example[1:] if len(example) > 1 else ["1", *example]
        failure = call(op["tool"], invalid, **args)["error"]
        assert failure["code"] == ("STACK_UNDERFLOW" if len(example) > 1 else "RESULT_COUNT"), op
        assert call(op["tool"], example, **args)["ok"]

    def scalar(text, **args):
        return call("calculate_rpn", text.split(), **args)

    assert scalar("2 10 ^")["result"]["value"] == "1024"
    assert scalar("1 -4096 ^")["result"]["value"] == "1"
    assert scalar("1 4096 1 + ^")["error"]["code"] == "MAGNITUDE_LIMIT"
    assert scalar("2 -4097 ^")["error"]["tokenIndex"] == 2
    for expression, answer in (("0 0 +", "0"), ("1 1 -", "0"), ("-1 0 *", "0"),
                               ("0 1 /", "0"), ("0 sqrt", "0")):
        assert scalar(expression)["result"]["value"] == answer
    assert scalar("1 ln")["result"]["value"] == "0"
    assert scalar("100 log")["result"]["value"] == "2"
    for text in ("0 ln", "-1 log", "-2 0.5 ^"):
        assert scalar(text)["error"]["code"] == "DOMAIN_ERROR"
    assert scalar("pi")["result"]["value"].startswith("3.141592653589793238462643383279502884")
    assert scalar("euler")["result"]["value"].startswith("2.71828182845904523536028747135266249")
    for token in ("pi", "euler"):
        assert scalar("1 " + token)["error"]["code"] == "RESULT_COUNT"
    for token in ("sin", "cos", "tan", "asin", "acos", "atan"):
        assert scalar("0 " + token)["error"]["code"] == "INVALID_ARGUMENT"
    assert scalar("30 sin", angleUnit="deg")["result"]["value"] == "0.5"
    assert scalar("200 cos", angleUnit="grad")["result"]["value"] == "-1"
    assert scalar("pi cos", angleUnit="rad")["result"]["value"] == "-1"
    assert scalar("90 tan", angleUnit="deg")["error"]["code"] == "DOMAIN_ERROR"
    assert scalar("45 tan", angleUnit="deg")["result"]["value"] == "1"
    for expression, expected in [
        ("-4 square","16"), ("-8 3 root","-2"), ("8 2 logx","3"), ("0 exp","1"),
        ("-2 ten","0.01"), ("-2 abs","2"), ("4 neg","-4"), ("4 inv","0.25"),
        ("0 fact","1"), ("10 fact","3628800"), ("10 3 comb","120"), ("10 3 perm","720"),
        ("150 0 comb","1"), ("1 asin","90"), ("0 acos","90"), ("1 atan","45"),
        ("0 sinh","0"), ("0 cosh","1"), ("0 tanh","0"), ("0 asinh","0"),
        ("1 acosh","0"), ("0 atanh","0")]:
        assert scalar(expression, angleUnit="deg")["result"]["value"] == expected, expression
    for expression in ("2 asin", "-2 acos", "0 acosh", "1 atanh", "0 inv", "-1 fact",
                       "0.5 fact", "150 1 + fact", "150 1 + 2 perm", "3 4 comb", "2 1 logx",
                       "1 0 root", "4096 1 + sinh", "4096 1 + cosh"):
        assert not scalar(expression, angleUnit="deg")["ok"], expression
    a = {"real":"3","imaginary":"4"}
    b = {"real":"1","imaginary":"2"}
    for key, r, i in [("+","4","6"), ("-","2","2"), ("*","-5","10"), ("/","2.2","-0.4")]:
        assert call("calculate_complex", [a,b,key])["result"] == {"type":"complex","real":r,"imaginary":i}
    assert not call("calculate_complex", [a,{"real":"0","imaginary":"0"},"/"])["ok"]
    assert not call("calculate_complex", [a,{"real":"1"},"+"])["ok"]
    for key, expected in [("mean","4"), ("median","4"), ("var","9"), ("sdev","3")]:
        assert call("calculate_statistics", [["7","1","4"],key])["result"]["value"] == expected
        assert not call("calculate_statistics", [["1"]*1025,key])["ok"]
    assert not call("calculate_statistics", [["1"],"var"])["ok"]
    assert not call("calculate_statistics", [["1","0","1"],"utpn"])["ok"]
    assert call("calculate_statistics", [["1","4","1"],"utpn"])["result"]["value"] == "0.5"
    assert call("calculate_statistics", [["1","4","3"],"utpn"])["result"]["value"].startswith("0.15865525393145705")
    assert call("calculate_statistics", [["1"]*1024,"mean"])["result"]["value"] == "1"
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
    for source, dest, expected in [("in","cm","2.54"), ("lb","kg","0.45359237"), ("gal","L","3.785411784"),
                                   ("kWh","J","3600000"), ("atm","Pa","101325")]:
        assert quantity(q("1",source),q("1",dest),"convert")["result"]["value"] == expected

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
    for bad in ([], ["1"]*1025, ["9"*65], [1], ["1e2"], [["1"]]):
        assert vector(bad, "abs")["error"]["tokenIndex"] == 0
    assert vector(["1"], full, "dot")["error"]["code"] == "SHAPE_MISMATCH"
    assert not vector(["1"], [], "dot")["ok"]
    assert not vector(["1"], "dot")["ok"]
    assert not vector(["1"], ["1"], "abs")["ok"]
    assert not vector(["1"], "cross")["ok"]
    assert vector(["0.1", "0.2"], ["2", "3"], "dot")["result"]["value"] == "0.8"

    def matrix(*tokens):
        return call("calculate_matrix", list(tokens))

    # The calculator accepts complex arrays. These MCP contracts remain real.
    for cell in ("(3,4)", {"real": "3", "imaginary": "4"}):
        assert not vector(["1", cell], "abs")["ok"]
        assert not matrix([[cell]], "det")["ok"]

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
    for bad in ([], [[]], [["1"], ["1", "2"]], [["1"]]*65, [["1"]*65], [["NaN"]], [[1]]):
        assert not matrix(bad, "det")["ok"]
        assert not matrix(right, bad, "*")["ok"]
    assert not matrix(left, "trn")["ok"]
    assert vector(["1"]*4096, ["2"]*4096, "dot")["result"]["value"] == "8192"
    assert not vector(["1"]*4097, ["1"], "dot")["ok"]
    assert vector(["1"]*1024, "abs")["result"]["value"] == "32"
    for key, value in [("+","3"), ("-","-1")]:
        assert vector(["1"]*1024, ["2"]*1024, key)["result"]["value"] == [value]*1024
        assert not vector(["1"], ["2","3"], key)["ok"]
        assert matrix([["1"]*64]*64, [["2"]*64]*64, key)["result"]["value"] == [[value]*64]*64
        assert not matrix(left, right, key)["ok"]
    assert matrix([["1"]*32]*32, [["2"]*32]*32, "*")["result"]["value"] == [["64"]*32]*32
    assert matrix([["1"]*32]*33, [["2"]*32]*32, "*")["error"]["code"] == "WORK_LIMIT"
    assert matrix([["9"*64]]*64, [["8"*64]*64], "*")["error"]["code"] == "OUTPUT_LIMIT"
    identity = [[str(int(i == j)) for i in range(32)] for j in range(32)]
    assert matrix(identity, "det")["result"]["value"] == "1"
    assert matrix(identity, "inv")["result"]["value"] == identity
    mixed = [row.copy() for row in identity]
    mixed[0][:2] = ["90000000", "0.1234567"]
    inverse = matrix(mixed, "inv")["result"]["value"]
    for col in range(32):
        residual = sum(Fraction(mixed[0][i])*Fraction(inverse[i][col]) for i in range(2))
        assert abs(residual - int(col == 0)) < Fraction(1, 10**60)
    mixed[0][0] = "900000000"
    assert matrix(mixed, "inv")["error"]["code"] == "WORK_LIMIT"
    # (3I + J)^-1 = I/3 - J/105. Both reply forms together exceed 128 KiB.
    dense = [["4" if i == j else "1" for j in range(32)] for i in range(32)]
    inverse = matrix(dense, "inv")["result"]["value"]
    assert len(inverse) == 32
    for i, row in enumerate(inverse):
        assert len(row) == 32
        for j, value in enumerate(row):
            expected = Fraction(int(i == j), 3) - Fraction(1, 105)
            assert abs(Fraction(value) - expected) < Fraction(1, 10**64)
    assert matrix(identity, "inv")["result"]["value"] == identity
    assert matrix([["3"]]*32, identity, "/")["result"]["value"] == [["3"]]*32
    for op in ("inv", "det"):
        assert matrix([["1"]*33]*33, op)["error"]["code"] == "WORK_LIMIT"
        assert matrix([[large]*5]*5, op)["error"]["code"] == "WORK_LIMIT"
    singular = [["1","1"],["2","2"]]
    assert matrix(singular, "inv")["error"]["code"] == "SINGULAR_MATRIX"
    assert matrix([["1"],["2"]], singular, "/")["error"]["code"] == "SINGULAR_MATRIX"
    assert not matrix([["1"]], singular, "/")["ok"]
    # Verify the inverse and solution with independent rational residuals.
    near = [["1","1"],["1","1."+"0"*39+"1"]]
    assert Decimal(matrix(near, "det")["result"]["value"]) == Decimal("1e-40")
    for a in (near, [["3","2"],["1","3"]]):
        for rhs, args in [([[1,0],[0,1]], [a,"inv"]), ([[5],[7]], [[["5"],["7"]],a,"/"])]:
            solution = matrix(*args)["result"]["value"]
            for row, targets in zip(a, rhs, strict=True):
                for col, target in zip(zip(*solution), targets, strict=True):
                    residual = sum(Fraction(x)*Fraction(y) for x,y in zip(row,col)) - target
                    assert abs(residual) < Fraction(1,10**60)
    triangle = [[str(i+1) if j >= i else "0" for j in range(16)] for i in range(16)]
    assert matrix(triangle, "egvl")["result"]["value"] == [str(i+1) for i in range(16)]
    assert not matrix([["1"]*3]*3, "egvl")["ok"]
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
    assert matrix([["0"]*17]*17, "egvl")["error"]["code"] == "SHAPE_MISMATCH"
    assert roots([["1", "1"], ["1", "1"]]) == [0, 2]

    # Higher-precision feasibility. Check square-root rounding using integers
    # only. Compare to Decimal independently through 512 significant digits.
    for digits in (64, 100, 101, 256, 512):
        scale = 10**(digits-1)
        n = 2 * scale**2
        floor = isqrt(n)
        rounded = floor + (4*n > (2*floor+1)**2)
        with localcontext() as ctx:
            ctx.prec = digits
            expected = Decimal(rounded).scaleb(1-digits)
            assert Decimal(2).sqrt() == expected
            if digits == 64:
                stored = scalar("2 sqrt", significantDigits=digits)["result"]
                assert Decimal(stored["value"]) == expected == Decimal(stored["display"])
                assert scalar("2 sqrt", significantDigits=1)["result"]["value"] == stored["value"]
                assert expected.as_tuple().exponent == -63
            else:
                assert expected != Decimal(stored["value"])
                assert scalar("2 sqrt", significantDigits=digits)["error"]["code"] == "UNSUPPORTED_PRECISION"
            # Form the small term from legal inputs even at 100 digits.
            # A fixed-width intermediate loses it when added to 1.
            small = Decimal(10) ** -digits
            assert (1 + small) - 1 == 0
            assert (1 + Fraction(small)) - 1 == Fraction(1, 10**digits)
            text = f"1 10 {digits} ^ /"
            if digits > 256:
                assert scalar(text)["error"]["code"] == "MAGNITUDE_LIMIT"
                continue
            assert Decimal(scalar(text)["result"]["value"]) == small
            assert scalar("1 " + text + " + 1 -")["result"]["value"] == "0"
            assert scalar("1 1 - " + text + " +")["result"]["value"] == f"1e-{digits}"
    for sign in ("", "-"):
        assert scalar(sign+"1 8 /", significantDigits=2)["result"]["display"] == sign+"0.13"
    assert scalar("1 10 30 ^ inv + 10 30 ^ ^")["error"]["code"] == "MAGNITUDE_LIMIT"
    assert scalar("1 1 10 30 ^ / + 10 30 ^ ^")["error"]["code"] == "MAGNITUDE_LIMIT"
    assert scalar("1 1 +")["result"]["value"] == "2"

    # Maximal representative plans. No brittle machine-specific timing assertion.
    workloads = {
        "power": ("calculate_rpn", ["1"] + ["4096", "^"]*63),
        "trig": ("calculate_rpn", [large] + ["sin"]*127),
        "fraction": ("calculate_exact", [large] + [large, "*"]*3 + ["1", "-"]*12),
        "quantity": ("calculate_quantity", [q("1", "psi")] + [q("1", "kPa"), "convert"]*15),
        "vector": ("calculate_vector", [[large]*32, [large]*32, "dot"]),
        "matrix": ("calculate_matrix", [limit, limit, "*"]),
        "spectrum": ("calculate_matrix", [[[large, "1"], ["1", "-1"]], "egvl"]),
    }
    for label, (name, tokens) in workloads.items():
        start = monotonic()
        result = call(name, tokens, **({"angleUnit": "rad"} if label == "trig" else {}))
        assert result["ok"], (label, result)
        print(f"{label} elapsed_ms={(monotonic()-start)*1000:.2f}")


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
