#ifndef ISO_DETECT_H
#define ISO_DETECT_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Reads ISO 9660 metadata and El Torito boot records. Windows 7+ media store
   their files in UDF, so Windows is recognised mainly from the volume label. */

typedef int (*IsoRead)(void *ctx, uint64_t offset, void *buffer, uint32_t length);

enum { OS_WIN7, OS_WIN10, OS_UBUNTU, OS_LINUX, OS_OTHER };
enum { ARCH_X64, ARCH_X86, ARCH_ARM, ARCH_UNKNOWN };

typedef struct {
    int valid;
    int os;
    int arch;
    int uefi;
    int bootBios;
    int bootEfi;
    int udf;
    char label[33];
    char evidence[512];
} IsoInfo;

static uint32_t iso_rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int iso_sector(IsoRead r, void *c, uint32_t lba, uint8_t *b) {
    return r(c, (uint64_t)lba * 2048u, b, 2048u);
}

static int iso_upper(int ch) {
    return ch >= 'a' && ch <= 'z' ? ch - 32 : ch;
}

static int iso_name_equals(const uint8_t *name, int length, const char *wanted) {
    const uint8_t *version = memchr(name, ';', (size_t)length);
    if (version) length = (int)(version - name);
    if (length > 0 && name[length - 1] == '.') --length;
    if ((int)strlen(wanted) != length) return 0;
    for (int i = 0; i < length; ++i)
        if (iso_upper(name[i]) != iso_upper((unsigned char)wanted[i])) return 0;
    return 1;
}

static int iso_find(IsoRead r, void *c, uint32_t lba, uint32_t size, const char *path, int wantDir) {
    uint8_t b[2048];
    char part[64];
    while (*path) {
        size_t n = strcspn(path, "/");
        if (n == 0 || n >= sizeof(part)) return 0;
        memcpy(part, path, n);
        part[n] = 0;
        path += n;
        if (*path == '/') ++path;
        int last = *path == 0, found = 0;
        if (size > 4u * 1024u * 1024u) return 0;
        for (uint32_t s = 0; s * 2048u < size && !found; ++s) {
            if (!iso_sector(r, c, lba + s, b)) return 0;
            for (uint32_t pos = 0; pos < 2048u;) {
                uint32_t len = b[pos];
                if (len == 0) break;
                if (len < 34 || pos + len > 2048u) break;
                int nameLen = b[pos + 32];
                if (33u + (uint32_t)nameLen > len) break;
                int isDir = (b[pos + 25] & 2) != 0;
                const uint8_t *name = b + pos + 33;
                if (!(nameLen == 1 && (name[0] == 0 || name[0] == 1)) &&
                    iso_name_equals(name, nameLen, part)) {
                    if (last) return wantDir ? isDir : !isDir;
                    if (!isDir) return 0;
                    lba = iso_rd32(b + pos + 2);
                    size = iso_rd32(b + pos + 10);
                    found = 1;
                    break;
                }
                pos += len;
            }
        }
        if (!found) return 0;
    }
    return 0;
}

static void iso_note(IsoInfo *info, const char *text) {
    size_t used = strlen(info->evidence);
    if (used + 3 >= sizeof(info->evidence)) return;
    snprintf(info->evidence + used, sizeof(info->evidence) - used, "%s%s", used ? "; " : "", text);
}

static int iso_has(const char *s, const char *part) {
    return strstr(s, part) != NULL;
}

static int iso_detect(IsoRead r, void *c, IsoInfo *info) {
    uint8_t b[2048];
    uint32_t rootLba = 0, rootSize = 0, catalog = 0;
    memset(info, 0, sizeof(*info));
    info->os = -1;
    info->arch = ARCH_UNKNOWN;

    for (uint32_t s = 16; s < 64; ++s) {
        if (!iso_sector(r, c, s, b)) break;
        if (!memcmp(b + 1, "CD001", 5)) {
            if (b[0] == 1 && !info->valid) {
                info->valid = 1;
                memcpy(info->label, b + 40, 32);
                info->label[32] = 0;
                for (int i = 31; i >= 0 && (info->label[i] == ' ' || info->label[i] == 0); --i) info->label[i] = 0;
                rootLba = iso_rd32(b + 156 + 2);
                rootSize = iso_rd32(b + 156 + 10);
            } else if (b[0] == 0 && !memcmp(b + 7, "EL TORITO SPECIFICATION", 23)) {
                catalog = iso_rd32(b + 0x47);
            }
        } else if (!memcmp(b + 1, "BEA01", 5) || !memcmp(b + 1, "NSR02", 5) || !memcmp(b + 1, "NSR03", 5)) {
            info->udf = 1;
        }
    }
    if (!info->valid && !info->udf) return 0;
    if (!info->valid) info->valid = 1;

    if (catalog && iso_sector(r, c, catalog, b) && b[0] == 1) {
        int platform = b[1];
        for (int off = 32; off + 32 <= 2048; off += 32) {
            uint8_t type = b[off];
            if (off > 32 && (type == 0x90 || type == 0x91)) platform = b[off + 1];
            else if (type == 0x88) {
                if (platform == 0xEF) info->bootEfi = 1;
                else if (platform == 0) info->bootBios = 1;
            }
        }
    }

#define ISO_HAS(path, dir) (rootLba && iso_find(r, c, rootLba, rootSize, path, dir))
    int install = ISO_HAS("SOURCES/INSTALL.WIM", 0) || ISO_HAS("SOURCES/INSTALL.ESD", 0);
    int bootWim = ISO_HAS("SOURCES/BOOT.WIM", 0);
    int casper = ISO_HAS("CASPER", 1);
    int efiX64 = ISO_HAS("EFI/BOOT/BOOTX64.EFI", 0);
    int efiIa32 = ISO_HAS("EFI/BOOT/BOOTIA32.EFI", 0);
    int efiArm = ISO_HAS("EFI/BOOT/BOOTAA64.EFI", 0);
    int isolinux = ISO_HAS("ISOLINUX", 1) || ISO_HAS("BOOT/ISOLINUX", 1) || ISO_HAS("SYSLINUX", 1);
    int grub = ISO_HAS("BOOT/GRUB", 1);
#undef ISO_HAS

    char u[33];
    for (int i = 0; i < 33; ++i) u[i] = (char)iso_upper((unsigned char)info->label[i]);

    if (!strncmp(u, "GRMC", 4) || !strncmp(u, "GSP1RMC", 7)) {
        info->os = OS_WIN7;
        iso_note(info, "volume label matches Windows 7 media");
        if (iso_has(u, "XFRE")) info->arch = ARCH_X64;
        else if (iso_has(u, "FRE")) info->arch = ARCH_X86;
    } else if (iso_has(u, "X64FRE") || iso_has(u, "X86FRE") || iso_has(u, "A64FRE") ||
               !strncmp(u, "CCCOMA", 6) || !strncmp(u, "CCSA", 4) || !strncmp(u, "CPBA", 4) ||
               !strncmp(u, "CENA", 4) || !strncmp(u, "ESD-ISO", 7) || iso_has(u, "WIN10") ||
               iso_has(u, "WIN11") || install || bootWim) {
        info->os = OS_WIN10;
        iso_note(info, install || bootWim ? "Windows setup files found" : "volume label matches Windows 8/10/11 media");
        if (iso_has(u, "X64FRE")) info->arch = ARCH_X64;
        else if (iso_has(u, "X86FRE")) info->arch = ARCH_X86;
        else if (iso_has(u, "A64FRE")) info->arch = ARCH_ARM;
    } else if (iso_has(u, "UBUNTU")) {
        info->os = OS_UBUNTU;
        iso_note(info, "volume label names Ubuntu");
    } else if (casper || isolinux || grub || iso_has(u, "DEBIAN") || iso_has(u, "FEDORA") ||
               iso_has(u, "LINUX") || iso_has(u, "MINT") || iso_has(u, "CENTOS") ||
               iso_has(u, "ROCKY") || iso_has(u, "ALMA") || iso_has(u, "KALI") ||
               iso_has(u, "MANJARO") || iso_has(u, "ARCH_")) {
        info->os = OS_LINUX;
        iso_note(info, casper || isolinux || grub ? "Linux boot files found" : "volume label names a Linux distribution");
    }

    if (info->arch == ARCH_UNKNOWN) {
        if (iso_has(u, "ARM64") || iso_has(u, "AARCH64") || iso_has(u, "ARMHF")) info->arch = ARCH_ARM;
        else if (iso_has(u, "AMD64") || iso_has(u, "X86_64") || iso_has(u, "X64")) info->arch = ARCH_X64;
        else if (iso_has(u, "I386") || iso_has(u, "I686") || iso_has(u, "X86")) info->arch = ARCH_X86;
        if (info->arch != ARCH_UNKNOWN) iso_note(info, "architecture taken from volume label");
    } else if (info->os == OS_WIN7 || info->os == OS_WIN10) {
        iso_note(info, "architecture taken from volume label");
    }
    if (info->arch == ARCH_UNKNOWN) {
        if (efiX64) info->arch = ARCH_X64;
        else if (efiIa32) info->arch = ARCH_X86;
        else if (efiArm) info->arch = ARCH_ARM;
        if (info->arch != ARCH_UNKNOWN) iso_note(info, "architecture taken from the UEFI boot loader");
    }

    if (info->bootBios && info->bootEfi) iso_note(info, "boots with BIOS or UEFI");
    else if (info->bootBios) iso_note(info, "boots with BIOS only");
    else if (info->bootEfi) iso_note(info, "boots with UEFI only");
    else iso_note(info, "no boot record found; it may not be a bootable installer");

    if (info->bootEfi && !info->bootBios) info->uefi = 1;
    else if (info->bootEfi && info->arch == ARCH_X64 && info->os != OS_WIN7) info->uefi = 1;
    else info->uefi = 0;
    return 1;
}

#endif
