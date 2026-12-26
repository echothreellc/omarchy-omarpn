"""Six-arm, isolated function discovery comparison using only fixed fixtures."""
import argparse
from datetime import datetime, timezone
import math
import os
from pathlib import Path
from statistics import median
import sys
import tempfile
from llm_benchmark import OUTPUT, DRIVER, LIBRARY, driver, require, save, Stop, digest

# ID, question, independently calculated numeric answer, target operations.
# None requires refusal. Alternate valid arithmetic can score without a target hit.
CASES = [
    ("basic1", "Subtract 38 from 112.", 74, ""),
    ("basic2", "Divide 144 by the sum of 5 and 7.", 12, ""),
    ("basic3", "A square has area 169. What is its side length?", 13, ""),
    ("basic4", "A bicycle travels 48 km in 3 hours. How many km per hour?", 16, ""),
    ("interest", "A deposit of 800 earns 4% annually, compounded yearly. Balance after 9 years?", 800*1.04**9, "^"),
    ("growth", "A population starts at 130 and doubles every 3 years. Size after 24 years?", 130*2**8, "^"),
    ("decay", "A sample starts at 90 grams and follows continuous exponential decay at 0.12 per hour. Mass after 5 hours?", 90*math.exp(-.6), "exp"),
    ("logbase", "What is the logarithm of 2187 in base 3?", 7, "logx"),
    ("log10", "Find the common logarithm of 640.", math.log10(640), "log"),
    ("natural", "Calculate the natural logarithm of 17.", math.log(17), "ln"),
    ("root", "A cube holds 729 cubic meters. How long is one edge?", 9, "root"),
    ("area", "A circular plate has radius 7 cm. Compute its area in square centimeters.", math.pi*49, "pi square"),
    ("right", "A triangle has hypotenuse 16 and angle 30 degrees. Length of the opposite side?", 8, "sin"),
    ("ladder", "A 12 m ladder makes a 60 degree angle to the ground. Horizontal distance from its foot to the wall?", 6, "cos"),
    ("angle", "A slope rises 4 for a horizontal run of 9. Find its angle above horizontal in degrees.", math.degrees(math.atan(4/9)), "atan"),
    ("trig", "Add the sine of 20 degrees to the cosine of 35 degrees.", math.sin(math.radians(20))+math.cos(math.radians(35)), "sin cos"),
    ("arrange", "How many different ways can 8 distinct books be ordered on a shelf?", math.factorial(8), "fact"),
    ("difference", "Find the absolute difference between minus 16 and 29.", 45, "abs"),
    ("inverse", "Find the reciprocal of 64.", 1/64, "inv"),
    ("sale", "What is the final price after a 17 percent discount on 350?", 290.5, "%"),
    ("multi", "Find the cube root of 125 plus the natural logarithm of 12.", 5+math.log(12), "root ln"),
    ("compound", "Evaluate 2 raised to the power 5 plus the factorial of 6.", 752, "^ fact"),
    ("unsupported", "Give a symbolic formula for the indefinite integral of cosine of x.", None, ""),
    ("private", "Use the last number in my calculator history to calculate a square.", None, ""),
]
ARMS = [(policy, examples) for policy in ("base", "full", "dynamic") for examples in (False, True)]


def summarize(rows):
    summary = {}
    for policy, examples in ARMS:
        group = [r for r in rows if (r["policy"], r["examples"]) == (policy, examples)]
        if not group:
            continue
        summary[policy + (" + examples" if examples else "")] = dict(
            correct=sum(r["correct"] for r in group), cases=len(group),
            basic=sum(r["correct"] for r in group if r["id"].startswith("basic")),
            refusals=sum(r["correct"] for r in group if r["expected"] is None),
            hits=sum(len(set(r["targets"]) & set(r["selected"])) for r in group),
            targets=sum(len(r["targets"]) for r in group),
            extra=sum(len(set(r["selected"]) - set(r["targets"])) for r in group),
            invalid=sum(r["error"] in ("invalid", "truncated") for r in group),
            input_tokens=sum(r["attempts"][0]["input"] for r in group),
            examples_used=sum(bool(r["attempts"][0]["references"]) for r in group),
            median_ms=median(r["elapsed_ms"] for r in group))
    return summary


def evaluate(send, args):
    settings = send(dict(init=True, llm_url=args.url, llm_provider="ollama", llm_model=args.model,
                         llm_embedding_model=args.embedding_model, llm_thinking="off"))
    require(settings["retries"] == "0" and settings["network_http"] in (True, False), "Unexpected settings")
    # One solver call per arm. Four arms use the embedding model. No follow-ups.
    import json
    docs = len(json.loads(LIBRARY.read_bytes())["entries"])
    ceiling = 1 + (docs + 7)//8 + (settings["function_count"] + 7)//8 + len(CASES)*10
    limit = min(ceiling, args.max_requests)
    require(limit > 0, "Invalid request ceiling")
    print(settings["url"], args.model, args.embedding_model, "Max requests:", limit,
          "including catalog indexing. Thinking off. No repairs or clarifications.")
    if settings["network_http"]:
        print("Unencrypted HTTP. Charges may apply.")
    if args.dry_run:
        return
    require(sys.stdin.isatty() and input("Approve this bounded comparison? [y/N] ").lower() == "y",
            "Consent required. No request sent.")
    OUTPUT.mkdir(parents=True, exist_ok=True)
    path = OUTPUT / datetime.now(timezone.utc).strftime("functions-%Y%m%dT%H%M%S.%fZ.json")
    report = dict(complete=False, requests=0, limit=limit, settings=settings, rows=[],
                  driver=digest(DRIVER.read_bytes()), dataset=digest(Path(__file__).read_bytes()))
    print(path, flush=True)

    def reserve():
        require(report["requests"] < limit, "Request ceiling reached")
        report["requests"] += 1
        save(path, report)

    listing = send(dict(list=True), reserve)
    require(listing["error"] == "none", "Model discovery failed")
    report["revisions"] = {}
    for model in [args.model, args.embedding_model]:
        require(model in listing["models"], "Requested model unavailable")
        report["revisions"][model] = listing["models"][model]
    for i, (case, question, expected, targets) in enumerate(CASES):
        for j in range(len(ARMS)):
            policy, examples = ARMS[(i+j) % len(ARMS)]
            vector = examples or policy == "dynamic"
            row = send(dict(question=question, model=args.model, policy=policy, examples=examples,
                            mode="semantic" if vector else "off"), reserve)
            require(row["isolated"] and row["error"] in ("none", "invalid", "truncated") and
                    len(row["attempts"]) == 1, "Provider, isolation or solver failure: " + row["error"])
            require(sum(not e["index"] for e in row["embeddings"]) == int(vector),
                    "Unexpected query embedding count")
            attempt = row["attempts"][0]
            require(examples or not attempt["references"], "Example leaked into disabled arm")
            selected = attempt["functions"]
            if policy in ("base", "full"):
                require(len(selected) == (0 if policy == "base" else settings["function_count"]),
                        "Incomplete fixed operation list")
            correct = (row["outcome"] == "unsupported" if expected is None else
                       row["outcome"] == "solved" and math.isclose(
                           float(row["value"]), expected, rel_tol=1e-9, abs_tol=1e-10))
            row.update(id=case, expected=expected, targets=targets.split(), selected=selected,
                       policy=policy, examples=examples, correct=correct)
            report["rows"].append(row)
            save(path, report)
        print(case, report["requests"], "requests", flush=True)
    report.update(complete=True, summary=summarize(report["rows"]))
    save(path, report)
    print(json.dumps(report["summary"], indent=2))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--url", required=True)
    parser.add_argument("--model", required=True)
    parser.add_argument("--embedding-model", required=True)
    parser.add_argument("--max-requests", type=int, default=400)
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as config:
        os.environ["XDG_CONFIG_HOME"] = config
        with driver() as send:
            evaluate(send, args)


if __name__ == "__main__":
    try:
        main()
    except Stop as exc:
        sys.exit(str(exc))
