#!/bin/sh
# Builds small test ISOs with xorriso and checks what auto-detect reports.
# Requires: xorriso and a C compiler (zig cc or cc).
set -e
cd "$(dirname "$0")"
CC=${CC:-cc}
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
$CC -O1 -Wall -Wextra -Werror detect-test.c -o "$W/detect-test"
cd "$W"
mkiso() { xorriso -as mkisofs -quiet "$@" 2>/dev/null; }

mkdir -p tu/casper tu/EFI/BOOT tu/boot/grub tu/isolinux
head -c 2048 /dev/urandom > tu/isolinux/isolinux.bin; head -c 4096 /dev/urandom > tu/EFI/BOOT/BOOTX64.EFI
head -c 1474560 /dev/zero > tu/boot/efi.img; echo k > tu/casper/vmlinuz
mkiso -V "Ubuntu 22.04.3 LTS amd64" -o ubuntu.iso -r -J -b isolinux/isolinux.bin -no-emul-boot -boot-load-size 4 -eltorito-alt-boot -e boot/efi.img -no-emul-boot tu

mkdir -p tm/casper tm/EFI/BOOT tm/boot
head -c 4096 /dev/urandom > tm/EFI/BOOT/BOOTX64.EFI; head -c 1474560 /dev/zero > tm/boot/efi.img; echo k > tm/casper/vmlinuz
mkiso -V "Linux Mint 21 Cinnamon" -o mint.iso -r -J -e boot/efi.img -no-emul-boot tm

for spec in "GSP1RMCULXFRER_EN_DVD:win7x64" "GRMCULFRER_EN_DVD:win7x86"; do
  L=${spec%%:*}; N=${spec##*:}; mkdir -p t$N/boot; echo UDF > t$N/README.TXT
  head -c 2048 /dev/urandom > t$N/boot/etfsboot.com
  mkiso -V "$L" -o $N.iso -b boot/etfsboot.com -no-emul-boot -boot-load-size 8 t$N
done

mkdir -p tw/boot tw/efi; echo UDF > tw/README.TXT; head -c 2048 /dev/urandom > tw/boot/etfsboot.com; head -c 1474560 /dev/zero > tw/efi/efisys.bin
mkiso -V "CCCOMA_X64FRE_EN-US_DV9" -o win10.iso -b boot/etfsboot.com -no-emul-boot -boot-load-size 8 -eltorito-alt-boot -e efi/efisys.bin -no-emul-boot tw
mkdir -p ta/efi; head -c 1474560 /dev/zero > ta/efi/efisys.bin
mkiso -V "CCCOMA_A64FRE_EN-US_DV9" -o winarm.iso -e efi/efisys.bin -no-emul-boot ta
mkdir -p td; echo hi > td/photo.txt; mkiso -V PHOTOS -o data.iso td
head -c 200000 /dev/urandom > random.iso

fail=0
check() { out=$(./detect-test "$1" | head -1); case "$out" in *"$2"*) echo "PASS $1";; *) echo "FAIL $1: $out"; fail=1;; esac; }
check ubuntu.iso  "os=Ubuntu arch=x64 fw=UEFI"
check mint.iso    "os=Other Linux arch=x64 fw=UEFI"
check win7x64.iso "os=Windows 7 arch=x64 fw=BIOS"
check win7x86.iso "os=Windows 7 arch=x86 fw=BIOS"
check win10.iso   "os=Windows 10 arch=x64 fw=UEFI"
check winarm.iso  "os=Windows 10 arch=ARM"
check data.iso    "os=unknown arch=unknown fw=BIOS"
check random.iso  "unreadable"
exit $fail
