#!/bin/sh
# Builds base/build/web (emulator) and base/build/*.fwsc (FM-1). Installs nothing.
set -eu
cd "$(dirname "$0")"
python3 patch.py
docker run --rm --platform linux/amd64 --user "$(id -u):$(id -g)" -v "$PWD/base:/work" \
  konsumer/foma-toolchain@sha256:722764b0fa28f2e19b53a001acc5b9c26af026b53c9b59ec89e4c078780bd42b python3 tools/build.py
