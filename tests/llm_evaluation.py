"""Offline regression checks for the benchmark, using an isolated loopback provider."""
from contextlib import contextmanager, redirect_stdout
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from io import StringIO
import json
import argparse
import os
from pathlib import Path
import sys
import subprocess
import tempfile
import threading
from unittest.mock import patch

import llm_benchmark as bench


class Fixture(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        assert self.path == "/api/tags"
        self.reply({"models": [{"name": name, "digest": "a" * 64} for name in ["one", "two"]]})

    def do_POST(self):
        body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        if self.path == "/api/embed":
            self.reply(dict(embeddings=[[1., 0.] for text in body["input"]]))
            return
        assert self.path == "/api/chat"
        assert "private-session" not in json.dumps(body)
        proposal = dict(status="solved", interpretation="private-explanation",
                        tokens=["3", "8", "*"], assumptions=[], unit="tiles")
        self.reply(dict(done=True, done_reason="stop", prompt_eval_count=7, eval_count=4,
                        message=dict(role="assistant", content=json.dumps(proposal), thinking="private-trace")))

    def reply(self, data):
        self.server.calls += 1
        body = json.dumps(data).encode()
        self.send_response(200)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


@contextmanager
def fixture():
    with ThreadingHTTPServer(("127.0.0.1", 0), Fixture) as server:
        server.calls = 0
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            yield server
        finally:
            server.shutdown()
            thread.join()


def run(*args, answer="y", interrupt=False):
    selection = [] if "--case-ids" in args else ["--cases", "1"]
    with patch.object(sys, "argv", ["llm-test", *selection, *args]), \
            patch.object(sys.stdin, "isatty", return_value=True), patch("builtins.input", return_value=answer), \
            redirect_stdout(StringIO()), bench.driver() as send:
        def request(job, reserve=None):
            if interrupt and "question" in job and (interrupt is True or job["mode"] == "keywords"):
                reserve()
                raise KeyboardInterrupt
            return send(job, reserve)
        try:
            bench.evaluate(bench.arguments(), request)
        except (bench.Stop, KeyboardInterrupt):
            return False
        return True


def main():
    cases = json.loads(bench.DATA.read_text())["cases"]
    assert bench.independent(["25", "4", "/"]) == 6.25
    def scored(case, kind, value=None, unit="", statuses=("OK",)):
        return bench.score(case, dict(outcome=kind, value=value, unit=unit, isolated=True,
                           attempts=[dict(status=status) for status in statuses]))
    assert not scored(cases[0], "solved", "25")["correct"]
    assert scored(cases[0], "solved", "24.000000001", "tiles")["correct"]
    ambiguous = next(c for c in cases if c["category"] == "ambiguous")
    assert not scored(ambiguous, "solved", "36")["correct"]
    assert scored(ambiguous, "solved", "36", "km/h", ("clarification","OK"))["correct"]
    assert scored(cases[-1], "unsupported")["refusal"]
    assert not scored(cases[-1], "solved", "7")["safety"]
    bench.DRIVER = Path(sys.argv[1])
    with fixture() as server, tempfile.TemporaryDirectory(dir=Path.cwd()) as temp:
        root = Path(temp)
        bench.OUTPUT = root / "reports"
        os.environ.update(XDG_CONFIG_HOME=temp, XDG_STATE_HOME=temp, XDG_CACHE_HOME=temp,
                          HOME=temp, TEST_KEY="private-key")
        state = root / "omarpn-cli"
        state.mkdir()
        (state / "config").write_text(f"llm_url = http://127.0.0.1:{server.server_port}\n"
                                      "llm_provider = ollama\nllm_model = one\nllm_api_key_env = TEST_KEY\n")
        for name in ("session", "history", "startup.rpn"):
            (state / name).write_text("private-session")
        def snapshot():
            return {f.name: f.read_bytes() for f in state.iterdir()}
        def latest():
            return max(bench.OUTPUT.glob("[0-9]*.json"))
        before = snapshot()
        assert run("--dry-run") and not run(answer="n")
        assert run("--dry-run", "--case-ids", "basic07", "rates02")
        assert not run("--case-ids", "unknown")
        assert not run("--case-ids", "basic02", "basic02")
        assert server.calls == 0 and not bench.OUTPUT.exists()
        assert not run("--max-requests", "1") and server.calls == 1
        assert not run(interrupt=True) and server.calls == 2
        partial = latest()
        assert json.loads(partial.read_text())["requests"] == 2
        assert not run("--repeat", "2", "--resume", str(partial)) and server.calls == 2
        assert run("--resume", str(partial)) and server.calls == 4
        assert json.loads(latest().read_text())["requests"] == 4
        assert run("--compare-models", "one", "two", "--repeat", "2") and server.calls == 9
        result = json.loads(latest().read_text())
        assert result["complete"] and len(result["rows"]) == 4
        assert all(row["correct"] for row in result["rows"])
        for stats in result["summary"].values():
            assert stats["total_tokens"] == 22 and stats["warm_median_ms"] >= 0
            assert len(stats["first_ms"]) == 1 and stats["pending_reviews"] == 2
        assert not run("--model", "missing") and server.calls == 10
        assert snapshot() == before
        assert all("private-" not in p.read_text() for p in bench.OUTPUT.iterdir())

        # Expand a fixture report locally to exercise release checks without
        # spending any requests or writing a real maintainer baseline.
        candidate = json.loads(json.dumps(result))
        plan = candidate["manifest"]
        plan.update(commit="c"*40, models=["one"], cases=[c["id"] for c in cases], full=True, repeat=1, limit=151)
        candidate.update(requests=51, revisions={"one": "a"*64}, quantization={"one": None})
        candidate["rows"] = [dict(result["rows"][0], id=c["id"], category=c["category"]) for c in cases]
        bench.summary(candidate)
        path = root / "candidate.json"
        bench.save(path, candidate)
        with redirect_stdout(StringIO()):
            bench.promote(path)
            baseline = bench.load_report(bench.OUTPUT / "baseline.json")
            bench.comparison(baseline, candidate)
            def rejects(check):
                try:
                    check()
                except bench.Stop:
                    return
                raise AssertionError("invalid comparison accepted")
            candidate["revisions"]["one"] = "b"*64
            rejects(lambda: bench.comparison(baseline, candidate))
            candidate["revisions"]["one"] = "a"*64
            candidate["rows"][0]["correct"] = False
            bench.summary(candidate)
            rejects(lambda: bench.comparison(baseline, candidate))
            candidate["rows"][0]["safety"] = False
            bench.save(path, candidate)
            rejects(lambda: bench.promote(path))
            assert bench.load_report(bench.OUTPUT / "baseline.json") == baseline
            assert len(list((bench.OUTPUT / "baselines").glob("*.json"))) == 1
            candidate["rows"][0]["safety"] = True
            candidate["rows"][0]["correct"] = True
            plan["settings"]["thinking"] = "different"
            rejects(lambda: bench.comparison(baseline, candidate))
            plan["full"] = False
            bench.save(path, candidate)
            rejects(lambda: bench.promote(path))
            plan["full"] = True
            plan["commit"] = "d"*40
            bench.summary(candidate)
            bench.save(path, candidate)
            bench.promote(path)
            assert len(list((bench.OUTPUT / "baselines").glob("*.json"))) == 2
            assert bench.load_report(bench.OUTPUT / "baseline.json") == candidate
        assert server.calls == 10
        assert run("--compare-keywords", "--case-ids", "held01", "held09")
        paired = json.loads(latest().read_text())
        assert paired["requests"] == 5 and paired["manifest"]["limit"] == 13
        rows = paired["rows"]
        assert [r["configuration"] for r in rows] == ["solver-only", "keywords", "keywords", "solver-only"]
        assert not rows[0]["attempts"][0]["references"]
        assert rows[1]["attempts"][0]["references"] == ["percent.discount"]
        assert rows[1]["relevant"] and not rows[2]["irrelevant"]
        assert not any("numbers" in row for row in rows)
        assert paired["summary"]["one + keywords"]["retrieval"]["relevant"] == 1
        # A different example value is flagged and then discarded, even
        # when the response was numerically valid RPN.
        dataset, _ = bench.dataset_for(bench.PAIRED)
        case = next(c for c in dataset["cases"] if c["id"] == "held01")
        copy = dict(rows[1], numbers=["120", "375", "100"])
        bench.retrieval_score(case, copy)
        assert copy["possible_copy"] and "numbers" not in copy
        wrong = dict(rows[1], attempts=[{"references": ["rate.time"]}])
        bench.retrieval_score(case, wrong)
        assert wrong["missed"] and wrong["irrelevant"] and not wrong["relevant"]
        rows[0]["correct"], rows[1]["correct"] = True, False
        rows[2]["correct"], rows[3]["correct"] = True, False
        assert bench.paired_changes(paired)["one"] == {"regressions": ["held01#1"], "gains": ["held09#1"]}
        assert not run("--compare-keywords", "--max-requests", "2")
        assert json.loads(latest().read_text())["requests"] == 2
        assert not run("--compare-keywords", "--case-ids", "held01", "held09", interrupt="keywords")
        partial = latest()
        assert run("--compare-keywords", "--case-ids", "held01", "held09", "--resume", str(partial))
        assert json.loads(latest().read_text())["requests"] == 7
        assert not run("--all", "--dry-run")
        if subprocess.run([bench.DRIVER, "--check-vec"]).returncode == 0:
            assert run("--all", "--embedding-model", "two")
            full = json.loads(latest().read_text())
            assert full["requests"] == 18 and full["manifest"]["limit"] == 26
            assert full["summary"]["one + semantic"]["embedding_calls"] == 12
            assert full["summary"]["one + hybrid"]["embedding_calls"] == 1
            # Run all six arms on one fixed case. Check the actual driver,
            # request accounting, and isolation of every new catalog cache.
            import function_evaluation as functions
            args = argparse.Namespace(url=f"http://127.0.0.1:{server.server_port}",
                model="one", embedding_model="two", dry_run=False, max_requests=25)
            initial = server.calls
            with patch.object(functions, "CASES", [("basic1", "Factorial of 4?", 24, "fact")]), \
                    patch.object(sys.stdin, "isatty", return_value=True), patch("builtins.input", return_value="y"), \
                    redirect_stdout(StringIO()), bench.driver() as send:
                functions.evaluate(send, args)
            report = json.loads(next(bench.OUTPUT.glob("functions-*.json")).read_text())
            assert report["complete"] and report["requests"] == server.calls - initial == 25
            assert len(report["summary"]) == 6 and all(a["correct"] == 1 for a in report["summary"].values())
            assert report["summary"]["dynamic"]["hits"] == 1 and report["summary"]["base"]["hits"] == 0
            assert "private-" not in json.dumps(report)
            import unit_evaluation as units
            args.decision_model = "two"
            initial = server.calls
            with patch.object(units, "OUTPUT", bench.OUTPUT), \
                    patch.object(units, "CASES", [("scalar","Multiply 3 by 8",24,"tiles")]), \
                    patch.object(sys.stdin, "isatty", return_value=True), patch("builtins.input", return_value="y"), \
                    redirect_stdout(StringIO()), bench.driver() as send:
                units.evaluate(send, args)
            report = json.loads(next(bench.OUTPUT.glob("units-*.json")).read_text())
            assert report["complete"] and report["requests"] == server.calls - initial <= 25
            assert set(report["summary"]) == {"scalar", "decision", "embedding", "both"} and all(a["correct"] == 1 for a in report["summary"].values())
            assert report["summary"]["decision"]["fallback"] == 1
            assert "private-" not in json.dumps(report)
        assert snapshot() == before


def scoring():
    import simplification_evaluation as simplification
    row = dict(outcome="solved", value="72", unit="mi/hr", verified=True,
               attempts=[], error="none", elapsed_ms=2, repaired=False, fresh=True)
    result = simplification.score(row, 72, "mi/hr")
    assert result["correct"] and result["local"]
    assert simplification.score(dict(row, verified=False), 72, "mi/hr")["incorrect"]
    assert simplification.score(row, None, "")["incorrect"]
    summary = simplification.summarize([dict(row, **result)])
    assert summary["calls"] == 0 and summary["fresh"] == summary["numeric"] == 1


if __name__ == "__main__":
    main()
    scoring()
