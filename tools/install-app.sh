#!/bin/bash
# Copies the Release build into /Applications (where Spotlight and Launchpad find it) and tells
# macOS to use that copy for songs double-clicked in Finder. Run again after each Release build.
set -euo pipefail
here="$(cd "$(dirname "$0")/.." && pwd)"
# This Mac's own build (tools/build-release.sh makes it).
app="$here/build-rel-$(uname -m)/Tracksmith_artefacts/Release/Tracksmith.app"
[[ -d "$app" ]] || { echo "Build it first: tools/build-release.sh $(uname -m)" >&2; exit 1; }
pgrep -qf "/Applications/Tracksmith.app/Contents/MacOS/Tracksmith" && { echo "Quit Tracksmith first." >&2; exit 1; }
rm -rf /Applications/Tracksmith.app
ditto "$app" /Applications/Tracksmith.app
lsregister=/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister
# Songs open with this copy, not the ones in the build folders.
for built in "$here"/build*/Tracksmith_artefacts/*/Tracksmith.app; do "$lsregister" -u "$built" 2>/dev/null || true; done
"$lsregister" -f /Applications/Tracksmith.app
mdimport /Applications/Tracksmith.app 2>/dev/null || true
echo "Installed /Applications/Tracksmith.app"
