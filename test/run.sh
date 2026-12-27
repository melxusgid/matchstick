#!/bin/sh
# Runs the button tests on the computer; no board needed.
set -e
cd "$(dirname "$0")"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
${CXX:-g++} -std=c++17 -Wall -Wextra -I../src test_gestures.cpp -o "$out/test"
"$out/test"
