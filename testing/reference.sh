#!/usr/bin/env bash
# reference.sh | testing/reference.sh | rev 1.0.0
# Build a comparison copy without touching the working tree or git index.
set -euo pipefail
cd "$(dirname "$0")/.."
base=b22dfffaaf8bf72a29c79a949379b4bf51d4080d
git cat-file -e "$base^{commit}" || {
    echo "Fetch the baseline with git fetch origin $base" >&2
    exit 1
}
mkdir -p build/reference
git archive "$base" | tar -x -C build/reference
# Use the POSIX equivalent of the Windows aligned allocation. Keep the
# original default scalar box path and SSE2 guided resampler.
sed -i -e 's/void __stdcall /void /g' \
    -e 's/void \*Ptr = _aligned_malloc(Size, 32);/void *Ptr = nullptr; if (posix_memalign(\&Ptr, 32, Size)) return nullptr;/' \
    -e 's/_aligned_free(Ptr)/free(Ptr)/' build/reference/boxfilter/boxfilter.cpp
sed -i '/^#define CHRONO/d' 'build/reference/fast bilateral filter/fast_bilateral_filter.cpp'
# Normalize trailing whitespace for the patch. The RGB coordinate overrun,
# stale hash on growth and ownership defects make raw timings unreliable.
sed -i 's/[[:blank:]]*$//' 'build/reference/permutohedral bilateral filter/permutohedral.h'
git apply --directory=build/reference --unidiff-zero testing/lattice.patch
