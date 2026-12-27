"""Export redacted per-trial evidence. No host, prompts, arguments or model prose."""
from collections import Counter
import csv
import statistics
import sys

from mcp_agent import ROOT, reconcile, schedule


def outcome(number, row):
    usage = row["usage"]
    calls = [e for e in row["events"] if e["code"] != "TURN_LIMIT"]
    calculations = [e for e in calls if e["name"] != "list_operations"]
    return dict(round=number, case=row["key"], side=row["side"], seed=row["seed"],
                reason=usage[-1]["reason"], requests=len(usage),
                reported=sum(u["input"] is not None for u in usage),
                input_known=sum(u["input"] or 0 for u in usage),
                output_known=sum(u["output"] or 0 for u in usage),
                initial=usage[0]["input"], seconds=row["seconds"],
                proposals=len(row["events"]), dispatched=len(calls),
                searches=len(calls)-len(calculations),
                successful_calculations=sum(e["code"] is None for e in calculations),
                outcomes=" ".join(e["code"] or "OK" for e in calculations),
                verified=int(row["verified"]), final=int(row["final"]), first=int(row["first"]),
                correct=int(row["correct"]))


def write_report(out):
    results = []
    for number in (1, 2):
        rows, used = reconcile(ROOT/f"round{number}", list(schedule(number)))
        if len(rows) != 40 or used > 120:
            raise ValueError("Incomplete pilot or exceeded budget")
        results.extend(outcome(number, row) for row in rows)
    writer = csv.DictWriter(out, fieldnames=list(results[0]), lineterminator="\n")
    writer.writeheader()
    writer.writerows(results)
    for side in "AB":
        trials = [r for r in results if r["side"] == side]
        print(side, Counter(r["reason"] for r in trials), file=sys.stderr)
        for field in ("requests", "reported", "input_known", "output_known", "proposals",
                      "dispatched", "searches", "successful_calculations", "correct", "first"):
            print(field, sum(r[field] for r in trials), end=" ", file=sys.stderr)
        print(file=sys.stderr)
        for field in ("initial", "seconds"):
            print(field, statistics.median(r[field] for r in trials if r[field] is not None), file=sys.stderr)
    for exclude in ({"harness_error"}, {"harness_error", "http_500", "tool_parse"}):
        pairs = Counter()
        for left, right in zip(results[::2], results[1::2]):
            if left["reason"] in exclude or right["reason"] in exclude:
                continue
            pair = sorted((left, right), key=lambda r: r["side"])
            pairs["".join(r["side"] for r in pair if r["correct"]) or "neither"] += 1
        print("excluded", sorted(exclude), pairs, file=sys.stderr)


if __name__ == "__main__":
    write_report(sys.stdout)
