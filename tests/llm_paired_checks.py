"""Loopback tests of pairing, contract selection and hard request limits."""
from contextlib import redirect_stdout
from http.server import ThreadingHTTPServer
from io import StringIO
import json
import re
from pathlib import Path
import sys
import tempfile
import threading
from unittest.mock import patch

import llm_paired as paired
from llm_quality_checks import Provider
from llm_paired_report import report as summary


class Fixture(Provider):
    def do_GET(self):
        self.reply(dict(models=[dict(name=m, digest="1"*64) for m in
                               ("gemma4:26b-mlx", "nimble:latest", "nomic-embed-text:v1.5")]))

    def do_POST(self):
        body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        if self.path != "/api/chat":
            assert "format" not in body
        if self.path == "/api/chat":
            prompt = body["messages"][0]["content"]
            assert "United States" in prompt
            self.server.prompts.append(prompt)
            structured = "11G prompt=" in prompt
            self.server.structured.append(structured)
            expected = paired.generation_schema() if structured and self.server.constrain else "json"
            assert body["format"] == expected
            reply = dict(quantities=["35_in"], rpn="A", target="cm") if structured else dict(rpn="35_in", target="cm")
            if self.server.guide:
                reply = dict(rpn="100 80 - 80 / 100 *")
            if structured and self.server.malformed:
                reply = dict(quantities=["35_in"], rpn="private-expression")
            self.reply(dict(done=True, done_reason="stop",
                            message=dict(role="assistant", content=json.dumps(reply), thinking="private")))
        elif self.path == "/v1/systemone":
            category = "percentage_ratio" if self.server.guide else "length"
            answers = {k: dict(type="score", score=.95 if k == category else .1) for k in body["questions"]}
            answers["plain_arithmetic"] = dict(type="noul", noul=.1)
            self.reply(dict(answers=answers))
        elif self.path == "/api/embed":
            self.reply(dict(embeddings=[[1., 0.] for _ in body["input"]]))
        else:
            self.send_error(404)


def run(server, folder, cap, constrain=False, arms="ABCDE"):
    server.constrain = constrain
    server.guide = arms == "guide"
    server.prompts = []
    server.calls, server.structured = 0, []
    args = ["paired", "--url", f"http://127.0.0.1:{server.server_port}", "--output", folder,
            "--max-requests", str(cap), "--arms", arms]
    if constrain:
        args.append("--constrain")
    case_id = "core15" if server.guide else "core03"
    cases = [c for c in paired.cases_for("core30") if c["id"] == case_id]
    with patch.object(sys, "argv", args), patch("builtins.input", return_value="y"), \
            patch.object(sys.stdin, "isatty", return_value=True), patch.object(paired, "cases_for", return_value=cases), \
            redirect_stdout(StringIO()):
        paired.main()


def check_percentages():
    # Verify the six independent answers without evaluating model expressions.
    expected = {"growth": (351-260)*100/260, "discount-rate": (190-133)*100/190,
                "original-price": 140*8/7, "unknown-base": 63*100/18,
                "saving": 240*18/100, "total": 96*108/100}
    cases = paired.cases_for("percentage18")
    assert len(cases) == len({c["id"] for c in cases}) == 18
    assert {(c["groups"][-1], c["locale"]) for c in cases} == {
        (name, locale) for name in expected for locale in paired.freeze.LOCALES}
    assert all(c["value"] == expected[c["groups"][-1]] for c in cases)
    known = {c["question"] for c in paired.quality.catalog()}
    assert all(c["question"] not in known for c in cases)


if __name__ == "__main__":
    check_percentages()
    with ThreadingHTTPServer(("127.0.0.1", 0), Fixture) as server, tempfile.TemporaryDirectory() as folder:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            server.malformed = False
            run(server, folder, 100)
            report = json.loads(next(Path(folder).glob("*.json")).read_bytes())
            assert report["complete"] and report["requests"] == server.calls
            assert "".join(r["arm"] for r in report["rows"]) == "ABCDEBCDEA"
            assert server.structured == [r["arm"] != "A" for r in report["rows"]]
            assert "private" not in str(report)
            result = summary(report)
            assert result["all"]["comparisons"]["AB"]["ties"] == 2
            assert result["en_US"]["metrics"]["C"]["roles"]["decisions"]["calls"] == 0
            assert result["length"]["metrics"]["B"]["counts"]["correct_units"] == 2
            try:
                summary(dict(report, rows=report["rows"][:-1]))
                raise AssertionError("missing trial accepted")
            except ValueError:
                pass
            for row in report["rows"]:
                assert row["score"] == "pass", row
                assert bool(row["decisions"]) == (row["arm"] in "ABD")
                assert bool(row["embeddings"]) == (row["arm"] in "ABC")
            variants = paired.generation_schema()["oneOf"]
            assert [v["required"] for v in variants] == [
                ["quantities", "rpn", "target"], ["status", "question"], ["status", "reason"]]
            pattern = variants[0]["properties"]["rpn"]["pattern"]
            assert all(re.fullmatch(pattern, t) for t in ("A", "A B +", "A B * 100 /", "A 2 *", "A B % -"))
            assert not any(re.fullmatch(pattern, t) for t in ("35", "35_in", "A B 3 *", "Q", "A 1_cm convert"))
            with tempfile.TemporaryDirectory() as other:
                run(server, other, 100, constrain=True)
                constrained = json.loads(next(Path(other).glob("*.json")).read_bytes())
                assert constrained["generation_schema"] == paired.generation_schema()
                assert all(r["score"] == "pass" for r in constrained["rows"])
            with tempfile.TemporaryDirectory() as other:
                run(server, other, 100, arms="typed")
                typed = json.loads(next(Path(other).glob("*.json")).read_bytes())
                assert typed["requests"] == server.calls and server.structured == [False]*8
                assert [r["arm"] for r in typed["rows"]] == paired.TYPED + paired.TYPED[::-1]
                assert set(summary(typed)["all"]["comparisons"]) == {"A-A1", "A-A2", "A-A3", "A1-A3", "A2-A3"}
                for row in typed["rows"]:
                    assert bool(row["decisions"]) == (row["arm"] in {"A", "A2"})
                    assert bool(row["embeddings"]) == (row["arm"] in {"A", "A1"})
            with tempfile.TemporaryDirectory() as other:
                run(server, other, 100, arms="retrieval")
                comparison = json.loads(next(Path(other).glob("*.json")).read_bytes())
                assert [r["arm"] for r in comparison["rows"]] == ["A", "A2", "A2", "A"]
                assert server.structured == [False]*4 and comparison["requests"] == server.calls
                assert summary(comparison)["all"]["comparisons"]["A-A2"]["ties"] == 2
                for row in comparison["rows"]:
                    assert row["decisions"] and row["score"] == "pass"
                    assert bool(row["embeddings"]) == (row["arm"] == "A")
            with tempfile.TemporaryDirectory() as other:
                run(server, other, 100, arms="guide")
                guide = json.loads(next(Path(other).glob("*.json")).read_bytes())
                extra = guide["guide_extra"]
                assert len(extra.splitlines()) == 4 and "75 63 - 75 / 100 *" in extra
                assert [r["arm"] for r in guide["rows"]] == ["A", "A4", "A4", "A"]
                assert summary(guide)["all"]["comparisons"]["A-A4"]["ties"] == 2
                assert server.structured == [False]*4
                for row, prompt in zip(guide["rows"], server.prompts, strict=True):
                    assert row["decisions"] and row["embeddings"] and row["score"] == "pass"
                    assert "Choose by the requested result" in prompt
                    assert prompt.replace(extra, "") == server.prompts[0]
                    assert prompt.count(extra) == int(row["arm"] == "A4")
            server.malformed = True
            with tempfile.TemporaryDirectory() as other:
                run(server, other, 100, constrain=True)
                bad = json.loads(next(Path(other).glob("*.json")).read_bytes())
                assert "private-expression" not in str(bad)
                assert all(r["attempts"][0]["contract_error"] == "missing_target"
                           for r in bad["rows"] if r["arm"] != "A")
            try:
                run(server, folder, 2)
                raise AssertionError("budget ignored")
            except paired.bench.Stop as exc:
                assert "ceiling" in str(exc) and server.calls == 2
        finally:
            server.shutdown()
