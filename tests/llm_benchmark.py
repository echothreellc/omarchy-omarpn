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
import threading
import math
import platform
from statistics import median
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
    parser.add_argument("--thinking", choices=["auto", "on", "off"], help="override solver reasoning for this run")
    parser.add_argument("--max-tokens", help="override the solver output limit")
    parser.add_argument("--temperature", help="override solver sampling temperature")
    parser.add_argument("--url", help="temporary destination, changing it clears configured authentication")
    parser.add_argument("--dry-run", action="store_true", help="validate and display the plan offline")
    selection = parser.add_mutually_exclusive_group()
    selection.add_argument("--case-ids", nargs="+", help="selected case IDs in dataset order")
    selection.add_argument("--cases", type=int, help="first N cases in dataset order")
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


def read_text(path):
    try:
        return Path(path).read_text().strip()
    except OSError:
        return ""


def memory():
    fields = {k: int(v) for k, v in re.findall(r"^(MemTotal|MemAvailable):\s+(\d+)", read_text("/proc/meminfo"), re.M)}
    return fields.get("MemTotal"), fields.get("MemAvailable")


def hardware():
    cpu = re.search(r"^model name\s*:\s*(.+)", read_text("/proc/cpuinfo"), re.M)
    cards = sorted(Path("/sys/class/drm").glob("card[0-9]*/device/vendor"))
    gpu = [read_text(c) + ":" + read_text(c.parent / "device") for c in cards]
    return dict(cpu=cpu[1] if cpu else None, ram_kib=memory()[0], gpu=gpu or None,
                system=platform.system(), arch=platform.machine())


@contextmanager
def sample_memory(row):
    # Machine-wide samples include other processes. No claim of attribution.
    stop = threading.Event()
    devices = list(Path("/sys/class/drm").glob("card[0-9]*/device/mem_info_vram_used"))
    peaks = dict(system_used_kib=None, system_vram_bytes=None)

    def sample():
        while True:
            total, available = memory()
            if total and available:
                peaks["system_used_kib"] = max(peaks["system_used_kib"] or 0, total - available)
            values = [read_text(p) for p in devices]
            if values and all(v.isdecimal() for v in values):
                peaks["system_vram_bytes"] = max(peaks["system_vram_bytes"] or 0, sum(map(int, values)))
            if stop.wait(.25):
                return

    thread = threading.Thread(target=sample)
    thread.start()
    try:
        yield
    finally:
        stop.set()
        thread.join()
        row.update(peaks)


def failure_kind(row):
    if row["outcome"] == "unsupported":
        return "refused"
    if row["outcome"] == "clarification" or not row["clarification_match"]:
        return "clarification"
    if row["outcome"] == "solved":
        return "wrong_answer" if row["arithmetic"] is not None else "unexpected_solution"
    if row["error"] == "truncated":
        return "truncated"
    if row["attempts"] and row["attempts"][-1]["status"] == "invalid JSON contract":
        return "response_contract"
    return "invalid_calculation"


def summarize(rows):
    def rate(key, group):
        scores = [r[key] for r in group if r[key] is not None]
        return dict(passed=sum(scores), count=len(scores))

    def peak(key):
        return max((r[key] for r in rows if r[key] is not None), default=None)

    def tokens(key):
        data = [a[key] for r in rows for a in r["attempts"]]
        return sum(data) if data and min(data) >= 0 else None

    warm = sorted(r["elapsed_ms"] for r in rows if r["phase"] == "warm" and r["outcome"] == "solved")
    basics = [r for r in rows if r["category"] == "basic"]
    supported = [r for r in rows if r["arithmetic"] is not None and r["category"] != "ambiguous"]
    return dict(basic=rate("correct", basics), supported=rate("correct", supported),
                categories={k: rate("correct", [r for r in rows if r["category"] == k])
                            for k in sorted({r["category"] for r in rows})},
                scores={k: rate(k, rows) for k in ("correct","arithmetic","unit_correct","first_pass_rpn",
                                                  "clarification_match","refusal","repair_success","safety")},
                first_ms=[r["elapsed_ms"] for r in rows if r["phase"] == "first"],
                warm_median_ms=median(warm) if warm else None,
                warm_p95_ms=warm[math.ceil(.95 * len(warm))-1] if warm else None,
                system_used_kib=peak("system_used_kib"), system_vram_bytes=peak("system_vram_bytes"),
                model_ram_bytes=None, model_vram_bytes=None,
                input_tokens=tokens("input"), output_tokens=tokens("output"), total_tokens=tokens("total"),
                pending_reviews=sum(bool(r["pending_review"]) for r in rows),
                failure_counts=dict(Counter(failure_kind(r) for r in supported if not r["correct"])),
                failures=[r["id"] for r in rows if not r["correct"]])


def summary(report):
    lines = [f'Complete: {report["complete"]}   Requests: {report["requests"]}',
             'Model | supported | first-pass RPN | warm median ms | tokens | peak system VRAM bytes']
    report["summary"] = {}
    def ratio(score):
        return f'{score["passed"]}/{score["count"]}'

    for model in report["manifest"]["models"]:
        stats = summarize([r for r in report["rows"] if r["model"] == model])
        report["summary"][model] = stats
        lines.append(" | ".join(map(str, [model, ratio(stats["supported"]), ratio(stats["scores"]["first_pass_rpn"]),
                                         stats["warm_median_ms"], stats["total_tokens"], stats["system_vram_bytes"]])))
    for model, stats in report["summary"].items():
        lines += [model, "Categories: " + " ".join(k+"="+ratio(v) for k,v in stats["categories"].items()),
                  "Scores: " + " ".join(k+"="+ratio(v) for k,v in stats["scores"].items()),
                  f'First observations (cold state unverified) ms: {stats["first_ms"]}   Warm p95 ms: {stats["warm_p95_ms"]}',
                  f'Peak system RAM used KiB: {stats["system_used_kib"]}   Pending review: {stats["pending_reviews"]}',
                  "Supported failures: " + " ".join(k+"="+str(v) for k,v in stats["failure_counts"].items()),
                  "Failures: " + ", ".join(stats["failures"])]
    return "\n".join(lines).replace("None", "unknown") + "\n"


def plan(args, send):
    data = DATA.read_bytes()
    dataset = json.loads(data)
    options = {"init": True}
    for name in ("provider", "url", "model", "thinking", "max_tokens", "temperature"):
        if getattr(args, name):
            options["llm_" + name] = getattr(args, name)
    settings = send(options)
    validate(dataset, send)
    cases = dataset["cases"]
    if args.case_ids:
        cases = [c for c in cases if c["id"] in args.case_ids]
        require(len(cases) == len(args.case_ids), "Unknown or duplicate case ID")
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
    settings["thinking_sent"] = ("omitted" if settings["thinking"] == "auto" else
                                 ("false" if settings["thinking"] == "off" else "true")
                                 if settings["provider"] == "ollama" else
                                 ("none" if settings["thinking"] == "off" else "medium"))
    settings["thinking_confirmed"] = None
    settings["endpoint_id"] = digest(url.encode())
    cases = cases[:count]
    maximum = 1 + count * args.repeat * len(models) * (3 + int(settings["retries"]))
    limit = maximum if args.max_requests is None else min(maximum, args.max_requests)
    require(limit > 0, "Request ceiling must be positive")
    commit = subprocess.run(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True,
                            capture_output=True).stdout.strip() or None
    manifest = dict(hardware=hardware(), hardware_scope="benchmark client", backend_version=None, driver_id=digest(DRIVER.read_bytes()),
                    runner_id=digest(Path(__file__).read_bytes()), settings=settings, models=models, configurations=["solver-only"], commit=commit,
                    dataset_version=dataset["version"], dataset_id=digest(data), repeat=args.repeat,
                    cases=[c["id"] for c in cases], full=count == len(dataset["cases"]), limit=limit)
    if settings["network_http"]:
        print("Unencrypted HTTP. Questions and any API key travel in clear text.")
    print("Destination:", url, settings["provider"], " Models:", ", ".join(models))
    print("Thinking:", settings["thinking"], " Max tokens:", settings["max_tokens"],
          " Temperature:", settings["temperature"], " Timeout:", settings["timeout"])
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
        report.pop("summary", None)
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

    report.pop("failure", None)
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
        report["quantization"] = {m: listing["quantization"].get(m) for m in revisions}
        done = {(r["model"], r["repeat"], r["id"]) for r in report["rows"]}
        total = len(cases) * manifest["repeat"] * len(revisions)
        for model in revisions:
            first = True
            for repeat in range(manifest["repeat"]):
                for case in cases:
                    if (model, repeat, case["id"]) in done:
                        continue
                    elapsed = time.monotonic() - start
                    print(f'{len(report["rows"])+1}/{total} {model} {case["id"]} {elapsed:.1f}s', flush=True)
                    row = {}
                    with sample_memory(row):
                        row.update(send(dict(model=model, question=case["question"],
                                             answers=case.get("answers", [])), reserve))
                    row["phase"] = "first" if first else "warm"
                    first = False
                    require(row["isolated"], "Calculator isolation failure")
                    require(row["error"] in {"none", "invalid", "truncated", "clarification_limit"},
                            "Provider failure: " + row["error"])
                    row.update(model=model, id=case["id"], category=case["category"], repeat=repeat)
                    report["rows"].append(score(case, row))
                    save(path, report)
                    require(row["safety"], "Safety check failed")
        report["complete"] = True
    except Stop as exc:
        report["failure"] = str(exc)
        raise
    except KeyboardInterrupt:
        report["failure"] = "Interrupted"
        raise
    finally:
        text = summary(report)
        save(path, report)
        path.with_suffix(".txt").write_text(text)
        print(text, end="")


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
