"""Package signed engines for GitHub Releases from an explicit allowlist."""
import hashlib
from pathlib import Path
import re
import subprocess
import sys
import zipfile

root = Path(__file__).resolve().parents[1]
dist = root / "dist"
if len(sys.argv) != 2:
    raise SystemExit("Usage: python3 scripts/package.py /private/path/channel.secret")
key = Path(sys.argv[1]).resolve()
if key.is_relative_to(root):
    raise SystemExit("Keep the release signing key outside the checkout")
version = re.search(r'version: "([0-9.]+)"', (root/"motor/package.blood").read_text())[1]
major, minor, patch = map(int, version.split("."))
assert max(major,minor,patch) < 1000
number = str(major*1000000+minor*1000+patch)
signer = root/".build/sign"
signer.parent.mkdir(exist_ok=True)
subprocess.run(["cc","-O2","-DENLACE_RELEASE","tools/sign.c","motor/vendor/hydrogen.c","-o",signer],cwd=root,check=True)
files = [root/name for name in (".gitignore","README.md","ACTUALIZACIONES.md","DISENO.md","LICENSE","motor/vendor/LICENSE",
    "licencias/zig.txt","licencias/mingw.txt","licencias/blood/LICENSE","licencias/blood/THIRD-PARTY-NOTICES.md","licencias/blood/UNICODE-LICENSE.txt")]
sums=[]
for suffix in [".exe","-mac","-mac-intel","-linux"]:
    engine = dist/("enlace"+suffix)
    signature = dist/(engine.name+".sig")
    signature.write_bytes(subprocess.check_output([signer,"sign",key,number,engine.name,engine]))
    assert signature.stat().st_size == 128
    files.extend([engine,signature,dist/("iniciar"+suffix)])
for p in files:
    if p.parent == dist:
        sums.append(hashlib.sha256(p.read_bytes()).hexdigest()+"  "+p.name)
manifest=dist/"SHA256SUMS.txt"
manifest.write_text("\n".join(sums)+"\n")
files.append(manifest)
output=dist/f"Enlace-{version}.zip"
with zipfile.ZipFile(output,"w",compression=zipfile.ZIP_DEFLATED) as archive:
    for p in files:
        if p.is_symlink() or p.suffix in (".secret",".key"): raise ValueError(p)
        name=p.name if p.parent == dist else str(p.relative_to(root))
        archive.write(p,f"Enlace-{version}/{name}")
with zipfile.ZipFile(output) as archive:
    assert archive.testzip() is None
print(output)
