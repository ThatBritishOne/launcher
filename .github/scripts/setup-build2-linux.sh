#!/usr/bin/env bash
set -euo pipefail
root=${RUNNER_TEMP:?}/build2
work=${RUNNER_TEMP}/build2-bootstrap
mkdir -p "$work"
cd "$work"
curl --fail --location --retry 3 -O https://download.build2.org/0.18.1/build2-install-0.18.1.sh
curl --fail --location --retry 3 -O https://download.build2.org/0.18.1/build2-toolchain-0.18.1.tar.xz
printf '%s\n' \
 '22b5e8e51fba6461954d2363884969ad760ee031b5b1a024c7e0b4913a2125f1  build2-install-0.18.1.sh' \
 'a5f3eab9d4522bc22704899593dd6c7013349a1b8c37278c8b2321073e25ff16  build2-toolchain-0.18.1.tar.xz' | sha256sum --check
sh build2-install-0.18.1.sh --local --yes --no-check --jobs 2 --cxx "${CXX:-g++}" "$root"
printf '%s\n' "$root/bin" >> "$GITHUB_PATH"
