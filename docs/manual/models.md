# Model settings in the CLI and TUI

The assistant is optional and disabled by default. Both terminal clients
share the same settings. Use `/llm status` to inspect them locally. Startup,
Tab completion, help and settings changes never contact a provider.
Story problem entry with `/ask` is still planned.

For a local Ollama server using its OpenAI-compatible interface, enter

```text
/config set llm_url http://localhost:11434/v1
/config set llm_model granite4.2:3b
/llm status
```

For native Ollama, set `llm_provider` to `ollama` and use
`http://localhost:11434` without `/v1`. For hosted services use HTTPS.
Plain HTTP requires a literal loopback address or `localhost`, pinned to
`127.0.0.1`. Never include a key, query or fragment in the URL.

Set `llm_api_key_env` to the **name** of a dedicated environment variable,
such as `OPENAI_API_KEY`. Never paste a secret into the calculator. Check
the destination, model names and variable name before granting access.
The server can log or forward requests. Consent lasts only in memory and
is cleared by configuration changes or reload. Changing provider or URL
through `/config` clears credential and auxiliary model bindings.

Use `/config help` for supported values. Unset `llm_url` or `llm_model` to
disable requests. `--fresh` still loads settings. Use `--no-config` to skip
settings and startup scripts. Retrieval and classifier preferences are
reserved for later phases.

## Provider limits

Both adapters use nonstreaming requests. The default timeout is 120 seconds.
Set `llm_timeout` in seconds and `llm_max_tokens` for the output reserve
(default 4096). With `llm_context_size = auto` the server sets the context.
An explicit size enables a conservative local estimate using UTF-8 bytes
plus message overhead and reserved output. Native Ollama also receives
the requested context size. If the estimate exceeds the budget, increase
the context or reduce the output reserve. No input is silently shortened.

Responses are limited to 128 KiB. The client requests uncompressed replies
and rejects other encodings. Requests never follow redirects. For a
connection error, check the provider, base path and certificate. For an
authentication error, verify the environment variable in the launching
shell. The calculator never prints the header or server error body.
