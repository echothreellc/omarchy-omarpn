"""Optional offline comparison. Requires tiktoken with o200k_base cached."""
import itertools
import json
from pathlib import Path
from types import SimpleNamespace
import sys
import tiktoken

from mcp_harness import client_for, invoke

encoding = tiktoken.get_encoding("o200k_base")
cases = ["8 2 /", "2 8 /", "3 3 * 4 4 * + sqrt", "3 2 -", "3 +", "1 0 /",
         "1 invalid", "9"*65, " ".join(["1"]*101), " ".join(["1"]*1025)]
array = json.loads((Path(__file__).resolve().parents[1] / "src/mcp/calculate.json").read_text())["inputSchema"]
compact = json.loads(json.dumps(array))
compact["required"] = ["rpn"]
del compact["properties"]["tokens"]
compact["properties"]["rpn"] = {"type": "string", "maxLength": 65536,
                                "description": "Separate tokens with one ASCII space."}


def cost(objects):
    texts = [json.dumps(item, separators=(",", ":")) for item in objects]
    return sum(len(s.encode()) for s in texts), sum(len(encoding.encode(s)) for s in texts)


serial = itertools.count()
with client_for(SimpleNamespace(url=None, unix=None, spawn=sys.argv[1], transport="stdio")) as client:
    def run(tokens):
        return invoke(client, serial, "tools/call", name="calculate_rpn",
                      arguments={"tokens": tokens})["structuredContent"]

    for case, expected in zip(cases, ["4", "0.25", "5", "1", ("STACK_UNDERFLOW", 1),
                                     ("DIVISION_BY_ZERO", 2), ("INVALID_TOKEN", 1),
                                     ("INVALID_TOKEN", 0), ("STACK_LIMIT", 100),
                                     ("TOKEN_LIMIT", None)], strict=True):
        # Compare equivalent token sequences after the experimental split.
        array_args = json.loads(json.dumps({"tokens": case.split()}))
        text = json.loads(json.dumps({"rpn": case}))["rpn"]
        assert len(text) <= 65536 and all(text.split(" "))
        result = run(array_args["tokens"])
        assert result == run(text.split(" "))
        if result["ok"]:
            assert result["result"]["value"] == expected
        else:
            assert (result["error"]["code"], result["error"].get("tokenIndex")) == expected

for schema, requests in [(array, [{"tokens": c.split()} for c in cases]),
                         (compact, [{"rpn": c} for c in cases])]:
    print(schema["required"][0], "schema", cost([schema]), "requests", cost(requests))
