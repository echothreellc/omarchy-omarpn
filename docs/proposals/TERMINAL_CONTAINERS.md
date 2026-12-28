# OmaRPN terminal containers for macOS and Windows

**Proposal · Open · No release assigned.** [Roadmap](../../ROADMAP.md#cross-platform-support) · [All proposals](README.md) · [Native ports](CROSS_PLATFORM.md)

A user installs Docker Desktop, pulls one Linux image and runs either
`omarpn-cli` or `omarpn-tui` in their usual terminal. They can start a
calculation in the CLI, close it, resume in the TUI and upgrade without
losing configuration, programs, history or precision.

Omarchy remains the primary platform. Keep both Arch packages, the desktop
and the isolated [MCP image](../manual/mcp.md#isolated-stdio-with-docker-or-podman)
independent. The terminal image has a writable user profile and optional
provider access. It must never start a server. Native desktop ports have
their own [plan](CROSS_PLATFORM.md).

## Proposed user experience

These commands describe a future interface. The image name is provisional.
Use Docker Desktop in Linux container mode. Run the commands in zsh or
PowerShell. Use one Docker context throughout.

```sh
docker pull ghcr.io/echothreellc/omarpn:latest
docker run --rm -it --pull=never --network=none -v omarpn-home:/home/omarpn ghcr.io/echothreellc/omarpn:latest omarpn-cli
docker run --rm -it --pull=never --network=none -v omarpn-home:/home/omarpn ghcr.io/echothreellc/omarpn:latest omarpn-tui
```

Close the first client before resuming the same session in the second.
The host terminal supplies the font, palette, keyboard and window size.
No display server is needed. The container can be discarded after each run.
A [named volume](https://docs.docker.com/engine/storage/volumes/) holds the
profile on the selected Docker engine. A different machine, engine or
context may have a different volume with the same name.

For scripts, omit the terminal and profile. Keep stdin open for a pipe.

```sh
docker run --rm --pull=never --network=none ghcr.io/echothreellc/omarpn:latest omarpn-cli "3 4 +"
echo "3 4 +" | docker run --rm -i --pull=never --network=none ghcr.io/echothreellc/omarpn:latest omarpn-cli --json
```

**Upgrade.** Close both clients, back up important data, repeat the pull
and relaunch. No configuration edits are needed for `:latest`. A running
process keeps its existing image. A pull changes what the next launch
uses. Offer exact version and verified digest examples in an advanced
section. Keep the previous image reference and a pre-upgrade backup for
rollback. An older binary may not understand a newer session format.

## Delivery plan

Use `TC` for milestone commits, for example `TC.1.1A Build both terminal clients`.
Each unchecked item is a separate milestone with its own tests and
documentation. Complete the phases in order. Host trials can begin with
the first local image. Record failures before expanding the support matrix.

| Phase | Deliverable | Ready when |
| --- | --- | --- |
| 1 | Local Linux image | Both clients work offline on AMD64 and ARM64 |
| 2 | Persistent profile | Cross-client resume, contention, recovery and upgrades pass |
| 3 | Terminal experience | Actual macOS and Windows terminals pass the visual and input checks |
| 4 | Host launchers | Interactive and scripted invocations preserve their respective contracts |
| 5 | Optional model access | Offline behavior and explicit provider access both pass |
| 6 | Distribution | Signed images, clean installs and upgrades pass on the declared targets |

## Phase 1 — Build one terminal image

- [ ] **1A. Build both clients.** Follow the [headless build guide](../development/DEVELOPMENT.md#building-another-frontend).
  Configure a clean build with `OMARPN_BUILD_GUI=OFF`, `OMARPN_BUILD_TUI=ON`
  and `OMARPN_BUILD_MCP=OFF`. Stage both executables, shared resources,
  help, language catalogs and licenses. Reuse the existing core and
  terminal libraries. Keep build dependencies out of the runtime.
- [ ] **1B. Define the runtime.** Use a stable non-root UID and GID, an
  owned home at `/home/omarpn` and an executable search path containing
  both commands. Allow either executable as the Docker command. Preserve
  arguments, signals and exit status. Include Qt Core and Network, the
  numerical libraries, libedit, wide-character ncurses, terminfo, UTF-8
  locale data and the TLS and SQLite dependencies needed in phase 5.
  Verify runtime loading and translations without a graphical session.
- [ ] **1C. Prove the image on both architectures.** Build locally from
  the same revision on native Linux AMD64 and ARM64 runners. Reuse the
  [OCI packaging](../../packaging/oci/) approach with separate dependency
  locks and license inventory. Compare CLI results and machine output
  with a native build. Start the TUI under a pseudo-terminal, calculate,
  inspect a result, resize and quit. Record image size and cold and warm
  startup times, including a one-shot CLI invocation.

**Exit check.** Exercise a fresh image without a profile, network, display,
privileged mode or host services. Check both version strings against the
source revision. Confirm no change to the existing MCP image or its entry
command. Keep generated test data under `build/`.

## Phase 2 — Persist the shared profile safely

- [ ] **2A. Initialize storage.** Set `HOME=/home/omarpn`. Use the existing
  XDG defaults below. Verify Docker initializes a new volume with writable
  directories for the runtime user. Check ownership on subsequent starts
  and give an actionable error for a read-only or incompatible volume.
  Never recursively change ownership of a host directory.
- [ ] **2B. Resume and recover.** Test separate containers sharing the
  same volume. Cover named and unnamed sessions, independent names in
  parallel, raw history merging, startup scripts, save failures and
  abrupt termination. Follow the lock tests below before shipping.
- [ ] **2C. Offer host-editable files.** Document optional
  [bind mounts](https://docs.docker.com/engine/storage/bind-mounts/)
  for just the configuration directory and a user-selected program
  directory at `/work`. Provide quoted zsh and PowerShell examples. Keep
  session files on the Linux volume. Test spaces, Unicode, CRLF input,
  missing sources, read-only imports and explicitly writable exports.
  A mount hides existing files at its target. Explain how to copy existing
  settings out first and how to return to the volume.
- [ ] **2D. Rehearse upgrades and backups.** With both clients stopped,
  export the profile, restore into a new volume and check ownership,
  permissions and the saved calculation. Repeat across two image versions.
  Test rollback against the restored copy. Document cache regeneration,
  backup privacy, volume inspection and removal separately from uninstall.
  Never delete a profile during an upgrade or launcher removal.

| Relative to the shared home | Contents | Verification |
| --- | --- | --- |
| `.config/omarpn-cli/` | `config` and `startup.rpn` | Both clients honor settings, `--no-config` and `--no-startup` |
| `.local/state/omarpn-cli/` | Sessions, history and locks | Restore full values, LAST X, undo and redo, keep history private |
| `.cache/omarpn/` | Retrieval cache | Reuse compatible entries, recover after cache loss |
| `omarpn/` | Proposed default workspace for user files | Export, recreate the container and import the same file |

**Lock tests.** [Session management](../../src/clisessions.cpp) uses
`QLockFile` with age-based expiry disabled for session locks. Container
hostnames and PID namespaces can differ even when two processes see the
same profile. Test the same numeric PID in different containers. Hold a
session in one client, attempt to open, rename or delete it from another
and confirm the first writer stays protected. Kill the holder, recreate
the container and verify recovery from the last successful save. Test
interrupted history writes separately. Never clear locks on startup based
solely on age or a missing local PID. If recovery fails, resolve the
ownership check or provide a tested recovery procedure that requires all
writers to stop before removing a confirmed stale lock.

**Exit check.** Save an exact fraction and a unit-bearing value in the CLI,
then use them in the TUI after removing the original container. Reverse
the direction. Check the result at full precision. Confirm `--fresh`
leaves sessions alone while still honoring configured startup behavior.
Run the [session recovery cases](../manual/sessions.md) with disposable
profiles. Verify batch commands leave a populated profile unchanged.

## Phase 3 — Qualify rendering and input

- [ ] **3A. Establish a baseline.** Extend the existing
  [CLI](../../tests/cli.sh) and [TUI](../../tests/tui.py) tests to run
  through the container boundary. Keep an outer pseudo-terminal so the
  Docker client receives real size changes. Compare the same inputs
  against native Linux runs. Verify the UTF-8 locale, `TERM` and available
  terminfo entries. Document a tested fallback for an unknown terminal.
- [ ] **3B. Test macOS.** Start with Apple silicon, Terminal.app and zsh.
  Exercise iTerm2 and Ghostty as additional targets. Record Intel Mac
  results separately when hardware is available.
- [ ] **3C. Test Windows.** Start with Windows Terminal, PowerShell 7
  and Linux containers on x64. Exercise a WSL2 shell separately, including
  its filesystem paths and Docker context. Qualify Windows on ARM64
  separately if a supported runtime and hardware are available.
- [ ] **3D. Document input differences.** Verify the existing selectable
  copy fallback without Wayland. Map intercepted function keys to
  accessible actions, including Ctrl+O. Keep native Omarchy selection,
  clipboard behavior and shortcuts intact. Record any unreachable action
  as a defect.

### Host acceptance checklist

Run the following on each claimed host and terminal combination. Record
OS, CPU, Docker Desktop, shell, terminal, font, locale, image digest and
test outcome. Capture light and dark screenshots using disposable data.

| Area | Required observation |
| --- | --- |
| CLI | Syntax colors, completion, editing, history and multiline input work. `NO_COLOR`, `--no-color` and dumb terminals suppress color. |
| TUI | Stack, registers, editor, command palette, help, inspector, program debugger and footer match the native layout at equal cell dimensions. |
| Symbols | Fractions, vectors, matrices, units, complex numbers and scientific notation align. Check wide characters and translated text for clipping. |
| Resize | Test 80 × 24, 40 × 10, below minimum and back. A taller window reveals additional content. |
| Input | Verify bare division, the 500 ms palette delay, immediate Tab, Enter, Backspace guard, paste, F11 or its action equivalent and cancellation. |
| Copy and scroll | Use Y in the stack browser, select the literal in the terminal, paste it back and verify the value. Check keyboard scrolling without mouse tracking. |
| Exit | Check normal quit, Ctrl+D at an empty prompt, interruption and a disconnected client. Verify echo, cursor, paste mode and subsequent shell input. |

The current [screen implementation](../../src/tuiscreen.cpp) uses local
Wayland and `wl-copy` for integrated copying. Expect native terminal
selection in Docker Desktop. Document mouse tracking, wheel scrolling and
direct clipboard limitations for each host. Do not promise identical
fonts or intercepted shortcuts. Consider opt-in OSC 52 copying and
independent mouse tracking later, with explicit user action and separate
review of clipboard access. Keep the selectable fallback available.

**Exit check.** Require a real Apple silicon Mac and a real Windows x64
host for the initial two-platform claim. A Linux pseudo-terminal test
cannot establish host rendering or key delivery. Publish results only for
tested combinations and identify any fallback users need.

## Phase 4 — Make everyday launches simple

- [ ] **4A. Define the launcher contract.** Provide optional host commands
  named `omarpn-cli` and `omarpn-tui`. Detect existing native installations
  and offer distinct names when needed. Keep the raw Docker instructions
  usable independently. Allow an explicit image reference and profile
  volume, default to the locally pulled `:latest` and explain how to fix
  a missing image, stopped engine or wrong container mode.
- [ ] **4B. Implement macOS and WSL launchers.** Use argument arrays and
  preserve stdin, stdout, stderr, signals and exit status. Test zsh and
  Bash. Forward supported terminal settings deliberately, including
  `NO_COLOR`. Supply an installed UTF-8 locale. Do not pass the entire
  host environment, mount a home directory or share the Docker socket.
- [ ] **4C. Implement PowerShell launchers.** Preserve native argument
  boundaries, pipeline input, UTF-8 text, stream separation and the
  process exit code. Test paths with spaces, quotes, negative numbers,
  RPN program delimiters, arrays and redirected files. Document any
  minimum PowerShell version established by these tests.
- [ ] **4D. Verify installation and removal.** Install into a test user
  account without silently editing shell profiles. Launch both commands
  in a new shell, upgrade and uninstall. Test interactive completion
  inside the calculator separately from host shell completion. Evaluate
  host completion latency before enabling a container launch per request.

| Invocation | Docker input | Profile and output |
| --- | --- | --- |
| Interactive CLI or TUI | `-it` with a real terminal | Shared profile and terminal rendering |
| CLI expression in arguments | No pseudo-terminal | No profile required, preserve stdout and errors |
| Piped CLI input | `-i` only | Stream stdin to EOF, keep stdout suitable for another program |
| CLI `--json` or `--keys` | No pseudo-terminal, keep stdin for stream mode | No prompts, colors, wrapper banners or session writes |
| TUI without a terminal | Reject with a clear diagnostic | Leave the profile untouched |

**Exit check.** Compare the direct executable with each launcher for
arguments, pipes, failures and cancellation. Check one final JSON snapshot,
one snapshot per piped keypad line and one snapshot for keypad arguments.
Verify `--help`, `--version`, `--fresh`, `--session`, `--full` and
`--no-config`. Preserve the behavior of filenames and calculator strings
without shell evaluation. Test the literal commands in this proposal from
clean shells before moving examples into the manual.

## Phase 5 — Keep model access explicit

- [ ] **5A. Qualify offline operation.** Keep the default launch offline
  with `--network=none`. Test arithmetic, programs, settings, completion,
  help and local status checks without a provider. Include the supported
  SQLite and sqlite-vec runtime and test cache creation, reuse across
  upgrades, interrupted builds and repair. Explain how to diagnose a
  missing extension inside the image.
- [ ] **5B. Add an explicit network option.** Document a separate launch
  with ordinary outbound networking and no published ports. Show a hosted
  provider and a host service reachable through Docker Desktop's
  `host.docker.internal` where available. Container loopback refers to
  the container. Treat the host endpoint as a separate provider URL and
  retain all applicable confirmations. Test unreachable hosts, certificate
  errors and timeouts without suggesting public exposure of a local model.
- [ ] **5C. Preserve privacy and review.** Forward only user-selected
  credential variable names from the host environment. Explain that
  Docker administrators can inspect container environment values. Keep
  secrets out of images, examples, saved settings, history and logs.
  Verify provider and URL changes clear credential bindings and auxiliary
  models. Exercise question consent, diagnostic approval, country and
  currency sharing separately. Retain isolated preview and explicit
  acceptance, including cancellation and stale replies.

**Exit check.** Use disposable credentials and a controlled test provider.
Run `build/omarpn_llm_driver --check-vec` in the test build. Confirm both
conversation suites actually ran. Exercise the packaged clients against
an isolated fixture and verify offline launches cannot reach it. Keep
live provider evaluation opt-in. Follow [model settings and privacy](../manual/models.md).

## Phase 6 — Publish and support upgrades

- [ ] **6A. Automate qualification.** Add terminal image jobs alongside
  the existing native and MCP jobs. Test the exact candidate images on
  both architectures, including non-root volume startup, pseudo-terminal
  behavior, machine output and offline execution. Run `bin/test` for code
  changes and the numerical and coverage checks for any engine changes.
  Keep the existing Arch packages and MCP isolation tests green.
- [ ] **6B. Prepare distribution.** Review the package name, license
  inventory, dependency updates and vulnerability findings. Adapt the
  [existing publisher](../../.github/ci/publish-image) to publish a
  separate multi-platform index with its own image references and checks.
  Use protected tag publication, verify the signed index and source
  provenance and check both platform SBOMs before moving aliases. Keep
  version tags stable. Only the newest stable version advances `:latest`.
  Rehearse a backport and a failed platform build.
- [ ] **6C. Write the user guide.** Add a short installation link to the
  README and a manual chapter with macOS and Windows quick starts, named
  volumes, optional host directories, wrappers, upgrades, backups and
  troubleshooting. Include the Docker Desktop prerequisite and startup
  cost. Put signature verification and digest pinning at the end. Resolve
  release metadata dynamically. Test links, installed documentation and
  source archive contents.
- [ ] **6D. Qualify the release.** Extend the [release checklist](../development/releasing.md)
  before the first release that includes this image. Follow its authorized
  phases. Confirm anonymous pulls, architecture selection and matching
  versions for both executables. Repeat fresh install and upgrade on each
  supported host. Record the revision, index digest, platform results,
  startup measurements and known limitations in the release evidence.

**Exit check.** A new user on each supported host can install, calculate,
save, resume in the other client, copy a value, upgrade and remove the
launchers using only the published instructions. A failed pull must leave
the previously installed calculator and profile usable. Confirm a rollback
from backup before advertising upgrade support.

## Decisions to revisit after trials

- Compare measured CLI startup cost with native execution before
  recommending the container for frequent one-shot calls or shell completion.
- Use the host matrix to decide whether Intel Macs, Windows ARM64, extra
  terminals and Podman warrant supported instructions.
- Track direct clipboard integration and native installers separately.
  Keep [native port planning](CROSS_PLATFORM.md) independent of Docker
  availability and adoption.
