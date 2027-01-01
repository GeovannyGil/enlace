"""Exercise actual Blood + UDP + libhydrogen, swapping only OS input for a fixture."""
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as temp:
    work = Path(temp)
    pkg = work / "motor"
    shutil.copytree(ROOT / "motor", pkg, ignore=shutil.ignore_patterns(".blood", "*.key"))
    src = pkg / "native.c"
    c = src.read_text().split("// Linux runs")[0]
    c += (ROOT / "tests/fake.h").read_text() + "\n#endif\n"
    # Drop the first transition and every fifth datagram. Duplicate the rest.
    send = "send(fd,(const char*)box,(int)(len+EXTRA),0);"
    assert c.count(send) == 1
    c = c.replace(send, """{
            static int sent, lost_transition;
            if (count && !lost_transition++) return;
            if (++sent%%5 == 0) return;
            %s
            %s
        }""" % (send, send))
    src.write_text(c)
    exe = work / "fixture"
    subprocess.run(["blood", "build", "motor.main", "--release", "-o", exe], cwd=pkg, check=True)
    subprocess.run([exe, "keygen"], cwd=work, check=True)
    def run(role):
        return subprocess.Popen([exe, role, "127.0.0.1"], cwd=work, text=True, stdout=subprocess.PIPE)
    win, mac = run("win"), run("mac")
    try:
        a = win.communicate(timeout=5)[0]
        b = mac.communicate(timeout=5)[0]
    finally:
        for proc in (win, mac):
            if proc.poll() is None:
                proc.kill()
                proc.wait()
    print("Windows", a, "macOS", b, sep="\n")
    assert win.returncode == mac.returncode == 0
    def events(log, kind):
        return [x for x in log.splitlines() if x.startswith("inject %d " % kind)]
    assert events(b, 4) == ["inject 4 %d %d" % x for x in
        [(55,1),(8,1),(8,0),(55,0),(58,1),(49,1),(49,0),(58,0),
         (58,1),(58,0),(55,1),(48,1),(48,0),(56,1),(48,1),(48,0),(56,0),(55,0),
         (55,1),(55,0),(58,1),(49,1),(49,0),(58,0),
         (56,1),(58,1),(58,0),(55,1),(46,1),(46,0),(55,0),(56,0),
         (58,1),(51,1),(51,1),(51,0),(58,0),
         (55,1),(56,1),(55,0),(58,1),(124,1),(124,0),(56,0),(58,0),
         (60,1),(55,1),(123,1),(123,0),(55,0),(60,0)]]
    assert [line for line in b.splitlines() if line.startswith("repeat ")] == ["repeat 51"]
    assert events(b,5) == ["inject 5 1 1","inject 5 1 0"]
    assert "inject 2 1391 479" in b
    assert events(b,3) == ["inject 3 0 120"]
    assert events(a,3) == ["inject 3 -12 42"]
    assert events(a,4) == ["inject 4 %d %d" % x for x in
        [(91,1),(32,1),(32,0),(91,0),
         (160,1),(162,1),(37,1),(37,0),(160,0),(162,0),
         (162,1),(160,1),(162,0),(164,1),(77,1),(77,0),(160,0),(164,0),
         (162,1),(162,0)]]
    import re
    def report(log, name):
        line = next(x for x in log.splitlines() if x.startswith(name + " | key_downs="))
        return {k:int(v) for k,v in re.findall(r"(\w+)=(\d+)", line)}
    tx, rx = report(a, "ENLACE TX"), report(b, "ENLACE KEYS")
    count = sum(line.endswith(" 1") for line in events(b,4))
    assert tx["key_downs"] == tx["acked"] == rx["key_downs"] == count
    assert tx["ack_max_us"] >= tx["ack_mean_us"] > 0
    assert rx["timed"] > 0 and "post_max_us" in rx
    assert "ingress_12ms=" in b and "feedback=" not in b
    assert any(int(n)>0 for n in re.findall(r"timestamps=(\d+)", b)), b
    assert "500 ms" in a and "capture 0" in a and "capture 0" in b
    assert a.count("capture 1") == a.count("capture 0") == 3
    print("OK. Seam reversal, F12, bidirectional input, packet loss, duplicates and disconnect recovery.")
