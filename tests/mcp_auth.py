"""MCP-T003, T012, T014, T018. Use discovery to verify authenticated access."""
import json
import os
from pathlib import Path
import tempfile

from mcp_admission import connect, exchange, status
from mcp_lifecycle import running


def request(port, token=None, body=b"{}", extra=b""):
    headers = (b"POST /mcp HTTP/1.1\r\nHost: 127.0.0.1:%d\r\n" % port +
               b"Content-Type: application/json\r\nAccept: application/json, text/event-stream\r\n")
    if token is not None:
        headers += b"Authorization: Bearer " + token + b"\r\n"
    return headers + extra + b"Content-Length: %d\r\n\r\n" % len(body) + body


VERSION = "2026-07-28"


def message(method="server/discover", id=1, **params):
    meta = {"io.modelcontextprotocol/protocolVersion": VERSION,
            "io.modelcontextprotocol/clientCapabilities": {}}
    return {"jsonrpc": "2.0", "id": id, "method": method, "params": {"_meta": meta, **params}}


def headers(method="server/discover", version=VERSION):
    return f"Mcp-Method: {method}\r\nMCP-Protocol-Version: {version}\r\n".encode()


def discover(port, token, extra=b""):
    return request(port, token, json.dumps(message()).encode(), headers() + extra)


def verify(port, token):
    good = discover(port, token)
    for bad in (None, b"", b"x" * 64, token + b"x", token[:-1]):
        assert exchange(port, request(port, bad, body=b"canary")) == 401
    with connect(port) as client:
        client.sendall(request(port)[:-2])
        assert status(client) == 401  # no wait for the declared body
    for header, code in [
            (b"Origin: null", 403), (b"Origin: http://127.0.0.1", 403),
            (b"Origin:", 403), (b"HOST: other", 400),
            (b"authorization: Bearer other", 400), (b"Content-Length: 2", 400),
            (b"Transfer-Encoding: chunked", 400), (b"Content-Encoding: gzip", 415),
            (b"Expect: 100-continue", 417), (b" folded", 400)]:
        assert exchange(port, request(port, token, extra=header + b"\r\n")) == code, header
    for old, new, code in [
            (b"POST", b"GET", 405), (b"POST", b"DELETE", 405),
            (b"/mcp", b"/mcp?canary", 404), (b"/mcp", b"/mcp/", 404),
            (b"127.0.0.1", b"localhost", 400), (b":%d" % port, b":0", 400),
            (b"Bearer", b"Basic", 401), (b"application/json", b"text/html", 415),
            (b"text/event-stream", b"*/*", 406),
            (b"text/event-stream", b"text/event-stream;q=0", 406),
            (b"application/json", b"application/json; charset=utf-8", 200)]:
        assert exchange(port, good.replace(old, new, 1)) == code, new
    assert exchange(port, request(port, extra=b"X-Forwarded-User: admin\r\n")) == 401
    assert exchange(port, good) == 200


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        with running(root) as (_, port):
            token = (root / "omarpn-mcp" / f"{port}.token").read_bytes()
            verify(port, token)
        with running(root, port=port):
            assert exchange(port, request(port, token)) == 401
        path = root / "persistent"
        args = "--token-file", str(path)
        path.touch(mode=0o600)
        path.write_bytes(token + b"\n")
        for _ in range(2):
            with running(root, *args) as (_, port):
                assert exchange(port, discover(port, token)) == 200
        next_token = os.urandom(32).hex().encode()
        path.write_bytes(next_token)
        with running(root, *args) as (_, port):
            assert exchange(port, request(port, token)) == 401
            assert exchange(port, discover(port, next_token)) == 200
