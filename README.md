# OmaRPN

[![Build and test](https://github.com/echothreellc/omarchy-omarpn/actions/workflows/test.yml/badge.svg?branch=main)](https://github.com/echothreellc/omarchy-omarpn/actions/workflows/test.yml)
[![Core line coverage requirement](https://img.shields.io/badge/core_line_coverage-100%25_required-2e7d32)](DEVELOPMENT.md#building-and-testing)
[![License MIT](https://img.shields.io/badge/license-MIT-blue)](LICENSE)

OmaRPN is a compact scientific calculator for [Omarchy](https://omarchy.org/) with reverse Polish notation (RPN), a dual-shift keypad, and a scrollable 100-level stack.

**[Download latest release](https://github.com/echothreellc/omarchy-omarpn/releases/latest)** · [Desktop](#desktop-calculator) · [CLI](#command-line-calculator) · [TUI](#full-screen-terminal-calculator) · [Install](#install-on-omarchy) · [First calculation](#first-calculation) · **[User manual](docs/manual/README.md)** · [Report an issue](https://github.com/echothreellc/omarchy-omarpn/issues/new/choose)

## Desktop calculator

Open **OmaRPN** from the launcher or run `omarpn`. Use the [keypad](docs/manual/desktop.md#keypad) or [keyboard shortcuts](docs/manual/desktop.md#keyboard) to work with fractions, units, complex numbers and matrices on the same stack. Press **F1** or **?** for help and **F12** for settings.

<p align="center">
  <img src="docs/screenshots/preview-dark.png" width="360" alt="Catppuccin dark theme showing ⅓, 42 km, 3 + 4i and a two-by-two matrix">
  <img src="docs/screenshots/preview-light.png" width="360" alt="Catppuccin Latte light theme showing the same fraction, distance, complex number and matrix">
</p>

- **Keyboard and touch** — use shortcuts, tap the colored shift keys, or swipe to undo a whole number.
- **Scientific functions** — work with powers, roots, logarithms, trigonometry, and six memory registers.
- **[GNU MPFR](https://www.mpfr.org/) math engine** — calculate with at least 512 bits of working precision and keep up to 64 significant decimal digits per result.
- **Desktop integration** — follow the active Omarchy theme and resume your stack after closing the app.

## Command-line calculator

Run `omarpn-cli` for an [interactive terminal session](docs/manual/cli.md).
In either terminal client, type `/help square root` and press Tab to find
commands by description. `/ask` includes the full [26-operation RPN catalog](docs/manual/models.md#rpn-function-discovery) by default. Interactive `/ask` requires [a solver, decision model and embedding model](docs/manual/models.md#configure-ask), semantic or hybrid retrieval, and the Arch `sqlite-vec` package. Enter `/ask` to open setup when settings are missing. By default, `/ask` shares the [system locale country](docs/manual/models.md#country-sharing-and-privacy) with the decision and solver models when available. For money questions, the solver also receives the [locale currency code](docs/manual/models.md#currency-sharing-and-privacy) by default. Disable these hints independently with `/config set llm_share_country off` and `/config set llm_share_currency off`. Run `/llm retrieval status` for [embedding diagnostics](docs/manual/models.md#retrieval-diagnostics). Check cached vectors with `/llm retrieval verify` and restore missing or damaged entries with `/llm retrieval repair`. Run `/llm retrieval prune` to apply cache limits locally. Use `/llm retrieval probe` to compare an unversioned model with a stored public sample. Try `/help percent.discount` for a [bundled mathematical example](docs/manual/models.md#keyword-examples) without a model. Run `/llm usage` for [session request and token totals by model](docs/manual/models.md#session-usage). Use `/llm status` to inspect [model settings](docs/manual/models.md) locally or `/llm test` for a consented provider check. Use `/llm inspect on` before the check and `/llm inspect` afterward to review the prompt, validation and usage. In the [interactive CLI](docs/manual/cli.md#ask-a-question) or [TUI](docs/manual/tui.md#ask-a-question), try `/ask What is half of 42?` after setup. Type the question on the same line and press **Enter**. Review the RPN, then press **Enter** to accept. Use **E** or **e** to edit locally or **Esc** to discard. A bare `/` followed by Enter divides Y by X.

For repeatable model comparisons, use the [manual quality suite](docs/development/llm-evaluation.md#manual-quality-suite). Run `bin/llm-test --quality --list` to browse problem groups offline. Live evaluations stay outside CI.

Bash, Zsh and Fish support [shell completion](docs/manual/cli.md#shell-completion) for both terminal clients.

Use [`/import` and `/export`](docs/manual/terminal-transfer.md) to move sessions, named objects and CSV or TSV tables between calculators.

The CLI keeps exact fractions, polar complex numbers, vectors and quantities on the same stack.

<img src="docs/screenshots/cli-dark.png" width="670" alt="CLI in a dark theme showing an exact half, a complex number in polar form, eigenvalues [3 1] and 100 km converted to miles">

For a single calculation, run `omarpn-cli '3 4 + 5 *'`. Try a [script with arguments](docs/manual/scripts.md#pass-arguments-from-the-shell) from the repository root with `omarpn-cli -f docs/examples/hypot.rpn 3 4` to get 5.

## Full-screen terminal calculator

Try `omarpn-tui` in a terminal at least
40 columns wide and 10 rows high.

```sh
omarpn-tui --fresh --no-config
```

Keep the stack, memory and recent results in view as you type. Press F1 for shortcuts or F11 to inspect a value. See the [TUI manual](docs/manual/tui.md) for the command palette, editors and debugger.

<img src="docs/screenshots/tui-dark.png" width="850" alt="Dark TUI theme showing the stack and registers with a fraction, polar complex number, speeds, matrix, scientific notation and hexadecimal words above recent results and the editor">

## Install on Omarchy

Both **v0.8.0** Arch packages include the desktop app (`omarpn`), CLI (`omarpn-cli`)
and TUI (`omarpn-tui`), shell completions and the manual under
`/usr/share/doc/omarpn/docs/manual/`. Choose the package matching `uname -m`.

| Architecture | Download |
| --- | --- |
| `x86_64` (Intel or AMD) | [Arch Linux package](https://github.com/echothreellc/omarchy-omarpn/releases/download/v0.8.0/omarpn-0.8.0-1-x86_64.pkg.tar.zst) |
| `aarch64` (ARM64) | [Arch Linux ARM package](https://github.com/echothreellc/omarchy-omarpn/releases/download/v0.8.0/omarpn-0.8.0-1-aarch64.pkg.tar.zst) |

Save the matching package and [SHA256SUMS](https://github.com/echothreellc/omarchy-omarpn/releases/download/v0.8.0/SHA256SUMS)
in `~/Downloads`. Keep the original filenames and leave the package compressed.

For additional verification before installing, use the
[GitHub CLI](https://cli.github.com/manual/gh_release_verify-asset) from
`~/Downloads` to confirm the package belongs to the release. If this
optional check fails, stop.

```sh
gh release verify-asset v0.8.0 "omarpn-0.8.0-1-$(uname -m).pkg.tar.zst" --repo echothreellc/omarchy-omarpn
```

Run the entire block. It checks only the package for your architecture and
requests administrator privileges only if verification succeeds.

```sh
(
  cd "$HOME/Downloads" || exit 1
  arch=$(uname -m)
  case "$arch" in
    x86_64|aarch64) ;;
    *) echo "Unsupported architecture" >&2; exit 1 ;;
  esac
  package="omarpn-0.8.0-1-$arch.pkg.tar.zst"
  digest=$(awk -v file="$package" '$2 == file { print $1 }' SHA256SUMS) || exit 1
  printf '%s  %s\n' "$digest" "$package" | sha256sum --check --strict - &&
    sudo pacman -U "./$package"
)
```

If checksum verification fails, stop and download both files again from the same release.

Press **Super+Space** and search for **OmaRPN**. Installation leaves Omacalc and your key bindings unchanged.

On Hyprland, the calculator requests a centered 416 × 620 floating window with seven visible stack levels at startup. **Super+T** toggles tiling. A taller window reveals more stack levels. Enlarging both dimensions scales the keypad and display together.

To uninstall the Arch package, run `sudo pacman -R omarpn`.

<details>
<summary>Build from source and install for your user account</summary>

Choose one installation method. A copy in `~/.local/bin` can take precedence over the Arch package.

```sh
sudo pacman -S --needed git base-devel cmake libedit ncurses gmp mpfr libmpc qt6-base qt6-declarative qt6-svg
git clone https://github.com/echothreellc/omarchy-omarpn.git
cd omarchy-omarpn
bin/build
```

Try `./build/omarpn` for the desktop or `./build/omarpn-cli '3 4 +'` for
the terminal. Install all three executables for your account from the project directory.

```sh
cmake --install build --prefix "$HOME/.local"
```

</details>

<details>
<summary>Match the launcher icon to your Omarchy theme</summary>

After installation, run `omarpn-theme-icon` once as your regular user. It adds OmaRPN to your Papercraft and Arcade icon overlays. Omarchy redraws the tile, stack and return arrow from the theme background, foreground and accent even when the calculator is closed. The OmaRPN helper leaves custom icons and the previous RPN Calc icon in place.

The running calculator follows the palette automatically. The standalone launcher icon uses a slate background and cyan arrow.

</details>

## Omarchy bar widget

The optional [OmaRPN launcher](https://github.com/echothreellc/omarchy-omarpn-plugin#installation) adds a button to the Omarchy bar. Install the desktop calculator first. The launcher has its own repository and updates independently of the calculator.

## First calculation

In RPN, enter the numbers first, then press the operator. To calculate **(3 + 4) × 5**, type `3 Enter 4 + 5 *`.

| Keys | What happens |
| --- | --- |
| `3 Enter` | Push 3 onto the stack. |
| `4 +` | Add 4 to 3. The result is 7. |
| `5 *` | Multiply 7 by 5. The result is **35**. |

Operators finish the current entry automatically. An empty stack shows blank values at depth 0. **Enter** finishes an entry or duplicates the top value, including zero. With no entry or value, **Enter** does nothing. The bottom row is level 1 (**x**), and the row above it is level 2 (**y**). For subtraction and division, order matters. `12 Enter 4 /` computes **y ÷ x**, giving **3**.

In a terminal, run `omarpn-cli '3 4 + 5 *'` to get the same **35**. Run
`omarpn-cli` without arguments for an interactive session. Type `/help` to
list commands or `/help root` for a worked example.

## [User manual](docs/manual/README.md)

- **Desktop** — [Keypad](docs/manual/desktop.md#keypad), [keyboard shortcuts](docs/manual/desktop.md#keyboard) and [Stack Inspector](docs/manual/desktop.md#stack-inspector)
- **Terminal** — [CLI usage](docs/manual/cli.md), [TUI guide](docs/manual/tui.md), [configuration and sessions](docs/manual/sessions.md) and [scripts](docs/manual/scripts.md)
- **Calculations** — [Fractions, units and precision](docs/manual/numbers.md), [number bases](docs/manual/bases.md), [complex numbers](docs/manual/complex.md), [matrices](docs/manual/matrices.md) and [statistics](docs/manual/statistics.md)
- **Programming** — [Variables, lists and strings](docs/manual/objects.md), [RPN and algebraic functions](docs/manual/programs.md), [interactive programs](docs/manual/interactive.md), [HP 48 transfer](docs/manual/transfer.md) and [examples](docs/examples/README.md)

See the [development guide](DEVELOPMENT.md) for building and testing, and the [roadmap](ROADMAP.md) for planned features.

## Credits

HP’s RPN calculators inspired the stack display and paired shift keys.
Tom Kerrigan’s iOS calculator inspired the compact touchscreen keypad.
Omacalc inspired the Omarchy theme integration
and the way the interface scales with the window.

OmaRPN is an independent project by Echo Three, LLC. No affiliation with or endorsement by the creators of these products is implied.
