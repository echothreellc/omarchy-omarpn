"""Run manually with python3 -B tests/llm_quality_checks.py after a quality dry run."""
from contextlib import redirect_stdout
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from io import StringIO
import json
from pathlib import Path
import sys
import tempfile
import threading
import unittest
from unittest.mock import patch

import llm_quality as quality


class Provider(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def reply(self, data):
        self.server.calls += 1
        body = json.dumps(data).encode()
        self.send_response(200)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        self.reply(dict(models=[dict(name=m) for m in ("solver", "embed", "decision")]))

    def do_POST(self):
        body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        if self.path == "/api/embed":
            self.reply(dict(embeddings=[[1., 0.] for _ in body["input"]]))
        elif self.path == "/v1/systemone":
            answers = {k: dict(type="score", score=.95 if k == "no_units_used" else .1)
                       for k in body["questions"]}
            answers["plain_arithmetic"] = dict(type="noul", noul=.95)
            self.reply(dict(answers=answers))
        elif self.path == "/api/chat":
            self.reply(dict(done=True, done_reason="stop",
                            message=dict(role="assistant", content='{"rpn":"38 47 +"}', thinking="private")))
        else:
            self.send_error(404)


class QualityChecks(unittest.TestCase):
    def test_catalog(self):
        cases = quality.catalog()
        for group, size in [("core30", 30), ("percent15", 15), ("reverse", 3), ("baseline50", 50),
                            ("held10", 10), ("retrieval", 32), ("canada", 6)]:
            self.assertEqual(len(quality.select(cases, [group], [])), size)
        self.assertEqual(len(quality.select(cases, ["percent15", "reverse"], ["core14"])), 15)
        with self.assertRaises(quality.Stop):
            quality.select(cases, ["missing"], [])

    def test_scoring(self):
        row = dict(isolated=True, outcome="solved", value="11.7", error="none", attempts=[])
        case = dict(expect="solved", value=11.7, reference="percent.tipamount")
        self.assertEqual(quality.score(case, row), "pass")
        self.assertFalse(row["hit"])
        self.assertEqual(quality.score(case, dict(row, value="7.605")), "wrong")
        self.assertEqual(quality.score(dict(case, unit="cm"), dict(row, unit="cm", verified=False)), "wrong-unit")
        self.assertEqual(quality.score(case, dict(row, outcome="failed", error="invalid")), "failed")
        with self.assertRaises(quality.Stop):
            quality.score(case, dict(row, error="timeout"))

    def test_comparison(self):
        with tempfile.TemporaryDirectory() as d:
            a, b = Path(d)/"a.json", Path(d)/"b.json"
            cases = quality.select(quality.catalog(), ["tax"], [])
            rows = [dict(id=c["id"], groups=c["groups"], score=s) for c, s in zip(cases, ["pass", "wrong"])]
            report = dict(format=quality.FORMAT, complete=True, cases=cases, rows=rows, repeat=1,
                          model="demo", decision="decision", embedding="embed", driver="mock", country="on",
                          currency="on", mode="semantic", library="x", runner="y", revisions={}, settings={})
            a.write_text(json.dumps(report))
            rows[0]["score"], rows[1]["score"] = "wrong", "pass"
            b.write_text(json.dumps(report))
            with redirect_stdout(StringIO()) as text:
                quality.compare([a, b])
            self.assertIn("regressed core11", text.getvalue())
            self.assertIn("improved pct06", text.getvalue())
            report["complete"] = False
            b.write_text(json.dumps(report))
            with self.assertRaises(quality.Stop), redirect_stdout(StringIO()):
                quality.compare([a, b])

    def test_driver(self):
        with tempfile.TemporaryDirectory() as d, ThreadingHTTPServer(("127.0.0.1", 0), Provider) as server:
            server.calls = 0
            threading.Thread(target=server.serve_forever, daemon=True).start()
            self.addCleanup(server.shutdown)
            args = ["quality", "--output", d, "--url", f"http://127.0.0.1:{server.server_port}",
                    "--model", "solver", "--embedding-model", "embed", "--decision-model", "decision",
                    "--case", "core01", "--case", "search-tune01", "--repeat", "2"]

            def run(*extra):
                with patch.object(sys, "argv", args+list(extra)), patch("builtins.input", return_value="y"), \
                        patch.object(sys.stdin, "isatty", return_value=True), redirect_stdout(StringIO()):
                    quality.main()

            run("--dry-run")
            self.assertEqual(server.calls, 0)
            run()
            path = next(Path(d).glob("*.json"))
            report = json.loads(path.read_text())
            self.assertTrue(report["complete"])
            self.assertEqual(report["requests"], server.calls)
            self.assertEqual(report["summary"]["core30"]["pass"], 2)
            self.assertEqual(len(report["rows"]), 4)
            self.assertNotIn("private", path.read_text())
            with redirect_stdout(StringIO()):
                quality.compare([path, path])
            before = server.calls
            with self.assertRaisesRegex(quality.Stop, "ceiling"):
                run("--max-requests", "1")
            self.assertEqual(server.calls, before+1)


if __name__ == "__main__":
    unittest.main()
