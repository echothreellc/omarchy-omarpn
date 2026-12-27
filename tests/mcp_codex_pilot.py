"""Opt-in, session-budgeted Codex comparison. Default invocation scores local traces."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import fcntl
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time

from mcp_agent import CASES, DATA, DIGEST, ROOT, compact, grade, schedule
from mcp_pilot import render

OUT = ROOT / "codex"
MODEL = "gpt-6.3-astra"
CODEX = "/usr/bin/codex"
BINS = {"A": (ROOT/"omarpn-mcp").resolve(), "B": (ROOT/"omarpn-mcp-pilot").resolve()}
REVISION = "2025-06-18"


def launch(key, side, path):
    cmd = [CODEX, "exec", "--ephemeral", "--ignore-user-config", "--skip-git-repo-check",
           "--no-read-memories", "--no-subagents", "--sandbox", "read-only",
           "--web-search", "disabled", "--json", "--disable", "apps", "--disable", "plugins",
           "--disable", "shell_tool", "--model", MODEL, "--effort", "low",
           "-c", "project_doc_max_bytes=0", "-c", "mcp_servers.omarpn.command=" + json.dumps(str(BINS[side])),
           "-c", "mcp_servers.omarpn.args=" + json.dumps(["--stdio", "--protocol", REVISION]),
           DATA["system"] + "\n\n" + CASES[key][2]]
    with tempfile.TemporaryDirectory() as work:
        env = dict(HOME=work, PATH="/usr/bin:/bin", NO_PROXY="127.0.0.1",
                   CODEX_HOME=os.environ.get("CODEX_HOME", str(Path.home()/".codex")))
        start = time.monotonic()
        result = subprocess.run(cmd, env=env, cwd=work, stdin=subprocess.DEVNULL,
                                capture_output=True, timeout=120)
        path.with_suffix(".time").write_text(str(round(time.monotonic()-start, 3)))
        path.write_bytes(result.stdout)
        if result.returncode:
            path.with_suffix(".err").write_bytes(result.stderr)
            raise RuntimeError("Codex failed. Review the reserved slot before continuing.")


def score(path, key, side):
    trace = [json.loads(line) for line in path.read_text().splitlines()]
    if not trace or trace[-1]["type"] != "turn.completed":
        raise RuntimeError(f"Incomplete Codex session {path.stem}")
    usage = trace[-1]["usage"]
    events, answer, wrappers = [], "", 0
    for event in trace:
        if event["type"] != "item.completed":
            continue
        item = event["item"]
        if item["type"] == "agent_message" and item.get("phase") != "commentary":
            answer = item["text"].strip()
        if item["type"] == "tool_call" and item.get("tool") == "exec":
            wrappers += 1
        if item["type"] == "mcp_tool_call":
            if item["server"] != "omarpn":
                raise RuntimeError("Unexpected MCP server")
            data = (item.get("result") or {}).get("structured_content")
            code = data.get("error", {}).get("code") if data else "MCP_FAILURE"
            value = render(data) if data and item["tool"] != "list_operations" else None
            events.append(dict(name=item["tool"], args=item["arguments"], code=code, value=value))
    return dict(key=key, side=side, events=events, answer=answer, usage=usage, wrappers=wrappers,
                seconds=float(path.with_suffix(".time").read_text()), **grade(key, side, events, answer))


def main(end):
    os.umask(0o077)
    OUT.mkdir(exist_ok=True)
    with (OUT/"lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        meta = dict(model=MODEL, effort="low", protocol=REVISION, corpus=DIGEST,
                    cli=subprocess.check_output([CODEX, "--version"], text=True).strip(),
                    binaries={s:hashlib.sha256(p.read_bytes()).hexdigest() for s,p in BINS.items()})
        config = OUT/"config.json"
        if not config.exists():
            config.write_text(compact(meta))
        if json.loads(config.read_text()) != meta:
            raise ValueError("Pilot inputs changed")
        plan = list(schedule(1)) + list(schedule(2))

        def execute(i):
            key, side, _ = plan[i-1]
            path = OUT/f"{i:02}.jsonl"
            slot = path.with_suffix(".reserved")
            if not slot.exists():
                with slot.open("x") as f:
                    print(key, side, file=f, flush=True)
                    os.fsync(f.fileno())
                launch(key, side, path)
            if not path.is_file() or slot.read_text().split() != [key, side]:
                raise RuntimeError("Unreconciled trial")
            row = score(path, key, side)
            print(i, key, side, row["correct"], row["calls"], flush=True)
            return row

        with ThreadPoolExecutor(max_workers=2) as pool:
            for i in range(1, end+1, 2):
                list(pool.map(execute, range(i, min(i+2, end+1))))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--approve-through", type=int, choices=(1, 40, 80))
    parser.add_argument("--midpoint-reviewed", action="store_true")
    args = parser.parse_args()
    if args.approve_through == 80 and (not args.midpoint_reviewed or
                                      not all((OUT/f"{i:02}.jsonl").exists() for i in range(1,41))):
        parser.error("Complete and review the first 40 sessions before proceeding")
    if args.approve_through:
        main(args.approve_through)
    else:
        for i, (key, side, _) in enumerate([*schedule(1), *schedule(2)], 1):
            path = OUT/f"{i:02}.jsonl"
            if path.exists():
                print(compact(score(path, key, side)))
