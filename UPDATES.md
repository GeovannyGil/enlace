# Updates and release builds

Run the launcher from the extracted folder with the peer IPv4 address. Use `iniciar.exe` on Windows, `./iniciar-mac` on Apple Silicon or `./iniciar-mac-intel` on Intel. The Linux launcher runs a network probe.

- On startup the launcher uses system curl and HTTPS to retrieve a platform descriptor from [GitHub Releases](https://github.com/GeovannyGil/enlace/releases/latest). A newer signed engine is downloaded by version tag and verified before use. Only the engine is updated. Your pairing key, local shortcuts and launcher remain in place.
- Append `--offline` to run the newest verified local engine without contacting GitHub.
- Append `--previous` for a single launch of the previous signed engine. Use this on both machines after stopping the running processes. It requires two valid local slots.

Run one instance per folder. The launcher selects the highest valid version across two slots. Interrupted downloads or mismatched binary and signature pairs do not overwrite the current valid slot. The inactive slot may be replaced on the next upgrade. Use a private, writable folder. The launcher checks project signatures independently of OS code signing. Changes to the launcher or its pinned public key require a fresh trusted installation.

The signed descriptor is 128 bytes. The first 64 bytes contain a format marker, version, platform and engine digest. The remaining 64 bytes are a libhydrogen signature. The release signing key must be backed up privately outside the repository. Never distribute it or use the pairing key for signing.

## Maintainers

Publish each tested release through GitHub Releases as the standard delivery channel. Existing installations should update when users reopen their launchers. Keep personal launch scripts, local addresses and pairing keys out of the distribution. Reserve the generic ZIP for first-time installations.

Use Linux with Blood 0.0.27, Clang 19, Zig 0.15.2, Python 3.10+ and a C compiler. Update the three-part version in `motor/package.blood` and the startup banner in `motor/native.c`. Keep the original engine asset names for existing launchers.

```sh
(cd motor && blood check && blood test && blood lint)
python3 tests/burst.py
python3 tests/integration.py
python3 tests/displays.py
python3 tests/typing.py
python3 tests/link.py
python3 tests/updates.py
./scripts/cross.sh
python3 scripts/package.py /private/path/channel.secret
```

Create a draft GitHub release tagged `vX.Y.Z` at the tested commit. Attach the ZIP, SHA256SUMS.txt, four engines and four matching .sig files. The optional dispatch workflow verifies a distribution commit against a supplied manifest digest before attaching files to an existing draft. Verify all ten assets before marking the version latest. Publishing source changes alone does not trigger engine updates.

After publication, check that the latest release points to the tested commit. Compare the public engine downloads and signatures with the local build. Test an upgrade in an isolated folder with a previous launcher and confirm the prior version remains available for rollback.

For an independent channel compile `tools/sign.c` and `motor/vendor/hydrogen.c` together and run the tool with `init /private/path/channel.secret`. Store the public output in `motor/channel.h`, change the repository URL in `motor/update.c` and distribute your own launcher. New keys cannot sign updates for existing installations.
