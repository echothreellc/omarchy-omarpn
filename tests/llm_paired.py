"""Manual 11G paired trials. Use only frozen synthetic cases."""
import argparse
from collections import Counter
from contextlib import ExitStack
from datetime import datetime, timezone
import json
import math
import os
from pathlib import Path
import subprocess
import sys
import tempfile

import llm_11g as freeze
import llm_benchmark as bench
from llm_benchmark import require
import llm_quality as quality


TYPED = ["A", "A1", "A2", "A3"]
CLASSIFIED = {"A", "A4", "B", "D", "A2"}
RETRIEVED = {"A", "A4", "B", "C", "A1"}
STRUCTURED = {"B", "C", "D", "E"}


def generation_schema():
    """Project local schema 1 onto prompt 2's three requested reply forms."""
    schema = json.loads(Path(__file__).with_name("llm_interpretation.schema.json").read_bytes())
    variants = [v for v in schema["oneOf"] if v["required"] != ["rpn"]]
    # Inline the text definitions so the provider need not resolve references.
    for variant in variants:
        for key, field in variant["properties"].items():
            if "$ref" in field:
                variant["properties"][key] = dict(type="string", minLength=1, maxLength=512)
    fields = variants[0]["properties"]
    token = "([A-P]|2|100|[a-z]+|[-+*/%^])"
    fields["rpn"]["pattern"] = "^" + token + "( " + token + ")*$"
    fields["quantities"]["items"]["pattern"] = r"^[+-]?[0-9]+(\.[0-9]+)?(_[A-Za-z0-9/^]+)?$"
    return {"oneOf": variants}


def cases_for(stage):
    if stage == "percentage18":
        problems = json.loads((freeze.HERE / "llm_percentage.json").read_bytes())
        return [dict(id=f"pct-{c['id']}-{locale}", locale=locale, question=c[locale],
                     groups=[stage, c["id"]], expect="solved", value=c["value"])
                for c in problems for locale in freeze.LOCALES]
    if stage == "historical":
        return freeze.historical()
    if stage == "holdout":
        return list(freeze.holdout())
    return quality.select(quality.catalog(), stage.split("+"), [])


def schedule(cases, arms, repeat):
    for rep in range(repeat):
        for i, case in enumerate(cases):
            n = (i + rep) % len(arms)
            if arms == TYPED:
                n = (i + rep//2) % len(arms)
            order = arms[n:] + arms[:n]
            if arms == TYPED and rep % 2:
                order.reverse()
            for arm in order:
                yield rep+1, case, arm


def job(case, arm, args):
    data = dict(quality=True, structured=arm in STRUCTURED, model=args.model,
                question=case["question"], mode="semantic" if arm in RETRIEVED else "off",
                country="on", currency="on", radians=case.get("radians", False),
                answers=case.get("answers", []))
    if arm in STRUCTURED and args.generation_schema:
        data["generation_schema"] = args.generation_schema
    if arm == "A" and "A4" in args.arms:
        data["base_guide"] = True
    if arm in CLASSIFIED:
        data["decision"] = args.decision_model
    return data


def score(case, row):
    require(row["isolated"], "Session isolation failed")
    row.pop("numbers", None)
    row["classification_stop"] = bool(row["decisions"] and not row["attempts"] and not row["embeddings"])
    row["review"] = row["outcome"] == "solved"
    row["numeric"] = (row["review"] and case["expect"] == "solved" and
                      math.isclose(float(row["value"]), float(case["value"]), rel_tol=1e-9,
                                   abs_tol=float(case.get("tolerance", 1e-9))))
    row["unit_ok"] = row["review"] and row.get("result_unit", "") == case.get("unit", "")
    if row["error"] in ("authentication", "provider_failure", "timeout", "unsupported_setting", "budget"):
        return "incomplete"
    result = quality.score(case, row)
    if result == "pass" and row["review"] and not row["unit_ok"]:
        return "wrong-unit"
    return result


def execute(args, cases, clients, settings):
    cfg = next(iter(settings.values()))
    require("interpretation_prompt" in cfg, "Build the paired driver first")
    if args.generation_schema:
        require(cfg.get("generation_schema_supported"), "Rebuild the paired driver for schema mode")
    if "A4" in args.arms:
        require(cfg.get("guide_extra"), "Rebuild the paired driver for guide mode")
        print("A4 adds these percentage examples:", cfg["guide_extra"])
    docs = len(json.loads(bench.LIBRARY.read_bytes())["entries"])
    batches = (docs+7)//8 + (cfg["function_count"]+7)//8
    roles = sum(1 + 2*(a in CLASSIFIED) + (a in RETRIEVED) for a in args.arms)
    rounds = sum(1+len(c.get("answers", [])) for c in cases)
    maximum = 1 + batches*len(clients) + rounds*roles*args.repeat
    limit = min(maximum, args.max_requests)
    models = [args.model, args.decision_model, args.embedding_model]
    print(cfg["url"], *models, "thinking off", sorted(clients))
    for arm in args.arms:
        print(arm, "structured" if arm in STRUCTURED else "typed RPN",
              "classification", arm in CLASSIFIED, "retrieval", arm in RETRIEVED,
              "schema" if arm in STRUCTURED and args.generation_schema else "JSON")
    print(args.stage, args.arms, len(cases)*len(args.arms)*args.repeat, "trials, ceiling", limit,
          "including discovery, indexing, finalists and scripted revisions.")
    print("Synthetic questions, country/currency hints and bundled references. Compute charges may apply.")
    if cfg["network_http"]:
        print("Unencrypted HTTP")
    if args.dry_run:
        return
    require(subprocess.run([bench.DRIVER, "--check-vec"]).returncode == 0, "sqlite-vec unavailable")
    require(sys.stdin.isatty() and input("Approve this run? [y/N] ").lower() == "y", "No requests sent")
    args.output.mkdir(parents=True, exist_ok=True)
    path = args.output / datetime.now(timezone.utc).strftime("paired-%Y%m%dT%H%M%S.%fZ.json")
    report = dict(format="11G.5-v1", stage=args.stage, arms=args.arms, repeat=args.repeat,
                  settings=settings, cases=cases, models=models, limit=limit, requests=0,
                  driver=bench.digest(bench.DRIVER.read_bytes()), runner=bench.digest(Path(__file__).read_bytes()),
                  library=bench.digest(bench.LIBRARY.read_bytes()), complete=False, rows=[])
    if "A4" in args.arms:
        report["guide_extra"] = cfg["guide_extra"]
    if args.generation_schema:
        report["generation_schema"] = args.generation_schema
    print(path, flush=True)

    def reserve():
        require(report["requests"] < limit, "Request ceiling reached")
        report["requests"] += 1
        bench.save(path, report)

    listing = next(iter(clients.values()))(dict(list=True), reserve)
    require(listing["error"] == "none", "Discovery failed: "+listing["error"])
    report["revisions"] = {m: listing["models"].get(m) for m in models}
    bench.save(path, report)
    require(all(report["revisions"].values()), "Missing model or digest: "+str(report["revisions"]))
    print("Frozen digests", report["revisions"], flush=True)
    for rep, case, arm in schedule(cases, args.arms, args.repeat):
        start = report["requests"]
        report["pending"] = [rep, case["id"], arm]
        row = clients[case["locale"]](job(case, arm, args), reserve)
        row.update(rep=rep, id=case["id"], arm=arm, locale=case["locale"], groups=case["groups"],
                   requests=report["requests"]-start)
        row["score"] = score(case, row)
        report["rows"].append(row)
        del report["pending"]
        bench.save(path, report)
        print(rep, case["id"], arm, row["score"], row["error"], row.get("value", ""),
              row["elapsed_ms"], "ms", report["requests"], flush=True)
        require(row["score"] != "incomplete", "Provider or budget failure")
        require(row["requests"] == sum(len(row[k]) for k in ("attempts", "embeddings", "decisions")),
                "Unexpected request accounting")
        require((arm in RETRIEVED or not row["embeddings"]) and (arm in CLASSIFIED or not row["decisions"]),
                "Disabled role made a call")
    report["complete"] = True
    bench.save(path, report)
    for arm in args.arms:
        print(arm, Counter(r["score"] for r in report["rows"] if r["arm"] == arm))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--url", required=True)
    p.add_argument("--model", default="gemma4:26b-mlx")
    p.add_argument("--decision-model", default="nimble:latest")
    p.add_argument("--embedding-model", default="nomic-embed-text:v1.5")
    p.add_argument("--stage", choices=["smoke10", "core30+percent15+physical", "historical",
                                      "solver", "holdout", "percentage18"], default="smoke10")
    p.add_argument("--arms", choices=["AB", "BCDE", "ABCDE", "typed", "retrieval", "guide"], default="AB")
    p.add_argument("--repeat", type=int, default=2)
    p.add_argument("--max-requests", type=int, required=True)
    p.add_argument("--constrain", action="store_true", help="Send prompt 2's structured schema for non-A solver calls")
    p.add_argument("--dry-run", action="store_true")
    p.add_argument("--output", type=Path, default=bench.OUTPUT)
    args = p.parse_args()
    variants = {"typed": TYPED, "retrieval": ["A", "A2"], "guide": ["A", "A4"]}
    if args.arms in variants:
        require(not args.constrain, "Typed RPN uses JSON mode")
        args.arms = variants[args.arms]
    args.generation_schema = generation_schema() if args.constrain else None
    require(args.repeat >= 2 and args.max_requests > 0, "Expected repeated trials and a positive ceiling")
    cases = cases_for(args.stage)
    require(all(len(c.get("answers", [])) <= 2 for c in cases), "Too many revisions")
    bench.DRIVER = bench.ROOT / "build/omarpn_llm_paired"
    pins = json.loads((freeze.HERE/"llm_11g_baseline.json").read_bytes())["sha256"]
    for name, value in freeze.fingerprints().items():
        require(name == "driver" or value == pins[name], "Changed frozen input: "+name)
    with tempfile.TemporaryDirectory() as home, ExitStack() as stack:
        stack.enter_context(quality.isolated_environment(home))
        clients, settings = {}, {}
        for locale in sorted({c["locale"] for c in cases}):
            os.environ.update(LC_ALL=locale+".UTF-8", LANG=locale+".UTF-8")
            send = clients[locale] = stack.enter_context(bench.driver())
            settings[locale] = send(dict(init="quality", llm_provider="ollama", llm_url=args.url,
                llm_model=args.model, llm_embedding_model=args.embedding_model, llm_thinking="off"))
            require(settings[locale]["locale"] == locale, "Locale unavailable: "+locale)
        execute(args, cases, clients, settings)


if __name__ == "__main__":
    try:
        main()
    except bench.Stop as exc:
        sys.exit(str(exc))
