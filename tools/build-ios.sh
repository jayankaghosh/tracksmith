#!/bin/zsh
# Builds the iPhone app with Xcode.
#   tools/build-ios.sh            Simulator build (build-ios-sim/)
#   tools/build-ios.sh device     iPhone build with your free Apple ID (build-ios/); needs your team ID:
#                                 TRACKSMITH_TEAM_ID=ABCDE12345 tools/build-ios.sh device
#   tools/build-ios.sh xcode      only generates build-ios/Tracksmith.xcodeproj, to open and Run from Xcode
set -euo pipefail
cd "$(dirname "$0")/.."

mode=${1:-sim}
[[ -d third_party/ios/onnxruntime.xcframework ]] || tools/fetch-ios.sh

configure() {
    cmake -B "$1" -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_DEPLOYMENT_TARGET=16.0 \
          -DTS_IOS_TEAM_ID="${TRACKSMITH_TEAM_ID:-}" -DCMAKE_XCODE_ATTRIBUTE_ONLY_ACTIVE_ARCH=YES
}

case $mode in
    sim)
        configure build-ios-sim
        cmake --build build-ios-sim --config Debug --target TracksmithMobile -- -sdk iphonesimulator -arch arm64 \
              CODE_SIGNING_ALLOWED=NO -quiet
        echo "Built: build-ios-sim/TracksmithMobile_artefacts/Debug/Tracksmith.app"
        ;;
    device)
        [[ -n "${TRACKSMITH_TEAM_ID:-}" ]] || { echo "Set TRACKSMITH_TEAM_ID to your team ID (see docs/DEVELOPING.md)" >&2; exit 1; }
        configure build-ios
        cmake --build build-ios --config Debug --target TracksmithMobile -- -sdk iphoneos -allowProvisioningUpdates -quiet
        echo "Built: build-ios/TracksmithMobile_artefacts/Debug/Tracksmith.app"
        ;;
    xcode)
        configure build-ios
        echo "Open build-ios/Tracksmith.xcodeproj, choose the TracksmithMobile scheme and your iPhone, then Run."
        ;;
    *) echo "usage: $0 [sim|device|xcode]" >&2; exit 1 ;;
esac
