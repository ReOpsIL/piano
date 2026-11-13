#!/usr/bin/env bash
#
# Publishes Horizon, the world-music listening app, as a GitHub release: scripts/github_release.sh
# with --product Horizon. Takes the same options (see its --help); a 0.x version is a pre-release.
#
# Usage: scripts/release_horizon.sh [options] VERSION
#   e.g. scripts/release_horizon.sh 0.1.0
#
# Tag: horizon-vVERSION. Asset: Horizon-VERSION-macOS.dmg and its .sha256.
set -euo pipefail
exec "$(dirname "${BASH_SOURCE[0]}")/github_release.sh" --product Horizon "$@"
