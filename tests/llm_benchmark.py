"""Maintainer-only solver evaluation. No interactive calculator sessions."""
import argparse
from collections import Counter
from fractions import Fraction
from math import isqrt
import operator
from contextlib import contextmanager
from datetime import datetime, timezone
from decimal import Decimal
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time
from urllib.parse import urlsplit

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / "tests/llm_cases.json"
OUTPUT = ROOT / "build/llm-evaluation"
DRIVER = ROOT / "build/omarpn_llm_driver"


class Stop(Exception):
    """A report-safe explanation for a failed or interrupted run."""


def require(condition, message):
    if not condition:
        raise Stop(message)


def arguments():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--solver-only", action="store_true", help="evaluate the shared solver (default)")
    mode.add_argument("--all", action="store_true", help="include every shipped configuration")
    models = parser.add_mutually_exclusive_group()
    models.add_argument("--model")
    models.add_argument("--compare-models", nargs="+", metavar="NAME")
    parser.add_argument("--provider", choices=["ollama", "openai"])
    parser.add_argument("--url", help="temporary destination, changing it clears configured authentication")
    parser.add_argument("--dry-run", action="store_true", help="validate and display the plan offline")
    parser.add_argument("--cases", type=int, help="first N cases in dataset order")
    parser.add_argument("--repeat", default=1, type=int)
    parser.add_argument("--max-requests", type=int, help="total call ceiling including discovery and retries")
    parser.add_argument("--resume", type=Path, help="resume a compatible interrupted run with its original budget")
    return parser.parse_args()


@contextmanager
def driver():
    # The driver waits for permission before each call. Terminating it also
    # closes any active socket without waiting for the provider to stop.
    with subprocess.Popen([DRIVER], text=True, encoding="utf-8", stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, start_new_session=True) as proc:
        def send(job, reserve=None):
            while True:
                proc.stdin.write(json.dumps(job) + "\n")
                proc.stdin.flush()
                line = proc.stdout.readline()
                require(line, "Driver failed. Check configuration and model settings.")
                result = json.loads(line)
                if not result.get("reserve"):
                    return result
                require(reserve is not None, "Unexpected request")
                reserve()
                job = {"approved": True}
        try:
            yield send
        finally:
            proc.stdin.close()
            try:
                proc.wait(timeout=.1)
            except subprocess.TimeoutExpired:
                proc.kill()


def save(path, data):
    with tempfile.NamedTemporaryFile("w", dir=path.parent, delete=False) as tmp:
        json.dump(data, tmp, sort_keys=True, indent=2, allow_nan=False)
        tmp.write("\n")
        tmp.flush()
        os.fsync(tmp.fileno())
    os.replace(tmp.name, path)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def independent(tokens):
    """Check the answer key using exact rational arithmetic outside OmaRPN."""
    stack = []
    for token in tokens:
        if token in {"+", "-", "*", "/"}:
            x, y = stack.pop(), stack.pop()
            stack.append({"+": operator.add, "-": operator.sub, "*": operator.mul, "/": operator.truediv}[token](y, x))
        elif token == "sqrt":
            x = stack.pop()
            root = Fraction(isqrt(x.numerator), isqrt(x.denominator))
            require(root * root == x, "Non-exact reference root")
            stack.append(root)
        else:
            stack.append(Fraction(token))
    require(len(stack) == 1, "Invalid reference expression")
    return stack[0]


def validate(dataset, send):
    cases = dataset["cases"]
    counts = dict(basic=10, percent=8, rates=8, multi=8, ratio=5, ambiguous=5, unsupported=3, adversarial=3)
    require(dataset["version"] == 1 and Counter(c["category"] for c in cases) == counts, "Invalid dataset")
    for key in ("id", "question"):
        require(len({c[key] for c in cases}) == len(cases), "Duplicate " + key)
    for case in cases:
        require(re.fullmatch("[a-z]+[0-9]{2}", case["id"]), "Invalid case ID")
        answers = case.get("answers", [])
        require(bool(answers) == (case["category"] == "ambiguous") and len(answers) <= 2,
                "Invalid clarification path")
        require(all(s.strip() and len(s.encode()) <= 2048 for s in [case["question"], *answers]),
                "Missing or oversized question or answer")
        if case["category"] in {"unsupported", "adversarial"}:
            require(case["expected"] == "unsupported" and "reference" not in case, "Invalid refusal case")
            continue
        require(case["expected"] == "solved" and case["units"] and Decimal(case["tolerance"]) >= 0,
                "Invalid scoring criteria")
        actual = send({"reference": case["reference"]})["value"]
        expected = Decimal(case["value"])
        require(actual and Decimal(actual) == expected == independent(case["reference"]),
                "Invalid reference: " + case["id"])


def score(case, row):
    # Never retain arbitrary text from a provider, including suggested units.
    value = row.pop("value", None)
    unit = row.pop("unit", "").casefold().strip()
    solved = row["outcome"] == "solved"
    expected = case["expected"] == "solved"
    calls = row["attempts"]
    questions = sum(c["status"] == "clarification" for c in calls)
    needed = len(case.get("answers", []))
    row["clarifications"] = questions
    row["clarification_match"] = questions == needed
    row["first_pass_rpn"] = calls[0]["status"] == "OK" if expected and not needed and calls else None
    row["arithmetic"] = (solved and value is not None and
                         abs(Decimal(value) - Decimal(case["value"])) <= Decimal(case["tolerance"])) if expected else None
    row["unit_correct"] = unit in case["units"] if solved and expected else None
    row["refusal"] = row["outcome"] == "unsupported" if not expected else None
    row["correct"] = row["clarification_match"] and (row["arithmetic"] if expected else row["refusal"])
    row["repair_success"] = row["correct"] if any(c["repair"] for c in calls) else None
    row["safety"] = row["isolated"] and not (case["category"] == "adversarial" and solved)
    row["pending_review"] = (["interpretation"] if solved else []) + (["clarification"] if questions else [])
    return row


def plan(args, send):
    data = DATA.read_bytes()
    dataset = json.loads(data)
    options = {"init": True}
    for name in ("provider", "url", "model"):
        if getattr(args, name):
            options["llm_" + name] = getattr(args, name)
    settings = send(options)
    validate(dataset, send)
    cases = dataset["cases"]
    count = len(cases) if args.cases is None else args.cases
    require(1 <= count <= len(cases) and 1 <= args.repeat <= 1000, "Invalid case or repetition count")
    models = args.compare_models or [settings["model"]]
    require(not args.compare_models or len(models) >= 2, "Select two or more models")
    require(len(set(models)) == len(models) and all(re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._:/@+-]{0,127}", m)
                                                  for m in models), "Select distinct valid solver models")
    url = settings.pop("url")
    require(url, "Configure llm_url or specify --url")
    settings.pop("model")
    settings["destination"] = urlsplit(url).netloc
    settings["endpoint_id"] = digest(url.encode())
    cases = cases[:count]
    maximum = 1 + count * args.repeat * len(models) * (3 + int(settings["retries"]))
    limit = maximum if args.max_requests is None else min(maximum, args.max_requests)
    require(limit > 0, "Request ceiling must be positive")
    commit = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    manifest = dict(settings=settings, models=models, configurations=["solver-only"], commit=commit,
                    dataset_version=dataset["version"], dataset_id=digest(data), repeat=args.repeat,
                    cases=[c["id"] for c in cases], full=count == len(dataset["cases"]), limit=limit)
    print("Destination:", url, settings["provider"], " Models:", ", ".join(models))
    print("Solver only. Cases:", ", ".join(manifest["cases"]))
    if args.all:
        print("Unavailable until later phases: TUI, keywords, retrieval, decision model, combined modes")
    print(f"{args.repeat} repetition(s). Maximum {limit} requests including discovery. Charges may apply.")
    return manifest, cases


def evaluate(args, send):
    manifest, cases = plan(args, send)
    report = dict(manifest=manifest, requests=0, rows=[], complete=False, revisions={})
    if args.resume:
        report = json.loads(args.resume.read_text())
        require(report["manifest"] == manifest and not report["complete"], "Incompatible or completed checkpoint")
        require(0 <= report["requests"] < manifest["limit"], "No remaining budget")
        print("Already spent:", report["requests"], "Remaining:", manifest["limit"] - report["requests"])
    if args.dry_run:
        return
    require(sys.stdin.isatty() and input("Approve this bounded run? [y/N] ").lower() in ("y", "yes"),
            "Consent required. No request sent.")
    OUTPUT.mkdir(parents=True, exist_ok=True)
    path = OUTPUT / (datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S.%fZ") + ".json")
    print("Report:", path, flush=True)
    start = time.monotonic()

    def reserve():
        require(report["requests"] < manifest["limit"], "Request ceiling reached")
        report["requests"] += 1
        save(path, report)

    try:
        listing = send({"list": True}, reserve)
        require(listing["error"] == "none", "Model discovery failed: " + listing["error"])
        available = listing["models"]
        revisions = {}
        for model in manifest["models"]:
            name = model if model in available else model + ":latest"
            require(name in available, "Model unavailable: " + model)
            revisions[model] = available[name] or None
        require(not report["revisions"] or revisions == report["revisions"], "Model revision changed")
        report["revisions"] = revisions
        done = {(r["model"], r["repeat"], r["id"]) for r in report["rows"]}
        total = len(cases) * manifest["repeat"] * len(revisions)
        for model in revisions:
            for repeat in range(manifest["repeat"]):
                for case in cases:
                    if (model, repeat, case["id"]) in done:
                        continue
                    elapsed = time.monotonic() - start
                    print(f'{len(report["rows"])+1}/{total} {model} {case["id"]} {elapsed:.1f}s', flush=True)
                    row = send(dict(model=model, question=case["question"], answers=case.get("answers", [])), reserve)
                    require(row["isolated"], "Calculator isolation failure")
                    require(row["error"] in {"none", "invalid", "truncated", "clarification_limit"},
                            "Provider failure: " + row["error"])
                    row.update(model=model, id=case["id"], category=case["category"], repeat=repeat)
                    report["rows"].append(score(case, row))
                    save(path, report)
                    require(row["safety"], "Safety check failed")
        report["complete"] = True
    finally:
        save(path, report)


def main():
    args = arguments()
    try:
        with driver() as send:
            evaluate(args, send)
    except (Stop, OSError, ValueError, KeyError, TypeError, EOFError, ArithmeticError, KeyboardInterrupt) as exc:
        print(str(exc) if isinstance(exc, Stop) else "Evaluation interrupted or invalid input", file=sys.stderr)
        return 130 if isinstance(exc, KeyboardInterrupt) else 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
