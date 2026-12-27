# Local MCP calculator

[Manual](README.md) · [Build instructions](../development/DEVELOPMENT.md#optional-mcp-listener)

`omarpn-mcp` is an optional Linux executable. It runs independently of the
desktop and terminal sessions. All tools are stateless. Use
`list_operations` with `{}` or a search such as `{"query":"compound interest"}`.
Only canonical tokens execute. Search terms are for discovery.

`calculate` accepts decimal strings and `+`, `-`, `*`, `/`, `sqrt`, `^`,
`ln`, `log` (base ten), `pi`, `euler`, `sin`, `cos` and `tan`.
Each calculation starts empty and returns one real value as a string. For example,
`{"tokens":["3","3","*","4","4","*","+","sqrt"]}` returns 5.
For powers use base then exponent. The exponent must be between −4096
and 4096. Trigonometry requires `angleUnit` set to `deg`, `rad` or `grad`.
For example, `{"tokens":["30","sin"],"angleUnit":"deg"}` returns 0.5.
Choose 1–64 `significantDigits` for display. Values are stored with up to
64 significant digits after each step. Cancellation can reduce accuracy.
For example, `1 1 10 100 ^ / + 1 -` loses the small increment when added
to 1. Subtracting first in `1 1 - 1 10 100 ^ / +` retains `1e-100`.
Requests for more than 64 display digits return `UNSUPPORTED_PRECISION`.
Use `calculate_exact` for bounded rational work.

Agents may send both inputs and answers to their provider.

## Install and verify

Follow the headless build instructions, then run these commands from the
source tree. The separate install component leaves both Arch packages alone.

```sh
cmake --install build/mcp --component mcp --prefix "$HOME/.local"
bin/mcp-test --list
bin/mcp-test --spawn "$HOME/.local/bin/omarpn-mcp" --group all
```

The harness uses synthetic inputs without a model. Prefer **stdio** for a
single agent and a **Unix socket** for clients sharing a local calculator.
Use **HTTP** only when you trust every process that could bind the port.
Choose one of the following entries for `~/.codex/config.toml`.

Use `--group arithmetic` for numerical references or `--group refusal` for
expected errors. A failing check exits nonzero. The harness targets revision
2026-07-28. Choose one revision per server instance.

## Private stdio child

Use an absolute path to a trusted executable. The host starts a private
child with inherited pipes and no listening port or bearer. The harness
selects stdio by default only when spawning a child. It fails if the
build lacks stdio. Use this entry for Codex CLI 0.180.0.

```toml
[mcp_servers.omarpn]
command = "/absolute/path/to/omarpn-mcp"
args = ["--stdio", "--protocol", "2025-06-18"]
```

For current clients omit the revision override. Send one UTF-8 JSON-RPC
object per line (at most 16 KiB before the newline). Only replies go to
stdout. Use `notifications/cancelled` with the pending request ID to cancel
work. Closing stdin drains complete requests and exits.

## Private Unix socket

Choose this transport to share a foreground calculator between clients
running under the same Linux account. In one terminal start the listener.
In another run the harness from the source tree.

```sh
omarpn-mcp --unix demo
# In the second terminal
bin/mcp-test --unix demo
```

For a disposable instance use `bin/mcp-test --spawn "$HOME/.local/bin/omarpn-mcp" --transport unix`.
Names are 1–32 ASCII letters or digits with hyphens and underscores allowed
after the first character. Both processes must use the same private
`XDG_RUNTIME_DIR`. The listener creates `omarpn-mcp/NAME.sock` (0600)
under that directory. Both directories must have mode 0700. Both endpoints
check the peer UID. Every process running as that user is trusted.
A name collision stops startup. After a crash check for a running listener
before removing a stale socket you own.

For Codex CLI 0.180.0 start `omarpn-mcp --unix demo --protocol 2025-06-18`
and choose this entry in place of the other configurations.

```toml
[mcp_servers.omarpn]
command = "/absolute/path/to/omarpn-mcp"
args = ["connect", "--unix", "demo"]
env_vars = ["XDG_RUNTIME_DIR"]
```

Each adapter opens one connection to the existing listener. It forwards
newline-delimited frames, requires no bearer and opens no TCP port.
Stopping the listener disconnects adapters. Restart the listener and
reconnect the host to resume.

## Attach over HTTP

HTTP binds only to `127.0.0.1`. A bearer authenticates the client. Another process
can claim a stopped server's port and receive the bearer or return false
results. Use HTTP only on a trusted machine. Do not expose the listener to
a network or share a token between trust domains.

For a disposable check, run
`bin/mcp-test --spawn "$HOME/.local/bin/omarpn-mcp" --transport http --group all`.

To attach, start `omarpn-mcp --http` in a terminal. In a second terminal run
`bin/mcp-test --url http://127.0.0.1:4848/mcp --case triangle`.
The harness reads the private ephemeral token from the login runtime
directory. It leaves the server running. Ctrl+C stops the server and removes
its token. Use `--port 0` to select a free port and copy the exact ready URL.

## Codex over HTTP

> **Persistent token warning**
>
> Codex can send the saved bearer to a different process if it reconnects
> while OmaRPN is stopped. That process could read requests, return false
> results and reuse the token after restart. If you suspect exposure,
> disconnect the client, verify the listener and rotate the token before
> reconnecting. Prefer stdio or Unix sockets on shared machines.

Codex CLI 0.180.0 uses revision 2025-06-18. Provision a private directory
(mode 0700) outside the repository. Use a secret manager to create a random
32-byte token encoded as 64 lowercase hex characters, store it in a regular
0600 file and inject the same value into the Codex process as
`OMARPN_MCP_TOKEN`. Keep the value out of configuration and command lines.

```sh
omarpn-mcp --http --protocol 2025-06-18 --token-file "$HOME/.config/omarpn-mcp/local.token"
```

Add this entry to `~/.codex/config.toml` and reconnect Codex.

```toml
[mcp_servers.omarpn]
url = "http://127.0.0.1:4848/mcp"
bearer_token_env_var = "OMARPN_MCP_TOKEN"
```

Ask Codex to use OmaRPN to find the hypotenuse for legs 3 and 4. Check for
a successful `tools/call` in the console and an answer of 5. Restarting with
the same file preserves access. To rotate, stop the server, atomically replace
the file, restart and refresh the client environment. Use `--token-file` on
the harness for an operator-provisioned token on a 2026-07-28 instance.

## Quantities

`calculate_quantity` accepts up to 32 RPN tokens. Push the source and a
target of value 1 before `convert`. Use `*` for speed in m/s times duration
in seconds. This request returns 348.6912 m without display rounding.

```json
{"tokens":[{"value":"65","unit":"mph"},{"value":"1","unit":"m/s"},"convert",{"value":"12","unit":"s"},"*"]}
```

Use `degC`, `degF` and `K` for absolute temperatures at or above absolute
zero and `deltaC`, `deltaF`, `deltaK` for differences. Converting between
these two groups is invalid. The tool schema lists all permitted units.

## Exact fractions

`calculate_exact` accepts integer and fraction strings with `+`, `-`, `*`
and `/`. Write denominators as positive integers without leading zeros.
For example, `{"tokens":["1/7","2/13","+","5/17","+"]}` returns numerator
`"914"` and denominator `"1547"`. Integers return denominator `"1"`.
Use up to 32 tokens, 64 digits per input component and 256 digits per
reduced component, including intermediate results.

## Vectors

`calculate_vector` accepts one postfix operation on decimal string arrays.
Use `{"tokens":[["3","4"],"abs"]}` for length 5 or
`{"tokens":[["3","4"],["1","2"],"dot"]}` for dot product 11. Vectors
contain 1–32 cells of up to 64 digits. Dot requires equal lengths.

## Matrices

`calculate_matrix` accepts rectangular row arrays of decimal strings,
with 1–4 rows and 1–4 columns per matrix and at most 64 digits per cell.
Use `{"tokens":[[["1","2"],["3","4"]],"det"]}` for determinant −2.
For a matrix product use `{"tokens":[[["1","2"]],[["3"],["4"]],"*"]}`
to obtain `[["11"]]`. Left columns must equal right rows.

For eigenvalues, use `{"tokens":[[["2","1"],["1","2"]],"egvl"]}`.
The result is a vector containing 1 and 3 in either order. Only real
symmetric 2×2 matrices qualify. Repeated values retain their multiplicity.
`UNRESOLVED_SPECTRUM` means the engine could not return both values
reliably, including when distinct roots round to the same stored value.
