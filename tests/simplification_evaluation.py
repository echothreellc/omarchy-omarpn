"""Replay fixed cases against saved 11F driver builds with one request journal."""
import argparse
import json
import math
import os
import sys
import tempfile
from pathlib import Path
from statistics import median

import llm_benchmark as bench
from unit_evaluation import ANSWERS, CASES

FRESH = [
    ("length", "Convert 2 yards to inches.", 72, "in"),
    ("clock", "What is 1 hour 45 minutes in seconds?", 6300, "s"),
    ("pace", "A cyclist covers 24 kilometers in 2 hours. Average speed in km/hr?", 12, "km/hr"),
    ("gap", "Subtract 25 cm from 1 meter in centimeters.", 75, "cm"),
    ("fraction", "What is one quarter of 68?", 17, ""),
    ("reject", "Convert 7 liters to seconds.", None, ""),
]


def score(row, expected, unit):
    solved = row["outcome"] == "solved"
    numeric = solved and expected is not None and math.isclose(float(row["value"]), expected, abs_tol=1e-9)
    correct = (numeric and row["unit"] == unit and (not unit or row["verified"])) if expected is not None else (
        row["outcome"] == "unsupported" or row["error"] == "invalid")
    return dict(correct=correct, numeric=numeric, incorrect=solved and not correct,
                extra=row["outcome"] == "clarification" or row["error"] == "clarification_limit",
                local=solved and not row["attempts"])


def summarize(rows):
    attempts = [a for r in rows for a in r["attempts"]]
    return dict(calls=len(attempts), median_ms=median(r["elapsed_ms"] for r in rows),
                fresh=sum(r["correct"] for r in rows if r["fresh"]),
                **{k: sum(r[k] for r in rows) for k in ("numeric","correct","incorrect","extra","local","repaired")},
                **{k: sum(a[k] for a in attempts if a[k] >= 0) for k in ("input","output")})


def evaluate(args, report):
    def reserve():
        bench.require(report["requests"] < args.max_requests, "Request ceiling reached")
        report["requests"] += 1
        bench.save(args.report, report)

    for stage in args.stages:
        bench.DRIVER = bench.ROOT / "build" / f"11f{stage}"
        bench.require(str(stage) not in report["runs"], "Stage already started")
        settings_file = Path(os.environ["XDG_CONFIG_HOME"]) / "omarpn-cli/config"
        settings_file.parent.mkdir(exist_ok=True)
        settings_file.write_text(f"llm_retries = {int(stage == 7)}\n")
        with bench.driver() as send:
            settings = send(dict(init=True, llm_url=args.url, llm_provider="ollama",
                                 llm_model=args.model, llm_thinking="off"))
            bench.require(settings["retries"] == str(int(stage == 7)), "Unexpected repair setting")
            run = dict(settings=settings, driver=bench.digest(bench.DRIVER.read_bytes()), rows=[])
            report["runs"][str(stage)] = run
            for case, question, expected, unit in CASES + FRESH:
                row = send(dict(question=question, model=args.model, mode="off", policy="full",
                                examples=False, radians=case=="rad", answers=ANSWERS.get(case, [])), reserve)
                bench.require(row["isolated"] and row["error"] not in (
                    "authentication","provider_failure","unsupported_setting"), "Provider or isolation failure")
                run["rows"].append(dict(row, case=case, fresh=case in {f[0] for f in FRESH},
                                        **score(row, expected, unit)))
                bench.save(args.report, report)
            run["summary"] = summarize(run["rows"])
            bench.save(args.report, report)
            print(stage, run["summary"], report["requests"], flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--url", required=True)
    parser.add_argument("--model", required=True)
    parser.add_argument("--report", type=Path, required=True)
    parser.add_argument("--max-requests", type=int, default=280)
    parser.add_argument("stages", nargs="+", type=int, choices=range(8))
    args = parser.parse_args()
    report = json.loads(args.report.read_text()) if args.report.exists() else dict(requests=0, runs={})
    print(args.url, args.model, "Stages", args.stages, "HTTP may be unencrypted. Calls may cost money.")
    print("Remaining requests", args.max_requests-report["requests"])
    bench.require(sys.stdin.isatty() and input("Approve? [y/N] ").lower()=="y", "Consent required")
    with tempfile.TemporaryDirectory() as config:
        os.environ["XDG_CONFIG_HOME"] = config
        evaluate(args, report)


if __name__ == "__main__":
    try:
        main()
    except bench.Stop as exc:
        sys.exit(str(exc))
