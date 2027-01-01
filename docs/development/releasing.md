# Releasing OmaRPN

**Pushing a version tag publishes a release automatically.** Merging into
`main` runs the full packaging checks without publishing. See the
[Test workflow](../../.github/workflows/test.yml) and
[packaging overview](DEVELOPMENT.md#packaging-and-releases).

Run each block from the repository root in the same Bash session. Stop at
any failed check. See the [v0.10.0 retrospective](releases/v0.10.0.md) for
timings, evidence and recovery examples.

## Phase 0 — Release readiness review

Start here when the planned work is complete, before changing the version
or opening the release PR. Record the findings with the release scope in
the [roadmap](../../ROADMAP.md) or link to a review there. Include the
revision reviewed, the previous release used for comparison and the
platforms actually tested.

- [ ] **1. Freeze scope.** State the headline improvement, what ships, what
  stays deferred and how to tell whether the release meets its goals.
  Record any agreed scope changes and repeat the affected checks.
- [ ] **2. Walk through the user experience.** Try the main tasks in each
  affected interface, first with a clean profile and then with saved work.
  Check discoverability, error recovery, cancellation and restart behavior.
- [ ] **3. Audit consistency.** Compare commands, defaults, shortcuts, help,
  completion and manual examples with the running clients. Check CLI flags,
  machine output and MCP discovery where applicable. Explain intentional
  differences between interfaces.
- [ ] **4. Verify upgrade compatibility.** Use the previous published release
  in an isolated profile to create representative sessions and exports.
  Keep an untouched backup. Reopen copies in the new build, check saved
  values and history, and run existing scripts. Document migration steps,
  breaking changes and any limits on returning to the previous version.
- [ ] **5. Review the previous retrospective.** Revisit unresolved failures,
  retries and missing platform checks. Confirm which fixes are still in
  place and carry outstanding work into the roadmap or the relevant phase.
- [ ] **6. Review visuals.** Compare the [screenshots](../screenshots/) with
  the running applications. Replay examples and check themes, labels,
  layout and alt text. Refresh stale captures and flag anything that needs
  the final version number for confirmation in Phase A.
- [ ] **7. Decide whether to proceed.** Record **ready for Phase A** or
  **blocked**, along with the evidence, accepted limitations and pending
  checks. Resolve blockers and repeat affected checks before proceeding.
  Distinguish untested platforms from verified ones.

A ready decision covers preparation only. Phase A still checks the versioned
candidate, and Phase B still requires full local and native CI qualification.

## Phase A — Prepare release metadata

- [ ] Install the [build and test dependencies](DEVELOPMENT.md#building-and-testing)
  and [packaging dependencies](DEVELOPMENT.md#packaging-and-releases)
  on Arch. Check GitHub CLI authentication, push access and release immutability.
- [ ] Set the project version in [CMakeLists.txt](../../CMakeLists.txt) without
  the leading `v`. Check that the tag is unused locally and on GitHub.
  Both tag queries below should produce no output.

```bash
repo=echothreellc/omarchy-omarpn
tag="v$(bin/dist --version)"
branch="dev/$tag"
test "$(git branch --show-current)" = "$branch"
gh auth status
git remote get-url origin
gh api "repos/$repo/immutable-releases" --jq .enabled
bin/package "$tag" --check-tag
git tag --list "$tag"
git ls-remote --tags origin "refs/tags/$tag"
```

- [ ] Under **Completed** in [ROADMAP.md](../../ROADMAP.md), insert the
  heading printed below.
  Move completed items into that section. Leave unfinished work open.
  Preview the release bullets below. The workflow requires at least one
  top-level checked item and stops collecting at the next subheading.

```bash
printf '### [%s](https://github.com/%s/releases/tag/%s)\n' "$tag" "$repo" "$tag"

# After editing ROADMAP.md
bin/release-notes "$tag" < ROADMAP.md
```

- [ ] Build the candidate with `bin/build` and review every
  [screenshot](../screenshots/) against it before opening the PR. Check both
  desktop themes, shifted key labels and icons. Replay the CLI and TUI examples
  with an isolated profile and check the results, help text and visible version.
  Recapture stale images, then check the rendered README and manual for
  clipping, broken links and accurate alt text.

- [ ] Update [README.md](../../README.md#install-on-omarchy) with both package
  links, filenames, bundled executables and the matching `SHA256SUMS` link.
  Update the tag and package filename in the [optional GitHub CLI verification
  command](../manual/install.md#verify-a-release-asset). Remove outdated version caveats. CI supplies the hashes at publication.

- [ ] Run `bin/release-check "$tag"` before starting expensive checks. It checks
  the release notes, download URLs and commands offline, then validates QML
  and the launcher. Without a tag it uses the version in CMakeLists.txt.
  Use `--metadata` to skip Qt or `--desktop` to run only the desktop checks.
  Verify actual downloads after publication.

```bash
bin/release-check "$tag"
```

## Phase B — Qualify the candidate

Open the PR early so local and native checks run in parallel. Record the
candidate commit, results and any limitations in the PR. After fixes,
push the new head, repeat affected local checks and review the new CI run.

- [ ] Review and commit the release changes on the development branch.
  Check that the working tree is clean before pushing. The source archive
  includes files from the working tree.

- [ ] Push the branch and review its pull request against `main`. Create one
  with `gh pr create --base main --head "$branch" --fill` if the list is empty.

```bash
git status --short --branch
git push origin "$branch"
gh pr list --base main --head "$branch"
```

- [ ] Apply the [live evaluation policy](../proposals/LLM.md#required-live-release-evaluation)
  to the changes since the previous release. Record the candidate commit and
  decision in the PR. If model inputs, answer acceptance and calculation results
  are unchanged, explain why and cite the relevant automated checks. Keep the
  existing baseline. All mandatory safety and privacy checks still apply.
- [ ] When required or uncertain, run `bin/llm-test --all` on the candidate
  with the reference models after obtaining approval.
  Add `--compare PATH` for a compatible [reviewed baseline](llm-evaluation.md#compare-releases).
  Record the sanitized results and regression review in the release pull request.
  Stop if required runs are missing, safety checks fail or regressions remain unresolved.

- [ ] Run as an ordinary user. Review coverage and any numerical discrepancies.
  Each package includes the desktop, CLI, TUI and MCP server. Install
  [sqlite-vec](../manual/models.md#retrieval-diagnostics) for full local
  coverage. Confirm `llm-conversation-cli` and `llm-conversation-tui` run in
  test, coverage and sanitizer jobs. Only package jobs intentionally omit
  the extension. Investigate unexpected skips before signing off.
  Check `build/coverage/coverage.txt` for 100% line coverage in `backend.cpp`,
  `decimal.cpp`, `program.cpp`, `algebra.cpp`, `restricted.cpp` and `keypad.cpp`.
  Keep atomic GCC profile updates enabled. Record the extended run of
  100,000 numerical comparisons with seed 4829107. If the HTTP shutdown
  timeout or sanitizer redirect failure recurs, retain the failing logs,
  record concurrency and investigate before retrying.
  Verify that native CI runs the installed TUI tests on x86-64 and ARM64.
  Check that Bash, Zsh and Fish complete both installed clients on both architectures.
  Check F1, F7, F8, F11, terminal resizing and shell restoration
  against the [TUI verification guide](../proposals/TUI.md#verification).
  With tmux installed, run `(cd build && python3 ../tests/tmux_smoke.py ./omarpn-tui)`.
  This uses a private server and checks the TUI exit status.
  In Ghostty, Kitty, Alacritty and an SSH terminal with a UTF-8 locale,
  launch `omarpn-tui --fresh --no-config`. Paste `« 6 7 * » eval`, press
  Enter and verify X is 42. Open F11, shrink below 40 × 10 and enlarge
  again. Check that the inspector still shows 42. In a disposable
  Wayland session with wl-copy, verify Y copies 42. Over SSH, check the
  selectable fallback. Exit and confirm normal shell input.
  Keep automated compositor tests isolated from the login clipboard and
  desktop portal. Avoid launching Hyprland portal services under a different
  compositor through a private session bus.
  Use the existing login session for local checks. The offscreen tests
  select Qt’s generic platform theme so they do not start another
  desktop portal. CI uses a private bus in its container.

```bash
git diff --check
bin/release-check "$tag"
bin/build
LANG=en_US.UTF-8 bin/test
LANG=en_US.UTF-8 bin/package "$tag"
(cd build/release && sha256sum --check SHA256SUMS)
stage=$(mktemp -d build/install.XXXXXX)
package=$(awk '/[.]pkg[.]tar[.]zst$/ { print $2 }' build/release/SHA256SUMS)
bsdtar -xf "build/release/$package" -C "$stage" usr
LANG=en_US.UTF-8 bin/check-installed "$stage/usr"
bin/numeric-test --extended --seed 4829107
LANG=en_US.UTF-8 bin/coverage
LANG=en_US.UTF-8 bin/sanitize
```

- [ ] For releases including MCP, verify the
  [Phase 4.6 exit check](../proposals/MCP.md#phase-46--default-build-and-packaging).
  Review the [local security decision](../proposals/MCP-THREAT-MODEL.md#phase-46-local-release-review)
  and record native x86_64 and aarch64 package job results. Check ownership
  of `/usr/bin/omarpn-mcp`, the installed manual, all three transport runs,
  unchanged agent configuration and absence of a background server. Verify
  that the headless opt-out and single-transport builds pass. Rebuild against
  current Arch libraries if an installed executable fails to load.

- [ ] For releases distributing the [MCP container](../proposals/MCP.md#phase-47--container-distribution),
  review native AMD64 and ARM64 test results, vulnerability findings, SBOMs
  and publishing permissions before tagging. Review the
  [dependency locks and license obligations](../proposals/MCP-THREAT-MODEL.md#phase-47-container-review).
  Protect version tags and restrict the `ghcr-release` environment to trusted
  release tags. Require review there before granting package and OIDC access.
  Check that the repository can publish `ghcr.io/echothreellc/omarpn-mcp`.
  Confirm the workflow has package write access and the organization
  permits public packages. Check [organization Packages settings](https://github.com/organizations/echothreellc/settings/packages)
  under **Package Creation**. Enabling **Public** affects the organization.
  A token without `read:packages` cannot establish whether a private package exists.
  Retain matching sources, recipes, patches, notices, license declarations
  and both scan reports outside the disposable build tree.

  The tag job publishes the tested archives after the GitHub Release succeeds.
  It stages per-run tags, verifies both revision labels, signs the index
  with Cosign and attaches SLSA provenance to the index and an SPDX SBOM
  to each platform digest. It verifies all signatures before applying the
  exact release tag. A conflicting exact tag stops publication. Only the
  newest stable version in each series advances its major.minor alias.
  Only the newest stable version overall advances `latest`. No branch
  push publishes an image.

- [ ] For releases shipping the [network service](../proposals/MCP.md#phase-5--authenticated-network-deployment),
  require passing Phase 4.7 compatibility regressions with the service
  disabled and enabled. Record the baseline revision and test results.
  Record Docker Compose and Podman checks for gateway isolation, revocation,
  multi-client load, restart recovery and rollback. Verify the stdio image
  still works with networking disabled.

- [ ] Mark a draft ready with `gh pr ready "$branch"`. Wait for
  **All checks passed** and required reviews before merging. The gate requires
  one preflight, tests, packaging, coverage and numerical comparisons on
  both architectures, both native container checks and x86_64 sanitizers. Inspect failed
  jobs and rerun just those checks after a transient runner failure. A skipped
  or cancelled group blocks publication. Use **All checks passed** as the
  required status check when configuring branch protection.

```bash
gh pr checks "$branch" --watch
```

- [ ] Confirm the separate **Apple silicon** workflow passed for the reviewed
  PR, including both builds, the precision comparison and the temporary tap.
  It runs alongside the Arch jobs. If GitHub reports that a hosted runner
  never acquired a job, use `gh run rerun RUN_ID --failed` on that same
  revision. Inspect actual test failures before retrying. Record the attempt
  number, macOS version and installed dependency versions.
- [ ] Complete [hands-on terminal acceptance](../proposals/CROSS_PLATFORM.md#develop-on-omarchy-and-build-on-macos)
  in Terminal.app on Apple silicon for the candidate. Record clipboard and SSH behavior, resize,
  translated text, intercepted shortcuts and restoration after cancellation.

## Phase C — Merge, publish and verify

Merge only the reviewed head. Publishing starts when the version tag is pushed.

```bash
gh pr merge "$branch" --merge --match-head-commit "$(git rev-parse HEAD)"
```

- [ ] After the merge lands, confirm the intended release commit is at
  `origin/main`. Find its **main push** run and watch it through the
  `release` job, which checks both packages and compares source archives.

```bash
git fetch origin --tags
git switch main
git merge --ff-only origin/main
commit=$(git rev-parse origin/main)
git log -1 --oneline "$commit"
test "$(git rev-parse HEAD)" = "$commit"
bin/package "$tag" --check-tag
gh run list --workflow test.yml --event push --branch main --commit "$commit"
read -rp 'Main run ID: ' main_run
gh run watch "$main_run" --exit-status
mac_run=$(gh run list --repo "$repo" --workflow macos.yml --event push \
  --branch main --commit "$commit" --limit 1 --json databaseId --jq '.[0].databaseId // empty')
test -n "$mac_run" && gh run watch "$mac_run" --repo "$repo" --exit-status
```

### Publish the verified commit

- [ ] Confirm the main run passed, the notes and version are correct, and
  the tag is still unused. Confirm the branch tip has not moved. The two
  tag queries must return no matches. Tag the verified commit explicitly.

```bash
bin/release-check "$tag"
# Reuse only the Mac result for the exact main push being tagged.
test "$(gh run view "$mac_run" --repo "$repo" --json headSha,headBranch,event,conclusion \
  --jq '[.headSha,.headBranch,.event,.conclusion] | join(" ")')" = "$commit main push success"
test "$(git ls-remote origin refs/heads/main | cut -f1)" = "$commit"
git tag --list "$tag"
git ls-remote --tags origin "refs/tags/$tag"
```

```bash
git tag "$tag" "$commit" && git push origin "refs/tags/$tag"
```

- [ ] Select the **tag push** run for this commit. It may take a moment to
  appear. Confirm the publication step succeeds.

```bash
gh run list --workflow test.yml --event push --commit "$commit" \
  --json databaseId,headBranch,status,url
read -rp 'Tag run ID: ' tag_run
gh run view "$tag_run" --web
```

- [ ] In the tag run, verify the commit, successful GitHub Release and
  both tested images before approving **ghcr-release** under **Review deployments**.
  The workflow waits for this approval. For a first upload, check visibility
  as soon as the package appears.

```bash
gh run watch "$tag_run" --exit-status
gh release view "$tag" --repo "$repo"
```

### Verify and finish

- [ ] For container releases, verify anonymous pulls of
  `ghcr.io/echothreellc/omarpn-mcp`, both platform manifests, the signed
  index digest, provenance, release aliases and offline stdio smoke tests.
  Verify the [signature, provenance and platform SBOMs](../manual/mcp.md#advanced-deployment-image-verification-and-pinning).
  Record the signed index digest alongside the release revision. Run the
  manual’s discovery example and check that the tag, commit and index
  digest match the published release. For a release other than the latest,
  select its tag explicitly.

- [ ] Download the four published assets and both CI artifacts into a fresh
  directory. Verify each package against the release and compare every
  published binary and source archive byte for byte with the tag build.

```bash
(
  set -euo pipefail
  mkdir -p build
  work=$(mktemp -d build/verify.XXXXXX)
  echo "$work"
  revision=$(sed -nE 's/^pkgrel=([0-9]+)$/\1/p' packaging/PKGBUILD.in)
  gh release download "$tag" --repo "$repo" --dir "$work/published"
  gh run download "$tag_run" --repo "$repo" --pattern 'release-*' --dir "$work/ci"
  cd "$work/published"
  sha256sum --check SHA256SUMS
  for arch in x86_64 aarch64; do
    package="omarpn-${tag#v}-$revision-$arch.pkg.tar.zst"
    source="omarpn-${tag#v}.tar.gz"
    gh release verify-asset "$tag" "$package" --repo "$repo"
    cmp "$package" "../ci/release-$arch/$package"
    cmp "$source" "../ci/release-$arch/$source"
  done
  gh release verify-asset "$tag" "$source" --repo "$repo"
  cat SHA256SUMS
  cd ../../..
  bin/homebrew-formula "$work/published/$source" > "$work/omarpn.rb"
)
```

- [ ] Confirm the release notes contain the intended changes and the same
  three hashes. CI appends them automatically. Check both README package
  links and the `SHA256SUMS` link against the published assets.
- [ ] Test the README install block with `sudo pacman` replaced by a harmless
  print command. The matching package and checksum must reach the print
  command. A missing entry or changed digest must stop before it.
- [ ] Check that the roadmap still lists outstanding work.

### Update the Homebrew tap

- [ ] Review the generated `omarpn.rb` in the verification directory printed
  above. Check the release URL, version, archive digest and pinned sqlite-vec
  resource. Never publish a local test URL. Submit the file as
  `Formula/omarpn.rb` in [the tap](https://github.com/echothreellc/homebrew-tap).
  Review the change and record the merged tap commit.
- [ ] On a clean Apple silicon Mac, install from the tap outside the checkout.
  Check both clients, completions, the manual and `/llm retrieval status`.
  Test a real upgrade from the previous formula when one exists. Save
  `1/3` in the old CLI, close it and resume in the upgraded TUI. Confirm
  history, settings and cache reuse. A CI revision upgrade exercises
  Homebrew packaging but cannot establish cross-version compatibility.

```bash
brew tap echothreellc/tap
brew audit echothreellc/tap/omarpn
brew install --build-from-source echothreellc/tap/omarpn
brew test echothreellc/tap/omarpn
omarpn-cli --version
omarpn-tui --version
```

- [ ] Verify the [installed MCP server with Codex](../proposals/CROSS_PLATFORM.md#native-mcp-for-codex)
  on Apple silicon. Exercise stdio, a private Unix socket and authenticated
  loopback HTTP. Compare discovery with the [public tool contract](../manual/mcp.md#public-tool-contract).
  Confirm an exact fraction, recovery from invalid input and clean shutdown.
  Record the formula version and results separately from harness checks.
- [ ] Record the installation evidence and supported macOS and terminal
  versions. On the first release, replace the pending notice in the tap
  README with the verified installation command.

### Write the release retrospective

- [ ] Once publication and verification are complete, write
  `docs/development/releases/<tag>.md` on the next development branch.
  Use the [v0.10.0 retrospective](releases/v0.10.0.md) as a model. Leave the
  published tag and assets unchanged.
- [ ] Link the PR, merge commit, release and workflow attempts. Record
  [CI timings](DEVELOPMENT.md#ci-timing-and-retries), including time to
  first failure, elapsed time and runner minutes. Separate retries from
  initial runs and exclude jobs carried over from earlier attempts.
- [ ] Summarize qualification results, accepted limitations and verification
  on each architecture. Include published checksums, the signed container
  index digest when applicable and the location of retained source and
  license evidence.
- [ ] Describe failures, recovery steps and what to change next time.
  Link the retrospective from the roadmap, close verified release tasks
  and add outstanding follow-ups. Confirm that `bin/release-notes` still
  produces the published bullets for the tag.

## Troubleshooting

### Recover from a private GHCR upload

If `publish-image` succeeded but `public-image` failed with an anonymous
`UNAUTHORIZED` error, check the [package settings](https://github.com/orgs/echothreellc/packages/container/omarpn-mcp/settings).
For the intended public image, select **Danger Zone → Change visibility → Public**.
This is permanent. If disabled, ask an organization owner to review
**Settings → Packages → Package Creation**. See [GitHub's visibility guide](https://docs.github.com/en/packages/learn-github-packages/configuring-a-packages-access-control-and-visibility).

Confirm the release and image publication jobs succeeded and only public
verification failed or was cancelled. Retry those checks on the same run.
Leave the tag, release assets and image digest unchanged.

```bash
gh run view "$tag_run" --log-failed
gh run rerun "$tag_run" --failed
gh run watch "$tag_run" --exit-status
```

Confirm both public jobs passed, then resume verification above.

### Other publication failures

If publication fails, inspect the failed job with
`gh run view "$tag_run" --log-failed` and check whether a release exists.
Retry a transient failure only for the same unchanged tag and commit if
nothing was published. If verification fails, pause installation guidance
and investigate. Never replace published assets or reuse a tag. Ship fixes
under a new version.
