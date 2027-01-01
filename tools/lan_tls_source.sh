#!/usr/bin/env bash
# Stage the pinned release for platform builds. An archive argument permits
# an offline build. Existing sources and notices are checked, not replaced.
set -euo pipefail

if [ "$#" -lt 1 ] || [ "$#" -gt 2 ]; then
    echo "usage: bash tools/lan_tls_source.sh DEST [ARCHIVE]" >&2
    exit 2
fi

dest=$1
expected=392215e5e4846df04e2f4c4516079303bd73edde837d8f3e68fb4d4d7ddf0126
name=mbedtls-4.1.2.tar.bz2
mkdir -p "$dest"
dest="$(cd "$dest" && pwd)"
archive="${2:-$dest/$name}"

if [ "$#" -eq 1 ] && [ ! -e "$archive" ]; then
    # A failed download is left separately for inspection and never reused.
    download="$dest/.$name.$$.download"
    test ! -e "$download"
    curl -q --proto '=https' --proto-redir '=https' -fsSL --retry 1 \
        "https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-4.1.2/$name" \
        -o "$download"
    if command -v sha256sum >/dev/null 2>&1; then
        got="$(sha256sum "$download" | awk '{print $1}')"
    else
        got="$(shasum -a 256 "$download" | awk '{print $1}')"
    fi
    test "$got" = "$expected"
    test ! -e "$archive"
    mv "$download" "$archive"
fi

test -f "$archive"
if command -v sha256sum >/dev/null 2>&1; then
    got="$(sha256sum "$archive" | awk '{print $1}')"
else
    got="$(shasum -a 256 "$archive" | awk '{print $1}')"
fi
if [ "$got" != "$expected" ]; then
    echo "Mbed TLS archive checksum mismatch" >&2
    exit 1
fi

source_dir="$dest/mbedtls"
if [ ! -e "$source_dir" ]; then
    mkdir "$source_dir"
    tar -xjf "$archive" -C "$source_dir" --strip-components=1
fi
test -d "$source_dir"

# Verify every extracted file and reject extra files before using a reused
# source tree. This also detects an incomplete extraction on a previous run.
python3 - "$archive" "$source_dir" <<'PY'
import os
import pathlib
import sys
import tarfile

archive, source = sys.argv[1:]
expected_files = set()
with tarfile.open(archive, "r:bz2") as package:
    for member in package:
        parts = pathlib.PurePosixPath(member.name).parts
        if not parts or parts[0] != "mbedtls-4.1.2" or ".." in parts:
            raise SystemExit("Unexpected path in the Mbed TLS archive")
        if member.isdir():
            continue
        if not member.isfile() or len(parts) < 2:
            raise SystemExit("Unexpected entry in the Mbed TLS archive")
        relative = pathlib.PurePosixPath(*parts[1:]).as_posix()
        if relative in expected_files:
            raise SystemExit("Duplicate entry in the Mbed TLS archive")
        expected_files.add(relative)
        path = os.path.join(source, *parts[1:])
        if os.path.islink(path) or not os.path.isfile(path):
            raise SystemExit("Mbed TLS source is missing or changed")
        with package.extractfile(member) as original, open(path, "rb") as staged:
            while True:
                left, right = original.read(65536), staged.read(65536)
                if left != right:
                    raise SystemExit("Mbed TLS source is missing or changed")
                if not left:
                    break
actual_files = set()
for root, dirs, files in os.walk(source, followlinks=False):
    if any(os.path.islink(os.path.join(root, name)) for name in dirs + files):
        raise SystemExit("Mbed TLS source contains an unexpected link")
    for name in files:
        actual_files.add(pathlib.Path(os.path.relpath(os.path.join(root, name), source)).as_posix())
if actual_files != expected_files:
    raise SystemExit("Mbed TLS source contains unexpected files")
PY

mkdir -p "$dest/lan-notices"
stage_notice() {
    local from=$1 to=$2
    if [ -e "$to" ]; then
        cmp -s "$from" "$to" || { echo "TLS license notice differs" >&2; exit 1; }
    else
        cp "$from" "$to"
    fi
}
stage_notice "$source_dir/LICENSE" "$dest/lan-notices/MBEDTLS-LICENSE.txt"
stage_notice "$source_dir/tf-psa-crypto/LICENSE" "$dest/lan-notices/TF-PSA-CRYPTO-LICENSE.txt"
echo "Mbed TLS 4.1.2 source and notices verified"
