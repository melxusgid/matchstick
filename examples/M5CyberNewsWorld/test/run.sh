#!/bin/sh
# Tests the feed reader on this computer. Real feeds saved to files can be added as arguments.
set -e
here=$(cd "$(dirname "$0")" && pwd)
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
g++ -std=c++17 -Wall -Wextra -g -fsanitize=address,undefined "$here/test.cpp" -o "$out/test"
"$out/test" "$@"
