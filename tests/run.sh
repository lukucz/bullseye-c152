#!/bin/sh
set -eu

cd "$(dirname "$0")"
work=$(mktemp -d "${TMPDIR:-/tmp}/bullseye-tests.XXXXXX")
trap 'rm -rf "$work"' EXIT

for source in *_test.cpp
do
  printf '%s\n' "$source"
  "${CXX:-c++}" -std=c++17 -Wall -Wextra -pedantic "$source" -o "$work/test"
  "$work/test"
done
