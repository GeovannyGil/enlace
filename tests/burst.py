"""Inject a 24-packet backlog into the real Blood event loop."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as temp:
    pkg = Path(temp) / "motor"
    shutil.copytree(root / "motor", pkg, ignore=shutil.ignore_patterns(".blood", "*.key"))
    shutil.copyfile(root / "tests/burst.c", pkg / "native.c")
    exe = Path(temp) / "burst"
    subprocess.run(["blood", "build", "motor.main", "--release", "-o", exe], cwd=pkg, check=True)
    log = subprocess.check_output([exe, "mac", "127.0.0.1"], cwd=pkg, text=True, timeout=5)
    print(log)
    assert log.splitlines() == [
        "event 2 101 80",
        "event 2 108 80", "event 5 1 1",
        "event 2 112 80", "event 5 1 0",
        "event 2 125 80",
        "burst=24 delayed=1 excess=23000",
    ]

    jitter = subprocess.check_output([exe, "mac", "127.0.0.1"], cwd=pkg, text=True, timeout=5,
                                     env={**os.environ, "TEST_JITTER": "1"})
    print(jitter)
    assert jitter.splitlines() == [
        "event 2 101 80",
        "event 2 116 80", "event 2 124 80", "event 2 132 80",
        "event 2 147 80", "event 2 155 80", "event 2 163 80",
        "event 2 178 80", "event 2 186 80", "event 2 194 80",
        "batch=31 peak=127351 over25=3 over50=2 requests=0 smoothed=3 settled=3",
    ]

    cut = subprocess.check_output([exe, "mac", "127.0.0.1"], cwd=pkg, text=True, timeout=5,
                                  env={**os.environ, "TEST_JITTER": "1", "INTERRUPT": "1"})
    print(cut)
    assert cut.splitlines() == [
        "event 2 101 80", "event 2 116 80", "event 2 133 80", "event 5 1 1",
        "event 2 135 80", "event 5 1 0", "event 2 163 80", "event 2 194 80",
        "batch=31 peak=127351 over25=2 over50=2 requests=0 smoothed=1 settled=0",
    ]

    direct = subprocess.check_output([exe, "mac", "127.0.0.1"], cwd=pkg, text=True, timeout=5,
                                     env={**os.environ, "TEST_JITTER": "1", "DIRECT": "1"})
    assert direct.splitlines() == [
        "event 2 101 80", "event 2 132 80", "event 2 163 80", "event 2 194 80",
        "batch=31 peak=127351 over25=3 over50=2 requests=0 smoothed=0 settled=0",
    ]
    print("OK. Direct delivery and opt-in recovery preserve final positions.")
