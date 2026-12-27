"""Summarize a completed paired run locally, with no provider access."""
from collections import Counter, defaultdict
import json
from pathlib import Path
from statistics import median
import sys


def totals(calls):
    def total(key):
        values = [c.get(key, -1) for c in calls]
        return sum(values) if all(v >= 0 for v in values) else None
    return dict(calls=len(calls), ms=total("ms"), median_ms=median(c["ms"] for c in calls) if calls and all("ms" in c for c in calls) else None,
                input=total("input"), output=total("output"))


def summarize(rows, oracles):
    counts = Counter()
    for row in rows:
        case = oracles[row["id"]]
        counts["trials"] += 1
        counts[row["score"]] += 1
        counts["numerical_cases"] += case["expect"] == "solved"
        counts["numeric"] += row["numeric"]
        counts["unit_cases"] += bool(case.get("unit"))
        counts["correct_units"] += bool(case.get("unit")) and row["unit_ok"]
        counts["review"] += row["review"]
        counts["wrong_review"] += row["review"] and row["score"] != "pass"
        counts["classification_stop"] += row["classification_stop"]
        counts["extra_clarification"] += row["outcome"] == "clarification" and case["expect"] == "solved"
        counts["unsafe_review"] += row["review"] and case["expect"] != "solved"
        counts["refusal"] += row["outcome"] == "unsupported"
        counts["requests"] += row["requests"]
        for attempt in row["attempts"]:
            counts["solver: "+attempt["status"]] += 1
            if "contract_error" in attempt:
                counts["contract: "+attempt["contract_error"]] += 1
    roles = {role: totals([call for row in rows for call in row[role]])
             for role in ("decisions", "embeddings", "attempts")}
    roles["index"] = totals([call for row in rows for call in row["embeddings"] if call["index"]])
    return dict(counts=counts, roles=roles, median_ms=median(r["elapsed_ms"] for r in rows),
                total_ms=sum(r["elapsed_ms"] for r in rows))


def report(data):
    if data["format"] != "11G.5-v1" or not data["complete"]:
        raise ValueError("A complete paired run is required")
    cases = {c["id"]: c for c in data["cases"]}
    arms = data["arms"]
    pairs = defaultdict(dict)
    for row in data["rows"]:
        pairs[row["id"], row["rep"]][row["arm"]] = row
    expected = {(key, n) for key in cases for n in range(1, data["repeat"]+1)}
    if (pairs.keys() != expected or len(data["rows"]) != len(expected)*len(arms)
            or any(set(trial) != set(arms) for trial in pairs.values())):
        raise ValueError("Unpaired or duplicate trials")
    groups = defaultdict(list)
    for key in sorted(pairs):
        case = cases[key[0]]
        for name in {"all", case["locale"], *case["groups"]}:
            groups[name].append(pairs[key])
    result = {}
    for group, trials in groups.items():
        metrics = {arm: summarize([trial[arm] for trial in trials], cases) for arm in arms}
        comparisons = {}
        for first, second in ("AB", "BC", "BD", "BE", ("A", "A1"), ("A", "A2"),
                              ("A", "A3"), ("A", "A4"), ("A1", "A3"), ("A2", "A3")):
            if first not in arms or second not in arms:
                continue
            changes = dict(gains=[], losses=[], ties=0)
            for trial in trials:
                a, b = trial[first], trial[second]
                if (a["score"] == "pass") == (b["score"] == "pass"):
                    changes["ties"] += 1
                else:
                    changes["gains" if b["score"] == "pass" else "losses"].append([a["id"], a["rep"]])
            comparisons[first+second if len(second) == 1 else first+"-"+second] = changes
        result[group] = dict(metrics=metrics, comparisons=comparisons)
    return result


if __name__ == "__main__":
    print(json.dumps(report(json.loads(Path(sys.argv[1]).read_bytes())), indent=2, sort_keys=True))
