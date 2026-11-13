#!/usr/bin/env bash
#
# Packages Horizon, the world-music listening app, for download: scripts/package_release.sh with
# --product Horizon. Takes the same options and signing variables (see its --help).
#
# Usage: scripts/package_horizon.sh [options] [VERSION]
#   e.g. scripts/package_horizon.sh 0.1.0
#        scripts/package_horizon.sh --universal --push USER/horizon 0.1.0
#
# Output: build/release/Horizon-VERSION-macOS.dmg (and .pkg)
set -euo pipefail
exec "$(dirname "${BASH_SOURCE[0]}")/package_release.sh" --product Horizon "$@"
