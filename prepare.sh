#!/usr/bin/env bash
# Source-only reference: no local AtomicInt64 patch, no EXP21 delta.
set -euo pipefail
repo=$(cd -- "$(dirname -- "$0")" && pwd)
base=a2307d8adfda9deafc7bd42ea0d915fb52edc094
out=${1:?Usage: bash prepare.sh NEW_OUTPUT_DIRECTORY}
mkdir -- "$out" # Fail rather than replacing a checkout.
out=$(cd -- "$out" && pwd)
curl --fail --location --silent --show-error --retry 2 \
    "https://codeload.github.com/LFRon/Turnip-Enhanced/tar.gz/$base" -o "$out/mesa.tar.gz"
(cd "$out"; echo '712b21af23c6ef4cc7f116b2f4f3b6c755e229ad73938588e6207580a5e26035  mesa.tar.gz' | sha256sum --check)
mkdir "$out/src"
tar -xzf "$out/mesa.tar.gz" --strip-components=1 -C "$out/src"
cd "$out/src"
for patch in 9c707da5 506da7ba 182afc7d; do
    git apply --check "$repo/patches/$patch.patch"
    git apply "$repo/patches/$patch.patch"
done
