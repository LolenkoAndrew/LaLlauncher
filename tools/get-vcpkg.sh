#!/bin/sh
# Puts vcpkg, which gets the C++ libraries, into cmake/vcpkg at the commit that Prism Launcher 12.0.0 uses.
# Prism has it as a submodule. This repository has none, so that a plain clone is enough.
set -eu
commit=908da3a305a0a8028d9602ab241b433652b3df69
cd "$(dirname "$0")/.."
[ -e cmake/vcpkg/scripts/buildsystems/vcpkg.cmake ] && exit 0
git init -q --object-format=sha1 cmake/vcpkg
git -C cmake/vcpkg fetch -q --depth 1 https://github.com/microsoft/vcpkg.git "$commit"
git -C cmake/vcpkg checkout -q FETCH_HEAD
