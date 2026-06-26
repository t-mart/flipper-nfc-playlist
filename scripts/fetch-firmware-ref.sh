#!/usr/bin/env sh
# Clone or update a local copy of the Unleashed firmware source.
#
# This copy lives at unleashed-firmware/ in the repo root and is git-ignored.
# It is used only as a reference for reading SDK call sites ("how do other apps
# call this API"); the app itself builds against the ufbt-downloaded SDK and
# does not need this tree to compile.
#
# It is deliberately a plain ignored clone, not a submodule: a submodule would
# pin a commit and add tracked metadata, making a huge firmware tree a
# dependency of this small app. A clone inside a clone is fine here because the
# path is git-ignored, so the outer repo never descends into it.
set -eu

REPO_URL="https://github.com/DarkFlippers/unleashed-firmware.git"
BRANCH="dev"
DEST="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)/unleashed-firmware"

if [ -d "$DEST/.git" ]; then
    echo "Updating firmware reference at $DEST"
    git -C "$DEST" fetch --depth 1 origin "$BRANCH"
    git -C "$DEST" checkout "$BRANCH"
    git -C "$DEST" reset --hard "origin/$BRANCH"
    git -C "$DEST" submodule update --init --recursive --depth 1
else
    echo "Cloning firmware reference into $DEST"
    git clone --depth 1 --branch "$BRANCH" \
        --recurse-submodules --shallow-submodules \
        "$REPO_URL" "$DEST"
fi

echo "Done. $DEST is git-ignored; use it only for reading SDK call sites."
