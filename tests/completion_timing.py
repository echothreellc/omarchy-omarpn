"""Report completion latency, including process startup, without a CI time threshold."""
import os
from pathlib import Path
from statistics import median
import subprocess
import sys
from tempfile import TemporaryDirectory
from time import monotonic


def measure(client, env, words, sessions):
    request = ("\0".join([*words, "", ""])).encode()
    times = []
    for _ in range(21):
        start = monotonic()
        result = subprocess.run([client, "--complete-v1", str(len(words) - 1)],
                                input=request, capture_output=True, env=env, timeout=5, check=True)
        times.append(1000 * (monotonic() - start))
        assert not result.stderr
        if words[0] == "--session":
            assert len(result.stdout.splitlines()) == sessions
        else:
            assert result.stdout
    repeated = sorted(times[1:])
    print(f"{client.name} {' '.join(words)} ({sessions} sessions) "
          f"first {times[0]:.1f} ms, median {median(repeated):.1f} ms, p95 {repeated[18]:.1f} ms")


with TemporaryDirectory(dir=Path.cwd()) as tmp:
    home = Path(tmp)
    env = dict(os.environ, HOME=tmp, XDG_STATE_HOME=tmp, XDG_CONFIG_HOME=str(home / "config"))
    for count in (0, 500):
        for i in range(count):
            (home / "omarpn-cli/sessions" / f"project-{i}").mkdir(parents=True)
        for binary in sys.argv[1:]:
            client = Path(binary).resolve()
            measure(client, env, ["--"], count)
            measure(client, env, ["--session", "proj"], count)
            if client.name == "omarpn-cli":
                measure(client, env, ["49", "sq"], count)
