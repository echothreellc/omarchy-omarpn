# Installation options

[Manual](README.md) · [Install the Arch package](../../README.md#install-on-omarchy)

The Arch package includes shell completions and the manual in
`/usr/share/doc/omarpn/docs/manual/`. To uninstall it, run `sudo pacman -R omarpn`.

For the Apple silicon CLI and TUI preview, see [OmaRPN on macOS](macos.md).

## Verify a release asset

For additional verification before installing, use the
[GitHub CLI](https://cli.github.com/manual/gh_release_verify-asset) from
`~/Downloads` to confirm the package belongs to the release. If this
optional check fails, stop.

```sh
gh release verify-asset v0.10.0 "omarpn-0.10.0-1-$(uname -m).pkg.tar.zst" --repo echothreellc/omarchy-omarpn
```

After this check, return to the [checksum and installation instructions](../../README.md#install-on-omarchy).

## Build from source

Choose one installation method. A copy in `~/.local/bin` can take precedence over the Arch package.

```sh
sudo pacman -S --needed git base-devel cmake libedit ncurses gmp mpfr libmpc llhttp libsodium simdjson qt6-base qt6-declarative qt6-svg
git clone https://github.com/echothreellc/omarchy-omarpn.git
cd omarchy-omarpn
bin/build
```

Try `./build/omarpn` for the desktop or `./build/omarpn-cli '3 4 +'` for
the terminal. Linux builds also include the [local MCP calculator](mcp.md).
To omit it, configure with `cmake -S . -B build -DOMARPN_BUILD_MCP=OFF`
before running `bin/build`. Set the same option to `ON` if upgrading a
build directory that cached the old default. Install for your account
from the project directory.

```sh
cmake --install build --prefix "$HOME/.local"
```

## Match the launcher icon to your theme

After installation, run `omarpn-theme-icon` once as your regular user. It adds OmaRPN to your Papercraft and Arcade icon overlays. Omarchy redraws the tile, stack and return arrow from the theme background, foreground and accent even when the calculator is closed. The OmaRPN helper leaves custom icons and the previous RPN Calc icon in place.

The running calculator follows the palette automatically. The standalone launcher icon uses a slate background and cyan arrow.
