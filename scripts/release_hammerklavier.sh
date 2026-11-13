#!/usr/bin/env bash
#
# Publishes Hammerklavier as a GitHub release: scripts/github_release.sh with --product
# Hammerklavier. Takes the same options (see its --help).
#
# Usage: scripts/release_hammerklavier.sh [options] VERSION
#   e.g. scripts/release_hammerklavier.sh 1.0.0
#        scripts/release_hammerklavier.sh --universal --draft 1.1.0
#
# Tag: hammerklavier-vVERSION. Asset: Hammerklavier-VERSION-macOS.dmg and its .sha256.
set -euo pipefail
exec "$(dirname "${BASH_SOURCE[0]}")/github_release.sh" --product Hammerklavier "$@"
