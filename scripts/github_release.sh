#!/usr/bin/env bash
#
# Publishes Hammerklavier or Horizon as a GitHub release: builds the disk image with
# package_release.sh, tags the commit, and uploads the image (and its SHA-256) to a release of
# its own. The two apps live in one repository, so each has its own tags:
# hammerklavier-v1.0.0, horizon-v0.1.0.
#
# Usage: scripts/github_release.sh [options] VERSION
#   VERSION                 e.g. 1.0.0
#   --product NAME          Hammerklavier or Horizon (default: $PRODUCT, else Hammerklavier)
#   --universal             build for Apple silicon and Intel (default: this Mac's architecture)
#   --skip-build            release the disk image already in build/release as it is
#   --draft                 make a draft release, to look over before publishing
#   --prerelease            mark it a pre-release (the default for a 0.x version)
#   --repo OWNER/NAME       the GitHub repository (default: the one 'origin' points at)
#
# Needs the GitHub CLI, signed in once:  brew install gh && gh auth login
# The commit released is HEAD, which must be committed and pushed: a release is made from what
# GitHub has, never from local changes. Signing and notarization take the same variables as
# package_release.sh (SIGN_IDENTITY, NOTARY_PROFILE); without them the image is ad hoc signed and
# the release notes say how to open it.
#
# scripts/release_hammerklavier.sh and scripts/release_horizon.sh are this with --product set.
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PRODUCT="${PRODUCT:-Hammerklavier}"
VERSION=""
PACKAGE_ARGS=()
SKIP_BUILD=0
DRAFT=0
PRERELEASE=""
REPO=""

while [[ $# -gt 0 ]]; do
    case "$1" in
        --product) PRODUCT="${2:?--product needs Hammerklavier or Horizon}"; shift ;;
        --universal) PACKAGE_ARGS+=(--universal) ;;
        --skip-build) SKIP_BUILD=1; PACKAGE_ARGS+=(--skip-build) ;;
        --draft) DRAFT=1 ;;
        --prerelease) PRERELEASE=1 ;;
        --repo) REPO="${2:?--repo needs OWNER/NAME}"; shift ;;
        -h|--help) sed -n '2,24p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        -*) echo "Unknown option: $1" >&2; exit 2 ;;
        *) VERSION="$1" ;;
    esac
    shift
done

[[ -n "$VERSION" ]] || { echo "Which version? e.g. scripts/github_release.sh --product $PRODUCT 1.0.0" >&2; exit 2; }
[[ "$VERSION" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo "A version is three numbers, such as 1.0.0." >&2; exit 2; }
case "$PRODUCT" in
    Hammerklavier)
        TAG_PREFIX="hammerklavier"
        SUMMARY="Hammerklavier, a physical-modelling keyboard instrument for macOS: acoustic and electric pianos, organs, a synthesizer, mallets, guitars and drums, with a backing band and Dream."
        ;;
    Horizon)
        TAG_PREFIX="horizon"
        SUMMARY="Horizon, a world-music listening app for macOS: slow, endless music from the world's traditions for focus, yoga, relaxation, meditation and sleep."
        ;;
    *) echo "Unknown product: $PRODUCT (Hammerklavier or Horizon)" >&2; exit 2 ;;
esac
[[ -z "$PRERELEASE" && "$VERSION" == 0.* ]] && PRERELEASE=1
TAG="$TAG_PREFIX-v$VERSION"

# --- Checks, before anything is built -------------------------------------------------------------
command -v gh >/dev/null || { echo "Needs the GitHub CLI: brew install gh && gh auth login" >&2; exit 2; }
gh auth status >/dev/null 2>&1 || { echo "The GitHub CLI is not signed in: run 'gh auth login' once." >&2; exit 2; }
cd "$REPO_ROOT"
if [[ -z "$REPO" ]]; then
    REMOTE="$(git remote get-url origin)"
    REPO="$(sed -E 's#^(git@github\.com:|https://github\.com/)##; s#\.git$##' <<<"$REMOTE")"
fi
if [[ -n "$(git status --porcelain --untracked-files=no)" ]]; then
    echo "There are uncommitted changes: commit them first, so the release is exactly a commit." >&2
    exit 1
fi
COMMIT="$(git rev-parse HEAD)"
git fetch --quiet origin
if [[ -z "$(git branch -r --contains "$COMMIT")" ]]; then
    echo "HEAD ($(git rev-parse --short HEAD)) is not on GitHub yet: push it first." >&2
    exit 1
fi
if git rev-parse -q --verify "refs/tags/$TAG" >/dev/null && [[ "$(git rev-parse "$TAG^{commit}")" != "$COMMIT" ]]; then
    echo "$TAG already marks another commit ($(git rev-parse --short "$TAG^{commit}")): choose a new version." >&2
    exit 1
fi

# --- The disk image ----------------------------------------------------------------------------
PRODUCT="$PRODUCT" "$REPO_ROOT/scripts/package_release.sh" --product "$PRODUCT" \
    ${PACKAGE_ARGS[@]+"${PACKAGE_ARGS[@]}"} "$VERSION"
DMG="$REPO_ROOT/build/release/$PRODUCT-$VERSION-macOS.dmg"
[[ -f "$DMG" ]] || { echo "No disk image at $DMG." >&2; exit 1; }
SUM_FILE="$DMG.sha256"
(cd "$(dirname "$DMG")" && shasum -a 256 "$(basename "$DMG")") > "$SUM_FILE"
SUM="$(cut -d' ' -f1 "$SUM_FILE")"
ARCHS="$(lipo -archs "$REPO_ROOT/build/$PRODUCT.app/Contents/MacOS/$PRODUCT")"

# --- Notes -------------------------------------------------------------------------------------
NOTES="$(mktemp)"
trap 'rm -f "$NOTES"' EXIT
{
    echo "$SUMMARY"
    echo
    echo "**Download** \`$(basename "$DMG")\`, open it, and drag $PRODUCT into Applications. Needs macOS 14 or later, on $( [[ "$ARCHS" == *x86_64* ]] && echo "Apple silicon or Intel" || echo "Apple silicon" )."
    echo
    if [[ -z "${NOTARY_PROFILE:-}" ]]; then
        echo "This build is not notarized by Apple, so the first time macOS says it cannot check $PRODUCT. To open it anyway:"
        echo "- macOS 15 and later: click Done, then System Settings > Privacy & Security > Open Anyway."
        echo "- macOS 14: Control-click $PRODUCT in Applications, choose Open, then Open."
        echo
    fi
    echo "Built from $(git rev-parse --short HEAD) ($(git log -1 --format=%s HEAD))."
    echo
    echo "SHA-256 of the disk image: \`$SUM\`"
} > "$NOTES"

# --- Tag and release ---------------------------------------------------------------------------
if ! git rev-parse -q --verify "refs/tags/$TAG" >/dev/null; then
    git tag -a "$TAG" -m "$PRODUCT $VERSION" "$COMMIT"
fi
git push --quiet origin "refs/tags/$TAG"

if gh release view "$TAG" --repo "$REPO" >/dev/null 2>&1; then
    echo "==> $TAG exists: replacing its disk image and notes"
    gh release upload "$TAG" "$DMG" "$SUM_FILE" --repo "$REPO" --clobber
    gh release edit "$TAG" --repo "$REPO" --notes-file "$NOTES"
else
    echo "==> Creating the release $TAG on $REPO"
    ARGS=(--repo "$REPO" --title "$PRODUCT $VERSION" --notes-file "$NOTES" --verify-tag)
    [[ "$DRAFT" == 1 ]] && ARGS+=(--draft)
    [[ "$PRERELEASE" == 1 ]] && ARGS+=(--prerelease)
    gh release create "$TAG" "$DMG" "$SUM_FILE" "${ARGS[@]}"
fi
echo
echo "Released: $(gh release view "$TAG" --repo "$REPO" --json url --jq .url)"
