"""Inject a 24-packet backlog into the real Blood event loop."""
from pathlib import Path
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
