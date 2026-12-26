"""Seeded differential tests for the shared RPN engine."""
import argparse
from decimal import Context, Decimal as D, InvalidOperation, ROUND_HALF_EVEN, localcontext
from fractions import Fraction
import json
import math
import operator
from pathlib import Path
import random
import secrets
import statistics
import subprocess
import sys
import time

try:
    import mpmath as mp
except ImportError:
    sys.exit("Install python-mpmath or run uv pip install --target build/numeric-deps mpmath")

if mp.libmp.BACKEND != "python":
    sys.exit("The reference requires mpmath's pure Python backend")

STORAGE = Context(prec=64, rounding=ROUND_HALF_EVEN)
BINARY = {"+": operator.add, "-": operator.sub, "*": operator.mul, "/": operator.truediv}
GROUPS = ("arithmetic", "extreme", "cancel", "chain", "fraction", "statistics",
          "root", "power", "log", "exp", "trig", "pole", "inverse", "hyperbolic",
          "factorial", "domain", "complex", "polar", "complex_scientific", "complex_power",
          "complex_trig", "complex_cuts", "curve_fit", "upper_tail")
BOUNDARIES = {
    "0 inv": "Division by zero",
    "1 0 /": "Division by zero",
    "0 ln": "Log requires a positive value",
    "1 0 root": "Root degree cannot be zero",
    "-8 2 root": "No real root",
    "1 atanh": "ATANH requires |x| < 1",
    "1e10000 10 *": "Numeric overflow",
    "1e-10000 10 /": "Numeric underflow",
    "1e63 1 + 1e63 -": D(1),
    "1e64 1 + 1e64 -": D(0),
    "1e9000 1e-8000 *": D("1e1000"),
    "deg 90 tan": "Tangent undefined at this angle",
    "grad -100 tan": "Tangent undefined at this angle",
    "rad pi 2 / tan": "Tangent undefined at this angle",
}


def stored(value):
    if isinstance(value, tuple):
        return tuple(stored(part) for part in value)
    if isinstance(value, str):
        return "!" + value
    if isinstance(value, Fraction):
        return str(value)  # Compare exact rational labels, including integer reductions.
    if isinstance(value, mp.mpf):
        value = D(mp.nstr(value, mp.mp.dps - 10))
    result = STORAGE.create_decimal(value)
    if result and result.adjusted() > 10000:
        return "!Numeric overflow"
    if result and result.adjusted() < -10000:
        return "!Numeric underflow"
    return result


def calculate(group, rng):
    """Generate exact decimal inputs. Only the reference uses the working context."""
    pick = rng.choice
    integer = rng.randint

    def sign():
        return pick((-1, 1))

    def decimal(scale=20):
        return D(sign() * integer(1, 10**18 - 1)).scaleb(integer(-scale, scale) - 17)

    if group in ("complex_trig", "complex_cuts"):
        if group == "complex_cuts":
            op = pick(("asin", "acos", "atan", "asinh", "acosh", "atanh"))
            a = D(sign() * integer(2, 100))
            b = D(sign()).scaleb(-integer(1, 80))
            if op in ("atan", "asinh"):
                a, b = b, a
        else:
            op = pick(("sin", "cos", "tan", "sinh", "cosh", "tanh",
                       "asin", "acos", "atan", "asinh", "acosh", "atanh"))
            a, b = decimal(2), decimal(2)
        mode = pick(("deg", "rad", "grad"))
        result = getattr(mp, op)(mp.mpc(str(a), str(b)))
        return f"{mode} ({a},{b}) {op}", (result.real, result.imag)
    if group == "complex_power":
        op = pick(("^", "root"))
        a, b = decimal(15), decimal(15)
        c, d = D(integer(1, 999) * sign()) / 100, D(integer(-999, 999)) / 100
        z, w = mp.mpc(str(a), str(b)), mp.mpc(str(c), str(d))
        result = mp.power(z, w if op == "^" else 1 / w)
        return f"({a},{b}) ({c},{d}) {op}", (result.real, result.imag)
    if group == "complex_scientific":
        op = pick(("sqrt", "ln", "exp", "^"))
        a, b = decimal(2 if op == "exp" else 15), decimal(15)
        z = mp.mpc(str(a), str(b))
        if op == "^":
            n = integer(-35, 35)
            # Binary approximations can put an exact decimal tie on the
            # wrong side. Compute the small integer powers independently.
            with localcontext() as ctx:
                ctx.prec = 3000
                u, v = D(1), D(0)
                for _ in range(abs(n)):
                    u, v = u*a - v*b, u*b + v*a
                if n < 0:
                    norm = u*u + v*v
                    u, v = u/norm, -v/norm
                return f"({a},{b}) {n} ^", (u, v)
        result = {"sqrt": mp.sqrt, "ln": mp.log, "exp": mp.exp}[op](z)
        return f"({a},{b}) {op}", (result.real, result.imag)
    if group == "polar":
        a, b = decimal(60), decimal(60)
        z = mp.mpc(str(a), str(b))
        literal = f"({a},{b})"
        op = pick(("abs", "arg", "sign"))
        if op == "abs":
            return f"{literal} abs", abs(z)
        if op == "sign":
            unit = z / abs(z)
            return f"{literal} sign", (unit.real, unit.imag)
        mode = pick(("deg", "grad", "rad"))
        angle = mp.arg(z)
        if mode != "rad":
            angle *= (180 if mode == "deg" else 200) / mp.pi
        return f"{mode} {literal} arg", angle
    if group == "complex":
        a, b, c, d = (decimal() for _ in range(4))
        op = pick(tuple(BINARY))
        if op == "+":
            pair = a + c, b + d
        elif op == "-":
            pair = a - c, b - d
        elif op == "*":
            pair = a*c - b*d, a*d + b*c
        else:
            norm = c*c + d*d
            pair = (a*c + b*d) / norm, (b*c - a*d) / norm
        return f"({a},{b}) ({c},{d}) {op}", pair
    if group in ("arithmetic", "extreme"):
        scale = 9970 if group == "extreme" else 20
        y, x = decimal(scale), decimal(scale)
        op = pick(tuple(BINARY))
        return f"{y} {x} {op}", BINARY[op](y, x)
    if group == "cancel":
        y = D(sign() * integer(10**62, 10**63 - 1)).scaleb(integer(-100, 100))
        x = y + D(sign() * integer(1, 9)).scaleb(y.adjusted() - 63)
        return f"{y} {x} -", y - x
    if group == "chain":
        y, x, z = decimal(), decimal(), decimal()
        # A real stack operation stores its result before the next one starts.
        intermediate = stored(y / x)
        return f"{y} {x} / {z} +", intermediate + z
    if group == "fraction":
        a, b = sign() * integer(1, 99999), integer(2, 99999)
        c, d = sign() * integer(1, 99999), integer(2, 99999)
        op = pick(tuple(BINARY))
        return f"{a}/{b} {c}/{d} {op}", BINARY[op](Fraction(a, b), Fraction(c, d))
    if group == "upper_tail":
        op = pick(("utpn", "utpc", "utpt", "utpf"))
        n, d = integer(1, 100), integer(1, 100)
        x = sign() * integer(1, 60)
        if op == "utpn":
            return f"{n} {d} {x} utpn", mp.erfc((x - n) / mp.sqrt(2*d)) / 2
        if op == "utpc":
            return f"{n} {abs(x)} utpc", mp.gammainc(n/2, abs(x)/2, mp.inf, regularized=True)
        if op == "utpt":
            half = mp.betainc(n/2, 0.5, 0, mp.mpf(n)/(n+x*x), regularized=True) / 2
            return f"{n} {x} utpt", half if x > 0 else 1 - half
        z = mp.mpf(d)/(d + n*abs(x))
        return f"{n} {d} {abs(x)} utpf", mp.betainc(d/2, n/2, 0, z, regularized=True)
    if group == "curve_fit":
        # Noisy positive pairs with both increasing and decreasing trends.
        rows = [(i, 10*i + integer(1, 9)) for i in range(1, integer(5, 11))]
        if sign() < 0:
            rows = [(i, rows[-i][1]) for i, _ in rows]
        model = pick(("expfit", "logfit", "pwrfit"))
        op = pick(("lr", "lr drop", "corr", "cov", "predx", "predy"))
        log_x, log_y = model != "expfit", model != "logfit"
        x = [mp.log(i) if log_x else mp.mpf(i) for i, _ in rows]
        y = [mp.log(j) if log_y else mp.mpf(j) for _, j in rows]
        mx, my = mp.fsum(x) / len(x), mp.fsum(y) / len(y)
        xx = mp.fsum((a - mx)**2 for a in x)
        yy = mp.fsum((b - my)**2 for b in y)
        xy = mp.fsum((a - mx)*(b - my) for a, b in zip(x, y))
        slope = xy / xx
        intercept = my - slope * mx
        values = {"lr": slope, "lr drop": mp.exp(intercept) if log_y else intercept,
                  "corr": xy / mp.sqrt(xx*yy), "cov": xy / (len(x) - 1)}
        matrix = "".join(f"[{i} {j}]" for i, j in rows)
        line = f"[{matrix}] stosig {model}"
        if op in values:
            return f"{line} {op}", values[op]
        if op == "predy":
            fitted = intercept + slope * (mp.log(3) if log_x else 3)
            return f"{line} 3 predy", mp.exp(fitted) if log_y else fitted
        inverse = ((mp.log(35) if log_y else 35) - intercept) / slope
        return f"{line} 35 predx", mp.exp(inverse) if log_x else inverse
    if group == "statistics":
        offset = pick((0, 10**integer(20, 60)))
        data = [offset + integer(-999, 999) for _ in range(integer(2, 12))]
        n = len(data)
        mean = D(sum(data)) / n
        op = pick(("mean", "tot", "var", "pvar", "sdev", "psdev", "median", "minsig", "maxsig",
                   "corr", "cov", "lr", "lr drop", "predx", "predy"))
        if op in ("corr", "cov", "lr", "lr drop", "predx", "predy"):
            other = [integer(-999, 999) - offset for _ in data]
            rows = "".join(f"[{a} 0 {b}]" for a, b in zip(data, other))
            line = f"[{rows}] stosig 3 1 colsig {op}"
            # Pairwise differences avoid subtracting raw moments or rounding means.
            pairs = [(a - data[j], b - other[j]) for i, (a, b) in enumerate(zip(data, other))
                     for j in range(i)]
            xy = D(sum(a*b for a, b in pairs))
            if op == "cov":
                return line, xy / (n * (n - 1))
            xx = sum(b*b for a, b in pairs)  # Independent column 3.
            if op == "corr":
                scale = D(sum(a*a for a, b in pairs) * xx)
                return line, xy / scale.sqrt() if scale else "Undefined result"
            query = integer(-999, 999)
            if op in ("predx", "predy"):
                line = f"[{rows}] stosig 3 1 colsig {query} {op}"
            if not xx:
                return line, "Singular fit"
            slope = Fraction(int(xy), xx)
            intercept = (sum(data) - slope * sum(other)) / n
            if op == "predx":
                if not slope:
                    return line, "Division by zero"
                result = (query - intercept) / slope
            elif op == "predy":
                result = intercept + slope * query
            else:
                result = slope if op == "lr" else intercept
            return line, D(result.numerator) / result.denominator
        # Two-pass centered variance, independent of the engine's raw moments.
        variance = sum((D(x) - mean)**2 for x in data) / (n - int(op in ("var", "sdev")))
        result = {"mean": mean, "tot": D(sum(data)), "median": statistics.median(map(D, data)),
                  "minsig": D(min(data)), "maxsig": D(max(data))}.get(op, variance)
        if op.endswith("sdev"):
            result = result.sqrt()
        return " ".join(f"{x} sig+" for x in data) + " " + op, result
    if group == "root":
        y = abs(decimal(500))
        if pick((True, False)):
            return f"{y} sqrt", y.sqrt()
        n = integer(2, 17)
        if n % 2:
            y *= sign()
        return f"{y} {n} root", (-1 if y < 0 else 1) * mp.root(str(abs(y)), n)
    if group == "power":
        y = abs(decimal(5))
        x = D(sign() * integer(1, 9999)).scaleb(-2)
        return f"{y} {x} ^", mp.power(str(y), str(x))
    if group == "log":
        x = pick((abs(decimal(800)), D(1) + D(sign()).scaleb(-integer(2, 62))))
        op = pick(("ln", "log"))
        return f"{x} {op}", x.ln() if op == "ln" else x.log10()
    if group == "exp":
        x = D(integer(-2400000, 2400000)).scaleb(-2)
        return f"{x} exp", x.exp()
    if group in ("trig", "pole"):
        if group == "pole":
            mode, quarter = pick((("deg", 90), ("grad", 100)))
            x = D(quarter * sign()) + D(sign()).scaleb(-integer(1, 60))
            op = "tan"
        else:
            mode = pick(("deg", "grad", "rad"))
            x = decimal(4)
            op = pick(("sin", "cos", "tan"))
        angle = mp.mpf(str(x))
        if mode != "rad":
            angle *= mp.pi / (180 if mode == "deg" else 200)
        return f"{mode} {x} {op}", getattr(mp, op)(angle)
    if group == "inverse":
        x = sign() * (D(1) + D(sign()).scaleb(-integer(1, 62)))
        op = pick(("asin", "acos"))
        result = "ASIN and ACOS require |x| ≤ 1" if abs(x) > 1 else getattr(mp, op)(str(x))
        return f"rad {x} {op}", result
    if group == "hyperbolic":
        x = D(integer(-100000, 100000)).scaleb(-3)
        op = pick(("sinh", "cosh", "tanh", "asinh"))
        return f"{x} {op}", getattr(mp, op)(str(x))
    if group == "factorial":
        n = integer(0, 400)
        return f"{n} fact", D(math.factorial(n))
    if group == "domain":
        x = -abs(decimal())
        return f"{x} sqrt", "Square root of negative number"
    raise ValueError(group)


def reference(seed, index, digits=250):
    with localcontext() as ctx, mp.workdps(digits):
        ctx.prec = digits
        if index <= len(BOUNDARIES):
            line, result = list(BOUNDARIES.items())[index - 1]
        else:
            group = GROUPS[(index - len(BOUNDARIES) - 1) % len(GROUPS)]
            line, result = calculate(group, random.Random(f"{seed}:{index}"))
        return line, stored(result)


def compare(expected, actual):
    if isinstance(expected, tuple):
        parts = actual[1:-1].split(",")
        if not actual.startswith("(") or not actual.endswith(")") or len(parts) != 2:
            return "missing complex pair"
        return compare(expected[0], parts[0]) or compare(expected[1], parts[1])
    if isinstance(expected, str):
        return None if expected == actual else "error or fraction mismatch"
    try:
        value = D(actual)
    except InvalidOperation:
        return "unexpected error or non-decimal result"
    if value == expected:
        return None
    if value.is_finite() and expected and abs(value - expected) == D(1).scaleb(expected.adjusted() - 63):
        return "one last-place unit"
    return "value mismatch"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--seed", type=int, help="random seed (generated if omitted)")
    size = parser.add_mutually_exclusive_group()
    size.add_argument("--extended", action="store_const", dest="count", const=100000)
    size.add_argument("--stress", action="store_const", dest="count", const=1000000)
    size.add_argument("--count", type=int, help="number of calculations (default 10000)")
    size.add_argument("--case", type=int, help="run one numbered case from the specified seed")
    args = parser.parse_args()
    if args.seed is None:
        if args.case is not None:
            parser.error("--case requires --seed")
        args.seed = secrets.randbits(64)
    if args.case is not None and args.case < 1:
        parser.error("case numbers start at 1")
    first = args.case or 1
    count = 1 if args.case else (10000 if args.count is None else args.count)
    if count < 1:
        parser.error("count must be positive")
    print(f"Seed {args.seed}, {count} cases, mpmath {mp.__version__} (python)", flush=True)
    start = time.monotonic()
    failures = 0
    suffix = f"-case-{first}" if args.case else ""
    report = Path(f"build/numeric-{args.seed}{suffix}-failures.jsonl")
    with report.open("w") as log:
        for begin in range(first, first + count, 1000):
            batch = range(begin, min(begin + 1000, first + count))
            cases = [reference(args.seed, i) for i in batch]
            lines = "".join(line + "\n" for line, _ in cases)
            try:
                proc = subprocess.run(["build/omarpn_numeric"], input=lines, text=True,
                                      stdout=subprocess.PIPE, timeout=30)
                output = proc.stdout.splitlines()
                status = f"driver exit {proc.returncode}"
            except subprocess.TimeoutExpired as exc:
                output = (exc.stdout or b"").decode().splitlines()
                status = "driver timeout"
                proc = None
            if len(output) > len(cases) or (len(output) == len(cases) and (not proc or proc.returncode)):
                sys.exit(f"{status} after case {batch[-1]} with {len(output)} responses")
            for pos, (line, expected) in enumerate(cases):
                i = begin + pos
                actual = output[pos] if pos < len(output) else status
                issue = compare(expected, actual)
                if issue:
                    retry_line, retry = reference(args.seed, i, 500)
                    if retry_line != line or retry != expected:
                        issue = f"unstable reference at 500 digits ({retry})"
                    failure = dict(seed=args.seed, case=i, input=line, expected=str(expected),
                                   actual=actual, issue=issue)
                    print(json.dumps(failure, ensure_ascii=False), file=log, flush=True)
                    failures += 1
                    if failures <= 5:
                        print(f"{issue}: {line}\n  expected {expected}\n  actual   {actual}\n"
                              f"  bin/numeric-test --seed {args.seed} --case {i}", file=sys.stderr)
                    if pos >= len(output):
                        sys.exit(f"{status} at case {i}. See {report}")
                elif args.case:
                    print(f"{line} → {actual}")
    print(f"{count - failures} passed, {failures} failed in {time.monotonic() - start:.2f}s")
    if failures:
        sys.exit(f"Failures recorded in {report}")
    report.unlink()


if __name__ == "__main__":
    main()
