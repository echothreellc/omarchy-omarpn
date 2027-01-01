"""Exercise provider diagnostics through a real terminal against loopback only."""
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import gzip
import json
import os
from pathlib import Path
import pty
from pty_helpers import finish, shell_modes
import re
import select
import signal
import sqlite3
import ssl
import subprocess
import sys
import tempfile
import termios
import threading
import time

binary = Path(sys.argv[1]).resolve()
vectors = subprocess.run([binary.with_name("omarpn_llm_driver"), "--check-vec"]).returncode == 0
tui = binary.name.endswith("-tui")


class Provider(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        self.handle_call(None)

    def do_POST(self):
        self.handle_call(json.loads(self.rfile.read(int(self.headers["Content-Length"]))))

    def handle_call(self, body):
        self.server.calls.append((self.command, self.path, self.headers.get("Authorization"), body))
        replies = {
            "/v1/models": {"data": [{"id": "demo"}]},
            "/api/tags": {"models": [{"name": "demo"}]},
            "/api/show": {"capabilities": ["completion"]},
            "/v1/embeddings": {"data": [{"embedding": [1, 0]}]},
            "/api/embed": {"embeddings": [[1, 0]]},
            "/v1/chat/completions": {"choices": [{"finish_reason": "stop", "message": message}]},
            "/api/chat": {"done": True, "done_reason": "stop", "message": message},
        }
        if body and isinstance(body.get("input"), list):
            if self.server.mode == "overlap":
                self.server.started.set()
                assert self.server.release.wait(5)
            vectors = [[1, 0] if ("Price after discount" in text or "private price" in text
                                   or "private discount" in text or "RPN y x %" in text)
                       else [0, 1] for text in body["input"]]
            replies["/api/embed"] = {"embeddings": vectors}
            replies["/v1/embeddings"] = {"data": [{"embedding": v, "index": i}
                                                for i, v in reversed(list(enumerate(vectors)))]}
        if self.path == "/v1/systemone" and self.server.mode == "units":
            questions = body["questions"]
            if len(questions) == 20:
                assert questions["plain_arithmetic"]["type"] == "noul"
                candidates = {"no_units_used", "time"} if body["state"] == "18 plus 27?" else {"ambiguous"}
                if body["state"] == "Total of $12 and $7?":
                    candidates = {"currency"}
                replies[self.path] = {"answers": {name: dict(type="score", score=.96 if name in candidates else .1)
                                                    for name in questions if name != "plain_arithmetic"}}
                replies[self.path]["answers"]["plain_arithmetic"] = dict(type="noul", noul=.55)
            else:
                replies[self.path] = {"answers": {"units": dict(type="choice", choice="no_units_used",
                    probabilities={"no_units_used": .95, "time": .05})}}
        if self.path not in replies:
            self.send_error(404)
            return
        if self.server.mode == "redirect":
            self.send_response(307)
            self.send_header("Location", "/unexpected")
            # Frame the empty response explicitly. With EOF framing Qt can
            # retry the original GET when the server closes immediately.
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        if self.server.mode == "malicious":
            bad = "private-canary\x1b]52;c;example\x07\u202e"
            replies[self.path] = {"models": [{"name": bad}], "data": [{"id": bad}]}
        mode = self.server.mode
        if body and body.get("model") == "classifier" and mode != "normal" and self.path.endswith(("chat","completions")):
            mode = "normal"
            msg = dict(message, content='{"action":"calculate"}')
            if "choices" in replies[self.path]:
                replies[self.path]["choices"][0]["message"] = msg
            else:
                replies[self.path]["message"] = msg
        if body and isinstance(body.get("input"), list):
            mode = "normal"
        if mode in ("story", "units") and body.get("model") == "demo":
            assert self.server.answers
            reply = replies[self.path]
            msg = dict(message, content=json.dumps(self.server.answers.pop(0)))
            if "choices" in reply:
                reply["choices"][0]["message"] = msg
            else:
                reply["message"] = msg
        data = json.dumps(replies[self.path]).encode()
        status = 200
        if mode == "auth":
            status, data = 401, b"private-error-canary"
        if mode == "unavailable":
            status, data = 503, b"private-error-canary"
        if mode == "malformed":
            data = b'{"unfinished":'
        if mode == "oversized":
            data = b"x" * (128 * 1024 + 1)
        if mode == "compressed":
            data = gzip.compress(b"x" * (128 * 1024 + 1))
        self.send_response(status)
        if mode == "compressed":
            self.send_header("Content-Encoding", "gzip")
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        try:
            if mode in ("timeout", "cancel", "interrupted"):
                self.wfile.write(data[:1])
                if mode == "interrupted":
                    return
                # Hold a real partial reply until the client has cancelled.
                ready, release, finished = self.server.gate
                ready.set()
                release.wait(5)
                try:
                    self.wfile.write(data[1:])
                finally:
                    finished.set()
            else:
                self.wfile.write(data)
        except (BrokenPipeError, ConnectionResetError):
            pass  # The client closes the socket on cancellation or size rejection.


message = {"role": "assistant", "reasoning": "private-trace", "content": '{"answer":4}'}


class Terminal:
    def __init__(self, fd, full_screen):
        self.fd = fd
        self.full_screen = full_screen
        self.buffer = b""

    def send(self, text):
        os.write(self.fd, text.encode())

    def close_report(self):
        # Ctrl+L forces a complete frame even if ncurses can reuse the header.
        self.send("\x1b\x0c")
        self.expect("Stack [")

    def dismiss_review(self):
        if self.full_screen:
            self.close_report()
        else:
            self.send("\x1b")
            self.expect("RPN>")

    def confirmation(self):
        raw = b""
        while b"[y/N/always]?" not in plain_text(raw):
            raw += self.expect("?") + b"?"
        return raw

    def expect(self, token):
        token = token.encode()
        deadline = time.monotonic() + 5
        while token not in self.buffer:
            remaining = deadline - time.monotonic()
            if remaining <= 0 or not select.select([self.fd], [], [], remaining)[0]:
                raise AssertionError((token, self.buffer[-120:]))
            self.buffer += os.read(self.fd, 65536)
        before, _, self.buffer = self.buffer.partition(token)
        return before

    def wait_for_provider(self, ready):
        # A terminal write can block before the client dispatches the request.
        deadline = time.monotonic() + 3
        while not ready.is_set():
            remaining = deadline - time.monotonic()
            assert remaining > 0, ("provider request did not arrive", self.buffer[-500:])
            if select.select([self.fd], [], [], min(.02, remaining))[0]:
                self.buffer += os.read(self.fd, 65536)


@contextmanager
def terminal(env, *args, client=binary):
    master, slave = pty.openpty()
    termios.tcsetwinsize(slave, (45, 300))
    saved = shell_modes(slave)
    with subprocess.Popen([client, *args], stdin=slave, stdout=slave, stderr=slave, env=env) as proc:
        try:
            term = Terminal(master, client.name.endswith("-tui"))
            term.proc = proc
            term.expect("OmaRPN" if client.name.endswith("-tui") else "RPN>")
            yield term
            term.send("/quit\r")
            deadline = time.monotonic() + 5
            if client.name.endswith("-tui"):
                # A wide redraw can fill the PTY before the child reads /quit.
                # Drain through the switch back to the normal screen.
                term.expect("\x1b[?1049l")
            assert finish(proc, master, deadline - time.monotonic()) == 0
            restored = shell_modes(slave)
            assert restored == saved, ("shell modes changed", saved, restored)
        finally:
            if proc.poll() is None:
                proc.kill()
            os.close(slave)
            os.close(master)


def check_recovery(env, server, config, native, execution):
    server.calls.clear()
    config.write_text(config.read_text() + f"llm_execution = {execution}\nllm_timeout = 1\n")
    state = config.parent / "session"
    history = config.parent / "history"
    with terminal(env) as term:
        term.send("23 4 +\r")
        term.expect("27")
    before = state.read_bytes(), history.read_bytes()
    cases = [("auth", "llm_api_key_env"), ("unavailable", "Provider request failed"),
             ("interrupted", "Provider request failed"), ("malformed", "Invalid model response"),
             ("oversized", "HTTP > 128 KiB"), ("compressed", "Invalid model response"),
             ("timeout", "llm_timeout"), ("cancel", "Cancelled"), ("normal", "2 + 2 = 4")]
    with terminal(env) as term:
        for i, (mode, expected) in enumerate(cases):
            ready, release, finished = server.gate = (threading.Event(), threading.Event(), threading.Event())
            server.mode = mode
            if mode in ("auth", "normal", "cancel"):
                term.send("/llm inspect on\r")
                term.expect("scrollback")
                if not tui:
                    term.expect("RPN>")
            term.send("/llm test\r")
            if mode in ("cancel", "timeout"):
                term.wait_for_provider(ready)
                if mode == "cancel":
                    term.proc.send_signal(signal.SIGINT)
            try:
                assert b"private-error-canary" not in term.expect(expected)
            finally:
                release.set()
            if mode in ("cancel", "timeout"):
                assert finished.wait(2)
            if not tui:
                term.expect("RPN>")
            if mode in ("auth", "normal", "cancel", "unavailable"):
                term.send("/llm inspect\r")
                if mode in ("auth", "normal"):
                    report = term.expect("calls = 1")
                    assert b"input = 2 + 2" in report
                    assert not any(k in report for k in (b"private-error-canary", b"private-trace", b"fixture-only"))
                    if tui:
                        term.close_report()
                    if mode == "normal":
                        term.send("/llm inspect off\r")
                        term.expect("No inspection data")
                else:
                    term.expect("No inspection data")
                if not tui:
                    term.expect("RPN>")
            assert len(server.calls) == i + 1, (mode, server.calls)
        assert state.read_bytes() == before[0] and history.read_bytes() == before[1]
        term.send("5 +\r")
        term.expect("32")
    assert history.read_bytes().splitlines() == [b"23 4 +", b"5 +"]
    with terminal(env) as term:
        term.send("1 +\r")
        term.expect("33")
    assert len(server.calls) == len(cases)


def check_inspection_lifetime(env, server):
    server.calls.clear()
    with terminal(env) as term:
        for change in ("/config set llm_timeout 119", "/session new inspection", None):
            term.send("/llm inspect on\r")
            term.expect("scrollback")
            term.send("/llm test\r")
            term.expect("2 + 2 = 4")
            if change:
                term.send(change + "\r")
                time.sleep(0.1)
                term.send("/llm inspect\r")
                term.expect("No inspection data")
    with terminal(env) as term:
        term.send("/llm inspect\r")
        term.expect("No inspection data")
    assert len(server.calls) == 3


def check_security(env, server, config, native):
    env = env.copy()
    env.pop("MISSING_FIXTURE_KEY", None)
    server.calls.clear()
    original = config.read_text()
    # HTTP status is local. A missing credential blocks even explicit diagnostics.
    config.write_text("llm_url = http://192.0.2.1:11434\nllm_model = demo\n"
                      "llm_decision_model = classifier\nllm_embedding_model = embed\n"
                      "llm_api_key_env = MISSING_FIXTURE_KEY\n")
    with terminal(env, "--fresh") as term:
        term.send("/llm status\r")
        if tui:
            term.expect("LLM Status")
            assert b"\x1b[31m" in term.expect("Using unencrypted communications to API")
        term.expect("llm_consent = no")
        term.expect("llm_diagnostic_consent = no")
        if not tui:
            term.expect("Unencrypted HTTP")
        if tui:
            term.close_report()
    # Stop at credential lookup before opening a socket. Both public and
    # private prompts must work even if the other grant is already active.
    remote = config.read_text()
    actions = ["models", "test", "capabilities test"]
    if vectors:
        actions += ["retrieval build", "retrieval repair", "retrieval rebuild", "retrieval probe"]
    for scheme in ("http", "https"):
        config.write_text(remote.replace("http://", scheme + "://"))
        with terminal(env, "--fresh") as term:
            def finish(token):
                raw = term.expect(token)
                before = plain_text(raw)
                assert b"[y/N" not in before
                if tui:
                    term.close_report()
                return raw

            def approve_question(command):
                term.send(command + "\r")
                prompt = term.confirmation()
                assert b"Allow sending questions?" in prompt
                assert (b"Unencrypted HTTP" in prompt) == (scheme == "http")
                term.send("y\r")
                finish("llm_api_key_env")

            if vectors and scheme == "https":
                approve_question("/llm retrieval test private query")
            for action in actions:
                term.send("/llm " + action + "\r")
                prompt = plain_text(term.confirmation())
                assert b"Allow public diagnostics?" in prompt and b"Charges may apply." in prompt
                assert b"does not authorize questions" in prompt and b"MISSING_FIXTURE_KEY" in prompt
                assert (b"Unencrypted HTTP" in prompt) == (scheme == "http")
                assert ("/llm " + action).encode() in prompt
                if action == "retrieval probe":
                    assert b"OmaRPN. A square has four equal sides." in prompt
                if action in ("retrieval build", "retrieval repair", "retrieval rebuild"):
                    assert b"Full build requests" in prompt
                else:
                    assert b"Planned requests" in prompt
                term.send("\r")
                finish("Cancelled")
            term.send("/llm test\r")
            term.confirmation()
            term.send("YeS\r")
            term.expect("Test Result:")
            assert b"\x1b[31m" in finish("llm_api_key_env")
            for action in actions:
                term.send("/llm " + action + "\r")
                finish("llm_api_key_env")
            term.send("/llm status\r")
            status = finish("llm_diagnostic_consent = yes")
            assert b"llm_consent = " + (b"yes" if vectors and scheme == "https" else b"no") in status
            if vectors:
                if scheme == "http":
                    approve_question("/ask private question")
                term.send(("/ask repeated" if scheme == "https" else "/llm retrieval test repeated") + "\r")
                finish("llm_api_key_env")
    if vectors:
        config.write_text(remote)
        for command, key in (("/llm models", "diagnostics"), ("/ask private", "questions")):
            with terminal(env, "--fresh") as term:
                term.send(command + "\r")
                assert b"always" in term.confirmation()
                term.send("always\r")
                term.expect("llm_api_key_env")
            assert "llm_trust_" + key + " = " in config.read_text()
        with terminal(env, "--fresh") as term:
            for command in ("/llm test", "/llm retrieval test repeated"):
                term.send(command + "\r")
                assert b"[y/N" not in plain_text(term.expect("llm_api_key_env"))
                if tui:
                    term.close_report()
        saved = config.read_text()
        with terminal(env, "--fresh") as term:
            term.send("/config unset llm_trust_diagnostics\r")
            term.expect("llm_trust_diagnostics = —")
        assert "llm_trust_diagnostics =" not in config.read_text()
        with terminal(env, "--fresh") as term:
            term.send("/llm status\r")
            term.expect("llm_consent = yes")
            term.expect("llm_diagnostic_consent = no")
            if tui:
                term.close_report()
        config.write_text(saved.replace("llm_model = demo", "llm_model = changed"))
        with terminal(env, "--fresh") as term:
            term.send("/llm status\r")
            term.expect("llm_consent = no")
            term.expect("llm_diagnostic_consent = no")
            if tui:
                term.close_report()
    config.write_text(remote)
    if vectors and not tui:
        with terminal(env, "--fresh") as term:
            for key in ("\x03", "\x04", "\x1b"):
                term.send("/ask private-consent\r")
                term.confirmation()
                term.send(key)
                term.expect("Cancelled")
                term.expect("RPN>")
            term.send("/ask killed-secret\x01\x0bprivate-denied\r")
            term.expect("Allow sending questions to this provider?")
            term.confirmation()
            term.send("n\r")
            term.expect("Cancelled")
            assert not server.calls
            term.expect("RPN>")
    with terminal(env, "--fresh") as term:
        # Missing credentials stop the request before any socket opens.
        term.send("/ask fixture question\r")
        if vectors:
            prompt = term.confirmation()
            assert b"Unencrypted HTTP" in prompt and b"Charges may apply." in prompt
            assert b"MISSING_FIXTURE_KEY" in prompt and b"192.0.2.1:11434" in prompt
            assert b"llm_provider=" not in prompt and b"Embedding model" in prompt
            assert b"\x1b[31m" in prompt and b"\x1b[33m" in prompt
            term.send("\r")
            term.expect("Cancelled")
            term.send("/ask fixture question\r")
            term.confirmation()
            term.send("Y\r" if native else "YeS\r")
            term.expect("llm_api_key_env")
            term.send("/ask repeated question\r")
            assert b"[y/N" not in plain_text(term.expect("llm_api_key_env"))
        else:
            assert b"[y/N" not in plain_text(term.expect("No question was sent"))
            if tui:
                term.close_report()
    assert not server.calls
    if tui:
        config.write_text("llm_url = https://example.org/v1\nllm_model = demo\n")
        with terminal(env, "--fresh") as term:
            term.send("/llm status\r")
            term.expect("LLM Status")
            assert b"\x1b[32m" in term.expect("Using encrypted communications to API")
            termios.tcsetwinsize(term.fd, (10, 40))
            term.proc.send_signal(signal.SIGWINCH)
            term.expect("LLM Status")
            term.expect("Using encrypted communications to")
            term.expect("API")
            term.send("\x1b")
            time.sleep(.1)
    config.write_text(original)
    with terminal(env, "--fresh") as term:
        term.send("/llm models\r")
        provider = "Ollama" if native else "OpenAI-compatible"
        if tui:
            term.expect("Available Models")
        assert b"[y/N" not in plain_text(term.expect("Provider: " + provider))
        endpoint = f"http://127.0.0.1:{server.server_port}" + ("" if native else "/v1")
        term.expect("API endpoint: " + endpoint)
        term.expect("Solver model: demo")
        term.expect("Decision model: classifier")
        term.expect("Embedding model: embed")
        gap = term.expect("Available models (1)")
        if not tui:
            assert b"\r\n\r\n" in gap
        term.expect("demo")
        assert server.calls == [("GET", "/api/tags" if native else "/v1/models", "Bearer fixture-only", None)]
        server.calls.clear()
        if tui:
            term.close_report()
        term.send("/llm test\r")
        assert b"[y/N" not in plain_text(term.expect("Test Result:"))
        result_style = term.expect("2 + 2 = 4")
        assert (b"\x1b[32m" if tui else b"\x1b[1;32m") in result_style, result_style
        assert len(server.calls) == 1
        assert server.calls[0][3]["messages"][-1] == {"role": "user", "content": "2 + 2"}
        server.calls.clear()
        term.send("/llm status\r")
        term.expect("llm_consent = auto")
        if tui:
            term.close_report()
    assert not server.calls

    with terminal(env, "--fresh") as term:
        term.send("/config set llm_provider " + ("openai" if native else "ollama") + "\r")
        term.expect("Cleared llm_api_key_env")
        if tui:
            term.close_report()
    assert "FIXTURE_KEY" not in config.read_text()
    assert "llm_embedding_model" not in config.read_text()
    config.write_text(original)
    with terminal(env, "--fresh", "--no-config") as term:
        term.send("/llm test\r")
        term.expect("llm = off")
    assert not server.calls

    if not tui:
        for command in ("/llm test", "/llm capabilities test", "/ask test"):
            for args in ([command], [], ["--json"], ["--keys"]):
                subprocess.run([binary, *args], input="" if args == [command] else command + "\n",
                               text=True, capture_output=True, env=env, timeout=5)
        assert not server.calls
    for configured in (False, True):
        config.write_text("".join(line for line in original.splitlines(keepends=True)
                                  if configured and not line.split("=")[0].strip().endswith("_model")))
        with terminal(env, "--fresh") as term:
            term.send("/llm models\r")
            term.expect("Provider: " + (provider if configured else "not configured"))
            term.expect("API endpoint: " + (endpoint if configured else "not configured"))
            term.expect("Solver model: not configured")
            term.expect("Decision model: not configured")
            term.expect("Embedding model: not configured")
            gap = term.expect("Available models (1)" if configured else
                              "Configure the provider and API endpoint to list available models.")
            if configured:
                term.expect("demo")
            if not tui:
                assert b"\r\n\r\n" in gap
            else:
                term.send("\x1b")
                time.sleep(.1)
        assert len(server.calls) == int(configured)
        server.calls.clear()
    config.write_text(original)
    for mode, expected in [("redirect", "HTTP 3xx"), ("malicious", "Invalid model response")]:
        server.mode = mode
        with terminal(env, "--fresh") as term:
            term.send("/llm models\r")
            output = term.expect(expected)
            assert b"private-canary" not in output and b"[y/N" not in plain_text(output)
        assert len(server.calls) == 1, (mode, [call[:2] for call in server.calls])
        server.calls.clear()
    server.mode = "normal"


def check_tls(root, env, config):
    # Generate a disposable, untrusted certificate. Nothing enters the system trust store.
    key, cert = root / "key.pem", root / "cert.pem"
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)

    def issue(names):
        subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "1",
                        "-subj", "/CN=fixture.invalid", "-addext", "subjectAltName=" + names,
                        "-keyout", key, "-out", cert], check=True, capture_output=True, timeout=15)
        ctx.load_cert_chain(cert, key)
        return subprocess.check_output(["openssl", "x509", "-in", cert, "-noout", "-fingerprint",
                                        "-sha256"]).strip().split(b"=")[1]

    names = "IP:127.0.0.1,DNS:localhost"
    fingerprint = issue(names)
    hello = threading.Event()
    ctx.set_servername_callback(lambda *args: hello.set())
    with ThreadingHTTPServer(("127.0.0.1", 0), Provider) as tls:
        tls.calls = []
        tls.mode = "normal"
        tls.socket = ctx.wrap_socket(tls.socket, server_side=True)
        thread = threading.Thread(target=tls.serve_forever, daemon=True)
        thread.start()
        try:
            def request(term, answer=None, expected="2 + 2 = 4"):
                before = len(tls.calls)
                term.send("/llm test\r")
                if answer is not None:
                    prompt = plain_text(term.confirmation())
                    assert b"Untrusted certificate" in prompt
                    if tui:
                        assert fingerprint[:47] in prompt and fingerprint[48:] in prompt, prompt
                    else:
                        assert fingerprint in prompt
                    assert b"always" in prompt and b"fixture-only" not in prompt
                    assert len(tls.calls) == before
                    term.send(answer + "\r")
                assert b"[y/N" not in plain_text(term.expect(expected))
                assert len(tls.calls) == before + int(expected == "2 + 2 = 4")
                if tui:
                    term.close_report()

            for host in ("127.0.0.1", "localhost"):
                hello.clear()
                config.write_text(f"llm_model = demo\nllm_url = https://{host}:{tls.server_port}/v1\n"
                                  "llm_api_key_env = FIXTURE_KEY\n")
                with terminal(env, "--fresh") as term:
                    request(term, "", "Provider request failed")
                    assert hello.is_set()
                    request(term, "y")
                    request(term)
                assert "llm_trust_certificate" not in config.read_text()
                with terminal(env, "--fresh") as term:
                    request(term, "always")
                assert "llm_trust_certificate = " in config.read_text()
                with terminal(env, "--fresh") as term:
                    request(term)
                    fingerprint = issue(names)
                    request(term, "n", "Provider request failed")
            issue("DNS:wrong.example")
            with terminal(env, "--fresh") as term:
                request(term, expected="Provider request failed")
        finally:
            tls.shutdown()
            thread.join()


def solver_calls(server):
    return [c for c in server.calls if c[3] and c[3].get("model") == "demo"]


def check_tui_recovery(env, server, config):
    server.calls.clear()
    config.write_text(config.read_text() + "llm_timeout = 1\n")
    solved = dict(status="solved", interpretation="long explanation " * 24,
                  unit="liters", assumptions=[], tokens=["18", "25", "*"])
    with terminal(env) as term:
        def resize(cols, rows):
            termios.tcsetwinsize(term.fd, (rows, cols))
            term.proc.send_signal(signal.SIGWINCH)

        term.send("46379\r\x0c")
        term.expect("Stack [1]")
        files = [config.parent / name for name in ("history", "session")]
        before = [p.read_bytes() for p in files]
        for mode in ("cancel", "timeout"):
            server.mode = mode
            ready, release, finished = server.gate = (threading.Event(), threading.Event(), threading.Event())
            term.send("/ask private slow\r")
            try:
                term.wait_for_provider(ready)
                waiting = term.expect("Solver request")
                assert b"Evaluating: private slow" in waiting
                if mode == "cancel":
                    resize(30, 8)
                    term.expect("40 x 10")
                    term.proc.send_signal(signal.SIGINT)
                    time.sleep(.1)
                    resize(80, 24)
                    term.expect("Cancelled")
                else:
                    term.expect("llm_timeout")
            finally:
                release.set()
            assert finished.wait(2)

        server.mode = "story"
        server.answers = [{"status": "clarification", "question": "Private follow-up?"}, solved, solved]
        term.send("/ask private clarification\r")
        term.expect("Private follow-up?")
        term.expect("Scroll")
        resize(40, 10)
        term.expect("Question: private clarification")
        term.send("\x1b[6~" * 3)
        term.expect("Round 1 of 4, edit")
        term.expect("clarify it.")
        term.send("\x1b[5~" * 3)
        term.expect("Question: private clarification")
        resize(80, 24)
        term.expect("Private follow-up?")
        term.send("\x04")
        term.expect("Cancelled")
        term.send("/ask private resize\r")
        term.expect("Discard")
        resize(40, 10)
        term.expect("AI MAY MAKE MISTAKES - CHECK RESULTS")
        term.expect("Answer:")
        term.expect("✓ 450")
        term.expect("Evaluation Result")
        term.expect("Question: private resize")
        term.expect("Enter")
        term.expect("Accept")
        term.expect("•")
        term.expect("E")
        term.expect("Edit")
        term.expect("•")
        term.expect("Discard")
        term.send("\x1b[6~" * 8)
        term.expect("Check whether")
        resize(30, 8)
        term.expect("40 x 10")
        # Wait for Enter to be ignored while undersized, then for a complete
        # review frame before sending an isolated edit key.
        term.send("\r\x0c")
        term.expect("40 x 10")
        resize(90, 24)
        term.expect("Discard")
        term.send("\x0c")
        term.expect("Discard")
        term.send("E")
        term.expect("RPN ")
        term.expect("Review")
        resize(40, 10)
        term.expect("Answer:")
        term.expect("✓ 450")
        term.expect("Review")
        term.send("\x01\x0b1 0 /")
        term.expect("Division by zero")
        resize(90, 24)
        term.expect("Answer:")
        term.expect("✗ Division by zero")
        term.proc.send_signal(signal.SIGINT)
        term.expect("Stack [1]")
        term.send("65432\x0f/ask\r")
        term.expect("Cancel")
        term.send("private action " + "x" * 90 + "\x0c")
        term.expect("Stack [1]")
        term.expect("╭")
        term.expect("\x1b[36m/ask")
        term.expect("private action")
        term.expect("╰")
        term.expect("Submit")
        term.send("\r")
        term.expect("Discard")
        term.send("\x1b")
        term.expect("65432")
        assert [p.read_bytes() for p in files] == before
        term.send("\x01\x0b12 34 +\r\x0c")
        term.expect("Stack [2]")
        term.expect("46")
    assert len(solver_calls(server)) == 5
    assert all(b"private" not in p.read_bytes() for p in files)
    server.mode = "normal"


def check_unit_decision(env, server, locale, share=True, currency=True):
    server.calls.clear()
    server.mode = "units"
    server.answers = [dict(rpn="18 27 +"), dict(rpn="12 7 +")]
    with terminal(env, "--fresh") as term:
        term.send("/ask 18 plus 27?\r")
        term.expect("Answer:")
        term.expect("45")
        term.expect("Discard")
        term.dismiss_review()
        term.send("/ask Total of $12 and $7?\r")
        term.expect("Answer:")
        term.expect("19")
        term.expect("Discard")
        term.dismiss_review()
        term.send("/ask Which gallon?\r")
        term.expect("Unit classification is unclear")
        term.expect("Round 1 of 4, edit your question to clarify it.")
        term.send("\x1b")
        term.expect("Cancelled")
    assert any(call[1] == "/api/embed" for call in server.calls)
    calls = [call for call in server.calls if call[1] != "/api/embed"]
    assert [call[1] for call in calls] == [
        "/v1/systemone", "/v1/systemone", "/api/chat", "/v1/systemone", "/api/chat", "/v1/systemone"]
    first, second, solver, _, money, _ = [call[3] for call in calls]
    country = locale["country"]
    code = locale["countryCode"]
    regional = f"{country}, {code}" if len(code) == 2 else country
    share = share and locale["language"] != "C" and bool(code)
    currency = currency and locale["language"] != "C" and locale["currency"] not in ("", "XXX")
    prompt = money["messages"][0]["content"]
    assert ("unless another currency is specified." in prompt) == currency
    if currency:
        assert f'Use {locale["currency"]} unless another currency is specified.' in prompt
    assert ("Use local conventions" in prompt) == share
    if share:
        assert f"Use local conventions ({regional})" in prompt
    for prompt in (first["questions"]["ambiguous"]["instructions"],
                   second["questions"]["units"]["instructions"]):
        assert ("Locale country:" in prompt) == share
        if share:
            assert f"Locale country: {country}." in prompt
    instructions = solver["messages"][0]["content"]
    assert ("Use local conventions" in instructions) == share
    if share:
        assert f"Use local conventions ({regional}) for regional units unless otherwise specified." in instructions
    assert "Locale country:" not in instructions
    for _, path, _, body in server.calls:
        if body is not money or not currency:
            assert "unless another currency" not in json.dumps(body)
        if path == "/api/embed" or not share:
            assert ", US)" not in json.dumps(body)
            assert "United States" not in json.dumps(body) and "Use local conventions" not in json.dumps(body)
    assert first["state"] == second["state"] == "18 plus 27?"
    assert set(second["questions"]["units"]["criteria"]) == {"time", "no_units_used"}
    assert "No physical units used" in solver["messages"][0]["content"]
    server.mode = "normal"


def check_parity(env, server):
    server.mode = "story"
    server.calls.clear()
    server.answers = [dict(rpn="5 12 * 8 + 2.54 *", unit="cm"), dict(rpn="30 sin")] * 2
    for client in (binary.with_name("omarpn-cli"), binary):
        with terminal(env, "--fresh", client=client) as term:
            term.send("/ask Convert 5 feet 8 inches to centimeters.\r")
            if client != binary:
                term.expect("Suggested unit (unverified)")
            term.expect("Answer:")
            term.expect("172.72")
            if client == binary:
                term.expect("Suggested unit (unverified)")
            term.expect("Discard")
            term.dismiss_review()
            term.send("/ask sine of 30 degrees\r")
            term.expect("Answer:")
            term.expect("0.5 (DEG)")
            term.expect("Discard")
            term.dismiss_review()
    assert len(solver_calls(server)) == 4 and solver_calls(server)[:2] == solver_calls(server)[2:]
    assert solver_calls(server)[0][3]["messages"][1]["content"] == "Convert 5 feet 8 inches to centimeters."
    instructions = solver_calls(server)[1][3]["messages"][0]["content"]
    assert "x sin " in instructions and "x cos " in instructions and "x fact " in instructions
    server.mode = "normal"


def check_tui_ask(env, server):
    server.calls.clear()
    server.mode = "story"
    server.answers = [{"status": "clarification", "question": "How many hours?"},
                      {"status": "unsupported", "reason": "fixture unsupported"}]
    with terminal(env, "--fresh") as term:
        term.send("/as\t\x0c")
        term.expect("/ask")
        term.expect("Submit")
        term.expect("•")
        term.expect("Cancel")
        term.send("private trip\r")
        assert b"[y/N" not in plain_text(term.expect("How many hours?"))
        term.expect("Round 1 of 4, edit your question to clarify it.")
        term.expect("Scroll")
        term.send(" !! /quit\r")
        term.expect("fixture unsupported")
        term.dismiss_review()
        term.send("45678 1 +\r")
        term.expect("45679")
    assert len(solver_calls(server)) == 2
    assert server.calls[-1][3]["messages"][1]["content"] == "private trip !! /quit"
    server.mode = "normal"


def check_ask(env, server, config):
    server.calls.clear()
    server.mode = "story"
    server.answers = [{"status": "unsupported", "reason": "fixture unsupported"}]
    question = "!! /quit << café 2 + \\"
    with terminal(env) as term:
        term.send("/help /llm\r")
        term.expect("Local checks")
        term.expect("Public diagnostics")
        term.expect("Charges may apply.")
        term.expect("/llm capabilities test")
        term.expect("These commands do not authorize /ask")
        term.expect("Embedding provider")
        term.expect("Charges may apply.")
        term.expect("/llm retrieval test TEXT")
        term.expect("Probe sends a public sample.")
        term.expect("shares consent with /ask")
        term.expect("Only loopback skips confirmation")
        term.expect("RPN>")
        term.send("/help /ask\r")
        term.expect("Check setup and destination with /llm status.")
        term.expect("Setup is local.")
        term.expect("any API key without encryption")
        term.expect("Questions stay out of command history.")
        term.expect("Accept to put the result on the stack.")
        term.expect("RPN>")
        assert not server.calls
        term.send("/ask\r")
        term.expect("/ask QUESTION")
        term.expect("RPN>")
        term.send("/ask private draft")
        assert b"\n" not in term.expect("private draft")
        term.send("\x1b")
        assert b"/ask QUESTION" not in term.expect("RPN>")
        term.send("/as\t")
        prefix = "\x1b[36m/ask\x1b[0m " if "highlight = on" in config.read_text() else "/ask "
        assert b"\n" not in term.expect(prefix)
        term.send("\x19" + question + "\r")
        term.expect("fixture unsupported")
        term.expect("Round 1 of 4, edit your question to clarify it.")
        term.expect("? ")
        term.send("\x1b")
        term.expect("Cancelled")
        clarify = {"status": "clarification", "question": "How many hours?"}
        stop = {"status": "unsupported", "reason": "end of exchange"}
        server.answers = [clarify] * 4 + [stop]
        term.send("/ask private trip\r")
        term.expect("\x1b[31mAI MAY MAKE MISTAKES - CHECK RESULTS\x1b[0m\r\n")
        draft = "private trip"
        for number, answer in enumerate([" !! /quit", " 2.5 hours", " by car", " in miles"], 1):
            term.expect("How many hours?")
            term.expect(f"Round {number} of 4, edit your question to clarify it.")
            term.expect("\n? ")
            term.expect(draft)
            term.send(answer + "\r")
            draft += answer
        term.expect("end of exchange")
        assert len(solver_calls(server)) == 6
        assert server.calls[-1][3]["messages"][1]["content"] == draft
        for key in ("\x1b", "\x07", "\x04", "\x03"):
            server.answers = [clarify]
            term.send("/ask another trip\r")
            term.expect("How many hours?")
            term.expect("\n? ")
            term.send(key)
            term.expect("Cancelled")
            term.expect("RPN>")
            ready, release, finished = server.gate = (threading.Event(), threading.Event(), threading.Event())
            server.mode = "cancel"
            term.send("/ask cancellable\r")
            term.expect("Solver request 1")
            term.wait_for_provider(ready)
            term.send(key)
            try:
                term.expect("Cancelled")
            finally:
                release.set()
            assert finished.wait(3)
            term.expect("RPN>")
            server.mode = "story"
        term.send("23 4 +\r")
        term.expect("27")
        term.send("\x1b[A\r")
        assert b"private-denied" not in term.expect("27")
    assert len(solver_calls(server)) == 14
    assert solver_calls(server)[0][3]["messages"][1] == {"role": "user", "content": question}
    assert (config.parent / "history").read_bytes().splitlines() == [b"/help /llm", b"/help /ask", b"23 4 +"]
    assert b"private-denied" not in (config.parent / "session").read_bytes()
    assert b"fixture unsupported" not in (config.parent / "session").read_bytes()
    server.mode = "normal"


def check_tui_review(env, server, config, execution):
    server.calls.clear()
    server.mode = "story"
    config.write_text(config.read_text() + f"llm_execution = {execution}\n")
    session = execution == "session"
    solved = dict(status="solved", interpretation="private discount", assumptions=["before tax"],
                  unit="USD", tokens=["100", "20", "100", "/", "*"])
    history, state = config.parent / "history", config.parent / "session"
    with terminal(env) as term:
        term.send("873410\r\x0c")
        term.expect("Stack [1]")
        before = history.read_bytes(), state.read_bytes()
        server.answers = [dict(rpn="100 0 /")]
        term.send("/ask private invalid\r")
        term.expect("Answer:")
        term.expect("✗ Change the rejected RPN")
        term.expect("Evaluation Result")
        term.expect("Division by zero")
        term.expect("Edit the RPN and review the result.")
        term.expect("Check")
        term.send("\r")
        term.expect("Change the rejected RPN")
        term.send("\x01\x0b1 2")
        term.expect("Expected 1 result, got 2")
        term.send(" /")
        term.expect("✓ 0.5")
        term.expect("Review")
        term.send("\r")
        term.expect("Discard")
        term.send("\x1b")
        time.sleep(.15)
        assert len(solver_calls(server)) == 1
        server.answers = [solved]
        term.send("/ask private price 20% off\r")
        term.expect("Answer:")
        term.expect("✓ 20")
        term.expect("Evaluation Result")
        term.expect("Question: private price 20% off")
        review = term.expect("RPN: 100 20 100 / *")
        assert b"Interpretation:" not in review and b"Assumption:" not in review
        assert "120 25 % -" in server.calls[-1][3]["messages"][0]["content"]
        term.expect("Suggested unit (unverified): USD")
        term.expect("Check whether")
        assert (b"Accept" in term.expect("Edit RPN")) == session
        term.expect("•")
        term.expect("Discard")
        term.send("a")
        time.sleep(.1)
        term.send("\x7f\x1b[200~\r\x1b[201~pasted-accept\r")
        time.sleep(.12)
        term.send("e")
        term.expect("Review")
        term.send("\x01\x0b1 0 /\r")
        term.expect("Division by zero")
        term.send("\x01\x0b1 3 /\r\r")
        term.expect("0.3333333333")
        term.expect("Discard")
        assert (history.read_bytes(), state.read_bytes()) == before
        term.send("\r")
        if not session:
            time.sleep(.08)
            term.send("\x1b")
        term.expect("Stack [2]" if session else "Stack [1]")
        if session:
            assert history.read_bytes().splitlines() == [b"873410", b"1 3 /"]
            term.send("/results\r")
            term.expect("1 3 /")
            term.send("\x1b")
            time.sleep(.1)
            term.send("undo\r\x0c")
            term.expect("Stack [1]")
        else:
            assert (history.read_bytes(), state.read_bytes()) == before
    assert len(solver_calls(server)) == 2
    assert b"private" not in history.read_bytes() + state.read_bytes()
    server.mode = "normal"


def check_review(env, server, config, execution):
    server.calls.clear()
    server.mode = "story"
    config.write_text(config.read_text() + f"llm_execution = {execution}\n")
    solved = dict(status="solved", interpretation="private discount", assumptions=["before tax"],
                  unit="USD", tokens=["100", "20", "100", "/", "*"])
    broken = dict(solved, tokens=["100", "0", "/"])
    history, state = config.parent / "history", config.parent / "session"
    session = execution == "session"
    with terminal(env) as term:
        term.send("87\r")
        term.expect("RPN>")
        before = history.read_bytes(), state.read_bytes()
        server.answers = [broken]
        term.send("/llm inspect on\r")
        term.expect("scrollback")
        term.send("/ask private price 20% off\r")
        assert b"[y/N" not in plain_text(term.expect("Question: private price 20% off"))
        term.expect("Interpretation: private discount")
        term.expect("Assumption: before tax")
        term.expect("RPN: 100 0 /")
        term.expect("Related examples:")
        term.expect("Division by zero")
        term.expect("Edit the RPN and review the result.")
        term.expect("? 100 0 /")
        term.expect("Enter  Check")
        term.expect("Change the rejected RPN")
        term.send("\r")
        term.expect("Change the rejected RPN")
        term.expect("? 100 0 /")
        assert len(solver_calls(server)) == 1
        term.send("\x01\x0b100 20 100 / *\r")
        term.expect("Question: private price 20% off")
        term.expect("RPN: 100 20 100 / *")
        term.expect("Dimensionless")
        term.expect("\x1b[1mAnswer:\x1b[0m 20")
        term.expect("Check whether")
        footer = term.expect("E Edit RPN • Esc Discard")
        assert ("Enter Accept • ".encode() in footer) == session
        term.send("a")
        time.sleep(.1)
        term.send("\x7f\x1b[200~\r\x1b[201~pasted-accept\r")
        time.sleep(.1)
        if not session:
            term.send("\r")
            time.sleep(.1)
        term.send("E")
        term.expect("? ")
        term.expect("100 20 100 / *")
        term.send("\x011\x0b")  # move home, insert 1, kill the suffix
        term.send(" 0")
        term.expect("Expected 1 result, got 2")
        term.send(" /")
        term.expect("Division by zero")
        term.send("\r")
        term.expect("Division by zero")
        term.expect("? 1 0 /")
        term.send("\x01\x0b1 2 /")
        term.expect("Enter  Review")
        term.expect("Answer: 0.5")
        term.send("\r\r")
        output = term.expect("Esc Discard")
        assert b"\x1b[1mAnswer:\x1b[0m 0.5" in output and b"Interpretation" not in output and b"USD" not in output
        term.send("e")
        term.expect("1 2 /")
        term.send("\x01\x0b1 3 /\r")
        term.expect("0.3333333333")
        term.expect("Esc Discard")
        assert len(solver_calls(server)) == 1 and (history.read_bytes(), state.read_bytes()) == before
        term.send("\r" if session else "\x1b")
        term.expect("RPN>")
        if session:
            assert history.read_bytes().splitlines() == [b"87", b"1 3 /"]
            term.send("/full\r")
            term.expect("0." + "3" * 64)
            term.send("/results\r")
            term.expect("1 3 /")
        else:
            assert (history.read_bytes(), state.read_bytes()) == before
        term.send("/llm inspect\r")
        report = term.expect("calls = 2")
        assert b"retrieval = semantic  count = 1  references = [percent.discount]" in report
        assert b"validation = division by zero" in report and b"1 3 /" not in report and b"private-trace" not in report
        term.expect("RPN>")
        for key in ("\x1b", "\x07", "\x04", "\x03"):
            for editing in (False, True):
                server.answers = [solved]
                term.send("/ask private cancel\r")
                term.expect("Esc Discard")
                if editing:
                    term.send("e")
                    term.expect("100 20 100 / *")
                term.send(key)
                term.expect("RPN>")
        assert len(solver_calls(server)) == 9
        # The search query is visible, but no question should be recalled.
        # On a failed search Ctrl+G first clears the query, then exits.
        term.send("\x12private\x07\x07\x01\x0b/history\r")
        recovered = term.expect("RPN>")
        assert b"bck?" in recovered and b"87" in recovered
        assert b"private price 20% off" not in recovered and b"private cancel" not in recovered
        assert b"100 20" not in recovered
        for data in (history.read_bytes(), state.read_bytes()):
            assert all(secret not in data for secret in (b"private", b"before tax", b"1 0 /", b"100 20"))
    with terminal(env) as term:
        if session:
            term.send("undo\r")
            assert b"0.333333" not in term.expect("RPN>")
        term.send("stack\r")
        stack = term.expect("RPN>")
        assert b"87" in stack and b"0.333333" not in stack
        if session:
            server.answers = [solved]
            term.send("/ask fail save\r")
            term.expect("Esc Discard")
            lock = config.parent / "history.lock"
            lock.mkdir()
            try:
                term.send("\r")
                term.expect("Result added to the stack, but the session could not be saved.")
                term.expect("RPN>")
            finally:
                lock.rmdir()
            term.send("undo\r")
            result = term.expect("RPN>")
            assert b"87" in result and b"20" not in result
    with terminal(env, "--no-color") as term:
        server.answers = [broken]
        term.send("/ask plain review\r")
        term.expect("? 100 0 /")
        term.send("\x01\x0b2 bogus\r")
        output = term.expect("Invalid or unsupported token: bogus")
        assert b"\x1b[31m" not in output and b"\x1b[1m" not in output
        term.expect("? 2 bogus")
        term.send("\x1b")
        term.expect("RPN>")
    server.mode = "normal"


def plain_text(raw):
    return re.sub(rb"\x1b(?:\(B|\[[0-9;]*m)", b"", raw)


def check_setup(root, env, server):
    home = root / "setup"
    settings = home / "omarpn-cli/config"
    server.calls.clear()
    profile = dict(env, XDG_CONFIG_HOME=str(home), XDG_STATE_HOME=str(home))
    with terminal(profile, "--no-color") as term:
        term.send("/llm status\r")
        raw = term.expect("Local readiness")
        assert not re.search(rb"\x1b\[[0-9;]*3[123]m", raw)
        assert "○ Provider".encode() in plain_text(raw)
        if tui:
            term.close_report()
    with terminal(profile) as term:
        term.send("/ask\r")
        if not vectors:
            raw = term.expect("No question was sent")
            assert "\x1b[31m✗".encode() in raw
            if b"yay -S" in raw:
                assert re.search(rb"\x1b\[(?:0;)?1myay -S", raw)
            before = plain_text(raw)
            assert b"Use your own server" not in before
            for label in ("Story Problem Solver — Setup", "Local requirements", "sqlite-vec",
                          "Model configuration", "○ Solver model", "/config set llm_model"):
                assert label.encode() in before, before
            if b"yay -S" in before:
                install = before.split(b"Model configuration")[0]
                assert b"yay -S --needed sqlite-vec" in install.split("✗ sqlite-vec".encode())[1]
                assert before.count(b"yay -S") == 1
            if tui:
                term.close_report()
            assert not server.calls and not settings.exists()
            return
        if tui:
            term.expect("/ask")
            separator = term.expect("AI MAY MAKE MISTAKES - CHECK RESULTS").rsplit(b"/ask", 1)[-1]
            assert b"\x1b[31m" in separator
            assert re.sub(rb"\x1b(?:\(B|\[[0-9;]*m)", b"", separator) == " ─ ".encode()
        else:
            term.expect("\x1b[31mAI MAY MAKE MISTAKES - CHECK RESULTS\x1b[0m\r\n")
        term.expect("Story Problem Solver — Setup")
        term.expect("Local requirements")
        local = term.expect("Model configuration")
        assert local.count("\x1b[32m✓".encode()) == 2
        assert "✓ sqlite-vec".encode() in plain_text(local)
        for label, example in (("Provider", "llm_provider ollama"),
                               ("Server URL", "llm_url http://localhost:11434"),
                               ("Solver model", "llm_model gemma4:26b"),
                               ("Decision model", "llm_decision_model nimble:latest"),
                               ("Embedding model", "llm_embedding_model nomic-embed-text:v1.5")):
            row = term.expect("/config set " + example)
            assert "\x1b[33m○".encode() in row and ("○ " + label).encode() in plain_text(row), row
            assert re.search(rb"\x1b\[(?:0;)?1m$", row), row
        term.expect("Use your own server")
        term.send("clear\r")
        term.expect("Invalid setting")
        term.send("/config set llm_provider ollama\r")
        term.expect("llm_provider = ollama")
        term.send("\x1b")
        time.sleep(.15)
        term.send("/ask /config set llm_model private-question\r")
        term.expect("Model configuration")
        reopened = term.expect("/config set llm_url http://localhost:11434")
        assert "✓ Provider".encode() in plain_text(reopened) and b"ollama" in reopened, reopened
        assert b"/config set llm_provider" not in reopened
        assert b"\x1b[2m" in reopened or b"\x1b[0;2m" in reopened, reopened
        assert "private-question" not in settings.read_text()
        for key, value in [("llm_url", "https://models.example.org/v1"),
                           ("llm_model", "demo"), ("llm_decision_model", "classifier"),
                           ("llm_retrieval_mode", "keywords"), ("llm_embedding_model", "embed")]:
            term.send(f"/config set {key} {value}\r")
            term.expect(" = " + value)
            assert f"{key} = {value}" in settings.read_text()
        term.send("/config set llm_retrieval_mode off\r")
        term.expect("Invalid setting")
        assert "llm_retrieval_mode = keywords" in settings.read_text()
        term.send("/config unset llm_retrieval_mode\r" if tui else "/config set llm_retrieval_mode hybrid\r")
        term.expect("Setup complete")
        assert not server.calls
        term.send("/ask fresh question\r")
        term.confirmation()
        term.send("n\r")
        term.expect("Cancelled")
    assert not server.calls
    if tui:
        assert "llm_retrieval_mode" not in settings.read_text()
    else:
        assert "llm_retrieval_mode = hybrid" in settings.read_text()
    history = settings.parent / "history"
    assert not history.exists() or not history.read_bytes()


def check_provider(root, server, native, highlight):
    env = dict(HOME=str(root), XDG_STATE_HOME=str(root), XDG_CONFIG_HOME=str(root),
               XDG_CACHE_HOME=str(root), TERM="xterm", LC_ALL="C.UTF-8", PATH=os.defpath,
               FIXTURE_KEY="fixture-only", PRIVATE_ENV="private-canary")
    for name in ("ASAN_OPTIONS", "LSAN_OPTIONS", "UBSAN_OPTIONS"):
        if name in os.environ:
            env[name] = os.environ[name]
    origin = f"http://127.0.0.1:{server.server_port}"
    url = origin if native else origin + "/v1"
    provider = "ollama" if native else "openai"
    config = root / "omarpn-cli/config"
    config.parent.mkdir()
    config.write_text(f"""llm_provider = {provider}
llm_url = {url}
llm_model = demo
llm_api_key_env = FIXTURE_KEY
llm_decision_model = classifier
llm_embedding_model = embed
llm_retrieval_keywords = on
highlight = {highlight}
""")
    if tui and native and highlight == "on":
        # Hold the model list open. Escape must stop the entire diagnostic plan.
        server.calls.clear()
        server.mode = "cancel"
        ready, release, finished = server.gate = (threading.Event(), threading.Event(), threading.Event())
        with terminal(env, "--fresh") as term:
            term.send("/llm capabilities test\r")
            try:
                term.wait_for_provider(ready)
                term.expect("[1/7]")
                term.expect("Model listing")
                term.expect("Cancel")
                time.sleep(.2)
                term.send("\x1b")
                term.expect("Cancelled")
            finally:
                release.set()
            assert finished.wait(2)
            assert len(server.calls) == 1
    server.calls.clear()
    server.mode = "normal"
    with terminal(env, "--fresh") as term:
        term.send("7349821 stoA 1928374\r")
        term.expect("1928374")
        assert not server.calls
        term.send("/llm capabilities test\r")
        report = term.expect("Example passed, enforcement unknown")
        assert b"[y/N" not in plain_text(report) and b"Solver model" in report
        assert b"\x1b[32m" in report and "✓".encode() in report
        term.expect("Decision model  ·  classifier")
        term.expect("Embedding model  ·  embed")
        term.expect("Verified")
        if tui:
            term.close_report()
        term.send("/llm usa\t\r")
        if tui:
            term.expect("LLM Usage")
        term.expect("LLM Usage — Current Session")
        term.expect("Input tokens")
        term.expect("Output tokens")
        term.expect("Model listing")
        term.expect("classifier")
        term.expect("demo")
        term.expect("embed")
        term.expect("Total")
        term.expect("partial count")
        if tui:
            term.close_report()
    expected = [("GET", "/api/tags" if native else "/v1/models", None)]
    for model in ["demo", "classifier", "embed"]:
        if native:
            expected.append(("POST", "/api/show", model))
        path = "/api/chat" if native else "/v1/chat/completions"
        if model == "embed":
            path = "/api/embed" if native else "/v1/embeddings"
        expected.append(("POST", path, model))
    assert [(method, path, body and body["model"]) for method, path, _, body in server.calls] == expected
    assert all(auth == "Bearer fixture-only" for _, _, auth, _ in server.calls)
    for _, path, _, body in server.calls:
        if not body:
            continue
        assert not any(s in json.dumps(body) for s in ["fixture-only", "7349821", "1928374", "private-canary"])
        if path == "/api/show":
            assert set(body) == {"model"}
        elif path.endswith(("embed", "embeddings")):
            assert body["input"] == "2 + 2"
            assert set(body) == ({"model", "input", "truncate"} if native else {"model", "input"})
        else:
            assert body["messages"] == [{"role": "system", "content": "Return JSON with one integer field named answer."},
                                        {"role": "user", "content": "2 + 2"}]
            assert set(body) == {"model", "messages", "stream"} | (
                {"options", "format"} if native else {"max_completion_tokens", "response_format"})
    config.write_text(config.read_text().replace("llm_retrieval_keywords = on", "llm_retrieval_mode = semantic"))
    if native and highlight == "on" and vectors:
        original = config.read_text()
        config.write_text(original.replace("classifier", "nimble:latest"))
        driver = binary.with_name("omarpn_llm_driver")
        locale = json.loads(subprocess.check_output([driver, "--locale"], env=env))
        # Qt on macOS uses the system locale even when LC_ALL names another one.
        check_unit_decision(env, server, locale)
        regional = dict(env, LC_ALL="en_US.UTF-8")
        locale = json.loads(subprocess.check_output([driver, "--locale"], env=regional))
        defaults = config.read_text()
        check_unit_decision(regional, server, locale)
        config.write_text(defaults + "llm_share_country = off\n")
        check_unit_decision(regional, server, locale, share=False)
        config.write_text(defaults + "llm_share_currency = off\n")
        check_unit_decision(regional, server, locale, currency=False)
        config.write_text(defaults + "llm_share_country = off\nllm_share_currency = off\n")
        check_unit_decision(regional, server, locale, share=False, currency=False)
        config.write_text(original)
    if highlight == "on":
        server.calls.clear()
        retrieval = root / "retrieval"
        settings = retrieval / "omarpn-cli/config"
        settings.parent.mkdir(parents=True)
        settings.write_text(config.read_text().replace("llm_model = demo\n", ""))
        private_env = dict(env, XDG_CONFIG_HOME=str(retrieval), XDG_STATE_HOME=str(retrieval),
                           XDG_CACHE_HOME=str(retrieval / "cache"))
        with terminal(private_env) as term:
            term.send("/llm retrieval status\r")
            if tui:
                term.expect("Retrieval Status")
            term.expect("not initialized")
            assert not server.calls
            if tui:
                term.close_report()
            if vectors:
                term.send("/llm retrieval probe\r")
                assert b"[y/N" not in plain_text(term.expect("probe = recorded"))
                assert len(server.calls) == 1
                assert server.calls[0][3]["input"] == ["OmaRPN. A square has four equal sides."]
                server.calls.clear()
            term.send("/llm retrieval test private discount !!\r")
            if not vectors:
                term.expect("sqlite-vec unavailable")
                assert not server.calls
            else:
                assert b"[y/N" not in plain_text(term.expect("Indexing batch 1 of "))
                term.expect("function percent 1.0000")
                term.expect("selected =")
                assert server.calls[-1][3]["input"] == ["private discount !!"]
                assert len(server.calls) == 15  # 11 example batches, 3 function batches, one query
                assert all(call[1].endswith(("embed", "embeddings")) for call in server.calls)
                assert all(1 <= len(call[3]["input"]) <= 8 for call in server.calls)
            if tui:
                term.close_report()
        cache = retrieval / "cache/omarpn/catalog.sqlite"
        assert cache.exists() == vectors
        if cache.exists():
            assert b"private discount" not in cache.read_bytes() and b"fixture-only" not in cache.read_bytes()
            count = len(server.calls)
            db = sqlite3.connect(cache)
            db.execute("PRAGMA user_version=999")
            db.close()
            newer = cache.read_bytes()
            with terminal(private_env) as term:
                term.send("/llm retrieval build\r")
                term.expect("Catalog cache unavailable")
                if tui:
                    term.close_report()
                assert cache.read_bytes() == newer and len(server.calls) == count
                db = sqlite3.connect(cache)
                db.execute("DROP TABLE cache_usage")
                db.execute("PRAGMA user_version=1" if native else "PRAGMA user_version=0")
                db.close()
                term.send("/llm retrieval build\r")
                term.expect("ready")
                assert len(server.calls) == count
                db = sqlite3.connect(cache)
                assert db.execute("PRAGMA user_version").fetchone() == (2,)
                db.close()
                if tui:
                    term.close_report()
            with terminal(private_env) as term:
                term.send("/llm retrieval verify\r")
                term.expect("examples = healthy")
                if tui:
                    term.close_report()
                term.send("/llm retrieval repair\r")
                term.expect("ready")
                if tui:
                    term.close_report()
                term.send("/llm retrieval prune\r")
                term.expect("namespaces_removed = 0")
                term.expect("bytes_reclaimed = ")
                if tui:
                    term.close_report()
                assert len(server.calls) == count
            db = sqlite3.connect(cache)
            db.execute("UPDATE vectors_v1 SET data=zeroblob(length(data)) WHERE id='percent.discount'")
            db.commit()
            db.close()
            damaged = cache.read_bytes()
            with terminal(private_env) as term:
                term.send("/llm retrieval verify\r")
                term.expect("repair needed")
                assert cache.read_bytes() == damaged and len(server.calls) == count
                if tui:
                    term.close_report()
                term.send("/llm retrieval repair\r")
                term.expect("ready")
                if tui:
                    term.close_report()
                assert len(server.calls) == count + 1 and len(server.calls[-1][3]["input"]) == 1
            count = len(server.calls)
            if tui and native:
                server.started, server.release = threading.Event(), threading.Event()
                server.mode = "overlap"
                with terminal(private_env, "--fresh", client=binary.with_name("omarpn-cli")) as first, \
                        terminal(private_env, "--fresh") as second:
                    first.send("/llm retrieval rebuild\r")
                    first.wait_for_provider(server.started)
                    # SQLite remains writable while the first provider call is blocked.
                    db = sqlite3.connect(cache, timeout=0)
                    db.execute("BEGIN IMMEDIATE")
                    db.rollback()
                    db.close()
                    second.send("/llm retrieval rebuild\r")
                    try:
                        second.expect("Waiting for another retrieval build.")
                    finally:
                        server.release.set()
                    first.expect("ready")
                    second.expect("ready")
                    second.close_report()
                assert len(server.calls) == count + 14, (count, len(server.calls))
                count = len(server.calls)
                server.mode = "normal"
            cache.write_bytes(b"broken database")
            with terminal(private_env) as term:
                term.send("/llm retrieval build\r")
                term.expect("Indexing batch 1 of ")
                term.expect("ready")
                assert len(server.calls) > count and cache.read_bytes().startswith(b"SQLite format 3")
                if tui:
                    term.close_report()
        assert all(b"private discount" not in f.read_bytes() for f in settings.parent.iterdir() if f.is_file())
    if native and highlight == "on":
        check_setup(root, env, server)
    server.calls.clear()
    with terminal(env, "--fresh") as term:
        term.send("/llm status\r")
        term.expect("Story Problem Solver")
        raw = term.expect("Model configuration")
        assert ("\x1b[32m✓" if vectors else "\x1b[31m✗").encode() in raw
        local = plain_text(raw)
        marker = "✓" if vectors else "○" if "✗ SQLite".encode() in local else "✗"
        assert (marker + " sqlite-vec").encode() in local, local
        models = term.expect("Local readiness")
        assert models.count("\x1b[32m✓".encode()) >= 5
        for label in ("✓ Solver model", "demo", "✓ Decision model", "classifier", "✓ Embedding model", "embed"):
            assert label.encode() in plain_text(models), models
        term.expect("Ready" if vectors else "Blocked")
        term.expect("Provider connection")
        term.expect("Not tested")
        if tui:
            term.close_report()
        assert not server.calls
    if not vectors:
        original = config.read_text()
        config.write_text(original + "llm_retrieval_fallback = keywords\n")
        with terminal(env, "--fresh") as term:
            term.send("47123\r")
            term.expect("47123")
            term.send("/ask private-blocked-question\r")
            before = term.expect("No question was sent")
            assert b"[y/N" not in plain_text(before) and b"Setup complete" not in before
            if tui:
                term.close_report()
            term.send("1 +\r")
            term.expect("47124")
        assert not server.calls
        assert config.read_text() == original + "llm_retrieval_fallback = keywords\n"
        config.write_text(original)
    elif tui:
        check_tui_ask(env, server)
    else:
        private = config.parent.parent / "ask"
        ask_config = private / "omarpn-cli/config"
        ask_config.parent.mkdir(parents=True)
        ask_config.write_text(config.read_text())
        check_ask(dict(env, XDG_CONFIG_HOME=str(private), XDG_STATE_HOME=str(private)), server, ask_config)
    if vectors:
        review = root / "review"
        review_config = review / "omarpn-cli/config"
        review_config.parent.mkdir(parents=True)
        review_config.write_text(config.read_text())
        review_check = check_tui_review if tui else check_review
        review_check(dict(env, XDG_CONFIG_HOME=str(review), XDG_STATE_HOME=str(review)),
                     server, review_config, "preview" if native == (highlight == "off") else "session")
        if tui and highlight == "on":
            check_parity(env, server)
            recovery = root / "recovery"
            test_config = recovery / "omarpn-cli/config"
            test_config.parent.mkdir(parents=True)
            test_config.write_text(config.read_text())
            check_tui_recovery(dict(env, XDG_CONFIG_HOME=str(recovery), XDG_STATE_HOME=str(recovery)),
                               server, test_config)
    check_recovery(env, server, config, native, "preview" if highlight == "off" else "session")
    if highlight == "off":
        check_inspection_lifetime(env, server)
        check_security(env, server, config, native)
        if not native:
            check_tls(root, env, config)


def main():
    with ThreadingHTTPServer(("127.0.0.1", 0), Provider) as server:
        server.calls = []
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            for native in (False, True):
                for highlight in ("on", "off"):
                    with tempfile.TemporaryDirectory(dir=Path.cwd()) as home:
                        check_provider(Path(home), server, native, highlight)
        finally:
            server.shutdown()
            thread.join()


if __name__ == "__main__":
    main()
