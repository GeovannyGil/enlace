"""Linux end-to-end launcher test. Simulated GitHub, isolated signing key."""
from pathlib import Path
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as temp:
    work = Path(temp)
    pkg = work / "motor"
    shutil.copytree(root / "motor", pkg, ignore=shutil.ignore_patterns(".blood", "*.key"))
    sign, launcher = work/"sign", work/"launcher"
    subprocess.run(["cc","-O2",root/"tools/sign.c",pkg/"vendor/hydrogen.c","-o",sign],check=True)
    secret = work/"fixture.secret"
    (pkg/"channel.h").write_bytes(subprocess.check_output([sign,"init",secret]))
    # Use a local command in this test build only. Production always uses system curl.
    fetch = work/"fixture-fetch"
    fetch.write_text("""#!/bin/sh
for arg do
    prev=$last
    last=$arg
done
case "$last" in
    https://github.com/GeovannyGil/enlace/releases/latest/download/enlace-linux.sig) cp remote.sig "$prev";;
    https://github.com/GeovannyGil/enlace/releases/download/v*/enlace-linux) cp remote.bin "$prev";;
    *) exit 1;;
esac
""")
    fetch.chmod(0o700)
    src = pkg/"update.c"
    src.write_text(src.read_text().replace('/usr/bin/curl',str(fetch)))
    subprocess.run(["blood","build","motor.launch.main","--release","-o",launcher],cwd=pkg,check=True)
    def release(path,version,target="enlace-linux"):
        f=work/path
        f.write_text(f"#!/bin/sh\necho launched-{version} $1 $2\n")
        f.chmod(0o700)
        sig=subprocess.check_output([sign,"sign",secret,str(version),target,f])
        (work/("remote.sig" if path=="remote.bin" else path+".sig")).write_bytes(sig)
    def expect(version,*flags):
        out=subprocess.check_output([launcher,"127.0.0.1",*flags],cwd=work,text=True,timeout=5)
        assert f"launched-{version} probe 127.0.0.1" in out, out
        assert (work/"enlace.key").read_bytes()==b"LOCAL ONLY"
        assert not list(work.glob(".enlace-update-*"))
    (work/"enlace.key").write_bytes(b"LOCAL ONLY")
    release("enlace-linux",3000)
    expect(3000,"--offline")
    release("remote.bin",3001)
    expect(3001)
    expect(3000,"--previous")
    release("remote.bin",3002)
    (work/"remote.bin").write_bytes(b"truncated")
    expect(3001)
    release("remote.bin",3003,"enlace.exe")
    expect(3001)
    release("remote.bin",3004)
    (work/"remote.sig").write_bytes(b"X"*128)
    expect(3001)
    release("remote.bin",3000)
    expect(3001)
    release("remote.bin",3005)
    expect(3005)
    expect(3001,"--previous")
    (work/"enlace-linux").write_bytes(b"damaged")
    expect(3001,"--offline")
    print("OK. Signed upgrades, rollback, offline mode, key preservation and rejected invalid assets.")
