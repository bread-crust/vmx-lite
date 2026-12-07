#!/bin/sh
# Cross-compiles VMX-Lite.exe for 64-bit Windows. Requires Zig (https://ziglang.org).
set -e
cd "$(dirname "$0")"
zig cc -target x86_64-windows-gnu -Os -s -municode -Wl,--subsystem,windows \
  -Wall -Wextra -Werror -Wno-unused-command-line-argument \
  src/vmx-lite.c -o VMX-Lite.exe -lcomdlg32 -lshell32 -lole32 -luuid -lgdi32
echo "Built VMX-Lite.exe"
