"""Test two stacked desktops over real loopback UDP without capturing user input."""
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
fixture = r"""
#include <assert.h>
static int role_id,step;
static uint64_t started;
static int system_init(int role) {
    role_id=role;
    if(role==1) {
        // Primary ultrawide above a narrower centered secondary.
        assert(add_display(0,0,3440,1440));
        assert(add_display(760,1440,1920,1080));
    } else {
        // The MacBook is primary, below an external display with a negative origin.
        assert(add_display(0,0,1440,900));
        assert(add_display(-560,-1440,2560,1440));
    }
    assert(finish_desktop(role==1));
    assert(display_count==2 && seam_at(1439)==&screens[0] && seam_at(1440)==&screens[1]);
    return 1;
}
int32_t el_start(void) { live=1; started=el_now(); return 1; }
static void system_capture(int on,int y) {
    if(on) return;
    const Display *d=park_display(&y);
    printf("park %d %d\n",desktop_x+d->x+(role_id==1?10:d->w-11),desktop_y+y);
}
static void system_inject(int kind,int a,int b) {
    assert(kind==2);
    printf("point %d %d\n",desktop_x+a,desktop_y+b);
}
static void system_stop(void) {}
static void system_wait(int us) {
    struct pollfd p={fd,POLLIN,0};
    poll(&p,1,(us+999)/1000);
    if(!live) return;
    int ms=(int)((el_now()-started)/1000);
    static const Input win[]={
        {1,1340,0},{2,0,200},{2,-100,0},{2,140,0},
        {1,2519,0},{2,-700,-1100},{6,0,0}
    };
    static const Input mac[]={
        {1,1439,0},{2,100,1},{2,1100,0},{2,-1300,0},
        {1,2339,0},{2,700,-1200},{6,0,0}
    };
    if(step<7 && ms>=(role_id==1?100:650)+step*60) {
        Input e=(role_id==1?win:mac)[step++];
        enqueue(e.kind,e.a,e.b);
    }
    if(ms>1200) done=1;
}
#endif
"""
with tempfile.TemporaryDirectory() as temp:
    work = Path(temp)
    pkg = work / "motor"
    shutil.copytree(ROOT / "motor", pkg, ignore=shutil.ignore_patterns(".blood","*.key"))
    src = pkg / "native.c"
    native = src.read_text().split("// Linux runs")[0]
    send = "send(fd,(const char*)box,(int)(len+EXTRA),0);"
    assert native.count(send) == 1
    # Exercise loss of the initial layout and duplicate delivery on retry.
    src.write_text(native.replace(send, "{ static int first=1; if(first) { first=0; return; } "
                                  + send + send + " }") + fixture)
    exe = work / "test"
    subprocess.run(["blood","build","motor.main","--release","-o",exe], cwd=pkg, check=True)
    subprocess.run([exe,"keygen"], cwd=work, check=True)
    peers = [subprocess.Popen([exe,r,"127.0.0.1"], cwd=work, text=True, stdout=subprocess.PIPE)
             for r in ("win","mac")]
    try:
        win, mac = [p.communicate(timeout=5)[0] for p in peers]
    finally:
        for proc in peers:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
    print(win, mac, sep="\n")
    assert all(p.returncode == 0 for p in peers)
    def lines(log, name):
        return [x for x in log.splitlines() if x.startswith(name)]
    assert lines(mac,"point") == ["point 1991 -100", "point 1439 100", "point 1339 100",
                                  "point 1431 899", "point 731 -201"]
    assert lines(win,"point") == ["point 8 1439", "point 760 1440", "point 1860 1440",
                                  "point 768 2519", "point 1468 1319"]
    assert lines(win,"park") == ["park 770 1560","park 10 1239"]
    assert lines(mac,"park") == ["park 1429 0","park 1989 -121"]
    print("OK. Top and bottom pairs, negative origins, vertical crossings, edge return and F12.")
