"""11G terminal conversations against a synthetic provider on loopback."""
from http.server import ThreadingHTTPServer
import errno
import json
import os
from pathlib import Path
import socket
import sys
import tempfile
import threading
import time

from llm import Provider, terminal, tui, vectors, solver_calls


class Fixture(Provider):
    def handle_call(self, body):
        if self.path == "/v1/systemone":
            self.server.decisions.append(body["state"])
            answers = {key: dict(type="score", score=.97 if key == "length" else .1)
                       for key in body["questions"]}
            answers["plain_arithmetic"] = dict(type="noul", noul=.1)
            data = json.dumps(dict(answers=answers)).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
            return
        if self.path == "/api/chat":
            # Keep each reply pending until the terminal shows that request.
            assert self.server.progress_seen.acquire(timeout=5)
        super().handle_call(body)


def exercise(root, server, execution):
    env = dict(HOME=str(root), XDG_CONFIG_HOME=str(root), XDG_STATE_HOME=str(root),
               XDG_CACHE_HOME=str(root), TERM="xterm", LC_ALL="en_US.UTF-8" if sys.platform == "darwin" else "C.UTF-8",
               PATH=os.defpath, SSH_CONNECTION="isolated")
    for name in ("ASAN_OPTIONS", "LSAN_OPTIONS", "UBSAN_OPTIONS"):
        if name in os.environ:
            env[name] = os.environ[name]
    ipv6 = server.address_family == socket.AF_INET6
    host = "[::1]" if ipv6 else "localhost"
    env["OMARPN_TEST_ORIGIN"] = f"http://{'[::1]' if ipv6 else '127.0.0.1'}:{server.server_port}"
    folder = root / "omarpn-cli"
    folder.mkdir()
    config = folder / "config"
    config.write_text(f"""llm_provider = ollama
llm_url = http://{host}:{server.server_port}
llm_model = demo
llm_decision_model = tev1
llm_embedding_model = embed
llm_execution = {execution}
""")
    session = execution == "session"
    history, state = folder / "history", folder / "session"

    def snapshot():
        return history.read_bytes(), state.read_bytes()

    server.calls, server.decisions = [], []
    server.progress_seen = threading.Semaphore(0)
    clarify = dict(status="clarification", question="What width?")
    solved = dict(quantities=["6_m", "4_m"], rpn="A B + 2 *", target="cm")
    server.answers = [clarify, solved]
    submitted = []

    original = config.read_text()
    for blocked in (dict(env, OMARPN_TEST_ORIGIN=""), dict(env, TEST_KEY="fake-only")):
        if "TEST_KEY" in blocked:
            config.write_text(original + "llm_api_key_env = TEST_KEY\n")
        with terminal(blocked, "--fresh") as term:
            term.send("/ask Private blocked fixture\r")
            term.expect("Cancelled")
            assert not server.calls and not server.decisions
        config.write_text(original)

    with terminal(env) as term:
        def progress(number, draft):
            submitted.append(draft)
            out = term.expect(f"Solver request {number} of up to 5")
            server.progress_seen.release()
            assert b"[y/N" not in out and b"Allow sending" not in out

        def back():
            term.expect("Stack [1]" if tui else "omarpn>")

        term.send("873410\r" + ("\x0c" if tui else ""))
        back()
        before = snapshot()
        if session:
            server.answers = [clarify] * 5 + server.answers
            draft = "Private limit"
            term.send("/ask " + draft + "\r")
            for number in range(1, 6):
                progress(number, draft)
                if number < 5:
                    term.expect(f"Round {number} of 4")
                    term.expect("Scroll" if tui else "? ")
                    term.send(" x\r")
                    draft += " x"
            term.expect("Revision limit reached")
            if not tui:
                back()
            assert snapshot() == before and len(solver_calls(server)) == 5
            server.answers.insert(0, dict(quantities=["8_m"], rpn="A", target="cm"))
            term.send("/ask Private 3 m\r")
            progress(1, "Private 3 m")
            term.expect("Rejected: unbound_quantity")
            term.expect("Edit the RPN")
            term.send("\x01\x0b3_m 1_cm convert")
            term.expect("✓ 300" if tui else "Answer: 300")
            term.send("\r")
            term.expect("Discard")
            term.send("\x1b")
            back()
            assert snapshot() == before and len(solver_calls(server)) == 6
        initial = "Private lot 51 perimeter 9 m"
        revised = "Private lot 51 perimeter 6 m by 4 m in cm"
        term.send("/ask " + initial + "\r")
        progress(1, initial)
        term.expect("What width?")
        term.expect("Round 1 of 4")
        term.expect("Scroll" if tui else "? ")
        term.send("\x01\x0b" + revised + "\r")
        progress(2, revised)
        if tui:
            term.expect("✓ 2000")
        term.expect("Question: " + revised)
        term.expect("Model interpretation: A = 6_m, B = 4_m")
        term.expect("Formula constants: 2")
        term.expect("Unused numbers: 51")
        term.expect("Proposed target: cm")
        term.expect("RPN: 6_m 4_m + 2 * 1_cm convert")
        term.expect("Result unit: centimeter (cm)")
        if not tui:
            term.expect("Answer:")
            term.expect("2000")
        assert (b"Accept" in term.expect("Discard")) == session
        assert snapshot() == before
        term.send("e")
        term.expect("Review")
        term.send("\x01\x0b1 0 /")
        term.expect("Division by zero")
        term.send("\x01\x0b98273 2 +")
        term.expect("✓ 98275" if tui else "Answer: 98275")
        term.send("\r")
        if not tui:
            term.expect("Question: " + revised)
        edited = term.expect("Discard")
        assert b"98273 2 +" in edited and b"Dimensionless" in edited, edited[-1000:]
        assert b"Model interpretation" not in edited and b"Proposed target" not in edited
        assert snapshot() == before and len(solver_calls(server)) == len(submitted)
        term.send("\r")
        if not session:
            time.sleep(.15)
            assert snapshot() == before
            term.send("\x1b")
        term.expect(("Stack [2]" if session else "Stack [1]") if tui else "omarpn>")
        assert history.read_bytes().splitlines() == ([b"873410", b"98273 2 +"] if session else [b"873410"])
        assert b"Private" not in b"".join(snapshot())

    assert server.decisions == submitted
    assert [call[3]["messages"][1]["content"] for call in solver_calls(server)] == submitted
    assert all("11G prompt=2 schema=1" in call[3]["messages"][0]["content"]
               for call in solver_calls(server))
    assert not server.answers
    for call in server.calls:
        assert not call[2] and "873410" not in str(call) and "98273" not in str(call)
    assert any(call[1] == "/api/embed" for call in server.calls)
    with terminal(env) as term:
        term.send("/full\r")
        term.expect("98275" if session else "873410")
        if tui:
            term.close_report()


class IPv6Server(ThreadingHTTPServer):
    address_family = socket.AF_INET6


def loopback(execution):
    if execution == "preview" and socket.has_ipv6:
        try:
            return IPv6Server(("::1", 0), Fixture)
        except OSError as error:
            if error.errno not in (errno.EAFNOSUPPORT, errno.EADDRNOTAVAIL):
                raise
            print("IPv6 loopback unavailable, exercising preview over IPv4")
    return ThreadingHTTPServer(("127.0.0.1", 0), Fixture)


if not vectors:
    print("The three-role conversation requires sqlite-vec")
    raise SystemExit(77)

for execution in ("session", "preview"):
    with loopback(execution) as server:
        print(execution, server.server_address[0])
        server.mode = "story"
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            with tempfile.TemporaryDirectory(dir=Path.cwd()) as home:
                exercise(Path(home), server, execution)
        finally:
            server.shutdown()
            thread.join()
