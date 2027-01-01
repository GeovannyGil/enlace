"""Start the real transport in either order with two Windows screens and one Mac."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import time
import re
import os

root = Path(__file__).resolve().parents[1]
fixture = r"""
#include <assert.h>
static int role_id,step;
static uint64_t started;
static int system_init(int role) {
    role_id=role;
    if(role==1) {
        assert(add_display(0,0,3440,1440));
        assert(add_display(760,1440,1920,1080));
    } else {
        assert(add_display(0,0,1800,1169));
    }
    assert(finish_desktop(role==1));
    return 1;
}
int32_t el_start(void) { live=1; started=el_now(); return 1; }
static void system_capture(int on,int y) {}
static void system_inject(int kind,int a,int b) {
    assert(kind==2);
    printf("point %d %d\n",a,b);
}
static void system_stop(void) {}
static void system_wait(int us) {
    struct pollfd p={fd,POLLIN,0};
    poll(&p,1,(us+999)/1000);
    if(!live) return;
    int ms=(int)((el_now()-started)/1000);
    if(role_id==1 && step<4 && ms>=100+100*step) {
        enqueue(step%2 ? 6 : 1,step==2 ? 2519 : 0,0);
        step++;
    }
    if(ms>600) done=1;
}
#endif
"""
with tempfile.TemporaryDirectory() as temp:
    work = Path(temp)
    pkg = work / "motor"
    shutil.copytree(root / "motor", pkg, ignore=shutil.ignore_patterns(".blood", "*.key"))
    src = pkg / "native.c"
    src.write_text(src.read_text().split("// Linux runs")[0] + fixture)
    exe = work / "startup"
    subprocess.run(["blood","build","motor.main","--release","-o",exe], cwd=pkg, check=True)
    subprocess.run([exe,"keygen"], cwd=work, check=True)

    def launch(role, folder=work):
        return subprocess.Popen([exe, role, "127.0.0.1"], cwd=folder, text=True,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT)

    for first, second in [("win","mac"), ("mac","win")]:
        with launch(first) as a:
            delay = 61 if first=="mac" and os.getenv("ENLACE_LONG_TEST") else 0.4
            time.sleep(delay)
            with launch(second) as b:
                try:
                    logs = {first:a.communicate(timeout=4)[0], second:b.communicate(timeout=4)[0]}
                finally:
                    for proc in (a,b):
                        if proc.poll() is None:
                            proc.kill()
        if delay > 60:
            assert "No packets from the configured peer" in logs[first]
            assert "Still waiting" in logs[first]
        for role, port, other in [("win",40311,40312), ("mac",40312,40311)]:
            assert f"local=127.0.0.1:{port} peer=127.0.0.1:{other}" in logs[role]
        print(f"Connected with {first} first after {delay}s", flush=True)
        assert a.returncode == b.returncode == 0
        assert all(" connected." in log for log in logs.values())
        assert [line for line in logs["mac"].splitlines() if line.startswith("point ")] == [
            "point 1791 0", "point 1791 1168"]

    other = work / "other"
    other.mkdir()
    subprocess.run([exe,"keygen"],cwd=other,check=True)
    with launch("mac") as a, launch("win",other) as b:
        try:
            time.sleep(5.6)
            assert a.poll() is None and b.poll() is None
            conflict = subprocess.run([exe,"mac","127.0.0.1"],cwd=work,
                                      text=True,capture_output=True,timeout=2)
            assert "Cannot bind UDP port 40312" in conflict.stderr
        finally:
            for proc in (a,b):
                if proc.poll() is None:
                    proc.terminate()
        for proc in (a,b):
            log = proc.communicate(timeout=2)[0]
            assert re.search(r"received=[1-9]\d* authenticated=0",log),log
            assert "none authenticated" in log and " connected." not in log
            assert "point " not in log and "Remote control active" not in log
    print("OK. Staggered launches, unequal displays, mismatched keys and duplicate instances.")
