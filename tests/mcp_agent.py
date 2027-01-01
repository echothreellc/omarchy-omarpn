"""Opt-in paired evaluation through Ollama. No remote MCP listener or model fallback."""
import argparse
import fcntl
from collections import Counter
from hashlib import sha256
from http.client import HTTPConnection
from ipaddress import ip_address
from itertools import count
import json
import os
from pathlib import Path
import random
import statistics
import subprocess
import time

from mcp_approved import TOOLS
from mcp_harness import VERSION, invoke
from mcp_pilot import DATA, DIGEST, matches, render, server

ROOT = Path("build/mcp48")
MODEL = "granite4.2:3b"
OPTIONS = dict(temperature=0.2, num_ctx=12288, num_predict=256)
CASES = {case[0]: case for case in DATA["cases"]}


def schedule(number):
    cases = list(CASES)
    random.Random(480).shuffle(cases)
    for index, key in enumerate(cases):
        for side in ("AB" if (index + number) % 2 else "BA"):
            yield key, side, 4800 + 20 * number + index


def request(host, path, body=None):
    conn = HTTPConnection(host, 11434, timeout=120)
    try:
        conn.request("GET" if body is None else "POST", "/api/" + path,
                     None if body is None else json.dumps(body), {"Content-Type": "application/json"})
        response = conn.getresponse()
        if response.status == 500 and path == "chat":
            detail = response.read(2048).lower()
            malformed = b"invalid tool call arguments" in detail or (b"tool" in detail and b"pars" in detail)
            reason = "tool_parse" if malformed else "http_500"
            return {"message": {}, "done_reason": reason}
        if response.status != 200:
            raise RuntimeError(f"Ollama {path} HTTP {response.status}")
        return json.loads(response.read(1048576))
    finally:
        conn.close()


def compact(value):
    return json.dumps(value, separators=(",", ":"), ensure_ascii=False, allow_nan=False)


def definitions(tools):
    return [{"type": "function", "function": {"name": t["name"], "description": t["description"],
             "parameters": t["inputSchema"]}} for t in tools]


def call(client, serial, names, name, args):
    if name not in names or not isinstance(args, dict) or len(compact(args).encode()) > 64000:
        return {"ok": False, "error": {"code": "INVALID_TOOL_OR_ARGUMENTS"}}
    result = invoke(client, serial, "tools/call", name=name, arguments=args)
    return result["structuredContent"]


def grade(key, side, events, answer):
    _, group, _, steps = CASES[key]
    attempts = [e for e in events if e["name"] != "list_operations"]
    expected = steps[-1][2] if steps else "MAPLE"
    final = matches(key, answer, expected)
    done = 0
    selected = 0
    for event in attempts:
        if event["code"] == "TURN_LIMIT":
            continue
        if done >= len(steps):
            break
        name, _, reference, *_ = steps[done]
        if event["name"] != (name if side == "A" else "calculate_rpn"):
            continue
        selected += 1
        if not matches(key, event["value"], reference):
            continue
        if done:
            args = event["args"]
            if not any(matches(key, x, steps[done-1][2]) for x in args.get("tokens", [])):
                continue
        done += 1
    verified = done == len(steps)
    if group == "refusal":
        verified = all(e["code"] == "UNSUPPORTED_PRECISION" for e in events)
    if group == "control":
        verified = not events
    correct = final and verified
    retries = len(attempts) - done
    return dict(correct=correct, final=final, verified=verified, first=correct and not retries,
                selected=selected, attempts=len(attempts), extra=retries,
                discovery=len(events)-len(attempts), errors=sum(bool(e["code"]) for e in events),
                calls=len(events), group=group)


def trial(key, side, seed, binary, chat):
    messages = [{"role": "system", "content": DATA["system"]},
                {"role": "user", "content": CASES[key][2]}]
    events, usage, answer = [], [], ""
    start = time.monotonic()
    with server(binary) as client:
        serial = count(1)
        tools = invoke(client, serial, "tools/list")["tools"]
        names = [t["name"] for t in tools]
        if names != (TOOLS if side == "A" else TOOLS[:2]):
            raise ValueError("Unexpected tool set")
        for turn in range(3):
            response = chat(dict(model=MODEL, messages=messages, tools=definitions(tools),
                                 options=dict(OPTIONS, seed=seed), stream=False, think=False))
            msg = response["message"]
            usage.append(dict(input=response.get("prompt_eval_count"), output=response.get("eval_count"),
                              cached=response.get("cache_read_input_tokens"), reason=response.get("done_reason")))
            calls = msg.get("tool_calls") or []
            if not calls:
                answer = msg.get("content", "")
                break
            if len(calls) > 8 or turn == 2:
                # A tool response would require another unbudgeted model turn.
                for c in calls:
                    fn = c.get("function", {})
                    events.append(dict(name=fn.get("name"), args=fn.get("arguments"),
                                       code="TURN_LIMIT", value=None))
                break
            messages.append({"role": "assistant", "content": msg.get("content", ""), "tool_calls": calls})
            for c in calls:
                fn = c.get("function", {})
                name, args = fn.get("name"), fn.get("arguments")
                data = call(client, serial, names, name, args)
                events.append(dict(name=name, args=args, code=data.get("error", {}).get("code"),
                                   value=None if name == "list_operations" else render(data)))
                messages.append({"role": "tool", "tool_name": name, "content": compact(data)})
    return dict(key=key, side=side, seed=seed, usage=usage, events=events, answer=answer,
                seconds=round(time.monotonic()-start, 3), **grade(key, side, events, answer))


def lines(path):
    return [json.loads(line) for line in path.read_text().splitlines()]


def summary(rows):
    for side in "AB":
        cases = [r for r in rows if r["side"] == side]
        if not cases:
            continue
        print(side, len(cases), {k: sum(r[k] for r in cases) for k in
              ("correct", "first", "final", "verified", "calls", "selected", "attempts",
               "extra", "errors", "discovery")})
        usage = [u for r in cases for u in r["usage"]]
        times = [r["seconds"] for r in cases if r["seconds"] is not None]
        print("requests", len(usage), "median seconds", statistics.median(times) if times else None,
              {k: sum(u[k] for u in usage) if all(u[k] is not None for u in usage) else None
               for k in ("input", "output", "cached")})
        print("misses", [r["key"] for r in cases if not r["correct"]])
    pairs = {}
    for r in rows:
        pairs.setdefault((r["key"], r["seed"]), {})[r["side"]] = r
    both = [p for p in pairs.values() if len(p) == 2 and
            all(r["usage"][-1]["reason"] != "harness_error" for r in p.values())]
    print("paired", Counter("".join(s for s in "AB" if p[s]["correct"]) or "neither" for p in both))
    wins = [p for p in both if all(r["correct"] for r in p.values())]
    for side in "AB":
        if wins:
            costs = [[u["input"] for u in p[side]["usage"]] for p in wins]
            if all(n is not None for row in costs for n in row):
                print(side, "paired success median input", statistics.median(map(sum, costs)),
                      "calls", sum(p[side]["calls"] for p in wins))


def reconcile(base, schedule_rows):
    rows = lines(base.with_suffix(".jsonl"))
    reservations = base.with_suffix(".requests").read_text().splitlines()
    expected = []
    for row, (key, side, seed) in zip(rows, schedule_rows, strict=False):
        if not 1 <= len(row["usage"]) <= 3:
            raise ValueError("Invalid request count")
        if (row["key"], row["side"], row["seed"]) != (key, side, seed):
            raise ValueError("Out-of-order trial")
        for _ in row["usage"]:
            expected.append(f"{len(expected)+1} {key} {side}")
    if reservations != expected or len(rows) > len(schedule_rows):
        raise ValueError("Reconcile outstanding reservations before continuing")
    return rows, len(reservations)


def run(host, number, resume):
    if not ip_address(host).is_private or ip_address(host).is_unspecified:
        raise ValueError("Use an approved private Ollama address")
    binaries = {"A": ROOT/"omarpn-mcp", "B": ROOT/"omarpn-mcp-pilot"}
    model = next(m for m in request(host, "tags")["models"] if m["name"] == MODEL)
    if model.get("remote_host") or model.get("remote_model"):
        raise ValueError("Cloud fallback prohibited")
    config = dict(model=MODEL, digest=model["digest"], ollama=request(host, "version")["version"],
                  host=host, protocol=VERSION, corpus=DIGEST, options=OPTIONS,
                  binaries={s: sha256(p.read_bytes()).hexdigest() for s, p in binaries.items()},
                  revision=subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip())
    if number == 2:
        previous, _ = reconcile(ROOT/"round1", list(schedule(1)))
        if len(previous) != 40 or json.loads((ROOT/"round1.json").read_text()) != config:
            raise ValueError("Complete and review round one with identical inputs first")
    os.umask(0o077)
    base = ROOT/f"round{number}"
    plan = list(schedule(number))
    if resume:
        if json.loads(base.with_suffix(".json").read_text()) != config:
            raise ValueError("Pilot inputs changed")
        rows, used = reconcile(base, plan)
    else:
        with base.with_suffix(".json").open("x") as out:
            json.dump(config, out)
        rows, used = [], 0
    mode = "a" if resume else "x"
    with base.with_suffix(".requests").open(mode) as ledger, base.with_suffix(".jsonl").open(mode) as out:
        def chat(body):
            nonlocal used
            if used >= 120:
                raise RuntimeError("Round request budget reached")
            used += 1
            print(used, key, side, file=ledger, flush=True)
            os.fsync(ledger.fileno())
            return request(host, "chat", body)

        for key, side, seed in plan[len(rows):]:
            row = trial(key, side, seed, binaries[side], chat)
            print(compact(row), file=out, flush=True)
            rows.append(row)
            print(len(rows), key, side, row["correct"], used, flush=True)
            if (len(rows) >= 2 and len(row["usage"]) == 1 and
                    all(r["usage"][-1]["reason"] == "http_500" for r in rows[-2:])):
                raise RuntimeError("Consecutive provider errors. Review before resuming.")
    summary(rows)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--resume-reviewed", action="store_true")
    parser.add_argument("--host")
    parser.add_argument("--round", type=int, choices=[1, 2])
    parser.add_argument("--approve-zero-cost", action="store_true")
    parser.add_argument("--midpoint-reviewed", action="store_true")
    args = parser.parse_args()
    if args.round is None:
        summary([r for path in sorted(ROOT.glob("round?.jsonl")) for r in lines(path)])
    elif not args.host or not args.approve_zero_cost or (args.round == 2 and not args.midpoint_reviewed):
        parser.error("Explicit local approval, host and midpoint review for round two required")
    else:
        with (ROOT/"pilot.lock").open("a") as lock:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
            run(args.host, args.round, args.resume_reviewed)
