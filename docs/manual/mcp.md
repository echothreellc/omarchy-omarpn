# Local MCP calculator

[Manual](README.md) · [Build instructions](../development/DEVELOPMENT.md#local-mcp-server)

`omarpn-mcp` ships in the default Linux build and can be [built on Apple silicon](macos.md#native-mcp). It runs independently of the
desktop and terminal sessions. All tools are stateless. Use
`list_operations` with `{}` or a search such as `{"query":"compound interest"}`.
The `operations` array matches your query. The separate `notations` array
always includes the three scalar tools, when to use each and ready-to-run
`arguments` for the same calculation. Try `{"query":"notation"}` to compare them.
Search terms are for discovery. The two expression tools compile to the
same restricted scalar operations. Use explicit multiplication and at most
4096 UTF-8 bytes. Calls cannot read variables, run programs or change a
terminal session. Supply `angleUnit` for trigonometry. Functional expressions
use radians only. Write `Log[2,8]` in FUN or `logx(8,2)` in ALG to get 3.

**Breaking change.** The scalar tool moved from `calculate` to
`calculate_rpn`. Refresh `tools/list` or update hardcoded calls. The token
arguments and result format are unchanged. The old name is unavailable.

`calculate_rpn` accepts decimal strings and `+`, `-`, `*`, `/`, `sqrt`, `^`,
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

The scalar stack allows 100 levels and 1024 tokens. Each literal or basic
arithmetic operation costs 1, sqrt costs 2 and other operations cost 8,
up to 4096 per plan. The two-second response budget includes queue wait.
All transports allow 64 KiB requests and 160 KiB replies. Use smaller
arrays on `OUTPUT_LIMIT`. Results are returned in both text and structured form.

Additional scalar operations include `square`, `abs`, `neg`, `inv` (nonzero),
`81 4 root` (degree magnitude 0.0001–4096, real roots only), `8 2 logx`
(positive argument and positive base other than one), `exp` and `ten`.
Use `asin` and `acos` on [−1,1] or `atan` with the same angle setting as
forward trig. Hyperbolic functions `sinh cosh tanh asinh acosh atanh` need
no angle setting. Use x ≥ 1 for acosh and |x| < 1 for atanh. For exp,
ten, sinh and cosh, |x| ≤ 4096. Stored exponent magnitude cannot exceed 256.

Use `5 fact`, `5 2 comb` and `5 2 perm` for 120, 10 and 20. Integers
must satisfy 0 ≤ k ≤ n ≤ 150. These MCP results are rounded reals and
the exponent limit still applies.

`calculate_complex` takes two objects then `+`, `-`, `*` or `/`.
For example `{"tokens":[{"real":"3","imaginary":"4"},{"real":"1","imaginary":"2"},"/"]}`
gives 2.2 − 0.4i. A zero divisor fails.

Use the [complex array tools](#complex-arrays) for mixed real and
complex cells. The original vector and matrix tools still accept only real
decimal strings. Use the [calculator](matrices.md) for complex spectra
and decompositions.

`calculate_statistics` accepts 1–1024 observations followed by `mean` or
`median`. Sample `var` and `sdev` require at least two. For example
`{"tokens":[["1","4","7"],"sdev"]}` gives 3. For a normal upper tail
use mean, positive variance and threshold in that order.
`{"tokens":[["1","4","3"],"utpn"]}` gives about 0.158655.

Agents may send both inputs and answers to their provider.

## Public tool contract

The first packaged MCP release supports protocol revision `2026-07-28`
by default and `2025-06-18` by explicit selection. Choose one at startup.
A protocol revision controls framing and initialization independently of
the application version. There is no automatic downgrade.

| Tool | Input | Successful structured content |
| --- | --- | --- |
| `list_operations` | Optional string `query` | `ok` and an `operations` array with canonical tokens, tools, inputs, results, limits and examples |
| `calculate_functional` | `{"expression":"Sin[Pi/2]","angleUnit":"rad"}`, optional `significantDigits` | Same as `calculate_rpn` |
| `calculate_algebraic` | `{"expression":"sqrt(3^2+4^2)"}`, optional `significantDigits` and `angleUnit` | Same as `calculate_rpn` |
| `calculate_rpn` | String tokens, optional `angleUnit` and `significantDigits` | `storageDigits` and real result with `value` and `display` |
| `calculate_quantity` | Quantities and operators | Quantity with `value` and `unit` |
| `calculate_exact` | Integer or fraction tokens and operators | Reduced fraction with `numerator` and `denominator` |
| `calculate_vector` | Vectors and an operator | Real or vector `value` |
| `calculate_matrix` | Matrices and an operator | Real, vector or row-major matrix `value` |
| `calculate_complex` | Two rectangular numbers and an operator | Complex `real` and `imaginary` components |
| `calculate_statistics` | One decimal array and an operator | Real `value` |
| `calculate_complex_vector` | Real or rectangular complex cells and an operator | Real norm, complex dot product or complex vector |
| `calculate_complex_matrix` | Rectangular arrays of real or complex cells and an operator | Complex determinant or complex matrix |

`calculate_algebraic` and `calculate_functional` take an `expression` string.
All other calculation tools take a `tokens` array in RPN order. Each call
starts fresh. Read the input and output schemas from `tools/list`. Send numbers
as decimal strings, including array cells. A calculation returns
`ok: true` and a `result` object with a lowercase `type`.
Read `structuredContent` directly. The text content encodes the same JSON.

A tool refusal sets `isError` and returns `ok: false` with `error.code`,
`error.message` and, when applicable, a zero-based `error.tokenIndex`.
Handle codes programmatically. Messages and discovery order may change.
Malformed envelopes and unknown tools can fail at the JSON-RPC layer.
A cancelled call may have no reply.

| Codes | Recovery |
| --- | --- |
| `INVALID_ARGUMENT`, `INVALID_TOKEN`, `STACK_UNDERFLOW`, `RESULT_COUNT` | Check schema, spelling, operand order and count |
| `DIVISION_BY_ZERO`, `DOMAIN_ERROR`, `INCOMPATIBLE_UNITS`, `SHAPE_MISMATCH`, `SINGULAR_MATRIX`, `UNRESOLVED_SPECTRUM` | Recheck the mathematical inputs |
| `UNSUPPORTED_PRECISION`, `MAGNITUDE_LIMIT`, `TOKEN_LIMIT`, `STACK_LIMIT`, `WORK_LIMIT`, `OUTPUT_LIMIT` | Adjust precision, scale or workload |
| `CANCELLED`, `TIMEOUT` | Check caller intent and available capacity before retrying |

After first publication, preserve tool names, operand order, existing
argument meanings, result shapes and error code meanings. Add operations
and optional arguments compatibly. Version breaking changes explicitly and
publish migration instructions. Resource limits can change with measured
costs. Consult current discovery and handle unfamiliar codes as failures.


## Install and verify

Once connected, try the [Moon flight example](#verify-the-connection-with-a-moon-flight)
to check that your agent can carry results between tool calls.

Both Arch packages include `/usr/bin/omarpn-mcp`. Installation starts no
listener and makes no changes to agent settings.

For a packaged installation check `/usr/bin/omarpn-mcp --version` and
`/usr/bin/omarpn-mcp --help`. To connect one agent, copy the
[stdio configuration](#private-stdio-child) into its settings. For a user
installation replace the command with the actual absolute path in
`~/.local/bin`. Restart the agent and check that it lists all 12 tools in the
[public tool contract](#public-tool-contract), including `calculate_rpn`,
`calculate_algebraic` and `calculate_functional`.
To disconnect, remove the entry and restart the agent.

For an offline check from a source checkout use the following commands.
Set `server` to `/usr/bin/omarpn-mcp` to test the Arch package.

```sh
server="$HOME/.local/bin/omarpn-mcp"
bin/mcp-test --list
bin/mcp-test --spawn "$server" --group all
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
command = "/usr/bin/omarpn-mcp"
args = ["--stdio", "--protocol", "2025-06-18"]
```

For clients supporting 2026-07-28 omit the revision override. Send one UTF-8 JSON-RPC
object per line (at most 64 KiB before the newline). Only replies go to
stdout. Use `notifications/cancelled` with the pending request ID to cancel
work. Closing stdin drains complete requests and exits.

## Isolated stdio with Docker or Podman

For local development, build from a
committed checkout with `bin/mcp-image-build podman` or
`bin/mcp-image-build docker` and use `localhost/omarpn-mcp:test`.

Codex starts one calculator using the local runtime. The runtime must
already work for your account. The only data channel is stdin/stdout.
There is no login, shared session, host directory, data volume or port
to configure. A Linux container runtime on Apple silicon should select
`linux/arm64` and on Intel Macs `linux/amd64`. On an Apple silicon Mac,
the maintainer launched a previous release from Codex through Docker.
The [Homebrew formula](macos.md#native-mcp) includes the native MCP server starting with v0.10.0.

### Quick start

Pull the latest stable release with the runtime you use for Codex.
The image is public and requires no registry login.

```sh
docker pull ghcr.io/echothreellc/omarpn-mcp:latest
# Or with Podman
podman pull ghcr.io/echothreellc/omarpn-mcp:latest
```

Both configurations use `--pull=never`, so Codex starts the local copy
without checking for updates. To verify the publisher and pin an exact
release, follow the [optional verification steps](#advanced-deployment-image-verification-and-pinning).

### Codex launch

Copy the entry for your runtime into your Codex configuration.
The command uses the compatibility protocol.
The default image command speaks the current protocol for other clients.

```toml
[mcp_servers.omarpn_isolated]
command = "docker"
args = [
  "run", "--rm", "-i", "--pull=never", "--network=none", "--read-only",
  "--cap-drop=ALL", "--security-opt=no-new-privileges",
  "--cpus=1", "--memory=256m", "--pids-limit=64",
  "ghcr.io/echothreellc/omarpn-mcp:latest",
  "--stdio", "--protocol", "2025-06-18"
]
```

```toml
[mcp_servers.omarpn_isolated]
command = "podman"
args = [
  "run", "--rm", "-i", "--pull=never", "--network=none", "--read-only",
  "--cap-drop=ALL", "--security-opt=no-new-privileges",
  "--cpus=1", "--memory=256m", "--pids-limit=64",
  "--read-only-tmpfs=false", "--http-proxy=false",
  "ghcr.io/echothreellc/omarpn-mcp:latest",
  "--stdio", "--protocol", "2025-06-18"
]
```

Restart Codex and check `/mcp` for the tools shipped with the selected image. Keep `-i` and omit
`-t` so a terminal cannot mix diagnostics into the JSON stream. Closing
stdin ends the process and `--rm` removes the container. After a forced
client shutdown, check `docker ps` or `podman ps` for a leftover instance.
The CPU, memory and process settings are adjustable examples. A runtime
that cannot enforce them needs cgroup support. An exhausted calculator
can be restarted with a fresh process. Podman tool discovery was verified
locally with Codex. Native CI exercises both launch commands.

### Upgrade to the latest release

Run the [quick start](#quick-start) pull command again with the same runtime,
then restart Codex and check `/mcp`. Pulling updates the local `:latest` tag.
Existing containers keep their original image. If your
configuration already uses `:latest`, no edits are needed.

## Private Unix socket

Choose this transport to share a foreground calculator between clients
running under the same user account. In one terminal start the listener.
In another run the harness from the source tree.

```sh
omarpn-mcp --unix demo
# In the second terminal
bin/mcp-test --unix demo
```

For a disposable instance use `bin/mcp-test --spawn "$server" --transport unix`.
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
command = "/usr/bin/omarpn-mcp"
args = ["connect", "--unix", "demo"]
env_vars = ["XDG_RUNTIME_DIR"]
```

Each adapter opens one connection to the existing listener. It forwards
newline-delimited frames, requires no bearer and opens no TCP port.
Press Ctrl+C in the listener terminal to stop it and disconnect its adapters. Restart the listener and
reconnect the host to resume.

## Attach over HTTP

HTTP binds only to `127.0.0.1`. A bearer authenticates the client. Another process
can claim a stopped server's port and receive the bearer or return false
results. Use HTTP only on a trusted machine. Do not expose the listener to
a network or share a token between trust domains.

For a disposable check, run
`bin/mcp-test --spawn "$server" --transport http --group all`.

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

## Verify the connection with a Moon flight

Paste this prompt into your connected agent. It works with any of the
transports above.

```text
Use the OmaRPN MCP server for all calculations. A spacecraft travels
384,400 km from Earth to the Moon. It starts from rest, accelerates at
1.5 m/s² for the first half of the journey, then decelerates at the same
rate for the second half, arriving at rest. Ignore gravity.

Calculate:
1. Total travel time in hours, minutes and seconds.
2. Maximum velocity in km/h and mph.
3. Maximum velocity as a percentage of the speed of light.
4. Kinetic energy at maximum velocity for a spacecraft of constant mass
   12,500 kg, expressed in gigajoules.
5. How travel time and kinetic energy change if acceleration doubles.

Use calculate_quantity for the speed conversions. Show the RPN expressions
you used, preserve full intermediate precision, and independently verify
the distance using the calculated velocity and travel time.
```

### Expected results

The spacecraft reaches peak speed halfway through the flight. Doubling
the acceleration saves **2 h 36 min 17.463 s** (29.2893%) and doubles
the peak kinetic energy. Only the displayed results below are rounded.

| Measurement | 1.5 m/s² | 3.0 m/s² |
| --- | ---: | ---: |
| Travel time | 8 h 53 min 36.662 s | 6 h 17 min 19.199 s |
| Peak speed in km/h | 86,444.988 | 122,251.675 |
| Peak speed in mph | 53,714.425 | 75,963.669 |
| Percentage of light speed | 0.008009707% | 0.011327436% |
| Peak kinetic energy | 3,603.75 GJ | 7,207.50 GJ |
| Recovered distance | 384,400 km | 384,400 km |

### Check the tool calls

Look for successful `calculate_rpn` and [`calculate_quantity`](#quantities)
calls in the agent's tool history or server log. Matching numbers alone
cannot confirm that the agent used OmaRPN.

For the first flight, these are example RPN inputs to `calculate_rpn`.
Use `3` in place of `1.5` for the second flight.

| Calculation | RPN |
| --- | --- |
| Distance in meters | `384400 1000 *` |
| Total time T in seconds | `384400000 1.5 / sqrt 2 *` |
| Peak speed V in m/s | `384400000 1.5 * sqrt` |
| Percentage of light speed | `V 299792458 / 100 *` |
| Peak energy in GJ, using V² = distance × acceleration | `12500 384400000 * 1.5 * 2 / 1000000000 /` |
| Distance check in km | `V T * 2 / 1000 /` |

`V` and `T` stand for the full decimal strings from `result.value` in the
earlier replies. Substitute those strings before sending the tokens.
For each speed conversion, send V with unit `m/s`, then a quantity of
`1` with unit `km/hr` or `mph`, then `convert`.

The velocity–time graph is a triangle with base T and height V. Its area
is the distance traveled. Check that both flights return `384400` km
without using the original distance as an input to the final call.
If the result is slightly off, check whether the agent reused a rounded
display value or converted the speed before multiplying.

## Check precision with a nulling interferometer

Paste this prompt into your connected agent to see how much accuracy a
calculation can lose when large terms nearly cancel.

```text
Use OmaRPN MCP for all numerical calculations. Nine equally spaced
receivers combine coherent signals with amplitude weights
[1, -8, 28, -56, 70, -56, 28, -8, 1]. Receiver k (0 through 8) has
phase kφ, where φ = 0.01 radians. The center weight is 70(1 + ε).
Normalize power by the fixed ideal peak power of 256².

1. Find leakage power P and suppression −10 log₁₀(P) in dB for
   ε = 0, +10⁻¹⁸ and −10⁻¹⁸. Explain why the sign matters.
2. Double φ and repeat. How much does ideal leakage increase?
3. At the original phase, find the largest symmetric calibration
   tolerance that guarantees P < 10⁻³⁶. Test both sides of the boundary.
4. Independently evaluate the ideal power at both phases using an
   expanded cosine sum and a stable half-angle formula. Compare the
   stored values and estimate how many digits cancellation costs.

Show the derivations, tool calls and intermediate results. Use radians
and 64 significant digits. Explain how many digits the comparison supports.
```

### Expected results

At 0.01 radians the negative error partially cancels the residual signal.
The positive error reinforces it and nearly triples the leakage power.
Doubling the phase increment increases ideal leakage by **65,522.89 times**.

| Relative error ε | Power at 0.01 rad | Suppression | Power at 0.02 rad | Suppression |
| ---: | ---: | ---: | ---: | ---: |
| 0 | 1.525777184296e-37 | 368.165089 dB | 9.997333679971e-33 | 320.001158 dB |
| +10⁻¹⁸ | 4.409617110553e-37 | 363.555991 dB | 1.005208865683e-32 | 319.977437 dB |
| −10⁻¹⁸ | 1.372985861629e-38 | 378.623339 dB | 9.942728239242e-33 | 320.024944 dB |

At 0.01 radians, **|ε| ≤ 2.228619046865 × 10⁻¹⁸** is a safe rounded
tolerance. Increasing the last digit to 6 fails for a positive error.
At 0.02 radians even the ideal array exceeds the leakage limit.

### Check the tool calls

Look for `calculate_rpn` calls with `"angleUnit":"rad"` and
`"significantDigits":64`. The weights are the coefficients of
`(1 − z)⁸`. Setting `z = exp(iφ)` gives the ideal response
`256 exp(4iφ) sin⁸(φ/2)`. The center receiver contributes an extra
`70ε exp(4iφ)`. Removing the common phase and dividing by 256 leaves
the real amplitude `sin⁸(φ/2) + 70ε/256`.

In the RPN below, substitute the **tokens** for each letter before sending
the call. Use `0.02` in place of `0.01` for the second phase. Inlining keeps
small results such as `3.906119793728278e-19` out of the input, since
`calculate_rpn` accepts decimal literals without exponents.

| Calculation | RPN |
| --- | --- |
| Ideal amplitude A | `0.01 2 / sin 8 ^` |
| Perturbation magnitude B | `70 256 / -18 ten *` |
| Ideal power P | `A square` |
| Positive and negative error powers | `A B + square` and `A B - square` |
| Suppression for any power P | `P log -10 *` |
| Ideal power ratio | `0.02 2 / sin 8 ^ 0.01 2 / sin 8 ^ / square` |
| Tolerance boundary at 0.01 rad | `-18 ten A - 256 * 70 /` |
| Positive error just below the boundary | `A 2.228619046865 -18 ten * 70 * 256 / + square` |

For either sign to pass, the worst-case amplitude `A + 70|ε|/256` must
stay strictly below 10⁻¹⁸. The exact boundary gives equality, so round
down when specifying an inclusive tolerance.

For an independent check, multiply the ideal response by its complex
conjugate and group receiver pairs by their separation. The expanded
power D uses these tokens in order in a single call.

```text
12870
22880 0.01 1 * cos * -
16016 0.01 2 * cos * +
8736  0.01 3 * cos * -
3640  0.01 4 * cos * +
1120  0.01 5 * cos * -
240   0.01 6 * cos * +
32    0.01 7 * cos * -
2     0.01 8 * cos * +
65536 /
```

Compare the two `result.value` strings at 0.01 radians.

| Method | Stored power |
| --- | --- |
| Expanded D | `1.5257771842955844627549278695831298828125e-37` |
| Stable P | `1.525777184295584462754927869724780196351667160977054961881326136e-37` |

Use `D P / 1 - abs log neg` to measure agreement in decimal digits.
Expect about **28 digits** at 0.01 radians and **32 digits** at 0.02.
At the smaller phase, terms in the tens of thousands cancel to leave
about 10⁻³² before normalization. That costs roughly 36 of the 64 stored
digits. The comparison cannot verify the remaining digits of the stable
result.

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
contain 1–1024 cells of up to 64 digits. Dot allows up to 4096. Use
`+` and `-` for elementwise operations. Binary operands need equal lengths.

## Matrices

`calculate_matrix` accepts rectangular row arrays of decimal strings,
with 1–64 rows and 1–64 columns per matrix and at most 64 digits per cell.
Use `{"tokens":[[["1","2"],["3","4"]],"det"]}` for determinant −2.
For a matrix product use `{"tokens":[[["1","2"]],[["3"],["4"]],"*"]}`
to obtain `[["11"]]`. Left columns must equal right rows. The product
of rows, inner dimension and output columns cannot exceed 32768. Use
`+` and `-` for equal shapes.

For a square matrix use `inv` for the inverse. To solve A x = b push the
right-hand column first, then A, then `/`. For example
`{"tokens":[[["5"],["11"]],[["1","2"],["3","4"]],"/"]}` gives `[["1"],["2"]]`.
Solves, inverses and determinants allow order up to 32 with order times
the largest digit count in any single cell at most 256. Count digits on
both sides of the decimal point, including leading zeros and any cells
in the right-hand column. For example, `90000000` and `0.1234567` each
use eight digits and can appear together at order 32. Singular solves
and inverses fail.
Exact elimination rounds at output. Check residuals for sensitive systems.

For eigenvalues, use `{"tokens":[[["2","1"],["1","2"]],"egvl"]}`.
The result is a vector containing 1 and 3 in either order. Supported inputs include real
symmetric 2×2 matrices and upper or lower triangular matrices up to 16×16. Repeated values retain their multiplicity.
`UNRESOLVED_SPECTRUM` means the engine could not return both values
reliably, including when distinct roots round to the same stored value.

## Complex arrays

Try the [seven complex calculation challenges](mcp-exercises.md) with a local agent.

Check `tools/list` for `calculate_complex_vector` and
`calculate_complex_matrix`. Older servers with eight tools accept complex
scalars only. Each new tool takes one operation at the end of `tokens`.
A real string such as `"3"` means 3 + 0i. For 3 + 4i use
`{"real":"3","imaginary":"4"}`. You can mix these forms, including in
the first row. Keep the same array shape throughout an operand.

| Tool | Operations | Limits |
| --- | --- | --- |
| `calculate_complex_vector` | `abs`, `conj`, `+`, `-`, `dot`, `cross` | 1–256 elements, up to 1,024 for `dot`. Equal lengths for binary operations. Exactly three elements for `cross`. |
| `calculate_complex_matrix` | `conj`, `trn`, `+`, `-`, `*` | 1–16 rows and columns. Equal shapes for addition and subtraction. Left columns must match right rows for multiplication. |
| `calculate_complex_matrix` | `det`, `inv`, `/`, `lsq` | Up to 4 × 4. Only `lsq` accepts a rectangular coefficient matrix. The exponent budget below also applies. |

For example, `{"tokens":[["3",{"real":"0","imaginary":"4"}],"abs"]}`
returns a real value of 5. DOT multiplies corresponding entries without
conjugation. To compute a Hermitian product, run `conj` on the first
vector and use its returned `value` as the first operand of `dot`.
TRN takes the conjugate transpose. Follow it with `conj` in a second
call for the ordinary transpose.

### Solve and verify

To solve A x = b, put the right-hand **column** first, then A, then
`/`. Each row of b is a one-element array. Pass this object to
`calculate_complex_matrix`.

```json
{"tokens":[
  [[{"real":"5","imaginary":"1"}],[{"real":"11","imaginary":"-2"}]],
  [[{"real":"1","imaginary":"1"},"2"],["3",{"real":"4","imaginary":"-1"}]],
  "/"
]}
```

The solution is a `complex_matrix` with one column. Pass A followed by
the solution's `result.value` and `*` to verify it.

```json
{"tokens":[
  [[{"real":"1","imaginary":"1"},"2"],["3",{"real":"4","imaginary":"-1"}]],
  [[{"real":"1","imaginary":"0"}],[{"real":"2","imaginary":"0"}]],
  "*"
]}
```

This returns the original right-hand column. For a least-squares fit
use the same order with `lsq`. It returns the minimum-norm solution even
when the system is rank deficient. A singular square solve or inverse
returns `SINGULAR_MATRIX`.

### Precision and reuse

Array results use `complex_vector` or `complex_matrix` and contain a pair
for every cell, even when the imaginary part is zero. DOT and DET return
a scalar with `type` set to `complex`. To use it as a cell, copy just
`real` and `imaginary`. Keep both as strings.

Each coordinate accepts up to 72 characters and 64 significant decimal
digits. Use an integer part, optional decimal fraction and optional
exponent such as `"1.25e-8"`. Both the supplied exponent and the one in
the stored representation must be within ±128. A complex result outside
that range returns `MAGNITUDE_LIMIT`.

For elimination, multiply the largest dimension of A by 64 plus the
largest absolute exponent in the stored coordinates of A and b. This
product must be at most 320. Fixed-point coordinates count as exponent
zero. For example a 4 × 4 system allows a stored exponent magnitude of
16. Larger work returns `WORK_LIMIT`. The request and response byte
limits apply independently, so a large array can exceed a wire limit
even when its shape is valid.

## Advanced deployment: Image verification and pinning

This optional procedure pins a release by digest. Run it in Bash with
GitHub CLI (`gh`), `crane`, Cosign 3 and `jq`.
The public image supports anonymous pulls. The example looks up the latest
GitHub release once. It checks the signature against the release workflow,
matches the provenance to the tagged commit and verifies the signed
software bill of materials for each platform. To choose a specific release, replace the `tag=...`
line with the exact Git tag, including its leading `v`.

```bash
(
  set -eo pipefail
  project=echothreellc/omarchy-omarpn
  repo=ghcr.io/echothreellc/omarpn-mcp
  tag=$(gh release view -R "$project" --json tagName --jq .tagName)
  sha=$(gh api "repos/$project/commits/$tag" --jq .sha)
  digest=$(crane digest "$repo:${tag#v}")
  image="$repo@$digest"
  identity="https://github.com/$project/.github/workflows/test.yml@refs/tags/$tag"
  verify=(--certificate-identity "$identity" --certificate-oidc-issuer https://token.actions.githubusercontent.com)
  cosign verify "${verify[@]}" "$image" >/dev/null
  cosign verify-attestation "${verify[@]}" --type slsaprovenance1 "$image" |
    jq -e --arg sha "$sha" 'if type == "array" then .[] else . end |
      .payload | @base64d | fromjson |
      any(.predicate.buildDefinition.resolvedDependencies[]; .digest.gitCommit == $sha)' >/dev/null
  platforms=$(crane manifest "$image" | jq -er '.manifests[].digest')
  for platform_digest in $platforms; do
    cosign verify-attestation "${verify[@]}" --type spdxjson "$repo@$platform_digest" >/dev/null
  done
  printf 'Verified %s (%s)\nimage="%s"\n' "$tag" "$sha" "$image"
)
```

Stop if any step fails. If the release image is still being published,
retry later. Copy and run the final `image="..."` line in your shell.
It pins the signed **index digest** for both platforms.

Pull the verified index once with `docker pull "$image"` or `podman pull "$image"`.

In the [Codex configuration](#codex-launch), replace the entire
`ghcr.io/echothreellc/omarpn-mcp:latest` reference with the output of
`echo "$image"`, keeping the TOML quotes. Restart Codex. To upgrade a
pinned installation, repeat verification and pull, update the digest
in the configuration and restart Codex.
