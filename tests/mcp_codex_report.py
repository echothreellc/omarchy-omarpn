"""Verify reservations and report paired Codex scores from local traces only."""
from collections import Counter
import csv
import json
from statistics import median
import sys

from mcp_codex_pilot import DIGEST, OUT, schedule, score


def collect():
    config = json.loads((OUT/"config.json").read_text())
    if config["corpus"] != DIGEST:
        raise ValueError("Corpus mismatch")
    for i, (key, side, _) in enumerate([*schedule(1), *schedule(2)], 1):
        path = OUT/f"{i:02}.jsonl"
        if not path.exists():
            continue
        if path.with_suffix(".reserved").read_text().split() != [key, side]:
            raise ValueError("Mismatched slot")
        row = score(path, key, side)
        usage = row["usage"]
        yield dict(slot=i, round=1+(i-1)//40, case=key, side=side,
                   correct=int(row["correct"]), first=int(row["first"]),
                   final=int(row["final"]), verified=int(row["verified"]),
                   wrappers=row["wrappers"], calls=row["calls"], searches=row["discovery"], errors=row["errors"],
                   outcomes=" ".join(e["code"] or "OK" for e in row["events"]),
                   seconds=row["seconds"], input=usage["input_tokens"], cached=usage["cached_input_tokens"],
                   output=usage["output_tokens"], reasoning=usage["reasoning_output_tokens"])


def summarize(rows):
    paired = {}
    for row in rows:
        paired.setdefault((row["round"], row["case"]), {})[row["side"]] = row
    full = [p for p in paired.values() if len(p) == 2]
    both = [p for p in full if all(r["correct"] for r in p.values())]
    print("paired", Counter("".join(s for s in "AB" if p[s]["correct"]) or "neither"
                            for p in full), file=sys.stderr)
    for side in "AB":
        trials = [r for r in rows if r["side"] == side]
        if not trials:
            continue
        print(side, len(trials), {k: sum(r[k] for r in trials) for k in
              ("correct", "first", "final", "verified", "wrappers", "calls", "searches", "errors",
               "input", "cached", "output", "reasoning")}, file=sys.stderr)
        print("median seconds", median(r["seconds"] for r in trials), file=sys.stderr)
        if both:
            print("paired successes median input", median(p[side]["input"] for p in both),
                  "calls", sum(p[side]["calls"] for p in both), file=sys.stderr)


if __name__ == "__main__":
    results = list(collect())
    if len(results) not in (40, 80) or [r["slot"] for r in results] != list(range(1, len(results)+1)):
        raise SystemExit("Complete a full round before exporting")
    writer = csv.DictWriter(sys.stdout, fieldnames=list(results[0]), lineterminator="\n")
    writer.writeheader()
    writer.writerows(results)
    summarize(results)
