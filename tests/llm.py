"""Exercise provider diagnostics through a real terminal against loopback only."""
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import pty
import select
import ssl
import subprocess
import sys
import tempfile
import termios
import threading
import time

binary = Path(sys.argv[1]).resolve()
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
        if self.path not in replies:
            self.send_error(404)
            return
        if self.server.mode == "redirect":
            self.send_response(307)
            self.send_header("Location", "/unexpected")
            self.end_headers()
            return
        if self.server.mode == "malicious":
            bad = "private-canary\x1b]52;c;example\x07\u202e"
            replies[self.path] = {"models": [{"name": bad}], "data": [{"id": bad}]}
        data = json.dumps(replies[self.path]).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)


message = {"role": "assistant", "content": '{"answer":4}'}


class Terminal:
    def __init__(self, fd):
        self.fd = fd
        self.buffer = b""

    def send(self, text):
        os.write(self.fd, text.encode())

    def expect(self, token):
        token = token.encode()
        deadline = time.monotonic() + 5
        while token not in self.buffer:
            if not select.select([self.fd], [], [], max(0, deadline - time.monotonic()))[0]:
                raise AssertionError((token, self.buffer[-120:]))
            self.buffer += os.read(self.fd, 65536)
        before, _, self.buffer = self.buffer.partition(token)
        return before


@contextmanager
def terminal(env, *args):
    master, slave = pty.openpty()
    termios.tcsetwinsize(slave, (45, 300))
    saved = termios.tcgetattr(slave)
    with subprocess.Popen([binary, *args], stdin=slave, stdout=slave, stderr=slave, env=env) as proc:
        try:
            term = Terminal(master)
            term.expect("OmaRPN" if tui else "omarpn>")
            yield term
            term.send("/quit\r")
            assert proc.wait(5) == 0
            assert termios.tcgetattr(slave) == saved
        finally:
            if proc.poll() is None:
                proc.kill()
            os.close(slave)
            os.close(master)


def check_security(env, server, config, native):
    server.calls.clear()
    original = config.read_text()
    with terminal(env, "--fresh") as term:
        term.send("/llm models\ry\r")
        term.expect("List models at")
        term.expect("[y/N]")
        term.send("n\r")
        term.expect("Cancelled")
        term.send("/llm test\r")
        term.expect("Test a public example")
        term.expect("[y/N]")
        term.send("\x1b[200~y\x1b[201~\r")
        term.expect("Cancelled")
    assert not server.calls

    with terminal(env, "--fresh") as term:
        term.send("/config set llm_provider " + ("openai" if native else "ollama") + "\r")
        term.expect("Cleared llm_api_key_env")
        if tui:
            term.send("\x1b")
            time.sleep(0.1)
    assert "FIXTURE_KEY" not in config.read_text()
    assert "llm_embedding_model" not in config.read_text()
    config.write_text(original)
    with terminal(env, "--fresh", "--no-config") as term:
        term.send("/llm test\r")
        term.expect("llm = off")
    assert not server.calls

    if not tui:
        for args, data in [(["/llm test"], ""), ([], "/llm test\n"),
                           (["--json"], "/llm test\n"), (["--keys"], "/llm test\n")]:
            subprocess.run([binary, *args], input=data, text=True, capture_output=True, env=env, timeout=5)
        assert not server.calls
    for mode, expected in [("redirect", "HTTP 3xx"), ("malicious", "Invalid model response")]:
        server.mode = mode
        with terminal(env, "--fresh") as term:
            term.send("/llm models\r")
            term.expect("[y/N]")
            term.send("y\r")
            assert b"private-canary" not in term.expect(expected)
        assert len(server.calls) == 1
        server.calls.clear()
    server.mode = "normal"


def check_tls(root, env, config):
    # Generate a disposable, untrusted certificate. Nothing enters the system trust store.
    key, cert = root / "key.pem", root / "cert.pem"
    subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "1",
                    "-subj", "/CN=localhost", "-addext", "subjectAltName=IP:127.0.0.1",
                    "-keyout", key, "-out", cert], check=True, capture_output=True, timeout=15)
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(cert, key)
    hello = threading.Event()
    ctx.set_servername_callback(lambda *args: hello.set())
    with ThreadingHTTPServer(("127.0.0.1", 0), Provider) as tls:
        tls.calls = []
        tls.mode = "normal"
        tls.socket = ctx.wrap_socket(tls.socket, server_side=True)
        thread = threading.Thread(target=tls.serve_forever, daemon=True)
        thread.start()
        try:
            config.write_text(f"llm_model = demo\nllm_url = https://127.0.0.1:{tls.server_port}/v1\n"
                              "llm_api_key_env = FIXTURE_KEY\n")
            with terminal(env, "--fresh") as term:
                term.send("/llm test\r")
                term.expect("[y/N]")
                term.send("y\r")
                term.expect("Provider request failed")
            assert hello.is_set() and not tls.calls
        finally:
            tls.shutdown()
            thread.join()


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
highlight = {highlight}
""")
    server.calls.clear()
    server.mode = "normal"
    with terminal(env, "--fresh") as term:
        term.send("7349821 stoA 1928374\r")
        term.expect("1928374")
        term.send("/llm capabilities test\r")
        term.expect("[y/N]")
        assert not server.calls
        term.send("y\r")
        term.expect("schema = example verified")
        if tui:
            term.send("\x1b")
            time.sleep(0.1)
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
    if highlight == "off":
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
