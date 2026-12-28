"""Restrict macdeployqt's Mach-O load paths to the bundle and macOS."""

from pathlib import Path
import os
import re
import subprocess
import sys


MACH_O = {
    bytes.fromhex(magic)
    for magic in ("cffaedfe", "feedfacf", "cafebabe", "bebafeca", "cafebabf", "bfbafeca")
}
LOAD_PATH = re.compile(r"cmd (LC_\w+)\s+cmdsize \d+\s+(?:name|path) (.*?) \(offset \d+\)")
SYSTEM = ("/System/Library/", "/usr/lib/")


def load_paths(binary):
    output = subprocess.check_output(["/usr/bin/otool", "-l", binary], text=True)
    return set(LOAD_PATH.findall(output))


def check_dependency(binary, name, frameworks, executable_dir, contents):
    if name.startswith(SYSTEM):
        return

    base, _, tail = name.partition("/")
    directories = {
        "@loader_path": binary.parent,
        "@executable_path": executable_dir,
        "@rpath": frameworks,
    }
    if base not in directories or not tail:
        raise ValueError(f"{binary}: external dependency {name}")
    target = (directories[base] / tail).resolve()
    if not target.is_relative_to(contents) or not target.is_file():
        raise ValueError(f"{binary}: missing bundled dependency {name}")


def relocate(binary, contents):
    frameworks = contents / "Frameworks"
    executable_dir = contents / "MacOS"
    local_rpath = "@loader_path/" + os.path.relpath(frameworks, binary.parent)
    paths = load_paths(binary)
    old_rpaths = {name for command, name in paths if command == "LC_RPATH"}
    needs_rpath = False
    edits = []
    for command, name in sorted(paths):
        if command == "LC_ID_DYLIB" and name.startswith("/"):
            edits.extend(("-id", "@rpath/" + str(binary.relative_to(frameworks))))
        elif command != "LC_ID_DYLIB" and command.endswith("_DYLIB"):
            check_dependency(binary, name, frameworks, executable_dir, contents)
            needs_rpath |= name.startswith("@rpath/")

    rpaths = {local_rpath} if needs_rpath else set()
    for path in sorted(old_rpaths - rpaths):
        edits.extend(("-delete_rpath", path))
    for path in sorted(rpaths - old_rpaths):
        edits.extend(("-add_rpath", path))

    if edits:
        subprocess.run(["/usr/bin/install_name_tool", *edits, binary], check=True)
        actual_rpaths = {name for command, name in load_paths(binary) if command == "LC_RPATH"}
        if actual_rpaths != rpaths:
            raise ValueError(f"{binary}: unexpected runpaths {actual_rpaths}")


def main():
    contents = Path(sys.argv[1]).resolve(strict=True) / "Contents"
    executable = contents / "MacOS/OmaRPN"
    count = 0
    for path in sorted(contents.rglob("*")):
        if path.is_symlink():
            if not path.resolve(strict=True).is_relative_to(contents):
                raise ValueError(f"{path}: symlink leaves the app bundle")
        elif path.is_file():
            with path.open("rb") as stream:
                is_macho = stream.read(4) in MACH_O
            if is_macho:
                relocate(path, contents)
                count += 1
    if not count or not executable.is_file():
        raise ValueError(f"{contents}: missing OmaRPN executable")
    print(f"Checked {count} Mach-O files for external dependencies.")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
