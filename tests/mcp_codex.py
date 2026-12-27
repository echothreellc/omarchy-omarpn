"""Opt-in Codex app-server inventory check. No thread, model turn or saved account."""
import json
from pathlib import Path
import re
import signal
import subprocess
import sys
import tempfile
import tomllib

from mcp_lifecycle import running, environment
from mcp_approved import TOOLS


def inventory(codex, home, config, token=""):
    env = dict(HOME=str(home), CODEX_HOME=str(home), PATH="/usr/bin:/bin",
               XDG_CONFIG_HOME=str(home), XDG_STATE_HOME=str(home), XDG_CACHE_HOME=str(home),
               XDG_RUNTIME_DIR=str(home.parent), OMARPN_MCP_TOKEN=token,
               OPENAI_BASE_URL="http://127.0.0.1:1/v1",
               HTTPS_PROXY="http://127.0.0.1:1", HTTP_PROXY="http://127.0.0.1:1",
               NO_PROXY="127.0.0.1")
    (home / "config.toml").write_text(f"""
check_for_update_on_startup = false
[analytics]
enabled = false
[mcp_servers.omarpn]
{config}
startup_timeout_sec = 5
""")
    with subprocess.Popen([codex, "app-server"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL, env=env, cwd=home, text=True) as proc:
        def send(method, params, number=None):
            request = {"method": method, "params": params}
            if number is not None:
                request["id"] = number
            print(json.dumps(request), file=proc.stdin, flush=True)
            if number is not None:
                for line in proc.stdout:
                    reply = json.loads(line)
                    if reply.get("id") == number:
                        return reply.get("result", {})
                raise RuntimeError("Codex closed the app-server channel")

        try:
            send("initialize", {"clientInfo": {"name": "omarpn-check", "version": "1"}}, 1)
            send("initialized", {})
            result = send("mcpServerStatus/list", {"serverName": "omarpn", "detail": "toolsAndAuthOnly"}, 2)
            return any(entry["name"] == "omarpn" and set(entry["tools"]) == set(TOOLS)
                       for entry in result.get("data", []))
        finally:
            proc.terminate()
            try:
                proc.wait(timeout=3)
            except subprocess.TimeoutExpired:
                proc.kill()


if __name__ == "__main__":
    def timeout(*_):
        raise TimeoutError("Codex inventory timed out")

    signal.signal(signal.SIGALRM, timeout)
    signal.alarm(25)
    codex = str(Path(sys.argv[2]).resolve(strict=True))
    executable = str(Path(sys.argv[1]).resolve(strict=True))
    manual = Path(__file__).resolve().parents[1] / "docs/manual/mcp.md"
    # Exercise the documented entries with a staged binary and ephemeral port.
    entries = re.findall(r"```toml\n\[mcp_servers.omarpn\]\n(.*?)\n```", manual.read_text(), re.S)
    # Only execute the reviewed forms. Reject unrelated commands or URLs.
    if [tomllib.loads(entry) for entry in entries] != [
        {"command": "/usr/bin/omarpn-mcp", "args": ["--stdio", "--protocol", "2025-06-18"]},
        {"command": "/usr/bin/omarpn-mcp", "args": ["connect", "--unix", "demo"],
         "env_vars": ["XDG_RUNTIME_DIR"]},
        {"url": "http://127.0.0.1:4848/mcp", "bearer_token_env_var": "OMARPN_MCP_TOKEN"},
    ]:
        raise SystemExit("Review changed Codex examples before running the inventory")
    stdio, unix, http = [entry.replace('"/usr/bin/omarpn-mcp"', json.dumps(executable))
                         for entry in entries]
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        home = root / "codex"
        home.mkdir(mode=0o700)
        if not inventory(codex, home, stdio):
            raise SystemExit("stdio inventory failed")
        print("stdio inventory passed")
        command = [executable, "--unix", "demo", "--protocol", "2025-06-18", "--json"]
        with subprocess.Popen(command, env=environment(root), stderr=subprocess.PIPE) as listener:
            try:
                assert json.loads(listener.stderr.readline())["event"] == "ready"
                if not inventory(codex, home, unix):
                    raise SystemExit("Unix adapter inventory failed")
                print("Unix adapter inventory passed")
            finally:
                listener.terminate()
                listener.wait(timeout=5)
        with running(root, "--json", "--protocol", "2025-06-18") as (server, port):
            token = (root / "omarpn-mcp" / f"{port}.token").read_text()
            found = inventory(codex, home, http.replace(":4848/", f":{port}/"), token)
            server.terminate()
            server.wait(timeout=5)
            events = [json.loads(line) for line in server.stderr]
            observed = False
            for event in events:
                if "http" in event:
                    print(event["event"], event.get("method", "-"), event["http"])
                    observed |= event.get("method") == "tools/list" and event["http"] == 200
            print("all approved tools listed:", found)
            sys.exit(0 if found and observed else 1)
