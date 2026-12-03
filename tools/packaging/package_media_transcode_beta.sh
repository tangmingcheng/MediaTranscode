#!/bin/sh
set -eu
exec python3 "$(dirname "$0")/package_release.py" "$@"
