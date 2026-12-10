#!/bin/sh
# Create a new ext4 image containing the static RV64 Linux app without mounting it.
set -eu
if [ "$#" -ne 1 ]; then
    echo "Usage: $0 OUTPUT.img" >&2
    exit 2
fi
image=$1
if [ -e "$image" ] || [ -L "$image" ]; then
    echo "Image already exists: $image" >&2
    exit 1
fi
work=$(mktemp -d "$(dirname "$image")/.here-disk.XXXXXX")
trap 'rm -rf -- "$work"' EXIT
mkdir "$work/files"
"${RISCV_GCC:-riscv64-unknown-elf-gcc}" -O2 -ffreestanding -nostdlib -static \
    -march=rv64gc -mabi=lp64d -mno-relax -msmall-data-limit=0 \
    -Wl,--build-id=none,-e,_start "$(dirname "$0")/linux_user_app.c" -o "$work/files/user_app"
dd if=/dev/zero of="$work/disk.img" bs=1M count=32
mkfs.ext4 -F -d "$work/files" "$work/disk.img"
# The hard link publishes the complete image and fails if the destination exists.
ln -T -- "$work/disk.img" "$image"
