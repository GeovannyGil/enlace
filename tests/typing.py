"""Inject separate timing faults through simulated OS adapters over loopback."""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
fixture = r"""
static int system_init(int role) { role_id=role; return 1; }
int32_t el_start(void) { live=1; started=el_now(); return 1; }
static void system_stop(void) {}
static void system_capture(int on,int y) {}
static void system_inject(int kind,int a,int b) {
    static int calls;
    if(kind==4 && b && ++calls==1) usleep(18000);
}
static void system_wait(int us) {
    struct pollfd p={fd,POLLIN,0};
    poll(&p,1,(us+999)/1000);
    if(!live) return;
    int ms=(int)((el_now()-started)/1000);
    static int step;
    if(role_id==1) {
        if(!step && ms>=100) { enqueue(1,400,0); step++; }
        if(step==1 && ms>=200) {
            // A delayed OS input queue, then a slow posting call on the peer.
            enqueue(4,65,1); usleep(60000); step++;
        }
        if(step==2 && ms>=350) { enqueue(4,65,0); step++; }
        if(step==3 && ms>=550) { enqueue(4,65,1); step++; }
        if(step==4 && ms>=750) { enqueue(4,65,0); step++; }
        if(step==5 && ms>=950) { delay_send=1; enqueue(4,65,1); step++; }
        if(step==6 && ms>=1150) { enqueue(4,65,0); step++; }
        if(step==7 && ms>=1250) { enqueue(6,0,0); step++; }
    } else if(!step && ms>=480) {
        // Leave the second key in the kernel receive queue for about 90 ms.
        step++; usleep(160000);
    }
    if(ms>=1500) done=1;
}
#endif
"""
with tempfile.TemporaryDirectory() as temp:
    work = Path(temp)
    pkg = work / "motor"
    shutil.copytree(root/"motor",pkg,ignore=shutil.ignore_patterns(".blood","*.key"))
    src = pkg/"native.c"
    body = src.read_text().split("// Linux runs")[0]
    send = "send(fd,(const char*)box,(int)(len+EXTRA),0);"
    assert body.count(send)==1
    body = body.replace("void el_send(", "static int role_id,delay_send; static uint64_t started;\nvoid el_send(")
    # Hold the third key after forming its send timestamp but before socket arrival.
    body = body.replace(send, "{ if(delay_send && count) { delay_send=0; usleep(75000); } "+send+" }")
    src.write_text(body+fixture)
    exe = work/"fixture"
    subprocess.run(["blood","build","motor.main","--release","-o",exe],cwd=pkg,check=True)
    subprocess.run([exe,"keygen"],cwd=work,check=True)
    peers = [subprocess.Popen([exe,role,"127.0.0.1"],cwd=work,text=True,stdout=subprocess.PIPE)
             for role in ("win","mac")]
    try:
        win,mac = [peer.communicate(timeout=6)[0] for peer in peers]
    finally:
        for peer in peers:
            if peer.poll() is None:
                peer.kill()
                peer.wait()
    assert all(p.returncode==0 for p in peers)
    def report(log,name):
        line = next(s for s in log.splitlines() if s.startswith("ENLACE "+name+" |"))
        print(line)
        return {k:int(v) for k,v in re.findall(r"(\w+)=(\d+)",line)}
    tx = report(win,"TX")
    keys = report(mac,"KEYS")
    assert tx["key_downs"]==tx["acked"]==keys["key_downs"]==keys["timed"]==3
    assert tx["input_queue_max_us"]>=55000 and tx["send_max_us"]>=70000
    assert tx["ack_50ms"]>=2 and tx["loop_25ms"]>=2
    assert keys["post_max_us"]>=15000 and keys["queue_max_us"]>=45000
    assert keys["extra_25ms"]==1 and keys["extra_max_us"]>=65000
    print("OK. Separated sender queue, late arrival, receiver queue and posting costs.")
