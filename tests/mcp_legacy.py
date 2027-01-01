"""MCP-T012. Explicit 2025-06-18 compatibility without implicit fallback."""
from mcp_approved import OPERATIONS, TOOLS
from http.client import HTTPResponse
import json
from pathlib import Path
import tempfile

from mcp_admission import connect, exchange
from mcp_auth import discover, request
from mcp_lifecycle import running

revision = "2025-06-18"
header = f"MCP-Protocol-Version: {revision}\r\n".encode()
initialize = {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {
    "protocolVersion": revision, "capabilities": {},
    "clientInfo": {"name": "inventory", "version": "1"}}}


def post(port, secret, message, extra=header, status=200):
    with connect(port) as client:
        client.sendall(request(port, secret, json.dumps(message).encode(), extra))
        with HTTPResponse(client) as reply:
            reply.begin()
            data = reply.read()
            assert reply.status == status, (reply.status, data)
            if status == 200:
                response = json.loads(data)
                assert response["id"] == message["id"]
                return response["result"]
            if status == 202:
                assert not data


with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    with running(root) as (_, port):
        token = (root / "omarpn-mcp" / f"{port}.token").read_bytes()
        post(port, token, initialize, b"", 400)
    with running(root, "--protocol", revision) as (_, port):
        token = (root / "omarpn-mcp" / f"{port}.token").read_bytes()
        post(port, None, initialize, b"", 401)
        post(port, token, initialize, b"MCP-Protocol-Version: 2026-07-28\r\n", 400)
        assert post(port, token, initialize, b"")["protocolVersion"] == revision
        post(port, token, {"jsonrpc": "2.0", "method": "notifications/initialized"}, status=202)
        listing = {"jsonrpc": "2.0", "id": 2, "method": "tools/list"}
        post(port, token, listing, b"", 400)
        post(port, token, listing, header + b"Mcp-Method: tools/list\r\n", 400)
        assert exchange(port, discover(port, token)) == 400
        tools = post(port, token, listing)["tools"]
        assert [t["name"] for t in tools] == TOOLS
        tool = tools[0]
        assert tool["name"] == "calculate_rpn"
        call = {"jsonrpc": "2.0", "method": "tools/call", "id": 3, "params": {
            "name": "calculate_rpn", "arguments": {"tokens": ["eval"]}}}
        post(port, None, call, status=401)
        post(port, token, call, header + b"Origin: null\r\n", 403)
        assert post(port, token, call)["structuredContent"]["error"]["code"] == "INVALID_TOKEN"
        call["params"]["arguments"]["tokens"] = ["8", "2", "/"]
        assert post(port, token, call)["structuredContent"]["result"]["value"] == "4"
        call["params"] = {"name": "calculate_complex_vector", "arguments": {
            "tokens": [[{"real": "0", "imaginary": "1"}], ["2"], "dot"]}}
        assert post(port, token, call)["structuredContent"]["result"] == {
            "type": "complex", "real": "0", "imaginary": "2"}
        call["params"] = {"name": "calculate_complex_matrix", "arguments": {
            "tokens": [[[{"real": "1", "imaginary": "2"}]], "trn"]}}
        assert post(port, token, call)["structuredContent"]["result"]["value"] == [
            [{"real": "1", "imaginary": "-2"}]]
        # Both protocol revisions expose the same stateless tool contract.
        call["params"] = {"name": "list_operations", "arguments": {}}
        operations = post(port, token, call)["structuredContent"]["operations"]
        for name, expected in OPERATIONS.items():
            assert [op["token"] for op in operations if op["tool"] == name] == expected
        call["params"] = {"name": "calculate_exact", "arguments": {"tokens": ["1/3", "1/6", "+"]}}
        result = post(port, token, call)
        assert not result["isError"]
        assert result["structuredContent"]["result"] == {
            "type": "fraction", "numerator": "1", "denominator": "2"}
        assert json.loads(result["content"][0]["text"]) == result["structuredContent"]
