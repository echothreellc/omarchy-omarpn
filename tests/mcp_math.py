"""Independent Phase 4 references and bounded workload probes. No model."""
from decimal import Decimal, localcontext, ROUND_HALF_UP
from fractions import Fraction
from itertools import count
from statistics import median
import sys
from time import monotonic
from types import SimpleNamespace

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


if __name__ == "__main__":
    references()
    opts = SimpleNamespace(url=None, unix=None, spawn=sys.argv[1], transport=sys.argv[2], token_file=None)
    with client_for(opts) as client:
        verify(client)
