#!/bin/bash
# Fetches liboqs and libiec61850 at the exact commits used for the published results, applies the
# encode-only patch to libiec61850, and installs both into ./deps. Then builds the benchmarks (make).
# No root needed.
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT=$PWD
LIBOQS_COMMIT=e4d6d6ccb7b79a4e33343a7e0f6ba2cc4e343c0a
IEC_COMMIT=6e265c54af66ea686453b6d31c4dcce1cf7ad2bd
mkdir -p third_party

fetch() { # dir url commit
  if [ ! -d "third_party/$1/.git" ]; then
    git init -q "third_party/$1"
    git -C "third_party/$1" remote add origin "$2"
  fi
  git -C "third_party/$1" fetch -q --depth 1 origin "$3"
  git -C "third_party/$1" checkout -q -f FETCH_HEAD
}
fetch liboqs https://github.com/open-quantum-safe/liboqs.git "$LIBOQS_COMMIT"
fetch libiec61850 https://github.com/mz-automation/libiec61850.git "$IEC_COMMIT"

(cd third_party/liboqs && cmake -GNinja -B build -DCMAKE_BUILD_TYPE=Release -DOQS_BUILD_ONLY_LIB=ON \
   -DOQS_MINIMAL_BUILD="KEM_ml_kem_768;SIG_ml_dsa_65" -DCMAKE_INSTALL_PREFIX="$ROOT/deps" && ninja -C build install)
(cd third_party/libiec61850 && git apply "$ROOT/patches/libiec61850-goose-encode.patch" && \
   cmake -GNinja -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_EXAMPLES=OFF -DBUILD_TESTS=OFF \
   -DCMAKE_INSTALL_PREFIX="$ROOT/deps" && ninja -C build install)
make
echo "built: $(ls bin | tr '\n' ' ')"
