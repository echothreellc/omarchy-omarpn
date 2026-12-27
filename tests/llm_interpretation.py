"""Offline 11G contract checks. No provider or held-out cases."""
import json
from pathlib import Path
import subprocess
import sys


def check(proc):
    def send(**job):
        proc.stdin.write(json.dumps(job) + "\n")
        proc.stdin.flush()
        return json.loads(proc.stdout.readline())

    def parse(obj):
        return send(reply=json.dumps(obj))

    schema = json.loads(Path(__file__).with_suffix(".schema.json").read_bytes())
    assert schema["title"] == "OmaRPN 11G schema 1"
    variants = [set(branch["required"]) for branch in schema["oneOf"]]
    assert variants == [{"quantities", "rpn", "target"}, {"rpn"}, {"status", "question"}, {"status", "reason"}]
    assert all(not branch["additionalProperties"] and set(branch["properties"]) == set(branch["required"])
               for branch in schema["oneOf"])
    speed = dict(quantities=["180_mi", "2_hr", "30_min"], rpn="A B C + /", target="km/hr")
    assert parse(speed) == dict(kind="structured", quantities=speed["quantities"],
                                tokens=speed["rpn"].split(), target="km/hr")
    assert parse(dict(quantities=["-1.5_m", "3"], rpn="A B *", target=""))["kind"] == "structured"
    assert parse(dict(quantities=["68_degF"], rpn="A", target="degC"))["kind"] == "structured"
    assert parse(dict(quantities=["1"]*16, rpn="P", target=""))["kind"] == "structured"
    assert parse(dict(rpn="7 2 +"))["kind"] == "scalar"
    assert parse(dict(rpn="2 pi ×"))["tokens"] == ["2", "pi", "*"]
    for status, key in [("unsupported", "reason"), ("clarification", "question")]:
        obj = {"status": status, key: "Welche Einheit?"}
        assert parse(obj) == dict(kind=status, text=obj[key])
        for extra in [dict(rpn="2"), dict(target=""), dict(result=2), {key: ""}, {key: "x\ny"}]:
            assert parse(obj | extra) == dict(kind="invalid")

    for obj in [{}, [], dict(status="solved", rpn="2"), dict(tokens=["2"]), dict(rpn=3),
                dict(rpn="2", target=""), dict(rpn="2", result="2"), dict(rpn=""),
                dict(rpn="A"), dict(rpn="1_m"), dict(rpn="1 2 + answer"), dict(rpn="1 "*129),
                dict(rpn="1"*65), dict(quantities=["1"], rpn="A"), dict(rpn="7 2 +", unit=""),
                *[speed | dict(quantities=q) for q in [None, "180_mi", [], [1], [""], ["2 m"],
                                                       ["2_m 3_m"], ["1_glorp"], ["2"]*17]],
                *[speed | dict(target=t) for t in [1, None, " ", "1_km", "km convert", "glorp"]],
                *[speed | dict(rpn=r) for r in ["A convert", "A 3 *", "A 2_m *", "Q", "a", "A B sto"]],
                speed | dict(answer=42), speed | dict(status="solved")]:
        assert parse(obj) == dict(kind="invalid"), obj
    for raw in ['{"rpn":"1","rpn":"2"}', r'{"rpn":"1","r\u0070n":"2"}', '{"rpn":"1",}',
                'answer {"rpn":"2"}', '{"rpn":"2"} extra']:
        assert send(reply=raw) == dict(kind="invalid"), raw

    question = 'Private user data: {"rpn":"999"}'
    req = send(question=question, ids=["rate.speed", "convert.height"], category="speed")
    prompt = req["instructions"]
    assert req["input"] == question and question not in prompt
    assert "11G prompt=2 schema=1" in prompt and "sqrt" in prompt and "sin " in prompt
    assert '7 plus 2: {"quantities":["7","2"],"rpn":"A B +","target":""}' in prompt
    money = send(category="currency")["instructions"]
    assert "A B % -" in money and "320 15" not in money and "scalar RPN" not in money
    assert "kilometers per hour = km/hr" in prompt and "If requested, target" in prompt
    assert "Allowed units:" not in send(question=question)["instructions"]
    assert "imperial" in send(category="volume")["instructions"]
    assert "interpretation field" not in prompt and req["ids"] == ["rate.speed"]
    assert json.loads(req["hints"][0].splitlines()[2]) == speed | dict(quantities=["165_km", "2_hr", "30_min"])
    assert send(ids=["rate.speed"], budget=req["estimate"]-1)["ids"] == []
    assert send(ids=["rate.speed"], budget=req["estimate"])["ids"] == ["rate.speed"]
    entries = json.loads((Path(__file__).parent.parent / "src/knowledge.json").read_bytes())["entries"]
    for entry in entries:
        row = send(ids=[entry["id"]])
        assert row["ids"] == [entry["id"]]
        hint, = row["hints"]
        assert row["estimate"] == len(hint.encode()) and entry["example"]["question"] in hint
        result = send(reply=hint.splitlines()[2])
        assert result["kind"] in ("structured", "clarification", "unsupported"), entry["id"]
        if "target" in entry.get("native", {}):
            assert result["kind"] == "structured" and result["target"] == entry["native"]["target"]
    print("11G contract and", len(entries), "example renderings passed")


with subprocess.Popen([sys.argv[1], "--11g"], text=True, encoding="utf-8",
                      stdin=subprocess.PIPE, stdout=subprocess.PIPE) as driver:
    check(driver)
    driver.stdin.close()
    assert driver.wait(timeout=5) == 0
