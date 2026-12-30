#!/usr/bin/env bash
# Linux helper used to build the experimental release. Blood 0.0.27,
# Clang 19, Zig 0.15.2. Zig supplies a cross-linker and the platform CRT.
set -euo pipefail
cd "$(dirname "$0")/.."
root="$PWD"
mkdir -p .build dist
export BLOOD_CPU=generic
build_target() {
    local name="$1" triple="$2" entry="$3" stem="$4" work
    work="$(mktemp -d "$root/.build/$name-XXXXXXXX")"
    (cd motor && blood build "$entry" --target "$name" --emit ir -o "$work/ir")
    (
        cd "$work"
        clang --target="$triple" -O2 -Wno-override-module -c ir/*.ll
        local native=("$root/motor/native.c" "$root/motor/update.c" "$root/motor/vendor/hydrogen.c")
        if [[ "$name" == windows-x64 ]]; then
            # LLVM's MSVC objects expect this CRT marker when linked with MinGW.
            echo 'int _fltused;' > crt.c
            zig cc -target x86_64-windows-gnu -O2 -s ./*.o crt.c "${native[@]}" \
                -lws2_32 -lwinmm -lbcrypt -luser32 -ladvapi32 -lntdll -lapi-ms-win-core-synch-l1-2-0 \
                -o "$root/dist/$stem.exe"
        else
            local arch=aarch64 output=$stem-mac
            if [[ "$name" == macos-x64 ]]; then
                arch=x86_64
                output=$stem-mac-intel
            fi
            zig cc -target "$arch-macos.15.0" -O2 -s ./*.o "${native[@]}" \
                -o "$root/dist/$output"
        fi
    )
}
for stem in enlace iniciar; do
    entry=motor.main
    if [[ "$stem" == iniciar ]]; then entry=motor.launch.main; fi
    build_target windows-x64 x86_64-pc-windows-msvc "$entry" "$stem"
    build_target macos-arm64 arm64-apple-macosx15.0 "$entry" "$stem"
    build_target macos-x64 x86_64-apple-macosx15.0 "$entry" "$stem"
    (cd motor && blood build "$entry" --release -o "$root/dist/$stem-linux")
done
