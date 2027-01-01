#!/usr/bin/env bash
# Run the complete Linux suite without physical input devices or a real pairing key.
set -euo pipefail
cd "$(dirname "$0")/.."
(cd motor && blood check && blood test && blood lint)
for suite in startup latency burst integration displays typing link updates; do
    printf '\nRunning %s\n' "$suite"
    python3 "tests/$suite.py"
done
