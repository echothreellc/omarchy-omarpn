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
