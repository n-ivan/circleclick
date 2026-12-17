#!/bin/sh
set -eu

output=$1
mkdir -p "$(dirname "$output")"
work=$(mktemp -d "$(dirname "$output")/makerom.XXXXXX")
trap 'rm -rf "$work"' EXIT
commit=589bdf1a817a90a1cbad4c9525280b686e9c8cbb
archive="$work/source.tar.gz"
curl --retry 3 -fsSL "https://codeload.github.com/3DSGuy/Project_CTR/tar.gz/$commit" -o "$archive"
echo "a441c31bbdbe59a7de8bd1db8feaa9c0fed29ff2793e14af58f26837754df038  $archive" | shasum -a 256 -c -
tar -xzf "$archive" -C "$work" --strip-components=2 "Project_CTR-$commit/makerom"

make -C "$work" deps
make -C "$work"
mv "$work/bin/makerom" "$output"
