#!/bin/sh
# Signs a built app with a local code-signing certificate, if this Mac has one.
# A stable signature lets macOS remember permissions (like the microphone) across rebuilds;
# ad-hoc signed builds look like a new app every time.
# Usage: sign-local.sh "<certificate name>" <path to .app>
identity="$1"
app="$2"

if security find-identity -p codesigning 2>/dev/null | grep -q "\"$identity\""; then
    codesign --force --deep --sign "$identity" "$app" && echo "Signed $app with \"$identity\""
else
    echo "No \"$identity\" certificate on this Mac; leaving $app ad-hoc signed"
fi
