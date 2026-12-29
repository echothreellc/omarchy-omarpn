# OmaRPN on Apple silicon

[Manual](README.md) · [Command line](cli.md) · [Full-screen calculator](tui.md)

Install both terminal clients from the [Homebrew tap](https://github.com/echothreellc/homebrew-tap)
on Apple silicon. Homebrew builds the formula from source.

```sh
brew install echothreellc/tap/omarpn
omarpn-cli --version
omarpn-tui
```

We tested v0.9.2 in Terminal.app on Apple silicon. We haven't verified
iTerm2 or Ghostty on macOS. The formula excludes the desktop app and the
MCP server. Build [native MCP](#native-mcp) from this checkout or use the [container](mcp.md#quick-start).

## Try a development build

Use an arm64 shell with Apple's Command Line Tools and Homebrew. Run these
commands in zsh from the root of a development checkout. This builds both
clients under `build/mac` and leaves any installed copy alone.

```sh
brew install cmake pkgconf qtbase gmp libmpc mpfr libedit ncurses sqlite
(
  set -e
  test "$(uname -m)" = arm64
  mkdir -p build/vec
  curl -fsSL --retry 3 -o build/vec/source.tar.gz \
    https://github.com/asg017/sqlite-vec/releases/download/v0.1.9/sqlite-vec-0.1.9-amalgamation.tar.gz
  echo "3acd67cb4aff080c7050926fd3cf8227905fe5b7ee3829d8ee5024ab1283cf61  build/vec/source.tar.gz" | shasum -a 256 -c -
  tar -xzf build/vec/source.tar.gz -C build/vec sqlite-vec.c sqlite-vec.h
  for lib in qtbase libmpc mpfr gmp libedit ncurses sqlite; do
    prefix=$(brew --prefix "$lib")
    export CMAKE_PREFIX_PATH="$prefix${CMAKE_PREFIX_PATH:+:$CMAKE_PREFIX_PATH}"
    export PKG_CONFIG_PATH="$prefix/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
  done
  sqlite=$(brew --prefix sqlite)
  cmake -S . -B build/mac -DOMARPN_BUILD_GUI=OFF -DOMARPN_BUILD_TUI=ON -DOMARPN_BUILD_MCP=OFF \
    -DSQLite3_INCLUDE_DIR="$sqlite/include" -DSQLite3_LIBRARY="$sqlite/lib/libsqlite3.dylib" \
    -DOMARPN_SQLITE_VEC_DIR="$PWD/build/vec"
  cmake --build build/mac --parallel 3 --target omarpn-cli omarpn-tui
)
```

The build includes sqlite-vec for optional [model retrieval](models.md#retrieval-diagnostics).
Both SQLite paths point to Homebrew so CMake cannot pair its library with
older headers from a framework such as Mono. Stop if the checksum fails. Ordinary calculations work offline.

## Experimental desktop app

From an Apple silicon checkout with the Command Line Tools and Homebrew,
build and install the Qt Quick desktop app.

```sh
brew install cmake pkgconf qtbase qtdeclarative qtshadertools qtsvg gmp mpfr libmpc libedit librsvg
bin/mac-desktop
open ~/Applications/OmaRPN.app
```

The script builds under `build/mac-app`, installs a locally signed
`OmaRPN.app` in your Applications folder and uses the Homebrew libraries
on this Mac. To install elsewhere, pass an absolute directory to
`bin/mac-desktop`. Quit OmaRPN before running the same command to rebuild
it after pulling changes. The desktop session uses macOS preferences
and stays separate from terminal sessions.

Open OmaRPN from Finder or Spotlight. Pin it using **Options → Keep in
Dock**. Try **3**, **Return**, **4**, **+** and expect **7**. Use
**Command+C** and **Command+V** to copy and paste a value. Press **Command+F** to search
[calculation history](desktop.md#calculation-history) or **Option+M** to open
[Variables](desktop.md#variables). See the
[desktop manual](desktop.md) for the keypad and stack controls.

### Build a self-contained app

With the same build dependencies, run `bin/mac-package` from the checkout.
It builds `build/mac-package/OmaRPN.app` with Qt Quick, its plugins and
QML modules, and the numerical libraries inside the bundle. The target
Apple silicon Mac can run the app without Homebrew. The build checks the
bundled library paths, verifies the local ad hoc signature, and renders
the calculator in an isolated preview before replacing the previous bundle.

Open the packaged app from Finder or run
`open build/mac-package/OmaRPN.app`. This developer package uses an ad hoc
signature. Public distribution has separate signing and notarization steps.

### Build and notarize a disk image

On the build Mac, select Xcode and make a **Developer ID Application**
certificate and its private key available in Keychain. With more than one
Developer ID Application identity, set `OMARPN_MAC_SIGN_IDENTITY` to the
certificate fingerprint shown by `security find-identity -v -p codesigning`.

```sh
bin/mac-package
bin/mac-dmg
```

The image appears at `build/mac-dmg/OmaRPN-<version>-macos-arm64.dmg`, using
the version from the app bundle. The script signs the bundled libraries,
frameworks and app with Developer ID and Hardened Runtime, and signs the
finished image. The mounted volume uses the OmaRPN drive icon. Move a
previous image and its notarization files together before rebuilding the
same version.

Create a Keychain profile once for Apple's notary service. Replace the
example account and team with your own. Enter an [app-specific
password](https://support.apple.com/en-us/102654) at the Terminal prompt.

```sh
xcrun notarytool store-credentials OmaRPN \
  --apple-id 'developer@example.com' --team-id 'YOURTEAMID'
```

Then run `bin/mac-notarize <path-to-dmg> OmaRPN`. The command uploads the
signed image, waits for Apple, staples and validates the ticket, checks
Gatekeeper, and writes the SHA-256 checksum. If Apple is still processing
after ten minutes, rerun the command with the same unmodified image to
check the existing submission. The submission ID and Apple’s status and
log are stored next to the DMG. Credentials stay in Keychain.

## Native MCP

The development build supports the same eight tools over stdio, private Unix
sockets and authenticated loopback HTTP. Run from the repository root.

```sh
brew install cmake pkgconf qtbase gmp libmpc mpfr libedit simdjson llhttp libsodium python
export PATH="$(brew --prefix)/bin:$PATH"
PKG_CONFIG_PATH="$(brew --prefix libedit)/lib/pkgconfig" cmake -S . -B build/mcp \
  -DCMAKE_PREFIX_PATH="$(brew --prefix qtbase)" -DOMARPN_BUILD_GUI=OFF \
  -DOMARPN_BUILD_TUI=OFF -DOMARPN_BUILD_MCP=ON
cmake --build build/mcp --parallel 3 --target omarpn-mcp omarpn-mcp-probe \
  omarpn-mcp-peer-test omarpn-mcp-spectrum-test
TMPDIR=/private/tmp ctest --test-dir build/mcp -R mcp --output-on-failure
cmake --install build/mcp --component mcp --prefix "$HOME/.local"
```

Use Homebrew Python for the tests. The server rejects symlinks in the
runtime path, including macOS aliases such as `/tmp` and `/var`.
For a listener, create a private directory and use the same absolute
path in each client shell. Choose one launch command per terminal.

```sh
export XDG_RUNTIME_DIR="$HOME/.omarpn-runtime"
mkdir -p -m 700 "$XDG_RUNTIME_DIR"
"$HOME/.local/bin/omarpn-mcp" --unix demo
# Or start the authenticated HTTP listener
"$HOME/.local/bin/omarpn-mcp" --http --port 4848
```

Stop a listener with Ctrl+C. See the [MCP manual](mcp.md) for client
settings, credential handling and the stdio transport.

## Try both clients

With Homebrew, run these commands directly. For a development build,
prefix each executable with `build/mac/`.

```sh
omarpn-cli '1/3_hr 1_min convert'
omarpn-cli --fresh --no-config
omarpn-tui --fresh --no-config
```

The first command prints `20_min`. At the interactive prompt, try
`.3_hr 1_min convert` for `18_min`. Enter `/quit` before starting the
other client. These examples leave your saved stack untouched.

For a persistent session, omit `--fresh`. Enter `1/3` in the CLI, quit,
then start the TUI to see the same fraction. Both clients use
[the same settings and sessions](sessions.md). The default locations are
`~/.config/omarpn-cli/` and `~/.local/state/omarpn-cli/`. Keep those
directories when replacing a build.

## Inspect and copy a value

Use a terminal at least 40 columns wide and 10 rows high. If **F11** moves
your windows aside to show the desktop, press **F11** again to bring them
back. You can leave your Mac keyboard settings unchanged.

1. At the TUI prompt, press **Ctrl+O**, type `inspector` and press **Return**.
2. In the [Stack Inspector](tui.md#stack-inspector), use the arrow keys to select a value.
3. Press **Y** to copy the stored value to the Mac clipboard with `pbcopy`.
   Switch to another app and press **Command+V** to paste.

Over SSH, **Y** displays the value for selection in your terminal instead.
