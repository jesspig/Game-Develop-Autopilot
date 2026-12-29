#!/usr/bin/env bash
set -euo pipefail

if [[ $(uname -s) != Darwin ]]; then
  echo "Requires macOS with Xcode tools and support for arm64 and x86_64 execution" >&2
  exit 2
fi
cd "$(dirname "$0")/../.."
for tool in cmake ninja bun codesign lipo shasum; do
  command -v "$tool" >/dev/null || { echo "Missing $tool" >&2; exit 2; }
done
mkdir -p .handoff
if [[ ! -f .handoff/.gitignore ]]; then printf "*\n" > .handoff/.gitignore; fi
[[ $(<.handoff/.gitignore) == "*" ]] || { echo "Check .handoff/.gitignore" >&2; exit 2; }
mkdir -p .handoff/evidence
out=$(mktemp -d "$PWD/.handoff/evidence/macos-cli.XXXXXXXX")
echo "Evidence: $out"
version=$(tr -d "[:space:]" < VERSION)
if [[ ! "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+(-[0-9A-Za-z]+([.-][0-9A-Za-z]+)*)?$ ]]; then
  echo "Invalid VERSION: $version" >&2
  exit 2
fi
git rev-parse HEAD > "$out/commit.txt"
export TMPDIR="$out"
for arch in arm64 x86_64; do
  build="$out/$arch"
  cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DGDA_ENABLE_TESTS=OFF \
    -DGDA_BUILD_PLUGIN=OFF -DCMAKE_OSX_ARCHITECTURES="$arch"
  cmake --build "$build" --target gda_cli
  binary="$build/gda"
  test "$(lipo -archs "$binary")" = "$arch"
  codesign --force --sign - "$binary"
  codesign --verify --strict "$binary"
  asset=${arch/x86_64/x64}
  archive="$out/gda-$version-macos-$asset.tar.gz"
  COPYFILE_DISABLE=1 tar -czf "$archive" -C "$build" gda
  bun tests/guard/verify_cli_package.ts "$archive" "$binary" | tee "$build/verification.log"
  if bun tests/guard/verify_cli_package.ts "$archive" "$build/missing/gda" > "$build/negative.log" 2>&1; then
    echo "Accepted a missing build product" >&2
    exit 1
  fi
  grep -Fq "Missing built CLI" "$build/negative.log"
  shasum -a 256 "$archive" >> "$out/sha256sums.txt"
done
