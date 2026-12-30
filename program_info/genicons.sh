#!/bin/sh
# Lumen uses the owner's PNG rather than the upstream vector artwork.
set -eu
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
exec python3 "$script_dir/../scripts/lumen/prepare-branding.py"
