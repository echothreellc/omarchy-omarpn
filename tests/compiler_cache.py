"""Check GCC cache invalidation and instrumentation in a disposable directory."""
import os
from pathlib import Path
import subprocess
import tempfile


def check(work):
    env = dict(os.environ, CCACHE_DIR=str(work / "cache"), CCACHE_TEMPDIR=str(work / "tmp"),
               CCACHE_CONFIGPATH="/dev/null", LC_ALL="C")
    env.pop("CCACHE_DISABLE", None)

    def run(*args, check=True):
        return subprocess.run(args, cwd=work, env=env, text=True, stdout=subprocess.PIPE,
                              check=check)

    def stats():
        values = dict(line.split() for line in run("ccache", "--print-stats").stdout.splitlines())
        return (int(values["direct_cache_hit"]) + int(values["preprocessed_cache_hit"]),
                int(values["cache_miss"]))

    source = work / "probe.cpp"
    header = work / "value.h"
    obj = work / "probe.o"
    header.write_text("#define VALUE 7\n")
    source.write_text('#include "value.h"\nint main() { return VALUE; }\n')
    compile_args = ("g++", "-c", "probe.cpp", "-o", "probe.o")

    def compile_cached(*flags):
        obj.unlink(missing_ok=True)
        run("ccache", *compile_args, *flags)

    def warm_build(*flags):
        hits, misses = stats()
        compile_cached(*flags)
        assert stats() == (hits, misses + 1), "expected a cold compilation"
        (work / "probe.gcno").unlink(missing_ok=True)
        compile_cached(*flags)
        assert stats() == (hits + 1, misses + 1), "expected a compiler cache hit"
        run("g++", *flags, "probe.o", "-o", "probe")

    run(*compile_args)
    reference = obj.read_bytes()
    warm_build()
    assert obj.read_bytes() == reference
    assert run("./probe", check=False).returncode == 7

    header.write_text("#define VALUE 35\n")
    warm_build()
    assert run("./probe", check=False).returncode == 35

    warm_build("--coverage")
    assert (work / "probe.gcno").is_file()
    assert run("./probe", check=False).returncode == 35
    assert "100.00%" in run("gcov", "probe.cpp").stdout

    source.write_text("int main(int argc, char**) { volatile int x = 2147483647; return x + argc; }\n")
    warm_build("-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-no-pie")
    assert "__asan_init" in run("nm", "probe.o").stdout
    result = subprocess.run(["./probe"], cwd=work, env=env, text=True, capture_output=True)
    assert result.returncode != 0 and "signed integer overflow" in result.stderr, result.stderr


if __name__ == "__main__":
    Path("build").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir="build") as directory:
        check(Path(directory).resolve())
    print("Cached objects, header invalidation, coverage and sanitizer checks passed")
