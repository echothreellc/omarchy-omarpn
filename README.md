# OmaRPN

OmaRPN is a scientific calculator for [Omarchy](https://omarchy.org/) that uses reverse Polish notation (RPN). Its desktop app and two terminal clients share a 100-level stack design and a [GNU MPFR](https://www.mpfr.org/) math engine with at least 512 bits of working precision.

- Work with exact fractions, convert units, and calculate with complex numbers, vectors and matrices.
- Solve linear systems, fit curves to data, and perform bit operations in different number bases.
- Automate calculations with RPN programs, algebraic functions and scripts. Both terminal clients also offer an optional [story problem solver](#story-problem-solver) that turns questions into RPN you can review.
- Give an AI agent access to [stateless local calculations](docs/manual/mcp.md) with `omarpn-mcp`. Agents connect only when configured.

## Desktop calculator

Run `omarpn`. Use the keyboard or tap the two colored shift keys to reach scientific functions. The calculator follows your Omarchy theme and restores your stack when you reopen it.

<p align="center">
  <img src="docs/screenshots/preview-dark.png" width="360" alt="Catppuccin dark theme showing ⅓, 42 km, 3 + 4i and a two-by-two matrix">
  <img src="docs/screenshots/preview-light.png" width="360" alt="Catppuccin Latte light theme showing the same fraction, distance, complex number and matrix">
</p>

## Full-screen terminal calculator

Run `omarpn-tui` to keep the stack, registers and recent results in view while you type. Press **F11** to inspect a value or **F1** for shortcuts.

<img src="docs/screenshots/tui-dark.png" width="850" alt="Dark TUI theme showing the stack and registers with a fraction, polar complex number, speeds, matrix, scientific notation and hexadecimal words above recent results and the editor">

## Command-line calculator

Run `omarpn-cli` for an interactive prompt with Tab completion and built-in help. You can also pass a calculation directly from the shell, pipe in data or use `--json` in scripts.

<img src="docs/screenshots/cli-dark.png" width="670" alt="CLI in a dark theme showing an exact half, a complex number in polar form, eigenvalues [3 1] and 100 km converted to miles">

## Story problem solver

In the interactive CLI or TUI, use `/ask` to describe a problem in plain language. The solver can run with [local models served by Ollama](docs/manual/models.md). It’s off by default.

Follow the [solver prerequisites and installation guide](docs/manual/models.md#solver-prerequisites-and-installation), then try this at the prompt:

```text
/ask I drove 180 miles in 2 hours and 30 minutes. What was my average speed in mph?
```

The model proposes an RPN calculation. OmaRPN runs it in isolation and previews the result. Here, `180 2.5 /` gives **72 mph**. You can edit the calculation, discard it or accept the result onto your stack.

**What to expect from local models.** Start with short questions that state the quantities, units and desired result. In our [v0.9.0 tests](docs/development/llm-14.md#llm-14c-live-evaluation) with a locally hosted Gemma 4 model, the solver got the right numerical answer for 80–90% of basic problems and about 70–84% of supported problems overall. These scores exclude units. Accuracy varies with the model, settings and complexity of the question.

The model can misread a ratio, skip a step or make an assumption when information is missing. **Check the proposed calculation and units before accepting.** For the example above, make sure the model used 2.5 hours for 2 hours and 30 minutes.

## Local MCP server

OmaRPN includes `omarpn-mcp`, a Model Context Protocol (MCP) server. [Connect an AI agent](docs/manual/mcp.md) to let it find supported operations and run high-precision calculations locally. Each calculation starts with an empty stack and leaves your desktop and terminal sessions untouched.

Try asking your connected agent to “Use OmaRPN to calculate the square root of 2 to 30 significant digits.” The agent can call `calculate` with these arguments.

```json
{"tokens":["2","sqrt"],"significantDigits":30}
```

The result rounded to 30 significant digits is `1.41421356237309504880168872421`.

## Install on Omarchy

Both **v0.9.1** packages include `omarpn`, `omarpn-tui`, `omarpn-cli` and `omarpn-mcp`. Run `uname -m` to choose your download.

| Architecture | Download |
| --- | --- |
| `x86_64` (Intel or AMD) | [Arch Linux package](https://github.com/echothreellc/omarchy-omarpn/releases/download/v0.9.1/omarpn-0.9.1-1-x86_64.pkg.tar.zst) |
| `aarch64` (ARM64) | [Arch Linux ARM package](https://github.com/echothreellc/omarchy-omarpn/releases/download/v0.9.1/omarpn-0.9.1-1-aarch64.pkg.tar.zst) |

Save the matching package and [SHA256SUMS](https://github.com/echothreellc/omarchy-omarpn/releases/download/v0.9.1/SHA256SUMS)
in `~/Downloads`. Keep the original filenames and leave the package compressed.

For an extra check, [verify the release asset](docs/manual/install.md#verify-a-release-asset) before continuing. Run this block to check the checksum and install the package only if it matches.

```sh
(
  cd "$HOME/Downloads" || exit 1
  arch=$(uname -m)
  case "$arch" in
    x86_64|aarch64) ;;
    *) echo "Unsupported architecture" >&2; exit 1 ;;
  esac
  package="omarpn-0.9.1-1-$arch.pkg.tar.zst"
  digest=$(awk -v file="$package" '$2 == file { print $1 }' SHA256SUMS) || exit 1
  printf '%s  %s\n' "$digest" "$package" | sha256sum --check --strict - &&
    sudo pacman -U "./$package"
)
```

If checksum verification fails, stop and download both files again from the same release.

[Build from source](docs/manual/install.md#build-from-source) · [Uninstall](docs/manual/install.md)

## Omarchy launcher

Press **Super+Space**, search for **OmaRPN** and press **Enter**. Installation leaves Omacalc and your key bindings unchanged.

The default launcher icon installs automatically. To [match it to your Papercraft or Arcade theme](docs/manual/install.md#match-the-launcher-icon-to-your-theme), run `omarpn-theme-icon` once without `sudo`.

For a button on the Omarchy bar, install the optional [OmaRPN launcher plugin](https://github.com/echothreellc/omarchy-omarpn-plugin#installation) after installing the calculator.

## First calculation

In RPN, enter the numbers before the operator. Try **(3 + 4) × 5** on the desktop.

| Keys | What happens |
| --- | --- |
| `3 Enter` | Push 3 onto the stack. |
| `4 +` | Add 4 to 3. The result is 7. |
| `5 *` | Multiply 7 by 5. The result is **35**. |

In the TUI or interactive CLI, type `3 4 + 5 *` and press **Enter**. From a shell, run `omarpn-cli '3 4 + 5 *'`. All three give **35**.

## User manual

[Full manual](docs/manual/README.md) · [Desktop](docs/manual/desktop.md) · [TUI](docs/manual/tui.md) · [CLI](docs/manual/cli.md) · [MCP for agents](docs/manual/mcp.md)

[Calculations](docs/manual/README.md#calculations) · [Programming](docs/manual/README.md#programming) · [Examples](docs/examples/README.md) · [Sessions](docs/manual/sessions.md) · [Assistant setup and privacy](docs/manual/models.md)

## AI-assisted development

OmaRPN is developed with the assistance of OpenAI Codex for implementation, testing, documentation, and code review.

The project includes automated regression tests and [comparisons with independent mathematical reference calculations](docs/development/DEVELOPMENT.md#numerical-differential-testing).

## Credits

HP’s RPN calculators inspired the stack display and paired shift keys.
Tom Kerrigan’s iOS calculator inspired the compact touchscreen keypad.
Omacalc inspired the Omarchy theme integration
and the way the interface scales with the window.

OmaRPN is an independent project by Echo Three, LLC. No affiliation with or endorsement by the creators of these products is implied.

[MIT license](LICENSE) · [Development guide](docs/development/DEVELOPMENT.md) · [Roadmap](ROADMAP.md) · [Report an issue](https://github.com/echothreellc/omarchy-omarpn/issues/new/choose)
