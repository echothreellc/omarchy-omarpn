"""Exercise release checks in a disposable checkout and installation prefix."""
import hashlib
from pathlib import Path
import shutil
import subprocess
import tarfile
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class ReleaseChecks(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory(dir=Path.cwd())
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        for name in ("bin/dist", "bin/package", "bin/release-check", "bin/release-notes",
                     "bin/check-installed", "CMakeLists.txt", "packaging/PKGBUILD.in",
                     "README.md", "docs/manual/install.md", "ROADMAP.md"):
            target = self.root / name
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy(ROOT / name, target)
        self.tag = "v" + subprocess.check_output(
            ["bin/dist", "--version"], cwd=self.root, text=True).strip()

    def reject(self, message, *args):
        result = subprocess.run(args, cwd=self.root, capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0, args)
        self.assertIn(message, result.stderr)

    def test_versions(self):
        for args in ([], [self.tag]):
            subprocess.run(["bin/release-check", "--metadata", *args], cwd=self.root, check=True)
        self.reject("Expected tag", "bin/release-check", "--metadata", self.tag + ".1")
        (self.root / "CMakeLists.txt").write_text("project(omarpn VERSION 1.2 LANGUAGES CXX)")
        self.reject("Expected tag", "bin/release-check", "--metadata")

    def test_homebrew(self):
        version = self.tag[1:]
        name = f"omarpn-{version}"
        archive = self.root / f"{name}.tar.gz"
        with tarfile.open(archive, "w:gz") as tar:
            for file in ("CMakeLists.txt", "packaging/homebrew/omarpn.rb.in"):
                tar.add(ROOT / file, arcname=f"{name}/{file}")
        command = [ROOT / "bin/homebrew-formula", archive]
        local = subprocess.check_output([*command, "--local"], text=True)
        self.assertIn(archive.as_uri(), local)
        checks = self.root / "SHA256SUMS"
        digest = hashlib.sha256(archive.read_bytes()).hexdigest()
        entry = f"{digest}  {archive.name}\n"
        for bad in ("", entry * 2, entry.replace(digest, "0" * 64)):
            checks.write_text(bad)
            self.reject("does not match", *command)
        checks.write_text(entry)
        release = subprocess.check_output(command, text=True)
        self.assertIn(f"/releases/download/{self.tag}/{archive.name}", release)
        self.assertIn(f'sha256 "{digest}"', release)
        self.assertNotIn("file://", release)
        self.assertNotIn("@URL@", release)

    def test_notes(self):
        heading = f"### [{self.tag}](https://github.com/echothreellc/omarchy-omarpn/releases/tag/{self.tag})"
        notes = f"## Completed\n{heading}\n- [x] Ship\n- [ ] Later\n#### More\n- [x] Ignore\n"
        self.assertEqual(subprocess.check_output(["bin/release-notes", self.tag], cwd=self.root,
                                                 text=True, input=notes), "- Ship\n")
        for broken, diagnostic in (
            (notes.replace("Completed", "Planned"), "heading"),
            (notes.replace("/tag/", "/wrong/"), "heading"),
            (notes + notes, "heading"),
            (notes.replace("- [x] Ship", "  - [x] Nested"), "checked release item"),
        ):
            (self.root / "ROADMAP.md").write_text(broken)
            self.reject(diagnostic, "bin/release-check", "--metadata")

    def test_stale_downloads(self):
        for file, token in (
            ("README.md", "x86_64.pkg.tar.zst"),
            ("README.md", "aarch64.pkg.tar.zst"),
            ("README.md", "/SHA256SUMS)"),
            ("README.md", "$arch.pkg.tar.zst"),
            ("docs/manual/install.md", "verify-asset " + self.tag),
        ):
            with self.subTest(token=token):
                path = self.root / file
                original = path.read_text()
                path.write_text(original.replace(token, "stale"))
                self.reject(file, "bin/release-check", "--metadata")
                path.write_text(original)

    def test_incomplete_install(self):
        prefix = self.root / "usr"
        prefix.mkdir()
        docs = prefix / "share/doc/omarpn/docs"
        self.reject("manual/README.md", "bin/check-installed", prefix)
        shutil.copytree(ROOT / "docs/manual", docs / "manual")
        self.reject("examples/hypot.rpn", "bin/check-installed", prefix)
        (docs / "examples").mkdir()
        shutil.copy(ROOT / "docs/examples/hypot.rpn", docs / "examples")
        self.reject("Missing installed executable", "bin/check-installed", prefix)

        # Stand in for the installed binaries so the test needs no GUI or build.
        (prefix / "bin").mkdir()
        false = shutil.which("false")
        self.assertIsNotNone(false)
        for client in ("omarpn", "omarpn-cli", "omarpn-tui"):
            (prefix / "bin" / client).symlink_to(false)
        self.reject("bin/omarpn-mcp", "bin/check-installed", prefix)
        (prefix / "bin/omarpn-mcp").symlink_to(false)
        example = docs / "examples/hypot.rpn"
        example.write_text("#!/bin/sh\necho 4\n")
        self.reject("expected 5", "bin/check-installed", prefix)
        example.write_text("#!/bin/sh\necho 5\n")
        (self.root / "tests").mkdir()
        shutil.copy(ROOT / "tests/shell_completion.py", self.root / "tests")
        self.reject("bash-completion/completions/omarpn-cli", "bin/check-installed", prefix)


if __name__ == "__main__":
    unittest.main()
