"""Synthetic input to simulated posting latency over encrypted Linux loopback.

Both processes read the same monotonic clock. No physical devices or user data.
"""
from pathlib import Path
import math
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
fixture = r"""
static int role_id,step;
static uint64_t started,events[3][512];
static int counts[3];
static void stamp(int kind,int idx) {
    if(idx>=0 && idx<512) events[kind][idx]=el_now();
}
static int system_init(int role) { role_id=role; return 1; }
int32_t el_start(void) { live=1; started=el_now(); return 1; }
static void system_stop(void) {
    for(int kind=0;kind<3;kind++)
        for(int i=0;i<512;i++) if(events[kind][i])
            printf("sample %d %d %" PRIu64 "\n",kind,i,events[kind][i]);
}
static void system_capture(int on,int y) {}
static void system_inject(int kind,int a,int b) {
    if(kind==2 && a<1911) stamp(0,1910-a);
    if(kind==4) { int k=b?1:2; stamp(k,counts[k]++); }
}
static void system_wait(int us) {
    struct pollfd p={fd,POLLIN,0};
    poll(&p,1,(us+999)/1000);
    if(!live) return;
    uint64_t elapsed=el_now()-started;
    if(role_id==1) {
        if(!step && elapsed>=50000) { enqueue(1,500,0); step++; }
        if(step>0 && step<=500 && elapsed>=100000+step*5000) {
            stamp(0,step-1);
            enqueue(2,-1,0);
            int kind=step%2 ? 1 : 2;
            stamp(kind,counts[kind]++);
            enqueue(4,65,step%2);
            step++;
        }
        if(step==501 && elapsed>=2750000) { enqueue(6,0,0); step++; }
    }
    if(elapsed>3000000) done=1;
}
#endif
"""

def samples(log):
    output = {}
    for line in log.splitlines():
        if line.startswith("sample "):
            _, kind, index, timestamp = line.split()
            output[(int(kind), int(index))] = int(timestamp)
    return output

with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    pkg = work / "motor"
    shutil.copytree(root/"motor",pkg,ignore=shutil.ignore_patterns(".blood","*.key"))
    src = pkg/"native.c"
    src.write_text(src.read_text().split("// Linux runs")[0].replace("40310+","40320+")+fixture)
    exe = work/"fixture"
    subprocess.run(["blood","build","motor.main","--release","-o",exe],cwd=pkg,check=True)
    subprocess.run([exe,"keygen"],cwd=work,check=True)
    for run in range(3):
        with (work/"win.txt").open("w+") as w, (work/"mac.txt").open("w+") as m:
            peers = [subprocess.Popen([exe,role,"127.0.0.1"],cwd=work,stdout=file)
                     for role,file in [("win",w), ("mac",m)]]
            try:
                for proc in peers:
                    assert proc.wait(timeout=6)==0
            finally:
                for proc in peers:
                    if proc.poll() is None:
                        proc.kill()
                        proc.wait()
            w.seek(0)
            m.seek(0)
            sent, posted = samples(w.read()), samples(m.read())
        assert len(sent)==1000 and set(posted)<=set(sent)
        for name, kinds in [("motion",(0,)), ("keyboard",(1,2))]:
            times = sorted(posted[k]-sent[k] for k in posted if k[0] in kinds)
            assert times and times[0]>=0
            if name=="keyboard":
                assert len(times)==500
            quantiles = [times[math.ceil(len(times)*q/100)-1] for q in [50,95,99]]
            print(f"run={run+1} {name} posted={len(times)}/500 p50_us={quantiles[0]} "
                  f"p95_us={quantiles[1]} p99_us={quantiles[2]} max_us={times[-1]} "
                  f"over_50ms={sum(t>=50000 for t in times)}")
