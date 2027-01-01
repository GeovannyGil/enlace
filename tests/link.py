"""Run the full idle link check on loopback with synthetic screen transitions."""
from pathlib import Path
import re
import os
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
    if(getenv("AUTO_TEST")) {
        if(ms>=25900) done=1;
        return;
    }
    if(role_id==1 && !step && ms>=100) { step++; enqueue(1,540,0); }
    if(role_id==1 && step==1 && ms>=10300) { step++; enqueue(6,540,0); }
    // Hold the Mac receiver while Windows is still sending.
    if(role_id==2 && !step && ms>=12000) { step++; usleep(81000); }
    if(ms>=35300) done=1;
}
#endif
"""
    # Delay three sends after their timestamps during the adaptive phase.
    # The same worker makes the following sender gaps visible as well.
    native = src.read_text().split("// Linux runs")[0]
    send = "send_packet(box,len);"
    assert native.count(send) == 1
    native = native.replace("void el_send(", "static int role_id; static uint64_t start_us;\nvoid el_send(")
    src.write_text(native.replace(send, """{
            static int stalls;
            if (role_id==1 && live && !getenv("AUTO_TEST") && stalls<3 &&
                el_now()-start_us>=17500000+110000*stalls) {
                stalls++;
                usleep(68000);
            }
            %s
        }""" % send) + fixture)
    exe = work / "test"
    subprocess.run(["blood","build","motor.main","--release","-o",exe], cwd=pkg, check=True)
    subprocess.run([exe,"keygen"], cwd=work, check=True)
    peers = [subprocess.Popen([exe,r,"127.0.0.1"], cwd=work, text=True, stdout=subprocess.PIPE)
             for r in ("win","mac")]
    try:
        win, mac = [p.communicate(timeout=43)[0] for p in peers]
    finally:
        for proc in peers:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
    print(win, mac, sep="\n")
    assert all(p.returncode == 0 for p in peers)
    assert win.count("Network check finished") == 1 and mac.count("ENLACE FLOW") == 2
    assert mac.count("inject ") == 1 and "inject 2 1431 449" in mac
    assert "inject " not in win
    modes = {}
    for mode, line in re.findall(r"ENLACE FLOW \| mode=(\w+) (.*)", mac):
        fields = {k:int(v) for k,v in re.findall(r"(\w+)=(\d+)", line)}
        assert 11500 < fields["duration_ms"] < 12500
        assert fields["updates"] > 500 and fields["stamps"] > 0
        assert sum(fields[k] for k in ("before_socket","after_socket","mixed","unknown")) == fields["gaps_50ms"]
        modes[mode] = fields
    assert modes["fixed"]["pace_requests"] == 0
    assert modes["fixed"]["after_socket"] >= 1
    assert modes["fixed"]["after_ms"] >= 65
    assert modes["adaptive"]["before_socket"] >= 3
    assert modes["adaptive"]["before_ms"] >= 170
    assert modes["adaptive"]["pace_requests"] > 0
    assert modes["adaptive"]["gaps_50ms"] >= 3
    assert modes["adaptive"]["stale_ms"] >= 145
    assert modes["adaptive"]["source_50ms"] >= 3
    assert modes["adaptive"]["ingress_50ms"] >= 3
    print("OK. Matched windows, induced stalls, adaptive response and no probe input.")

    def check_rtt(log):
        line = next(x for x in log.splitlines() if x.startswith("ENLACE RTT |"))
        r = {k:int(v) for k,v in re.findall(r"(\w+)=(\d+)", line)}
        assert 100 < r["samples"] <= 481 and r["pending"] <= 1
        assert 0 < r["p50_us"] <= r["p95_us"] <= r["p99_us"] <= r["max_us"]
        return r
    check_rtt(mac)
    peers = [subprocess.Popen([exe,r,"127.0.0.1"], cwd=work, text=True,
                              env={**os.environ, "AUTO_TEST":"1"}, stdout=subprocess.PIPE)
             for r in ("win","mac")]
    try:
        win, mac = [p.communicate(timeout=32)[0] for p in peers]
    finally:
        for proc in peers:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
    print(win, mac, sep="\n")
    assert all(p.returncode == 0 for p in peers)
    assert win.count("Network check finished") == 1 and mac.count("ENLACE FLOW") == 2
    assert "inject " not in win+mac and "capture " not in win+mac
    check_rtt(mac)
    print("OK. Automatic idle comparison and RTT percentiles without user input.")
