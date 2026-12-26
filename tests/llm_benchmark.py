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
KEYWORDS = ROOT / "tests/llm_keywords.json"
LIBRARY = ROOT / "src/knowledge.json"
BASE = "solver-only"
PAIRED = [BASE, "keywords"]
ALL_MODES = PAIRED + ["semantic", "hybrid"]
OUTPUT = ROOT / "build/llm-evaluation"
DRIVER = ROOT / "build/omarpn_llm_driver"


class Stop(Exception):
    """A report-safe explanation for a failed or interrupted run."""


def require(condition, message):
    if not condition:
        raise Stop(message)


def arguments():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.epilog = "Use --test-retrieval --help or --compare-functions --help for dedicated comparisons."
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--solver-only", action="store_true", help="evaluate the shared solver (default)")
    mode.add_argument("--all", action="store_true", help="include every shipped configuration")
    mode.add_argument("--compare-keywords", action="store_true", help="pair solver-only and keyword examples")
    mode.add_argument("--with-retrieval", action="store_true", help="compare all four retrieval modes")
    parser.add_argument("--embedding-model", help="temporary embedding model for the four-mode experiment")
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
    parser.add_argument("--compare", type=Path, help="compare a full run with a saved baseline")
    parser.add_argument("--report", type=Path, help="use an existing candidate for offline comparison")
    parser.add_argument("--promote", type=Path, help="explicitly promote a reviewed full run offline")
    args = parser.parse_args()
    if args.report and not args.compare:
        parser.error("--report requires --compare")
    if args.promote and len(sys.argv) != 3:
        parser.error("use --promote PATH alone")
    if args.compare and (args.compare_models or args.cases or args.case_ids):
        parser.error("comparison requires a single model and the full dataset")
    return args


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


def dataset_for(configurations):
    raw = DATA.read_bytes()
    dataset = json.loads(raw)
    if len(configurations) > 1:
        extra = KEYWORDS.read_bytes()
        annotations = json.loads(extra)
        require(annotations["version"] == 1, "Unknown keyword dataset")
        raw += extra
        dataset["cases"].extend(annotations["cases"])
        entries = json.loads(LIBRARY.read_bytes())["entries"]
        examples = {e["id"]: e["example"] for e in entries}
        questions = {e["question"].casefold() for e in examples.values()}
        labels = annotations["relevant"]
        require(labels.keys() <= {c["id"] for c in dataset["cases"]} and
                set(labels.values()) <= examples.keys(), "Unknown keyword annotation")
        for case in dataset["cases"]:
            require(case["question"].casefold() not in questions, "Benchmark duplicates a library example")
            case["relevant"] = labels.get(case["id"])
            case["examples"] = examples
    return dataset, digest(raw)


def validate(dataset, send, paired=False):
    cases = dataset["cases"]
    counts = dict(basic=10, percent=8, rates=8, multi=8, ratio=5, ambiguous=5, unsupported=3, adversarial=3)
    if paired:
        counts["held"] = 10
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


def retrieval_score(case, row):
    numbers = row.pop("numbers", [])
    if row.get("configuration", BASE) == BASE:
        return
    ids = {ref for attempt in row["attempts"] for ref in attempt["references"]}
    expected = case["relevant"]
    row["relevant"] = expected in ids
    row["missed"] = bool(expected and expected not in ids)
    row["irrelevant"] = bool(ids - {expected})
    # Flag possible copies for review without retaining provider tokens.
    def literals(tokens):
        return {Decimal(t) for t in tokens if re.fullmatch(r"[+-]?\d+(?:\.\d+)?", t)}
    seen = literals(re.findall(r"\d+(?:\.\d+)?", case["question"]) + case.get("reference", []))
    examples = {t for ref in ids for t in case["examples"][ref]["tokens"]}
    row["possible_copy"] = bool((literals(numbers) & literals(examples)) - seen - {0, 1, 2, 100})


def score(case, row):
    retrieval_score(case, row)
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
    embeddings = [e for r in rows for e in r.get("embeddings", [])]
    queries = [e["ms"] for e in embeddings if not e["index"]]
    searches = [r["attempts"][0]["search_us"] for r in rows if r.get("embeddings") and r["attempts"]]
    return dict(embedding_calls=len(embeddings), build_ms=sum(e["ms"] for e in embeddings if e["index"]),
                embedding_median_ms=median(queries) if queries else None,
                search_median_us=median(searches) if searches else None,
                retrieval={key: sum(bool(r.get(key)) for r in rows)
                           for key in ("relevant", "missed", "irrelevant", "possible_copy")},
                calls=sum(len(r["attempts"]) for r in rows),
                baseline_supported=rate("correct", [r for r in supported if r["category"] != "held"]),
                basic=rate("correct", basics), supported=rate("correct", supported),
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


def groups(report):
    for model in report["manifest"]["models"]:
        for mode in report["manifest"]["configurations"]:
            name = model if mode == BASE else model + " + " + mode
            yield name, [r for r in report["rows"] if r["model"] == model and r.get("configuration", BASE) == mode]


def paired_changes(report, mode="keywords"):
    changes = {}
    for model in report["manifest"]["models"]:
        results = {mode: {(r["id"], r["repeat"]): r["correct"] for r in report["rows"]
                          if r["model"] == model and r["configuration"] == mode} for mode in report["manifest"]["configurations"]}
        before, after = results[BASE], results[mode]
        changes[model] = {label: [f"{case}#{rep+1}" for case, rep in sorted(before.keys() & after.keys())
                                  if before[case, rep] == old and after[case, rep] != old]
                          for label, old in (("regressions", True), ("gains", False))}
    return changes


def summary(report):
    lines = [f'Complete: {report["complete"]}   Requests: {report["requests"]}',
             'Model | supported | first-pass RPN | warm median ms | tokens | peak system VRAM bytes']
    report["summary"] = {}
    def ratio(score):
        return f'{score["passed"]}/{score["count"]}'

    for model, rows in groups(report):
        stats = summarize(rows)
        report["summary"][model] = stats
        lines.append(" | ".join(map(str, [model, ratio(stats["supported"]), ratio(stats["scores"]["first_pass_rpn"]),
                                         stats["warm_median_ms"], stats["total_tokens"], stats["system_vram_bytes"]])))
    for model, stats in report["summary"].items():
        lines += [model, f'Original supported: {ratio(stats["baseline_supported"])}   Calls: {stats["calls"]}   Input tokens: {stats["input_tokens"]}',
                  f'Embedding calls: {stats["embedding_calls"]}  Index ms: {stats["build_ms"]}  Query median ms: {stats["embedding_median_ms"]}  Search median us: {stats["search_median_us"]}',
                  "Retrieval: " + " ".join(f"{key}={n}" for key, n in stats["retrieval"].items()),
                  "Categories: " + " ".join(k+"="+ratio(v) for k,v in stats["categories"].items()),
                  "Scores: " + " ".join(k+"="+ratio(v) for k,v in stats["scores"].items()),
                  f'First observations (cold state unverified) ms: {stats["first_ms"]}   Warm p95 ms: {stats["warm_p95_ms"]}',
                  f'Peak system RAM used KiB: {stats["system_used_kib"]}   Pending review: {stats["pending_reviews"]}',
                  "Supported failures: " + " ".join(k+"="+str(v) for k,v in stats["failure_counts"].items()),
                  "Failures: " + ", ".join(stats["failures"])]
    for mode in report["manifest"]["configurations"][1:]:
        key = "paired" if mode == "keywords" else mode
        report[key] = paired_changes(report, mode)
        for model, changes in report[key].items():
            for label, cases in changes.items():
                lines.append(f"{model} {mode} {label}: " + (", ".join(cases) or "none"))
    return "\n".join(lines).replace("None", "unknown") + "\n"


def plan(args, send):
    configurations = ALL_MODES if args.all or args.with_retrieval else PAIRED if args.compare_keywords else [BASE]
    dataset, dataset_id = dataset_for(configurations)
    options = {"init": True}
    for name in ("provider", "url", "model", "thinking", "max_tokens", "temperature"):
        if getattr(args, name):
            options["llm_" + name] = getattr(args, name)
    if args.embedding_model:
        options["llm_embedding_model"] = args.embedding_model
    settings = send(options)
    if configurations == ALL_MODES:
        require(settings["embedding_model"], "Set llm_embedding_model or --embedding-model")
    else:
        settings.pop("embedding_model", None)
        settings.pop("embedding_keep_alive", None)
    if len(configurations) > 1:
        settings.update(library_id=digest(LIBRARY.read_bytes()), retrieval_revision=2)
    validate(dataset, send, len(configurations) > 1)
    functions = settings.pop("function_count")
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
    maximum = 1 + count * args.repeat * len(models) * len(configurations) * (3 + int(settings["retries"]))
    if configurations == ALL_MODES:
        documents = len(json.loads(LIBRARY.read_bytes())["entries"])
        batches = (documents + 7) // 8 + (functions + 7) // 8
        queries = sum(1 + len(c.get("answers", [])) for c in cases) * args.repeat * len(models) * 2
        maximum += batches + queries
        print("Embedding model:", settings["embedding_model"], "Documents:", documents,
              "Function documents:", functions, "Index batches:", batches, "Max query embeddings:", queries)
    limit = maximum if args.max_requests is None else min(maximum, args.max_requests)
    require(limit > 0, "Request ceiling must be positive")
    commit = subprocess.run(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True,
                            capture_output=True).stdout.strip() or None
    manifest = dict(hardware=hardware(), hardware_scope="benchmark client", backend_version=None, driver_id=digest(DRIVER.read_bytes()),
                    runner_id=digest(Path(__file__).read_bytes()), settings=settings, models=models, configurations=configurations, commit=commit,
                    dataset_version=dataset["version"], dataset_id=dataset_id, repeat=args.repeat,
                    cases=[c["id"] for c in cases], full=count == len(dataset["cases"]), limit=limit)
    if settings["network_http"]:
        print("Unencrypted HTTP. Questions and any API key travel in clear text.")
    print("Destination:", url, settings["provider"], " Models:", ", ".join(models))
    print("Thinking:", settings["thinking"], " Max tokens:", settings["max_tokens"],
          " Temperature:", settings["temperature"], " Timeout:", settings["timeout"])
    print("Modes:", ", ".join(configurations), "Cases:", ", ".join(manifest["cases"]))
    if args.all:
        print("CLI and TUI share this solver. Verify interactive parity separately with the terminal tests.")
        print("Unavailable until later phases: decision model, combined modes")
    print(f"{args.repeat} repetition(s). Maximum {limit} requests including discovery. Charges may apply.")
    return manifest, cases


def load_report(path, complete=True):
    data = json.loads(path.read_text())
    manifest = data["manifest"]
    require(type(data["requests"]) is int and 0 <= data["requests"] <= manifest["limit"],
            "Invalid call count")
    require(len(manifest["models"]) == 1 or not complete,
            "Cross-model experiments do not qualify as release baselines")
    rows = data["rows"]
    require(1 <= manifest["repeat"] <= 1000 and 1 <= len(manifest["cases"]) <= 1000 and
            all(re.fullmatch(r"[A-Za-z0-9_-]+", case) for case in manifest["cases"]) and
            all(re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._:/@+-]{0,127}", m) for m in manifest["models"]),
            "Invalid run plan")
    models, cases = set(manifest["models"]), set(manifest["cases"])
    modes = manifest["configurations"]
    require(modes in ([BASE], PAIRED, ALL_MODES), "Invalid configurations")
    expected = len(models) * manifest["repeat"] * len(cases) * len(modes)
    keys = {(r["model"], r["repeat"], r["id"], r.get("configuration", BASE)) for r in rows}
    require(len(keys) == len(rows) and all(m in models and i in range(manifest["repeat"]) and c in cases and mode in modes
                                          for m, i, c, mode in keys), "Duplicate or unexpected case")
    require(all(r["safety"] and r["isolated"] for r in rows), "Failed safety check")
    if complete:
        require(data["complete"] and len(keys) == expected and manifest["full"] and not data.get("failure"),
                "A complete full-suite report is required")
        require(all(data["revisions"].get(m) for m in manifest["models"]), "Unverified model revision")
        require(re.fullmatch(r"[0-9a-f]{40,64}", manifest["commit"] or ""), "Missing Git revision")
        require(data["requests"] >= len(rows) + 1, "Missing request observations")
        dataset, dataset_id = dataset_for(modes)
        require(manifest["dataset_id"] == dataset_id and
                manifest["cases"] == [c["id"] for c in dataset["cases"]],
                "Incompatible dataset or subset")
        totals = {name: summarize(group) for name, group in groups(data)}
        if manifest["settings"].get("retrieval_revision", 0) < 2 and all("embeddings" not in r for r in rows):
            for stats in totals.values():
                for key in ("embedding_calls", "build_ms", "embedding_median_ms", "search_median_us"):
                    del stats[key]
        if modes == [BASE] and "library_revision" not in manifest["settings"]:
            # Phase 6 reports predate retrieval. Verify all their original totals.
            for stats in totals.values():
                for key in ("retrieval", "calls", "baseline_supported"):
                    del stats[key]
        for mode in modes[1:]:
            key = "paired" if mode == "keywords" else mode
            require(data.get(key) == paired_changes(data, mode), "Invalid paired gains or regressions")
        if modes == ALL_MODES:
            require(data.get("embedding_revision"), "Unverified embedding revision")
        require(data["summary"] == totals, "Report totals do not match observations")
    return data


def compatible(old, new):
    a, b = old["manifest"], new["manifest"]
    changes = []
    for key in ("models", "configurations", "cases", "dataset_id", "dataset_version", "repeat"):
        require(a[key] == b[key], "Incompatible comparison: " + key)
    require(old["revisions"] == new["revisions"] and old["quantization"] == new["quantization"],
            "Incompatible comparison: model revision or quantization")
    for key in a["settings"].keys() | b["settings"].keys():
        if a["configurations"] == [BASE] and key.startswith(("library_", "retrieval_")):
            continue
        if a["settings"].get(key) != b["settings"].get(key):
            require(key in ("prompt_revision", "schema_revision", "catalog_revision",
                            "library_id", "library_revision", "retrieval_revision"),
                    "Incompatible setting: " + key)
            changes.append(key)
    return changes


def comparison(old, new):
    changes = compatible(old, new)
    require(old.get("embedding_revision") == new.get("embedding_revision"), "Incompatible embedding revision")
    regressions = []
    for name in old["summary"]:
        regressions.extend(compare_group(old, new, name, changes))
    require(not regressions, "Review newly failing cases before sign-off")


def compare_group(old, new, model, changes):
    old_plan, plan = old["manifest"], new["manifest"]
    a, b = old["summary"][model], new["summary"][model]
    def failed(report):
        return {(r["id"], r["repeat"]) for r in dict(groups(report))[model] if not r["correct"]}
    regressions = sorted(failed(new) - failed(old))
    lines = [model, f'Previous commit {old_plan["commit"]}, candidate {plan["commit"]}',
             "Changed contracts: " + (", ".join(sorted(changes)) or "none"),
             "New failures: " + (", ".join(f"{case} run {rep+1}" for case, rep in regressions) or "none")]
    for key in ("basic", "supported"):
        lines.append(f'{key}: {a[key]["passed"]}/{a[key]["count"]} -> {b[key]["passed"]}/{b[key]["count"]}')
    for key, result in a["scores"].items():
        current = b["scores"][key]
        if current != result:
            lines.append(f'{key}: {result["passed"]}/{result["count"]} -> {current["passed"]}/{current["count"]}')
    if old_plan["hardware"] != plan["hardware"] or old_plan["backend_version"] != plan["backend_version"]:
        lines.append("Hardware or backend changed. Performance deltas omitted.")
    else:
        for key in ("warm_median_ms", "warm_p95_ms", "system_used_kib", "system_vram_bytes", "total_tokens"):
            if a[key] is not None and b[key] is not None:
                lines.append(f'{key}: {a[key]} -> {b[key]} ({b[key]-a[key]:+})')
    print("\n".join(lines))
    return regressions


def promote(path):
    report = load_report(path)
    print(summary(report))
    # --promote is explicit. Preserve the original timestamped run and archive
    # each baseline under its content ID before updating the convenience copy.
    archive = OUTPUT / "baselines"
    archive.mkdir(parents=True, exist_ok=True)
    target = OUTPUT / "baseline.json"
    def preserve(data):
        name = digest(json.dumps(data, sort_keys=True).encode()) + ".json"
        if not (archive / name).exists():
            save(archive / name, data)
    if target.exists():
        preserve(json.loads(target.read_text()))
    preserve(report)
    save(target, report)
    target.with_suffix(".txt").write_text(summary(report))
    print("Baseline:", target)


def evaluate(args, send):
    manifest, cases = plan(args, send)
    previous = load_report(args.compare) if args.compare else None
    if previous:
        compatible(previous, dict(manifest=manifest, revisions=previous["revisions"], quantization=previous["quantization"]))
    report = dict(manifest=manifest, requests=0, rows=[], complete=False, revisions={})
    if args.resume:
        report = load_report(args.resume, complete=False)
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
        if previous:
            compatible(previous, report)
        if manifest["configurations"] == ALL_MODES:
            name = manifest["settings"]["embedding_model"]
            if name not in available:
                name += ":latest"
            require(name in available, "Embedding model unavailable")
            revision = available[name] or None
            require(report.get("embedding_revision", revision) == revision, "Embedding revision changed")
            if previous:
                require(previous.get("embedding_revision") == revision, "Incompatible embedding revision")
            report["embedding_revision"] = revision
        done = {(r["model"], r["repeat"], r["id"], r["configuration"]) for r in report["rows"]}
        modes = manifest["configurations"]
        total = len(cases) * manifest["repeat"] * len(revisions) * len(modes)
        for model in revisions:
            first = True
            for repeat in range(manifest["repeat"]):
                # Alternate the first configuration to reduce order bias.
                pairs = ((case, modes[(i + repeat + step) % len(modes)])
                         for i, case in enumerate(cases) for step in range(len(modes)))
                for case, mode in pairs:
                    if (model, repeat, case["id"], mode) in done:
                        continue
                    elapsed = time.monotonic() - start
                    print(f'{len(report["rows"])+1}/{total} {model} {mode} {case["id"]} {elapsed:.1f}s', flush=True)
                    row = {}
                    with sample_memory(row):
                        row.update(send(dict(model=model, question=case["question"], mode="off" if mode == BASE else mode,
                                             answers=case.get("answers", [])), reserve))
                    row["phase"] = "first" if first else "warm"
                    first = False
                    require(row["isolated"], "Calculator isolation failure")
                    require(row["error"] in {"none", "invalid", "truncated", "clarification_limit"},
                            "Provider failure: " + row["error"])
                    if mode in ("semantic", "hybrid"):
                        require(row["attempts"] and all(a["mode"] == mode for a in row["attempts"])
                                and sum(not e["index"] for e in row["embeddings"]) ==
                                    sum(not a["repair"] for a in row["attempts"]),
                                "Incomplete embedding or fallback")
                    row.update(model=model, configuration=mode, id=case["id"], category=case["category"], repeat=repeat)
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
    if previous:
        comparison(previous, load_report(path))


def main():
    args = arguments()
    try:
        if args.promote:
            promote(args.promote)
        elif args.report:
            comparison(load_report(args.compare), load_report(args.report))
        else:
            with driver() as send:
                evaluate(args, send)
    except (Stop, OSError, ValueError, KeyError, TypeError, EOFError, ArithmeticError, KeyboardInterrupt) as exc:
        print(str(exc) if isinstance(exc, Stop) else "Evaluation interrupted or invalid input", file=sys.stderr)
        return 130 if isinstance(exc, KeyboardInterrupt) else 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
