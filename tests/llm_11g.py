"""Offline 11G.1 freeze check. Never request inference or model discovery."""
import json
import os
from pathlib import Path
import tempfile

import llm_benchmark as bench
import llm_quality as quality
from llm_benchmark import require

HERE = Path(__file__).resolve().parent
LOCALES = ("en_US", "de_DE", "fr_FR")


def historical():
    return [c for c in quality.catalog() if {"units", "fresh"}.intersection(c["groups"])]


def holdout():
    for problem in json.loads((HERE / "llm_11g_holdout.json").read_text()):
        for locale in LOCALES:
            yield dict(id=f"11g-{problem['id']}-{locale}", locale=locale,
                       question=problem[locale], groups=["11g-holdout", problem["group"]],
                       expect=problem.get("expect", "solved"),
                       **{k: problem[k] for k in ("value", "unit", "inputs", "ignore") if k in problem})


def fingerprints():
    def digest(rows):
        return bench.digest(json.dumps(rows, sort_keys=True, separators=(",", ":")).encode())
    return dict(driver=bench.digest(bench.DRIVER.read_bytes()),
                library=bench.digest(bench.LIBRARY.read_bytes()),
                historical=digest(historical()), holdout=digest(list(holdout())),
                catalog=digest(quality.catalog()))


def settings(init, locale):
    with tempfile.TemporaryDirectory() as home, quality.isolated_environment(home):
        os.environ.update(LC_ALL=locale+".UTF-8", LANG=locale+".UTF-8")
        with bench.driver() as send:
            result = send(init)
            require(result.pop("locale") == locale, "Locale unavailable: "+locale)
            return result


def check():
    freeze = json.loads((HERE / "llm_11g_baseline.json").read_text())
    for name, digest in fingerprints().items():
        require(digest == freeze["sha256"][name], "Frozen input changed: "+name)
    for locale in (*LOCALES, "en_CA"):
        require(settings(freeze["init"], locale) == freeze["settings"], "Driver settings changed")
    old, new = historical(), list(holdout())
    require(len(old) == 26 and len(new) == 36, "Fixture count changed")
    catalog = quality.catalog() + new
    for field in ("question", "id"):
        require(len({c[field] for c in catalog}) == len(catalog), "Duplicate "+field)

    # Independent dimensional calculations, no calculator or model output.
    from math import isclose, sin, radians, cos
    mile, inch = 1.609344, 2.54
    answers = {
        "units-mixed": ((5*12+8)*inch, "cm"), "units-duration": (3*60+15, "min"),
        "units-rate": (90*mile/(1+30/60), "km/hr"), "units-compound": (36*1000/3600, "m/s"),
        "units-area": (6*4, "m^2"), "units-absolute": ((68-32)*5/9, "degC"),
        "units-rad": (sin(radians(30)), ""), "units-deg": (cos(0), ""),
        "units-ratio": (6*100/30, ""), "units-volume": (2*231*inch**3/1000, "L"),
        "units-mass": (8*453.59237/16, "g"), "units-changed": (4*mile, "km"),
        "units-omitted": ((2+2)*100+50, "cm"), "units-subtraction": (2*100-30, "cm"),
        "units-scalar": (13*7, ""), "units-percentage": (240*.15, ""),
        "fresh-length": (2*3*12, "in"), "fresh-clock": ((60+45)*60, "s"),
        "fresh-pace": (24/2, "km/hr"), "fresh-gap": (100-25, "cm"), "fresh-fraction": (68/4, ""),
        "11g-spool": ((3*100+45)*2, "cm"), "11g-seams": ((12+12)*10+8, "mm"),
        "11g-trim": (1.8*100-35, "cm"), "11g-tram": (18*60/24, "km/hr"),
        "11g-edging": (2*(11+7), "m"), "11g-rebate": (88*(1-.125), ""),
        "11g-reading": ((-13-32)*5/9, "degC"), "11g-label": (.75*100**2, "cm^2"),
    }
    for c in old + new:
        key = c["id"].removesuffix("-"+c["locale"])
        if key in answers:
            value, unit = answers[key]
            require(c["expect"] == "solved" and c["unit"] == unit and
                    isclose(float(c["value"]), value, rel_tol=1e-14), key)
        else:
            require(c["expect"] in ("unsupported", "reject", "clarify-gallons") and
                    c.get("value") is None, key)
    print("A verified offline. 26 historical and 36 held-out cases. No provider calls.")


if __name__ == "__main__":
    bench.DRIVER = bench.ROOT / "build/11g/driver-A"
    check()
