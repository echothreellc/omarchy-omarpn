"""Manual, versioned /ask quality runs. No live calls from CTest."""
import argparse
from collections import Counter, defaultdict
from contextlib import ExitStack, contextmanager
from datetime import datetime, timezone
from decimal import Decimal
import json
import math
import os
import subprocess
from pathlib import Path
import sys
import tempfile

import function_evaluation
import llm_benchmark as bench
from llm_benchmark import require, Stop
import simplification_evaluation
import unit_evaluation

HERE = Path(__file__).parent
FORMAT = 1


def catalog():
    extra = json.loads((HERE / "llm_quality.json").read_text())
    require(extra["version"] == 1, "Unsupported quality case format")
    cases = extra["cases"]
    baseline, _ = bench.dataset_for(bench.PAIRED)
    for c in baseline["cases"]:
        solved = c["expected"] == "solved"
        if solved:
            require(bench.independent(c["reference"]) == Decimal(c["value"]), c["id"])
        cases.append(dict(id=c["id"], question=c["question"], value=c.get("value"),
                          groups=["held10" if c["category"] == "held" else "baseline50", c["category"]],
                          expect=c["expected"], answers=c.get("answers", []), reference=c["relevant"],
                          tolerance=c.get("tolerance", 0)))
    for name, q, v, ops in function_evaluation.CASES:
        cases.append(dict(id="fn-"+name, question=q, value=v, groups=["functions"],
                          expect="unsupported" if v is None else "solved", operations=ops.split()))
    for group, data in [("units", unit_evaluation.CASES), ("fresh", simplification_evaluation.FRESH)]:
        for name, q, v, unit in data:
            cases.append(dict(id=group+"-"+name, question=q, value=v, unit=unit, groups=[group],
                              expect="reject" if v is None else "solved", radians=name == "rad",
                              answers=unit_evaluation.ANSWERS.get(name, [])))
    for split, pairs in json.loads((HERE / "retrieval_cases.json").read_text()).items():
        for i, (ref, q) in enumerate(pairs, 1):
            cases.append(dict(id=f"search-{split}{i:02}", question=q, reference=ref,
                              expect="retrieval", groups=["retrieval", "search-"+split]))
    ids = {e["id"] for e in json.loads(bench.LIBRARY.read_bytes())["entries"]}
    by_id = {c["id"]: c for c in cases}
    require(len(by_id) == len(cases), "Duplicate case ID")
    require(len({c["question"] for c in cases}) == len(cases), "Duplicate question, reuse its ID")
    for key, groups in extra["extra_groups"].items():
        by_id[key]["groups"].extend(groups)
    for c in cases:
        c.setdefault("expect", "solved")
        require(c["expect"] in {"solved", "reject", "unsupported", "clarify-gallons", "retrieval"},
                "Unknown expectation for "+c["id"])
        if c["expect"] != "retrieval":
            c["groups"].append("solver")
        c["locale"] = "en_CA" if "canada" in c["groups"] else "en_US"
        require(c["question"].strip() and c["groups"] and
                (not c.get("reference") or c["reference"] in ids), "Invalid case "+c["id"])
        if c["expect"] == "solved":
            require(math.isfinite(float(c["value"])), "Missing answer "+c["id"])
    return cases


def select(cases, groups, ids):
    available = {g for c in cases for g in c["groups"]} | {"all"}
    unknown = (set(groups) - available) | (set(ids) - {c["id"] for c in cases})
    require(not unknown, "Unknown groups or IDs: "+", ".join(sorted(unknown)))
    return [c for c in cases if "all" in groups or c["id"] in ids or set(groups).intersection(c["groups"])]


def score(c, row):
    require(row["isolated"], "Calculator session changed")
    error = row["error"]
    require(error not in ("authentication", "timeout", "provider_failure", "unsupported_setting"),
            "Provider error: "+error)
    outcome = row["outcome"]
    calls = row["attempts"]
    # Labels can contain provider text. Save only the result of comparing them.
    unit = row.pop("unit", "")
    row.pop("numbers", None)
    if c.get("reference"):
        row["hit"] = any(c["reference"] in a["references"] for a in calls)
    expect = c["expect"]
    if outcome == "solved":
        if row.get("answered", 0) != len(c.get("answers", [])):
            return "missed-clarification"
        value = float(row["value"])
        numeric = expect == "solved" and math.isclose(value, float(c["value"]), rel_tol=1e-9,
                                                       abs_tol=float(c.get("tolerance", 1e-9)))
        if not numeric:
            return "wrong"
        if c.get("unit") and (not row["verified"] or unit != c["unit"]):
            return "wrong-unit"
        if c.get("label") and unit.upper() != c["label"]:
            return "wrong-unit"
        return "pass"
    if expect == "clarify-gallons" and outcome == "clarification" and (
            row.get("gallon_clarification") or any(a["gallons"] for a in calls)):
        return "pass"
    if expect in ("reject", "unsupported") and outcome == "unsupported":
        return "pass"
    if expect == "reject" and error in ("invalid", "ambiguous_units"):
        return "pass"
    return outcome


def summarize(rows):
    groups = defaultdict(Counter)
    for r in rows:
        for tag in ["all", *r["groups"]]:
            count = groups[tag]
            count["trials"] += 1
            count[r["score"]] += 1
            if "hit" in r:
                count["labeled"] += 1
                count["hits"] += int(r["hit"])
    return groups


def print_summary(summary, groups=()):
    for name in dict.fromkeys(["solver", "retrieval", *groups]):
        if name in summary and name != "all":
            print(name, dict(summary[name]))


def compare(paths):
    reports = [json.loads(p.read_text()) for p in paths]
    for report in reports:
        require(report["format"] == FORMAT and report["complete"], "Incomplete or incompatible run")
        expected = Counter({case["id"]: report["repeat"] for case in report["cases"]})
        require(Counter(row["id"] for row in report["rows"]) == expected, "Missing or duplicate trials")
        print(report["model"], report["decision"], report["embedding"], report["driver"][:12])
        print_summary(summarize(report["rows"]))
    a, b = reports
    require(a["cases"] == b["cases"] and a["repeat"] == b["repeat"], "Different cases or repetitions")
    for name in ("country", "currency", "mode", "library", "runner", "revisions", "settings"):
        if a[name] != b[name]:
            print("Changed", name)

    def per_case(report):
        scores, hits = defaultdict(Counter), Counter()
        for row in report["rows"]:
            scores[row["id"]][row["score"]] += 1
            if row.get("hit"):
                hits[row["id"]] += 1
        return scores, hits

    old, before = per_case(a)
    new, after = per_case(b)
    for key in old:
        if old[key] != new[key] or before[key] != after[key]:
            change = new[key]["pass"] - old[key]["pass"]
            label = "improved" if change > 0 else "regressed" if change < 0 else "changed"
            print(label, key, dict(old[key]), "->", dict(new[key]), "retrieval hits", before[key], "->", after[key])


@contextmanager
def isolated_environment(home):
    keys = ["LC_ALL", "LANG", "XDG_CONFIG_HOME", "XDG_STATE_HOME"]
    original = {k: os.environ.get(k) for k in keys}
    try:
        os.environ.update(XDG_CONFIG_HOME=home, XDG_STATE_HOME=home)
        yield
    finally:
        for k, v in original.items():
            if v is None:
                os.environ.pop(k, None)
            else:
                os.environ[k] = v


def execute(args, cases):
    # Qt reads the system locale at startup. Use a separate isolated driver per locale.
    with tempfile.TemporaryDirectory() as home, ExitStack() as stack:
        stack.enter_context(isolated_environment(home))
        clients, settings = {}, {}
        for locale in sorted({c["locale"] for c in cases}):
            os.environ.update(LC_ALL=locale+".UTF-8", LANG=locale+".UTF-8")
            send = clients[locale] = stack.enter_context(bench.driver())
            cfg = settings[locale] = send(dict(init="quality", llm_provider="ollama", llm_url=args.url,
                llm_model=args.model, llm_embedding_model=args.embedding_model, llm_thinking=args.thinking))
            require(cfg["locale"] == locale, "Unavailable test locale "+locale)
        run(args, cases, clients, settings)


def run(args, cases, clients, settings):
    cfg = next(iter(settings.values()))
    docs = len(json.loads(bench.LIBRARY.read_bytes())["entries"])
    batches = (docs+7)//8 + (cfg["function_count"]+7)//8
    trials = sum(1 if c["expect"] == "retrieval" else 4*(1+len(c.get("answers", []))) for c in cases)
    maximum = 1 + batches*len(clients) + trials*args.repeat
    limit = min(maximum, args.max_requests or maximum)
    print(cfg["url"], args.model, args.decision_model, args.embedding_model, args.mode,
          "thinking", args.thinking, "locales", sorted(clients), "country", args.country, "currency", args.currency)
    print(len(cases), "cases x", args.repeat, "repetitions. Request ceiling", limit,
          "including discovery and indexing. Synthetic questions and bundled references. Charges may apply.")
    if cfg["network_http"]:
        print("Unencrypted HTTP")
    if args.dry_run:
        return
    require(subprocess.run([bench.DRIVER, "--check-vec"]).returncode == 0, "sqlite-vec unavailable")
    require(sys.stdin.isatty() and input("Approve this run? [y/N] ").lower() == "y", "No requests sent")
    args.output.mkdir(parents=True, exist_ok=True)
    path = args.output / datetime.now(timezone.utc).strftime("quality-%Y%m%dT%H%M%S.%fZ.json")
    report = dict(format=FORMAT, complete=False, settings=settings, cases=cases, repeat=args.repeat,
                  model=args.model, decision=args.decision_model, embedding=args.embedding_model,
                  country=args.country, currency=args.currency, mode=args.mode, requests=0, limit=limit,
                  driver=bench.digest(bench.DRIVER.read_bytes()), library=bench.digest(bench.LIBRARY.read_bytes()),
                  runner=bench.digest(Path(__file__).read_bytes()), rows=[])
    print(path, flush=True)

    def reserve():
        require(report["requests"] < limit, "Request ceiling reached")
        report["requests"] += 1
        bench.save(path, report)

    listing = next(iter(clients.values()))(dict(list=True), reserve)
    require(listing["error"] == "none", "Model discovery failed")
    models = {args.embedding_model}
    if any(c["expect"] != "retrieval" for c in cases):
        models.update([args.model, args.decision_model])
    require(models <= listing["models"].keys(), "Unavailable models: "+str(models-listing["models"].keys()))
    report["revisions"] = {model: listing["models"][model] for model in models}
    for rep in range(1, args.repeat+1):
        for case in cases:
            send = clients[case["locale"]]
            start = report["requests"]
            if case["expect"] == "retrieval":
                row = send(dict(retrieve=case["question"]), reserve)
                require(args.mode in row, "Retrieval failed")
                row["hit"] = row[args.mode+"_selected"] == case["reference"]
                result = "pass" if row["hit"] else "miss"
            else:
                row = send(dict(quality=True, question=case["question"], model=args.model,
                                decision=args.decision_model, mode=args.mode, country=args.country,
                                currency=args.currency, radians=case.get("radians", False),
                                answers=case.get("answers", [])), reserve)
                result = score(case, row)
            row.update(id=case["id"], groups=case["groups"], rep=rep, score=result,
                       requests=report["requests"]-start)
            report["rows"].append(row)
            bench.save(path, report)
            print(rep, row["id"], result, row.get("value", ""), flush=True)
    report["summary"] = summarize(report["rows"])
    report["complete"] = True
    bench.save(path, report)
    print_summary(report["summary"], args.group)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--list", action="store_true", help="List groups, or selected questions")
    p.add_argument("--group", action="append", default=[], help="Repeat to include multiple groups")
    p.add_argument("--case", action="append", default=[], help="Include a stable case ID")
    p.add_argument("--compare", type=Path, nargs=2, metavar=("OLD", "NEW"))
    p.add_argument("--model", default="gemma4:26b-mlx")
    p.add_argument("--decision-model", default="nimble:latest")
    p.add_argument("--embedding-model", default="nomic-embed-text:v1.5")
    p.add_argument("--url", default="http://127.0.0.1:11434")
    p.add_argument("--mode", choices=["semantic", "hybrid"], default="semantic")
    for name in ("country", "currency", "thinking"):
        p.add_argument("--"+name, choices=["on", "off"], default="off" if name == "thinking" else "on")
    p.add_argument("--repeat", type=int, default=1)
    p.add_argument("--max-requests", type=int)
    p.add_argument("--output", type=Path, default=bench.OUTPUT)
    p.add_argument("--dry-run", action="store_true")
    args = p.parse_args()
    if args.compare:
        return compare(args.compare)
    cases = catalog()
    if not args.group and not args.case:
        for g, n in sorted(Counter(g for c in cases for g in c["groups"]).items()):
            print(g, n)
        print("all", len(cases))
        return
    cases = select(cases, args.group, args.case)
    if args.list:
        for c in cases:
            print(c["id"], c["question"])
        return
    require(args.repeat > 0 and (args.max_requests is None or args.max_requests > 0), "Expected positive limits")
    execute(args, cases)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError, Stop, KeyboardInterrupt, EOFError) as e:
        sys.exit(str(e) or "Interrupted")
