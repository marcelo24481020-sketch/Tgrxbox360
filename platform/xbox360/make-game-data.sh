#!/bin/bash
# tgr360: makes the game's data from YOUR OWN cartridge dump.
#   platform/xbox360/make-game-data.sh <rom: Top Gear Rally (USA).z64> <outdir>
#
# Unlike the DKR port (Golden Balloon reads the ROM at run time), the brally
# port does NOT read a ROM at run time: it needs only the cartridge's data,
# ROM 0x70AB0..end, extracted at build time (ports/tgrally/tools/assets.py).
# This script therefore writes TWO files into OUTDIR (and refuses to
# overwrite either):
#   tgr.z64      the ROM, normalised to .z64 byte order (your own copy, kept)
#   romdata.bin  ROM[0x70AB0:] — what the build embeds / what the .xex reads
#                at start-up (ROMDATA=file). This is the game data: never share it.
# The ROM itself is never copied into the repo.
set -euo pipefail
ROM="${1:?usage: make-game-data.sh <rom> <outdir>}"
OUT="${2:?usage: make-game-data.sh <rom> <outdir>}"
mkdir -p "$OUT"
[ ! -e "$OUT/tgr.z64" ] && [ ! -e "$OUT/romdata.bin" ] || {
	echo "$OUT already has tgr.z64 or romdata.bin; nothing was overwritten" >&2; exit 1; }
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
cat >"$TMP/convert.py" <<'EOF'
import hashlib, sys
rom_path, outdir = sys.argv[1], sys.argv[2]
data = bytearray(open(rom_path, "rb").read())
magic = bytes(data[:4])
if magic == bytes.fromhex("37804012"):      # .v64: 16-bit words swapped
    data[0::2], data[1::2] = data[1::2], data[0::2]
elif magic == bytes.fromhex("40123780"):    # .n64: 32-bit words little-endian
    data[0::4], data[1::4], data[2::4], data[3::4] = data[3::4], data[2::4], data[1::4], data[0::4]
elif magic != bytes.fromhex("80371240"):
    sys.exit("this isn't an N64 ROM")
if len(data) != 0x800000:
    sys.exit(f"unexpected ROM size: {len(data)} bytes (Top Gear Rally USA is 8 MB)")
title = bytes(data[0x20:0x34]).decode("ascii", "replace").strip()
code = bytes(data[0x3B:0x3F]).decode("ascii", "replace")
if code != "NGRE":
    sys.exit(f"this isn't Top Gear Rally (USA): {title!r} {code!r}")
# The cartridge's SHA1 in .z64 order (brally tools/tgrally/region.py, usa).
sha1 = hashlib.sha1(bytes(data)).hexdigest()
if sha1 != "bfc51f086ebdb78904dc24ad0c3a2d946e26d022":
    sys.exit(f"SHA1 mismatch: {sha1} (expected the USA cartridge)")
print(f"ROM: {title}, USA, 8 MB, sha1 {sha1}")
open(f"{outdir}/tgr.z64", "wb").write(bytes(data))
# The port's data: everything from the end of the code (TEXT_E = 0x70AB0).
open(f"{outdir}/romdata.bin", "wb").write(bytes(data[0x70AB0:]))
print(f"romdata.bin: {len(data) - 0x70AB0} bytes (ROM 0x70AB0..0x800000)")
EOF
python3 -I "$TMP/convert.py" "$ROM" "$OUT"
ls -la "$OUT/tgr.z64" "$OUT/romdata.bin"
