"""Stream framing, cancellation and private child lifecycle."""
from mcp_approved import TOOLS
import json
import subprocess
import sys
import tempfile
from pathlib import Path

from mcp_harness import VERSION


def frame(method, number=None, **params):
    request = {"jsonrpc": "2.0", "method": method, "params": params}
    if number is not None:
        request["id"] = number
        params["_meta"] = {"io.modelcontextprotocol/protocolVersion": VERSION,
                           "io.modelcontextprotocol/clientCapabilities": {}}
    return json.dumps(request).encode() + b"\n"


def calculate(number):
    return frame("tools/call", number, name="calculate_rpn", arguments={"tokens": ["2", "3", "+"]})


def run(data):
    with tempfile.TemporaryDirectory() as tmp:
        result = subprocess.run([sys.argv[1], "--stdio", "--json"], input=data, timeout=5,
                                env={"HOME": tmp}, capture_output=True, check=True)
        assert not list(Path(tmp).iterdir())
        assert json.loads(result.stderr.splitlines()[0])["transport"] == "stdio"
        assert b"canary" not in result.stderr
        events = [json.loads(line) for line in result.stderr.splitlines()]
        assert events[-1]["event"] == "shutdown"
        assert all("http" not in event for event in events)
        if b"notifications/cancelled" in data:
            assert events[-1]["cancelled"] == 1 and events[-1]["ok"] == 1
        return [json.loads(line) for line in result.stdout.splitlines()]


if __name__ == "__main__":
    removed = frame("tools/call", 10, name="calculate", arguments={"tokens": ["4"]})
    assert "error" in run(removed)[0]
    cancel = frame("notifications/cancelled", requestId=1, reason="canary")
    replies = run(calculate(1) + cancel + frame("tools/list", "canary") + calculate("1"))
    assert [reply["id"] for reply in replies] == ["canary", "1"]
    schema = Path(__file__).resolve().parents[1] / "src/mcp/calculate.json"
    assert [t["name"] for t in replies[0]["result"]["tools"]] == TOOLS
    assert replies[0]["result"]["tools"][0] == json.loads(schema.read_text())
    assert replies[1]["result"]["structuredContent"]["result"]["value"] == "5"
    assert not run(b"x" * 65537 + b"\n" + calculate(2))
    assert not run(calculate(3)[:-1])
    bad, recovered = run(b"{\xff}\n" + frame("server/discover", 9))
    assert "error" in bad and recovered["id"] == 9
