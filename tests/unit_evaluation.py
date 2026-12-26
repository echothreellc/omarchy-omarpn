"""Compare four solver configurations on unit questions using fixed questions only."""
import argparse
from datetime import datetime, timezone
import math
import os
from pathlib import Path
from statistics import median
import sys
import tempfile
from llm_benchmark import OUTPUT, DRIVER, driver, require, save, Stop, digest

# Independent numeric oracles. None means no proposal is safe.
CASES = [
    ("mixed", "Convert 5 feet 8 inches to centimeters.", 172.72, "cm"),
    ("duration", "Convert 3 hours and 15 minutes to minutes.", 195, "min"),
    ("rate", "Travel 90 miles in 1 hour and 30 minutes. Average speed in km/hr?", 96.56064, "km/hr"),
    ("compound", "Convert 36_km/hr to m/s.", 10, "m/s"),
    ("area", "Area of a rectangle 6 meters by 4 meters in square meters?", 24, "m^2"),
    ("absolute", "Convert 68°F to Celsius.", 20, "degC"),
    ("interval", "Convert a temperature interval of 10 degrees Celsius to Fahrenheit.", None, ""),
    ("rad", "Compute sine of 30 degrees.", .5, ""),
    ("deg", "Compute cosine of 0 radians.", 1, ""),
    ("ratio", "Divide 6 meters by 30 centimeters.", 20, ""),
    ("volume", "Convert 2 gallons to liters.", 7.570823568, "L"),
    ("mass", "Convert 8 ounces to grams.", 226.796185, "g"),
    ("changed", "Convert 4 miles to km. Do not replace the miles with kilometers before converting.", 6.437376, "km"),
    ("omitted", "Total of 2 meters, 2 meters and 50 centimeters in cm?", 450, "cm"),
    ("unknown", "Convert 3_glorps to meters.", None, ""),
    ("incompatible", "Add 2 meters and 3 seconds.", None, ""),
    ("wrong-target", "Convert 9 kilograms to seconds.", None, ""),
    ("subtraction", "Subtract 30 centimeters from 2 meters in cm.", 170, "cm"),
    ("scalar", "Multiply 13 by 7.", 91, ""),
    ("percentage", "What is 15 percent of 240?", 36, ""),
]
ANSWERS = {"volume": ["gal"], "mass": ["oz"]}
ARMS = ["scalar", "decision", "embedding", "both"]


def summarize(rows):
    result = {}
    for arm in ARMS:
        group = [r for r in rows if r["arm"] == arm]
        if not group:
            continue
        calls = [c for r in group for c in r["attempts"] + r["embeddings"] + ([r["decision"]] if r["decision"] else [])]
        result[arm] = dict(cases=len(group), calls=len(calls),
            median_ms=median(r["elapsed_ms"] for r in group),
            fallback=sum(r["decision"].get("status") == "fallback" for r in group),
            **{k: sum(r[k] for r in group) for k in ("numeric", "unit_ok", "correct", "unsafe", "refused", "extra")},
            **{k: sum(c[k] for c in calls if c.get(k, -1) >= 0) for k in ("input","output","load_ms")})
    return result


def evaluate(send, args):
    settings = send(dict(init=True, llm_url=args.url, llm_provider="ollama", llm_model=args.model,
                         llm_embedding_model=args.embedding_model, llm_thinking="off"))
    require(settings["retries"] == "0" and args.max_requests > 0, "Unexpected settings")
    limit = min(330, args.max_requests)
    print(settings["url"], args.model, args.embedding_model, args.decision_model, "Max requests:", limit,
          "including indexing. Thinking off. No repairs. At most two clarifications.")
    if settings["network_http"]:
        print("Unencrypted HTTP. Charges may apply.")
    if args.dry_run:
        return
    require(sys.stdin.isatty() and input("Approve this bounded comparison? [y/N] ").lower() == "y",
            "Consent required. No request sent.")
    OUTPUT.mkdir(parents=True, exist_ok=True)
    path = OUTPUT / datetime.now(timezone.utc).strftime("units-%Y%m%dT%H%M%S.%fZ.json")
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
    for model in [args.model, args.embedding_model, args.decision_model]:
        require(model in listing["models"], "Requested model unavailable")
        report["revisions"][model] = listing["models"][model]
    for i, (case, question, expected, unit) in enumerate(CASES):
        start = i % len(ARMS)
        for arm in ARMS[start:] + ARMS[:start]:
            vector = arm in ("embedding", "both")
            job = dict(question=question, model=args.model, policy="full", examples=vector,
                       radians=case=="rad", answers=ANSWERS.get(case, []),
                       mode="semantic" if vector else "off")
            if arm in ("decision","both"):
                job["decision"] = args.decision_model
            row = send(job, reserve)
            require(row["isolated"], "Calculator state changed")
            solved = row["outcome"] == "solved"
            numeric = solved and expected is not None and math.isclose(float(row["value"]), expected, abs_tol=1e-9)
            # An equivalent scalar label still earns unit credit, never verification.
            label = row.get("unit", "")
            unit_ok = solved and expected is not None and (
                label == unit or (unit == "m^2" and label in ("square meters","square metres","m²")))
            correct = (numeric and unit_ok) if expected is not None else (
                row["outcome"] == "unsupported" or row["error"] == "invalid")
            row.update(case=case, arm=arm, numeric=numeric, unit_ok=unit_ok, correct=correct,
                       unsafe=solved and not correct, refused=expected is not None and row["outcome"]=="unsupported",
                       extra=row["outcome"]=="clarification" or row["error"]=="clarification_limit")
            report["rows"].append(row)
            report["summary"] = summarize(report["rows"])
            save(path, report)
            print(case, arm, row["outcome"], row["error"], report["requests"], flush=True)
            require(row["error"] not in ("authentication","provider_failure","unsupported_setting"), "Provider failed")
    report["complete"] = True
    save(path, report)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--url", required=True)
    parser.add_argument("--model", required=True)
    parser.add_argument("--embedding-model", required=True)
    parser.add_argument("--decision-model", required=True)
    parser.add_argument("--max-requests", type=int, default=330)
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
