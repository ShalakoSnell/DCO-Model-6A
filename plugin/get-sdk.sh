#!/bin/sh
# Fetches the Steinberg VST3 SDK (MIT licence) into plugin/vst3sdk. Needs git.
set -e
cd "$(dirname "$0")"
if [ -d vst3sdk ]; then
    echo "vst3sdk already here. To update: cd vst3sdk && git pull && git submodule update --init --recursive"
    exit 0
fi
git clone --recursive --depth 1 https://github.com/steinbergmedia/vst3sdk.git vst3sdk
echo "Done. Next: cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release"
