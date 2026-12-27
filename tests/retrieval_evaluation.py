"""Evaluate retrieval in isolation. Neither search calls the solver."""
import argparse
import json
import sys
from datetime import datetime, timezone
from llm_benchmark import ROOT, OUTPUT, LIBRARY, driver, require, save, Stop, digest


def metrics(rows, mode, minimum, margin):
    relevant = hits = correct = wrong = skipped = 0
    reciprocal = 0
    for row in rows:
        expected = row["expected"]
        ranked = row[mode]
        ids = [c[0] for c in ranked]
        if expected:
            relevant += 1
            if expected in ids:
                hits += 1
                reciprocal += 1 / (ids.index(expected) + 1)
        if not ranked or ranked[0][1] < minimum or (len(ranked) > 1 and
                sum(ranked[0][1:]) - sum(ranked[1][1:]) < margin):
            skipped += 1
        elif ids[0] == expected:
            correct += 1
        else:
            wrong += 1
    return dict(relevant=relevant, top4=hits, correct=correct, incorrect=wrong, skipped=skipped,
                mrr4=round(reciprocal / max(1, relevant), 3))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--provider", choices=["ollama", "openai"], required=True)
    parser.add_argument("--url", required=True)
    parser.add_argument("--embedding-model", required=True)
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args()
    cases = json.loads((ROOT / "tests/retrieval_cases.json").read_text())
    entries = json.loads(LIBRARY.read_bytes())["entries"]
    ids = {e["id"] for e in entries}
    questions = [q for group in cases.values() for _, q in group]
    require(len(set(questions)) == len(questions) and
            all(not label or label in ids for group in cases.values() for label, _ in group), "Invalid labels")
    limit = (len(ids) + 7) // 8 + len(questions)
    with driver() as send:
        settings = send(dict(init=True, llm_url=args.url, llm_provider=args.provider,
                             llm_embedding_model=args.embedding_model))
        limit += (settings["function_count"] + 7) // 8
        print(settings["url"], args.embedding_model, len(ids), "documents,", len(questions),
              "curated queries. Max requests:", limit, "Charges may apply.")
        if settings["network_http"]:
            print("Unencrypted HTTP")
        if args.dry_run:
            return
        require(sys.stdin.isatty() and input("Approve index and test requests? [y/N] ").lower() == "y",
                "Consent required")
        OUTPUT.mkdir(exist_ok=True, parents=True)
        path = OUTPUT / datetime.now(timezone.utc).strftime("retrieval-%Y%m%dT%H%M%S.%fZ.json")
        print(path, flush=True)
        report = dict(model=args.embedding_model, library=digest(LIBRARY.read_bytes()), requests=0,
                      limit=limit, tune=[], held=[], calibration={})

        def reserve():
            require(report["requests"] < limit, "Request ceiling reached")
            report["requests"] += 1
            save(path, report)

        for split in ("tune", "held"):
            for label, question in cases[split]:
                row = send(dict(retrieve=question), reserve)
                require("semantic" in row and "hybrid" in row, "Embedding failed")
                report[split].append(dict(expected=label, **row))
            for mode in ("semantic", "hybrid"):
                if split == "tune":
                    def utility(pair):
                        scores = metrics(report["tune"], mode, *pair)
                        # Avoid "winning" by never selecting anything. Prefer
                        # at least 25% coverage before maximizing utility.
                        return (scores["skipped"] <= .75 * len(report["tune"]), scores["correct"] - 2 * scores["incorrect"], -scores["incorrect"], *pair)
                    report["calibration"][mode] = max(((a/100, b/1000) for a in range(45, 86, 5)
                                                       for b in [5, 10, 15, 25, 40, 60, 80]), key=utility)
                thresholds = report["calibration"][mode]
                print(split, mode, thresholds, metrics(report[split], mode, *thresholds))
            save(path, report)


if __name__ == "__main__":
    try:
        main()
    except (Stop, OSError, KeyboardInterrupt) as error:
        sys.exit(str(error) or "Interrupted")
