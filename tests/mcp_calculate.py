"""MCP-T002, T013, T015, T016. Independent permission and result fixtures."""
from mcp_approved import TOOLS, SCALARS
from http.client import HTTPResponse
import json
from pathlib import Path
import tempfile

from mcp_admission import connect
from mcp_auth import headers, message, request
from mcp_lifecycle import running


def rpc(port, secret, method, **params):
    extra = headers(method)
    if method == "tools/call":
        extra += b"Mcp-Name: calculate_rpn\r\n"
    body = json.dumps(message(method, **params)).encode()
    with connect(port) as client:
        client.sendall(request(port, secret, body, extra))
        with HTTPResponse(client) as reply:
            reply.begin()
            data = json.loads(reply.read())
            assert reply.status == 200 and data["id"] == 1, data
    result = data["result"]
    assert result["resultType"] == "complete"
    return result


def call(port, secret, **arguments):
    result = rpc(port, secret, "tools/call", name="calculate_rpn", arguments=arguments)
    content = result["structuredContent"]
    assert result["isError"] is (not content["ok"])
    text, = result["content"]
    assert text["type"] == "text" and json.loads(text["text"]) == content
    return content


def verify(port, secret):
    tools = rpc(port, secret, "tools/list")["tools"]
    assert [t["name"] for t in tools] == TOOLS
    tool = tools[0]
    assert tool["name"] == "calculate_rpn" and tool["annotations"]["readOnlyHint"]
    schema = tool["inputSchema"]
    assert schema["required"] == ["tokens"] and not schema["additionalProperties"]
    props = schema["properties"]
    assert props["tokens"]["maxItems"] == 1024
    assert props["tokens"]["items"]["oneOf"][0]["enum"] == SCALARS
    assert props["significantDigits"] == {"type": "integer", "minimum": 1, "maximum": 64, "default": 10}
    success, refusal = tool["outputSchema"]["oneOf"]
    assert set(success["required"]) == {"ok", "storageDigits", "result"}
    assert set(refusal["required"]) == {"ok", "error"}
    codes = refusal["properties"]["error"]["properties"]["code"]["enum"]

    def good(tokens, value, display=None, **options):
        actual = call(port, secret, tokens=tokens.split(), **options)
        assert actual == {"ok": True, "storageDigits": 64, "result": {
            "type": "real", "value": value, "display": display or value}}, actual

    def bad(code, index=None, **arguments):
        actual = call(port, secret, **arguments)
        assert set(actual) == {"ok", "error"} and not actual["ok"], actual
        error = actual["error"]
        assert error["code"] == code and code in codes, error
        assert error["message"] and error.get("tokenIndex") == index, error
        assert "canary" not in str(error)

    good("3 3 * 4 4 * + sqrt", "5")
    good("7 2 -", "5")
    good("7 2 /", "3.5")
    good("1 8 /", "0.125", "0.13", significantDigits=2)
    good("1 3 /", "0." + "3"*64, "0.3333333333")
    good("1 3 /", "0." + "3"*64, significantDigits=64)
    good("-0.125", "-0.125", "-0.1", significantDigits=1)
    bad("DIVISION_BY_ZERO", 4, tokens=["8", "2", "/", "0", "/"])
    good("4 sqrt", "2")
    bad("DOMAIN_ERROR", 1, tokens=["-1", "sqrt"])
    bad("STACK_UNDERFLOW", 0, tokens=["+"])
    bad("RESULT_COUNT", tokens=["1", "2"])
    bad("RESULT_COUNT", tokens=[])
    bad("TOKEN_LIMIT", tokens=["1"]*1025)
    bad("WORK_LIMIT", 512, tokens=["1"] + ["sin"]*512, angleUnit="rad")
    good(" ".join(["1"]*100 + ["+"]*99), "100")
    bad("STACK_LIMIT", 100, tokens=["1"]*101)
    bad("MAGNITUDE_LIMIT", 8, tokens=["9"*64] + ["9"*64, "*"]*4)
    for token in ("sq", "arcsin", "!", "power", "1e2", "1_m", "'+'", "add", "canary", "9"*65):
        bad("INVALID_TOKEN", 0, tokens=[token])
    bad("INVALID_ARGUMENT", 0, tokens=[1])
    bad("INVALID_ARGUMENT", 0, tokens=[{"canary": "1"}])
    bad("INVALID_ARGUMENT", tokens=["1"], profile="Story")
    bad("INVALID_ARGUMENT")
    for value in (0, 65, 100):
        bad("UNSUPPORTED_PRECISION", tokens=["2", "sqrt"], significantDigits=value)
    for value in (None, True, "3", 1.5):
        bad("INVALID_ARGUMENT", tokens=["1"], significantDigits=value)
    good("+3 -1 +", "2")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        with running(root) as (_, port):
            verify(port, (root / "omarpn-mcp" / f"{port}.token").read_bytes())
