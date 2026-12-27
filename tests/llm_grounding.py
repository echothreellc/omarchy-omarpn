"""Offline checks of 11G binding, expansion and isolated evaluation."""
import json
import math
from pathlib import Path
import subprocess
import sys


def check(driver):
    def send(**job):
        driver.stdin.write(json.dumps(job)+"\n")
        driver.stdin.flush()
        return json.loads(driver.stdout.readline())

    def run(question, rpn, quantities=None, target="", **options):
        reply = dict(rpn=rpn)
        if quantities is not None:
            reply.update(quantities=quantities, target=target)
        row = send(question=question, reply=json.dumps(reply), **options)
        if row["kind"] != "review":
            assert "value" not in row and "expanded" not in row
        return row

    def reject(reason, *args, **kwargs):
        row = run(*args, **kwargs)
        assert row == dict(kind="rejected", reason=reason), row

    def review(value, unit, *args, **kwargs):
        row = run(*args, **kwargs)
        assert row["kind"] == "review" and (row["value"], row["unit"]) == (value, unit), row
        assert row["question"] == args[0]
        return row

    speed = review("115.872768", "km/hr", "180 mi in 2 h and 30 min", "A B C + /",
                   ["180_mi", "2_hr", "30_min"], "km/hr", category="speed")
    assert speed["expanded"] == "180_mi 2_hr 30_min + / 1_km/hr convert"
    assert speed["target"] == "km/hr" and not speed["constants"] and not speed["unused"]
    assert [item["name"] for item in speed["bindings"]] == ["A", "B", "C"]

    # One occurrence can be referenced many times, never bound twice.
    row = review("20", "m", "6 m by 4 m", "A B + A B + +", ["6_m", "4_m"])
    assert row["expanded"] == "6_m 4_m + 6_m 4_m + +"
    reject("unbound_quantity", "6 m", "A B +", ["6_m", "6_m"])
    reject("unbound_literal", "6", "6 6 +")
    row = review("12", "m", "6 m + 6 m", "A B +", ["6_m", "6_m"])
    assert [item["occurrence"] for item in row["bindings"]] == [1, 2]
    reject("unknown_reference", "6 m", "A C +", ["6_m"])
    reject("unused_reference", "6 m and 4 m", "A", ["6_m", "4_m"])
    row = review("10", "m", "Lot 51: 4 m, 6 m, 4 m", "A B +", ["6_m", "4_m"])
    assert [item["occurrence"] for item in row["bindings"]] == [3, 2]
    assert row["unused"] == [dict(occurrence=1, source="51"), dict(occurrence=4, source="4")]
    review("21", "m", "7 m × 3", "A B *", ["7_m", "3"])
    review("136", "", " ".join(map(str, range(1, 17))), "A " + " ".join(c+" +" for c in "BCDEFGHIJKLMNOP"),
           list(map(str, range(1, 17))))

    # Rebind against the current revision only, even in the same process.
    reject("unbound_quantity", "5 m", "A B +", ["5_m", "3_m"])
    review("8", "m", "5 m\n3 m", "A B +", ["5_m", "3_m"])
    reject("unbound_quantity", "5 m\n4 m", "A B +", ["5_m", "3_m"])
    reject("unbound_literal", "7", "7 1.609344 *")
    assert run("7 mi", "A 1.609344 *", ["7_mi"])["kind"] == "invalid"
    assert run("7 mi", "A", ["7_mi"], "fake")["kind"] == "invalid"
    row = review("16", "", "8", "8 2 *")
    assert row["constants"] == ["2"] and len(row["bindings"]) == 1
    row = review("4", "", "2", "2 2 +")
    assert row["constants"] == ["2"] and row["bindings"][0]["name"] == "1"
    assert review("24", "", "12% of 200", "A B * 100 /", ["12", "200"])["constants"] == ["100"]
    assert run("circle", "pi euler *")["constants"] == ["pi", "euler"]

    review("-1.25", "", "−003,50 + +2.25", "-3.5 2.25 +")
    review("0.25", "", ".5 / 2", "0.5 2 /")
    review("6", "", "9-3", "9 3 -")
    review("2", "m", "5 m - 3 m", "A B -", ["5_m", "3_m"])
    review("2.5", "m", "1,50 m + 1 m", "A B +", ["1.5_m", "1_m"])
    review("2.5", "m", "1.50 m + 1 m", "A B +", ["1.5_m", "1_m"])
    assert run("two", "2")["kind"] == "clarification"
    reject("unbound_literal", "-3", "3")
    reject("unbound_literal", "3", "-3")
    reject("unbound_literal", "1.00000000000000000000001", "1")
    reject("unbound_literal", "123456789012345678901234567891", "123456789012345678901234567890")
    for ambiguous in ["1,200.25", "1 000", "1.2.3", "1e3", "1e-3", "--3", "1,000", "− 3", "value − 3", "three"]:
        row = run(ambiguous, "3")
        assert row["kind"] == "clarification" and row["reason"] == "explicit_digits_required", (ambiguous, row)
    row = review("90000", "cm^2", "9_m^2 in cm^2", "A", ["9_m^2"], "cm^2")
    assert not row["unused"]
    reject("unbound_quantity", "9 m^2", "A B *", ["9_m^2", "2"])
    review("81", "", "9^2", "9 2 ^")
    review("0.5", "", "30°", "A sin", ["30_deg"], angle="RAD")
    review("0", "degC", "32 °F", "A", ["32_degF"], "degC")
    reject("incompatible_units", "32 °F and 10 °F", "A B -", ["32_degF", "10_degF"])
    reject("incompatible_units", "5 m + 3 s", "A B +", ["5_m", "3_s"])
    reject("incompatible_units", "7 m", "A", ["7_m"], "s")
    reject("missing_units", "7 m", "7", category="length")
    reject("missing_units", "7 m", "A", ["7"], "cm")
    # An unsupported unary operation must fail closed and leave the next job usable.
    assert run("7 m", "A abs", ["7_m"])["kind"] == "rejected"
    review("7", "m", "7 m", "A", ["7_m"])
    reject("arithmetic", "5 / 0", "5 0 /")
    reject("underflow", "7", "7 +")
    reject("result_count", "7 3", "7 3")
    reject("magnitude", "151!", "151 fact")
    reject("depth_limit", "7", "A "*33 + "+ "*32, ["7"])
    # The generated target and convert consume the last two token slots.
    review("44100", "cm", "7 m", "A 2 abs * " + "A + "*61, ["7_m"], "cm")
    reject("token_limit", "7 m", "A " + "A + "*63, ["7_m"], "cm")
    reject("invalid_question", "7"*8193, "7")

    assert run("7 miles in km", "A", ["7_mile"], "km")["kind"] == "invalid"
    review("11.265408", "km", "7 miles in km", "A", ["7_mi"], "km")

    # Semantically wrong proposals remain visible as such to the scorer.
    # Equal values and compatible dimensions do not establish intent.
    row = review("7", "km", "7 miles in meters", "A", ["7_km"], "km")
    assert row["bindings"][0]["quantity"] == "7_km" and row["target"] == "km"
    assert review("14", "m", "7 m", "A 2 *", ["7_m"])["constants"] == ["2"]
    review("50", "degF", "rise of 10 °C", "A", ["10_degC"], "degF")


    # Check every rendered retrieval example against the existing library,
    # keeping the multilingual holdout outside prompt development.
    library = Path(__file__).resolve().parents[1] / "src/knowledge.json"
    for entry in json.loads(library.read_bytes())["entries"]:
        example = entry["example"]
        hint, = send(ids=[entry["id"]])["hints"]
        reply = hint.splitlines()[2]
        result = send(question=example["question"], reply=reply)
        expected = json.loads(reply).get("status", "review")
        assert result["kind"] == expected, (entry["id"], result)
        if expected == "review":
            assert not result["unused"], entry["id"]
            value = float(example["expected"].split("_")[0])
            assert math.isclose(float(result["value"]), value, rel_tol=1e-9), entry["id"]
            assert result["unit"] == entry.get("native", {}).get("target", ""), entry["id"]


with subprocess.Popen([sys.argv[1], "--11g"], text=True, encoding="utf-8",
                      stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
    check(proc)
    proc.stdin.close()
    assert proc.wait(timeout=5) == 0
