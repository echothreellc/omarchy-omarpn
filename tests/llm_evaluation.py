"""Offline regression checks for the benchmark, using an isolated loopback provider."""
from contextlib import contextmanager, redirect_stdout
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from io import StringIO
import json
import os
from pathlib import Path
import sys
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
        assert self.path == "/api/chat"
        body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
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
            if interrupt and "question" in job:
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
                           attempts=[dict(status=status, repair=False) for status in statuses]))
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
        os.environ.update(XDG_CONFIG_HOME=temp, XDG_STATE_HOME=temp, HOME=temp, TEST_KEY="private-key")
        state = root / "omarpn-cli"
        state.mkdir()
        (state / "config").write_text(f"llm_url = http://127.0.0.1:{server.server_port}\n"
                                      "llm_provider = ollama\nllm_model = one\nllm_api_key_env = TEST_KEY\n")
        for name in ("session", "history", "startup.rpn"):
            (state / name).write_text("private-session")
        def snapshot():
            return {f.name: f.read_bytes() for f in state.iterdir()}
        def latest():
            return max(bench.OUTPUT.glob("*.json"))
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


if __name__ == "__main__":
    main()
