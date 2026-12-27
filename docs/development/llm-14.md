# Story problem assistant qualification for v0.9.0

The [LLM-14 release checks](../proposals/LLM.md#llm-14--release-qualification)
cover the experimental CLI and TUI assistant at `a2206cb` on x86_64 Linux.
The qualification commits change documentation only.

## LLM-14A integration and security

| Check | Result |
| --- | --- |
| `bin/test` | 46/46 passed |
| `bin/coverage` | 24/24 passed with MCP disabled in the coverage build |
| `bin/sanitize` | 46/46 passed with address, leak and undefined behavior checks |

The six required engine files each reached 100% line coverage, including
`restricted.cpp`. The solver reached 96.65%, transport 98.83%, provider
settings 96.57%, unit decisions 87.42%, retrieval 93.26% and vector cache
93.37%. These are line counts. The live suite below measures answer quality.

Both terminal clients used isolated settings and loopback providers.
Tests covered disabled mode, denied consent, redirects, credential redaction,
malformed and oversized replies, cancellation, timeouts, late responses
and recovery. CLI batch, pipe, JSON and keypad inputs made no requests.
The [shared tests](../../tests/llm_tests.cpp) also exercised stale proposals
and repeated acceptance.

## LLM-14B manual walkthrough

Using separate temporary config, state and cache directories, drive
`omarpn-cli --fresh` and `omarpn-tui --fresh` through the
[shared setup](../manual/models.md#configure-ask). On `a2206cb` both
pseudo-terminals passed the following walkthrough with a loopback Ollama
fixture, a System One speed classification and scripted solver replies.

1. Start with no settings. Enter the five setup commands using the fixture
   URL and models. Check that setup sends nothing. Put 87 on the stack.
2. Ask the [CLI speed question](../manual/cli.md#review-and-edit), approve
   the loopback destination and supply the missing 2.5 hours. Verify
   `72_mph` after the second solver reply.
3. Press E, replace the expression with `180_mi 2.5_hr / 1_mph convert`,
   review and accept. Check that one undo restores the prior stack depth.
4. Run `/config unset llm_url`. Verify that a new question returns to
   setup. No request should follow the second solver reply.

The [terminal fixtures](../../tests/llm.py) also exercised preview, discard,
history privacy, independent country and currency preferences, capabilities,
retrieval verification and repair, credential clearing, cancellation and
recovery after a failed diagnostic. This tests the controls and messages
independently of live model quality.
