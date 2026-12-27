"""Measure a single Linux CTest run, retaining per-suite results under build/."""
import argparse
import os
from pathlib import Path
import subprocess
import time
import xml.etree.ElementTree as ET


def rss_kib(pid):
    """Sum sampled resident memory of the process tree, including shared pages."""
    proc = Path("/proc") / str(pid)
    try:
        pages = int((proc / "statm").read_text().split()[1])
        children = (proc / f"task/{pid}/children").read_text().split()
    except (OSError, IndexError):
        return 0  # Exited between samples.
    return pages * (os.sysconf("SC_PAGE_SIZE") // 1024) + sum(rss_kib(child) for child in children)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("workers", type=int)
    parser.add_argument("--build", type=Path, default=Path("build"))
    args = parser.parse_args()
    if args.workers < 1:
        parser.error("workers must be positive")
    report = args.build.resolve() / f"ctest-{args.workers}-{time.time_ns()}.xml"
    cmd = ["ctest", "--test-dir", str(args.build), "--parallel", str(args.workers),
           "--output-on-failure", "--no-tests=error", "--output-junit", str(report)]
    start = time.monotonic()
    peak = 0
    with subprocess.Popen(cmd, env=dict(os.environ, QT_QPA_PLATFORM="offscreen")) as run:
        while run.poll() is None:
            peak = max(peak, rss_kib(run.pid))
            time.sleep(0.2)
    elapsed = time.monotonic() - start
    print(f"{args.workers} workers, {elapsed:.1f}s, sampled peak RSS {peak / 1024:.1f} MiB")
    if report.exists():
        results = ET.parse(report).getroot()
        print(f"{results.attrib['tests']} suites, {results.attrib['skipped']} skipped in {report}")
    raise SystemExit(run.returncode)


if __name__ == "__main__":
    main()
