"""Offline Phase 4.8 size comparison. Draft schemas never reach the server."""
import copy
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys

import tiktoken

from mcp_approved import OPERATIONS, TOOLS
from mcp_complex import wrapped_catalog
from mcp_stdio import frame


def tokenizer():
    cache = Path(os.environ.setdefault("TIKTOKEN_CACHE_DIR", "build/encodings"))
    vocab = cache / "fb374d419588a4632f3f557e76b4b70aebbca790"
    expected = "446a9538cb6c348e3516120d7c08b09f57c36495e2acfffe59a5bf8b0cfb1a2d"
    if not vocab.is_file() or hashlib.sha256(vocab.read_bytes()).hexdigest() != expected:
        raise SystemExit(f"Offline measurement requires a cached o200k_base vocabulary at {vocab}")
    return tiktoken.get_encoding("o200k_base")


def compact(value):
    return json.dumps(value, ensure_ascii=False, separators=(",", ":"), sort_keys=True)


def capture(binary, data, *args):
    result = subprocess.run([binary, "--stdio", *args], input=data, capture_output=True,
                            timeout=10, check=True)
    return [json.loads(line)["result"] for line in result.stdout.splitlines()]


def baseline(binary, expected=TOOLS):
    listing, discovery = capture(binary, frame("tools/list", 1) +
                                 frame("tools/call", 2, name="list_operations", arguments={}))
    revision = "2025-06-18"
    requests = [
        dict(id=1, method="initialize", params=dict(protocolVersion=revision, capabilities={},
                                                   clientInfo=dict(name="cost", version="1"))),
        dict(method="notifications/initialized"),
        dict(id=2, method="tools/list"),
    ]
    wire = "".join(compact(dict(x, jsonrpc="2.0")) + "\n" for x in requests)
    legacy = capture(binary, wire.encode(), "--protocol", revision)
    tools = listing["tools"]
    assert tools == legacy[-1]["tools"] and [t["name"] for t in tools] == expected
    return tools, discovery


def drafts(tools):
    by_name = {t["name"]: t for t in tools}
    calculators = [t for t in tools if t["name"] != "list_operations"]
    tool = copy.deepcopy(by_name["calculate_rpn"])
    tool["description"] = " ".join(t["description"] for t in calculators)
    tool["outputSchema"] = {"anyOf": [t["outputSchema"] for t in calculators]}
    control = dict(tool, inputSchema={"anyOf": [t["inputSchema"] for t in calculators]})

    def operand(domain):
        schema = by_name["calculate_" + domain]["inputSchema"]
        return schema["properties"]["tokens"]["items"]["oneOf"][0]

    # Illustrative union only. Statistics share the vector literal shape.
    tool["description"] = ('Evaluate a typed RPN expression. Wrap exact values as '
                           '{"fraction":"1/3"}. Domain limits apply. ' + tool["description"])
    tokens = tool["inputSchema"]["properties"]["tokens"]
    scalar = tokens["items"]
    operators = dict.fromkeys(op for name in TOOLS for op in OPERATIONS.get(name, []))
    scalar["oneOf"][0]["enum"] = list(operators)
    fraction = {"type": "object", "additionalProperties": False, "required": ["fraction"],
                "properties": {"fraction": operand("exact")}}
    arrays = [{"type": "object", "additionalProperties": False, "required": [domain],
               "properties": {domain: operand(domain)}} for domain in ("complex_vector", "complex_matrix")]
    tokens["items"] = {"oneOf": [scalar, operand("quantity"), fraction, operand("vector"),
                                operand("matrix"), operand("complex"), *arrays]}
    return [tool, by_name["list_operations"]], [control, by_name["list_operations"]]


def main(binary, pilot=None):
    encoding = tokenizer()

    def cost(value):
        text = compact(value)
        return len(text.encode()), len(encoding.encode_ordinary(text))

    tools, discovery = baseline(binary)
    typed, control = drafts(tools)
    catalogs = [("current", tools), ("array wrappers", wrapped_catalog(tools)),
                ("typed draft", typed), ("unmerged control", control)]
    if pilot:
        other, found = baseline(pilot, ["calculate_rpn", "list_operations"])
        catalogs.append(("pilot", other))
        print("pilot discovery structured/full", cost(found["structuredContent"]), cost(found))
        for label, definitions in (("A", tools), ("B", other)):
            print(label, "function array", cost([{"type": "function", "function": {
                "name": t["name"], "description": t["description"], "parameters": t["inputSchema"]
            }} for t in definitions]))
    print("tiktoken", tiktoken.__version__, encoding.name)
    print("name | full bytes/tokens | name + description + inputSchema bytes/tokens")
    for label, value in [(t["name"], t) for t in tools] + catalogs:
        items = value if isinstance(value, list) else [value]
        inputs = [{k: t[k] for k in ("name", "description", "inputSchema")} for t in items]
        print(label, cost(value), cost(inputs if isinstance(value, list) else inputs[0]))
    print("list_operations({}) structured content", cost(discovery["structuredContent"]))
    print("list_operations({}) full result", cost(discovery))


if __name__ == "__main__":
    main(*sys.argv[1:])
