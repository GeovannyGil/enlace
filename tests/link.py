"""Run the full idle link check on loopback with synthetic screen transitions."""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    pkg = work / "motor"
    shutil.copytree(root / "motor", pkg, ignore=shutil.ignore_patterns(".blood", "*.key"))
    src = pkg / "native.c"
    fixture = (root / "tests/fake.h").read_text().split("static void system_wait")[0]
    fixture += """
static void system_wait(int us) {
    struct pollfd p={fd,POLLIN,0};
    poll(&p,1,(us+999)/1000);
    if(!live) return;
    int ms=(int)((el_now()-start_us)/1000);
    if(role_id==1 && !step && ms>=100) { step++; enqueue(1,540,0); }
    if(role_id==1 && step==1 && ms>=10300) { step++; enqueue(6,540,0); }
    if(ms>=22800) done=1;
}
#endif
"""
    src.write_text(src.read_text().split("// Linux runs")[0] + fixture)
    exe = work / "test"
    subprocess.run(["blood","build","motor.main","--release","-o",exe], cwd=pkg, check=True)
    subprocess.run([exe,"keygen"], cwd=work, check=True)
    peers = [subprocess.Popen([exe,r,"127.0.0.1"], cwd=work, text=True, stdout=subprocess.PIPE)
             for r in ("win","mac")]
    try:
        win, mac = [p.communicate(timeout=30)[0] for p in peers]
    finally:
        for proc in peers:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
    print(win, mac, sep="\n")
    assert all(p.returncode == 0 for p in peers)
    assert win.count("Network check finished") == mac.count("ENLACE LINK") == 1
    assert mac.count("inject ") == 1 and "inject 2 1431 449" in mac
    assert "inject " not in win
    fields = {k:int(v) for k,v in re.findall(r"((?:slow|fast)_\w+)=(\d+)",mac)}
    assert fields["fast_samples"] > 2*fields["slow_samples"] > 500, fields
    assert fields["fast_stamps"] > 0 and fields["slow_stamps"] > 0, fields
    print("OK. Two distinct idle rates, no probe input, one report.")
