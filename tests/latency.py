"""Synthetic input to simulated posting latency over encrypted Linux loopback.

Both processes read the same monotonic clock. No physical devices or user data.
"""
from pathlib import Path
import math
import os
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
static int system_init(int role) {
    role_id=role;
    scenario=atoi(getenv("ENLACE_TEST_SCENARIO"));
    return 1;
}
int32_t el_start(void) { live=1; started=el_now(); return 1; }
static void system_stop(void) {
    for(int kind=0;kind<3;kind++)
        for(int i=0;i<512;i++) if(events[kind][i])
            printf("sample %d %d %" PRIu64 "\n",kind,i,events[kind][i]);
}
static void system_capture(int on,int y) {}
static void system_inject(int kind,int a,int b) {
    if(kind==2 && a<1911) stamp(0,1910-a);
    if(kind==4) {
        assert(a==0 && b==(counts[1]==counts[2]));
        int k=b?1:2;
        stamp(k,counts[k]++);
    }
}
static void system_wait(int us) {
    struct pollfd p={fd,POLLIN,0};
    poll(&p,1,(us+999)/1000);
    if(!live) return;
    uint64_t elapsed=el_now()-started;
    if(role_id==1) {
        if(!step && elapsed>=50000) { enqueue(1,500,0); step++; }
        if(step>0 && step<=500 && elapsed>=100000+step*5000) {
            if(scenario>=2 && step%100==70 && step<400) {
                static const uint64_t durations[]={85000,100000,120000,405000};
                hold_start=el_now();
                hold_until=hold_start+durations[step/100];
            }
            stamp(0,step-1);
            enqueue(2,-1,0);
            int stride=scenario?10:1;
            if(step%stride==0) {
                int down=(step/stride)%2;
                int kind=down ? 1 : 2;
                stamp(kind,counts[kind]++);
                enqueue(4,65,down);
            }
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
            key = int(kind), int(index)
            assert key not in output
            output[key] = int(timestamp)
    return output

def recovery(log, sent, posted):
    # A superseded motion update counts as recovered when the receiver
    # reaches or passes the last position generated before the link reopened.
    resumes = [list(map(int,line.split()[1:])) for line in log.splitlines()
               if line.startswith("resume ")]
    assert [row[0] for row in resumes] == [85000,100000,120000,405000]
    for requested, start, end, held in resumes:
        assert held and end-start>=requested
        target = max(i for (k,i),t in sent.items() if k==0 and t<end)
        pointer = min(t for (k,i),t in posted.items() if k==0 and i>=target)
        keyboard = max(posted[k] for k,t in sent.items() if k[0]!=0 and start<=t<end)
        assert pointer>=end and keyboard>=end
        print(f"  stall_ms={requested//1000} actual_us={end-start} packets={held} "
              f"motion_catchup_us={pointer-end} key_catchup_us={keyboard-end}")

with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    pkg = work / "motor"
    shutil.copytree(root/"motor",pkg,ignore=shutil.ignore_patterns(".blood","*.key"))
    src = pkg/"native.c"
    body = src.read_text().split("// Linux runs")[0].replace("40310+","40320+")
    assert body.count("send_packet(box,len);")==1
    body = body.replace("send_packet(box,len);","stall_send(box,len);")
    body = body.replace("void el_send(",(root/"tests/stall.h").read_text()+"\nvoid el_send(")
    src.write_text(body+fixture)
    exe = work/"fixture"
    subprocess.run(["blood","build","motor.main","--release","-o",exe],cwd=pkg,check=True)
    subprocess.run([exe,"keygen"],cwd=work,check=True)
    for run, scenario in enumerate([0,0,0,1,2,3],1):
        env = {**os.environ, "ENLACE_TEST_SCENARIO":str(scenario), "ENLACE_SMOOTH":"0"}
        mode = ["rapid","baseline","burst","loss"][scenario]
        with (work/"win.txt").open("w+") as w, (work/"mac.txt").open("w+") as m:
            peers = [subprocess.Popen([exe,role,"127.0.0.1"],cwd=work,stdout=file,env=env)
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
            win, mac = w.read(), m.read()
            sent, posted = samples(win), samples(mac)
        expected_keys = 50 if scenario else 500
        assert len(sent)==500+expected_keys and set(posted)<=set(sent), (win[:600],mac[:600])
        assert (0,499) in posted and "No response" not in win+mac
        print(f"run={run} mode={mode}")
        for name, kinds in [("motion",(0,)), ("keyboard",(1,2))]:
            times = sorted(posted[k]-sent[k] for k in posted if k[0] in kinds)
            assert times and times[0]>=0
            expected = 500 if name=="motion" else expected_keys
            if name=="keyboard":
                assert len(times)==expected
            quantiles = [times[math.ceil(len(times)*q/100)-1] for q in [50,95,99]]
            print(f"  {name} posted={len(times)}/{expected} p50_us={quantiles[0]} "
                  f"p95_us={quantiles[1]} p99_us={quantiles[2]} max_us={times[-1]} "
                  f"over_50ms={sum(t>=50000 for t in times)}")
        # Pointer positions may be coalesced. A fast p99 for the remaining
        # positions can hide a freeze, so also measure actual delivery gaps.
        updates = [posted[k] for k in sorted(posted) if k[0]==0]
        gaps = [b-a for a,b in zip(updates,updates[1:])]
        assert min(gaps)>=0
        print(f"  motion_gaps_50ms={sum(dt>=50000 for dt in gaps)} worst_gap_us={max(gaps)}")
        if scenario>=2:
            assert sum(dt>=50000 for dt in gaps)>=4
            recovery(win, sent, posted)
