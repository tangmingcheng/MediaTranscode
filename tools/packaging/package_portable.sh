#!/bin/sh
set -eu
sdk=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
exec python3 "$sdk/tools/packaging/package_portable.py" "$sdk" --archive "$@"
