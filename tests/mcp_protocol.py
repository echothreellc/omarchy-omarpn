"""MCP-T012/T015. Pinned 2026-07-28 discovery, listing and HTTP metadata."""
from mcp_approved import TOOLS
from http.client import HTTPResponse
import json
from pathlib import Path
import tempfile

from mcp_admission import connect
from mcp_auth import VERSION, headers, message, request
from mcp_lifecycle import running


def verify(port, secret):
    def post(body, http=200, error=None, extra=None):
        if extra is None:
            extra = headers(body["method"]) if isinstance(body, dict) and "method" in body else headers()
        wire = body if isinstance(body, bytes) else json.dumps(body).encode()
        with connect(port) as client:
            client.sendall(request(port, secret, wire, extra))
            with HTTPResponse(client) as reply:
                reply.begin()
                data = reply.read()
                assert reply.status == http, (http, reply.status, data)
                assert int(reply.getheader("Content-Length")) == len(data)
                if http == 202:
                    assert not data
                    return
                assert reply.getheader("Content-Type") == "application/json"
        obj = json.loads(data)
        assert obj["jsonrpc"] == "2.0"
        if isinstance(body, dict) and "id" in body:
            assert obj["id"] == body["id"] and type(obj["id"]) is type(body["id"])
        if error:
            assert "result" not in obj and obj["error"]["code"] == error, (wire, obj)
            assert b"canary" not in data
            return obj["error"]
        result = obj["result"]
        assert result["resultType"] == "complete" and "error" not in obj
        info = result["_meta"]["io.modelcontextprotocol/serverInfo"]
        assert info["name"] == "omarpn-mcp" and info["version"]
        return result

    assert [t["name"] for t in post(message("tools/list"))["tools"]] == TOOLS  # no prior discovery
    for id in ("", "λ" * 64, 0, 2**53 + 1, -(2**63), 2**63 - 1):
        discovery = post(message(id=id))
        assert discovery["supportedVersions"] == [VERSION]
        assert discovery["capabilities"] == {"tools": {}}
    for raw in (b'{', b'{"bad":"\xff"}', b'{"bad":[tru]}', b'{} {}'):
        post(raw, 400, -32700)
    for raw in (b'[]', b'{}', b'{"id":null}', b'{"id":true}', b'{"id":1.5}',
                b'{"id":9223372036854775808}', b'{"id":"' + b'a'*129 + b'"}',
                b'{"x":' + b'['*12 + b'0' + b']'*12 + b'}'):
        post(raw, 400, -32600)
    for fragment in (b'"id":2', br'"m\u0065thod":"tools/list"',
                     br'"x":[{"a":0,"\u0061":1}]'):
        post(b'{' + fragment + b',' + json.dumps(message()).encode()[1:], 400, -32600)
    body = json.dumps(message()).encode()
    post(body.replace(b'"_meta": {', b'"_meta": {"io.modelcontextprotocol/clientCapabilities":{},'),
         400, -32600)
    post(body.replace(b'"params": {', br'"params": {"arguments":{"tokens":[],"tok\u0065ns":[]},'),
         400, -32600)
    for invalid in ({"jsonrpc": "1.0"}, {"result": {}}, {"error": {}}, {"method": 7}):
        post(message() | invalid, 400, -32600)
    post(message() | {"params": []}, 400, -32602)
    for key, bad in (("clientInfo", {"name": "canary"}), ("clientCapabilities", [])):
        rpc = message()
        rpc["params"]["_meta"]["io.modelcontextprotocol/" + key] = bad
        post(rpc, 400, -32602)
    for key in ("protocolVersion", "clientCapabilities"):
        rpc = message()
        del rpc["params"]["_meta"]["io.modelcontextprotocol/" + key]
        post(rpc, 400, -32602)
    for extra in (b"", headers("tools/list"), headers(version="2025-11-25"),
                  headers() + b"Mcp-Name: canary\r\n"):
        post(message(), 400, -32020, extra)
    old = message()
    old["params"]["_meta"]["io.modelcontextprotocol/protocolVersion"] = "2025-11-25"
    error = post(old, 400, -32022, headers(version="2025-11-25"))
    assert error["data"] == {"requested": "2025-11-25", "supported": [VERSION]}
    post(message("server/discover"), extra=headers().lower())
    post(message("initialize"), 404, -32601)
    post(message("tools/list", cursor="canary"), 400, -32602)
    call = message("tools/call", name="canary", arguments={})
    post(call, 400, -32020)
    post(call, 400, -32020, headers("tools/call") + b"Mcp-Name: other\r\n")
    post(call, 400, -32602, headers("tools/call") + b"Mcp-Name: canary\r\n")
    post(message("resources/read", uri="urn:canary"), 400, -32020,
         headers("resources/read") + b"Mcp-Name: wrong\r\n")
    post(message("prompts/get", name="canary"), 404, -32601,
         headers("prompts/get") + b"Mcp-Name: canary\r\n")
    post(message("tools/call", name="λ"), 400, -32602,
         headers("tools/call") + b"Mcp-Name: =?base64?zrs=?=\r\n")
    post({"jsonrpc": "2.0", "method": "notifications/example"}, 202, extra=b"")
    post(message("tools/list", id="recovered"))


with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    with running(root) as (_, port):
        verify(port, (root / "omarpn-mcp" / f"{port}.token").read_bytes())
