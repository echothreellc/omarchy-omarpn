# Model settings in the CLI and TUI

The assistant is optional and disabled by default. Both terminal clients
share the same settings. Use `/llm status` to inspect them locally. Startup,
Tab completion, help and settings changes never contact a provider.
Story problem entry with `/ask` is still planned.

For a local Ollama server using its OpenAI-compatible interface, enter

```text
/config set llm-url http://localhost:11434/v1
/config set llm-model granite4.2:3b
/llm status
```

For native Ollama, set `llm-provider` to `ollama` and use
`http://localhost:11434` without `/v1`. For hosted services use HTTPS.
Plain HTTP requires a literal loopback address or `localhost`, pinned to
`127.0.0.1`. Never include a key, query or fragment in the URL.

Set `llm-api-key-env` to the **name** of a dedicated environment variable,
such as `OPENAI_API_KEY`. Never paste a secret into the calculator. Check
the destination, model names and variable name before granting access.
The server can log or forward requests. Consent lasts only in memory and
is cleared by configuration changes or reload. Changing provider or URL
through `/config` clears credential and auxiliary model bindings.

Use `/config help` for supported values. Unset `llm-url` or `llm-model` to
disable requests. `--fresh` still loads settings. Use `--no-config` to skip
settings and startup scripts. Retrieval and classifier preferences are
reserved for later phases.
