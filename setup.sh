#!/bin/sh
# After a fresh clone: unpacks the open-source base (foma, GPL-3.0) that beat/ builds on. Then: sh beat/build.sh (needs Docker)
set -eu
cd "$(dirname "$0")"
[ -d beat/base ] || git clone -q -b main foma/foma-885100f.bundle beat/base
