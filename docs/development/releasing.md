# Releasing OmaRPN

**Pushing a version tag publishes a release automatically.** Merging into
`main` runs the full packaging checks without publishing. See the
[Test workflow](../../.github/workflows/test.yml) and
[packaging overview](DEVELOPMENT.md#packaging-and-releases).

Run each block from the repository root in the same Bash session. Stop at
any failed check. The examples use the 0.7.0 development branch. Substitute
the intended version and branch for later releases.

## 1. Prepare the release pull request

- [ ] For the first release including MCP, verify the
  [Phase 4.6 exit check](../proposals/MCP.md#phase-46--default-build-and-packaging).
  Review the [local security decision](../proposals/MCP-THREAT-MODEL.md#phase-46-local-release-review)
  and record native x86_64 and aarch64 package job results. Check ownership
  of `/usr/bin/omarpn-mcp`, the installed manual, all three transport runs,
  unchanged agent configuration and absence of a background server. Verify
  that the headless opt-out and single-transport builds pass. Rebuild against
  current Arch libraries if an installed executable fails to load. Remove the
  pre-release MCP notes from the README and manual when updating the tag.

- [ ] For releases distributing the [MCP container](../proposals/MCP.md#phase-47--container-distribution),
  review native AMD64 and ARM64 test results, vulnerability findings, SBOMs
  and publishing permissions before tagging. Review the
  [dependency locks and license obligations](../proposals/MCP-THREAT-MODEL.md#phase-47-container-review).
  Protect version tags and restrict the `ghcr-release` environment to trusted
  release tags. Require review there before granting package and OIDC access.
  Check that the repository can publish `ghcr.io/echothreellc/omarpn-mcp`.
  Arrange public visibility for that package before anonymous verification.
  If the first upload creates a private package, make it public in GitHub
  Packages and rerun the failed anonymous verification jobs.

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

- [ ] For the first assistant release and changes to assistant behavior, run the
  [live evaluation](llm-evaluation.md#compare-releases) on the candidate.
  Record the commit, sanitized summary and regression review. Block sign-off
  on incomplete runs, safety failures or unresolved regressions.

- [ ] Install the [build and test dependencies](DEVELOPMENT.md#building-and-testing)
  and [packaging dependencies](DEVELOPMENT.md#packaging-and-releases)
  on Arch. Check GitHub CLI authentication, push access and release immutability.
- [ ] Set the project version in [CMakeLists.txt](../../CMakeLists.txt) without
  the leading `v`. Check that the tag is unused locally and on GitHub.
  Both tag queries below should produce no output.

```bash
repo=echothreellc/omarchy-omarpn
branch=dev/v0.7.0
tag=v0.7.0
gh auth status
git remote get-url origin
git branch --show-current
bin/package "$tag" --check-tag
git tag --list "$tag"
git ls-remote --tags origin "refs/tags/$tag"
```

- [ ] Under **Completed** in [ROADMAP.md](../../ROADMAP.md), add a heading
  like `### [v0.7.0](https://github.com/echothreellc/omarchy-omarpn/releases/tag/v0.7.0)`.
  Move completed items into that section. Leave unfinished work open.
  Preview the release bullets below. The workflow requires at least one
  top-level checked item and stops collecting at the next subheading.

```bash
bin/release-notes "$tag" < ROADMAP.md
```

- [ ] Update [README.md](../../README.md#install-on-omarchy) with both package
  links, filenames, bundled executables and the matching `SHA256SUMS` link.
  Update the tag and package filename in the [optional GitHub CLI verification
  command](../manual/install.md#verify-a-release-asset). Remove outdated version caveats. CI supplies the hashes at publication.

## 2. Run local checks

- [ ] Run `bin/release-check "$tag"` before starting expensive checks. It checks
  the release notes, download URLs and commands offline, then validates QML
  and the launcher. Without a tag it uses the version in CMakeLists.txt.
  Use `--metadata` to skip Qt or `--desktop` to run only the desktop checks.
  Verify actual downloads after publication.

- [ ] For the first release shipping the story problem assistant and any release
  affecting its behavior, complete the [required live evaluation](../proposals/LLM.md#required-live-release-evaluation)
  on the candidate commit. Run `bin/llm-test --all` with the reference models.
  Establish the first baseline or add `--compare PATH` for the previous report.
  Record the sanitized results and regression review in the release pull request.
  Stop if required runs are missing, safety checks fail or regressions remain unresolved.

- [ ] Run as an ordinary user. Review coverage and any numerical discrepancies.
  The desktop, CLI and TUI ship in one package per architecture.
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
```

- [ ] Review and commit the release changes on the development branch.
  Check that the working tree is clean before pushing. The source archive
  includes files from the working tree.

## 3. Merge and verify main

- [ ] Push the branch and review its pull request against `main`. Create one
  with `gh pr create --base main --head "$branch" --fill` if needed.

```bash
git status --short --branch
git push origin "$branch"
gh pr view "$branch"
```

- [ ] Mark a draft ready with `gh pr ready "$branch"`. Wait for
  **All checks passed** and required reviews before merging. The gate requires
  one preflight, tests, packaging, coverage and numerical comparisons on
  both architectures, plus x86_64 sanitizers. Inspect failed
  jobs and rerun just those checks after a transient runner failure. A skipped
  or cancelled group blocks publication. Use **All checks passed** as the
  required status check when configuring branch protection.

```bash
gh pr checks "$branch" --watch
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
```

## 4. Publish

- [ ] Confirm the main run passed, the notes and version are correct, and
  the tag is still unused. Tag the verified commit explicitly.

```bash
git tag "$tag" "$commit" && git push origin "refs/tags/$tag"
```

- [ ] Select the **tag push** run for this commit. It may take a moment to
  appear. Confirm the publication step succeeds.

```bash
gh run list --workflow test.yml --event push --commit "$commit" \
  --json databaseId,headBranch,status,url
read -rp 'Tag run ID: ' tag_run
gh run watch "$tag_run" --exit-status
gh release view "$tag" --repo "$repo"
```

## 5. Verify and finish

- [ ] For container releases, verify anonymous pulls of
  `ghcr.io/echothreellc/omarpn-mcp`, both platform manifests, the signed
  index digest, provenance, release aliases and offline stdio smoke tests.
  Record the digest alongside the release revision.

- [ ] Download the four published assets and both CI artifacts into a fresh
  directory. Verify each package against the release and compare every
  published binary and source archive byte for byte with the tag build.

```bash
(
  set -euo pipefail
  mkdir -p build
  work=$(mktemp -d build/verify.XXXXXX)
  echo "$work"
  gh release download "$tag" --repo "$repo" --dir "$work/published"
  gh run download "$tag_run" --repo "$repo" --pattern 'release-*' --dir "$work/ci"
  cd "$work/published"
  sha256sum --check SHA256SUMS
  for arch in x86_64 aarch64; do
    package="omarpn-${tag#v}-1-$arch.pkg.tar.zst"
    source="omarpn-${tag#v}.tar.gz"
    gh release verify-asset "$tag" "$package" --repo "$repo"
    cmp "$package" "../ci/release-$arch/$package"
    cmp "$source" "../ci/release-$arch/$source"
  done
  cat SHA256SUMS
)
```

- [ ] Confirm the release notes contain the intended changes and the same
  three hashes. CI appends them automatically. Check both README package
  links and the `SHA256SUMS` link against the published assets.
- [ ] Test the README install block with `sudo pacman` replaced by a harmless
  print command. The matching package and checksum must reach the print
  command. A missing entry or changed digest must stop before it.
- [ ] Check that the roadmap still lists outstanding work.

If publication fails, inspect the failed job with
`gh run view "$tag_run" --log-failed` and check whether a release exists.
Retry a transient failure only for the same unchanged tag and commit if
nothing was published. If verification fails, pause installation guidance
and investigate. Never replace published assets or reuse a tag. Ship fixes
under a new version.
