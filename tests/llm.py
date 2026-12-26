"""Exercise provider diagnostics through a real terminal against loopback only."""
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import pty
import select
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
                raise AssertionError((token, self.buffer[-600:]))
            self.buffer += os.read(self.fd, 65536)
        before, _, self.buffer = self.buffer.partition(token)
        return before


@contextmanager
def terminal(env, *args):
    master, slave = pty.openpty()
    termios.tcsetwinsize(slave, (45, 120))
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


def check_provider(root, server, native, highlight):
    env = dict(HOME=str(root), XDG_STATE_HOME=str(root), XDG_CONFIG_HOME=str(root),
               XDG_CACHE_HOME=str(root), TERM="xterm", LC_ALL="C.UTF-8", PATH=os.defpath,
               FIXTURE_KEY="fixture-only")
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
    with terminal(env, "--fresh") as term:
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
