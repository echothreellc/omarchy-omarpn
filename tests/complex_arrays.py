"""Compare complex arrays from the CLI with independent high-precision references."""
import json
import random
import subprocess
from pathlib import Path

import mpmath as mp


CLI = Path(__file__).resolve().parents[1] / "build" / "omarpn-cli"


def number(cell):
    if isinstance(cell, dict):
        return mp.mpc(cell["real"], cell["imaginary"])
    return mp.mpf(cell)


def evaluate(expression):
    data = subprocess.check_output([CLI, "--json", expression])
    rows = json.loads(data)["typed"]["rows"]
    for index in range(len(rows)):
        item = rows[str(index)]
        if item["type"] == "matrix":
            yield mp.matrix([[number(x) for x in row] for row in item["values"]])
        elif item["type"] == "vector":
            yield mp.matrix([number(x) for x in item["values"]])
        else:
            yield number(item)


def check_matrix(rng, m, n):
    def cell():
        return f"({rng.randint(-8, 8)},{rng.randint(-7, 6)})"

    literal = "[" + "".join("[" + " ".join(cell() for _ in range(n)) + "]" for _ in range(m)) + "]"
    a, = evaluate(literal)
    checks = 0

    def check(name, actual, expected):
        nonlocal checks
        error = mp.norm(actual - expected)
        # These small integer fixtures leave six guard digits for accumulated rounding.
        if not error < mp.mpf("1e-58"):
            raise AssertionError(f"{literal} {name} error {error}")
        checks += 1

    u, vh, s = evaluate(literal + " svd")
    check("singular values", s, mp.svd(a, compute_uv=False))
    check("left singular vectors", u.H * u, mp.eye(m))
    check("right singular vectors", vh * vh.H, mp.eye(n))
    check("svd", u[:, :len(s)] * mp.diag(s) * vh[:len(s), :], a)
    q, r, p = evaluate(literal + " qr")
    check("qr", q * r, a * p)
    check("qr unitary", q.H * q, mp.eye(m))
    l, q, p = evaluate(literal + " lq")
    check("lq", l * q, p * a)
    check("lq unitary", q * q.H, mp.eye(n))
    b = mp.matrix(list(range(1, m + 1)))
    rhs = "[" + " ".join(map(str, range(1, m + 1))) + "] "
    x, = evaluate(rhs + literal + " lsq")
    # These seeded cases have full row or column rank.
    reference = mp.inverse(a.H * a) * a.H * b if m >= n else a.H * mp.inverse(a * a.H) * b
    check("least squares", x, reference)
    if m == n:
        d, = evaluate(literal + " det")
        check("determinant", d, mp.det(a))
        inv, = evaluate(literal + " inv")
        check("inverse", inv, mp.inverse(a))
        x, = evaluate(rhs + literal + " /")
        check("solve", x, mp.lu_solve(a, b))
        q, t = evaluate(literal + " schur")
        check("schur", q * t * q.H, a)
        check("schur unitary", q.H * q, mp.eye(n))
        v, d = evaluate(literal + " egv")
        check("eigenpairs", a * v, v * mp.diag(d))
        l, u, p = evaluate(literal + " lu")
        check("lu", l * u, p * a)
    return checks


if __name__ == "__main__":
    mp.mp.dps = 85
    rng = random.Random(721)
    shapes = [(2, 2), (3, 3), (4, 4), (5, 5), (6, 6), (4, 2), (3, 5)]
    total = sum(check_matrix(rng, m, n) for m, n in shapes * 3)
    print(f"{total} complex array checks passed")
