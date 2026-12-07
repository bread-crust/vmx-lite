# VMX Lite

A tiny (about 45 KB) Windows wizard that turns an installer ISO into a ready-to-open VMware Workstation virtual machine. It creates a `.vmx` file and a blank disk.

No installer, no PowerShell, no .NET, no admin rights.

![VMX Lite settings page with auto-detected Windows 7 settings](screenshot.png)

## Use it

1. Download [`VMX-Lite.exe`](https://github.com/bread-crust/vmx-lite/raw/main/download/VMX-Lite.exe). It's in the `download` folder.
2. Double-click it, or drag an ISO onto it.
3. Pick your ISO, a VM name, and where to save it.
4. Check the settings it detected (OS, 32/64-bit, BIOS/UEFI), then set RAM, CPU cores and disk size.
5. Click **Create VM**, then open the new `machine.vmx` in VMware Workstation and install your OS.

After the installer's first restart, don't press a key to boot from CD/DVD again. Once installation is finished, disconnect the ISO in VMware's settings.

## Auto-detect

The wizard reads the ISO's disc label, its boot records (BIOS and/or UEFI) and, for Linux discs, its file list. It recognizes:

| ISO | Preset |
| --- | --- |
| Windows 7 | Windows 7 (x86 or x64, BIOS) |
| Windows 8 / 10 / 11 | Windows 10 |
| Ubuntu and flavors | Ubuntu |
| Other Linux (Mint, Debian, Fedora, …) | Other Linux |
| Anything else | Other: pick settings yourself |

Detection is a best guess, and you can change every setting. Windows discs are recognized mainly by their label, so renamed or custom-built Windows ISOs may show as "not recognised". ARM ISOs trigger a warning, because VMware Workstation on an Intel/AMD PC can't run them.

## Requirements

- 64-bit Windows 10/11 on an Intel/AMD PC
- VMware Workstation 14 or newer. The wizard finds `vmware-vdiskmanager.exe` automatically, or asks you to locate it.
- A bootable x86/x64 installer ISO and any license it needs

## What it creates

The wizard creates a new folder containing `machine.vmx`, a growable `disk.vmdk` (8–120 GB) and `disk-creation.log`.

- Existing folders are never overwritten.
- The ISO is referenced where it is. It is never copied or modified.
- Defaults: IDE disk and CD/DVD, NAT networking disconnected at startup, and clipboard, shared folders and 3D acceleration disabled.
- BIOS boot order is disk first, then CD/DVD.

**Not included:** an OS, a license, VMware Tools, or Windows 11 TPM/Secure Boot setup.

## Build from source

The build needs [Zig](https://ziglang.org) and cross-compiles from Linux, macOS or Windows:

```sh
./build.sh
```

## Tests

The tests need `xorriso` and a C compiler. They build small test ISOs and check what auto-detect reports:

```sh
CC="zig cc" ./tests/run-tests.sh
```

## Notes

- The `.exe` is unsigned, so Windows SmartScreen may warn about an unknown publisher. It is built from this source with `./build.sh`. SHA-256: `b35cac71075b2e6be7ca3d22b20a202e8b0621a5123a3ce74fa002a53915b335`
- Windows 7 is no longer supported by Microsoft. Keep old guests offline when you can, and avoid sensitive browsing in them.
- VMX Lite is an independent tool and is not affiliated with VMware or Broadcom.

## License

[MIT](LICENSE)
