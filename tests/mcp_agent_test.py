"""Exercise the pilot without contacting Ollama."""
from collections import Counter
from pathlib import Path
import sys

from mcp_agent import CASES, grade, schedule, trial
from mcp_pilot import typed


def check(a, b):
    first = list(schedule(1))
    second = list(schedule(2))
    assert len(first) == 40 and Counter(s for _, s, _ in first) == {"A": 20, "B": 20}
    assert all(k == l and s != t and i != j for (k,s,i),(l,t,j) in zip(first,second))
    for key, side, seed in first:
        _, group, _, steps = CASES[key]
        calls = []
        for name, tokens, answer, *options in steps:
            args = dict(tokens=tokens if side == "A" else typed(name, tokens))
            if options:
                args.update(options[0])
            calls.append(dict(function=dict(name=name if side == "A" else "calculate", arguments=args)))

        def chat(body):
            assert len(body["tools"]) == (8 if side == "A" else 2)
            if calls:
                return {"message": {"tool_calls": [calls.pop(0)]}}
            return {"message": {"content": steps[-1][2] if steps else "MAPLE"}}

        row = trial(key, side, seed, Path(a if side == "A" else b), chat)
        assert row["correct"] and row["first"], row
        if group not in ("refusal", "control"):
            assert not grade(key, side, [], row["answer"])["correct"]
            assert not grade(key, side, row["events"], "0")["correct"]
    assert not grade("control","B",[dict(name="list_operations",code=None)],"MAPLE")["correct"]
    assert not grade("precision","A",[], "1.414")["correct"]
    print("40 synthetic agent replays passed")


if __name__ == "__main__":
    check(*sys.argv[1:])
