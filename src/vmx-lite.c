#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include "iso-detect.h"

enum { NEXT = 100, BACK, ISO_PICK, FOLDER_PICK };
static HWND window, nextButton, backButton, heading, status;
static HWND pages[3][24];
static int pageCounts[3], page;
static HWND isoEdit, nameEdit, folderEdit, osChoice, archChoice, firmwareChoice;
static HWND ramEdit, cpuEdit, diskEdit, networkCheck, review, detectText;
static int dpi = 96;
static wchar_t detectedIso[MAX_PATH];
#define S(v) MulDiv((v), dpi, 96)
static HFONT font;
static HANDLE diskProcess;
static BOOL finished;
static wchar_t iso[MAX_PATH], name[101], parent[MAX_PATH], output[MAX_PATH];
static wchar_t manager[MAX_PATH], diskPath[MAX_PATH], vmxPath[MAX_PATH];
static int selectedOS, selectedArch, selectedFirmware, ramMB, cpuCount, diskGB;
static BOOL networking;
static const wchar_t *guestIDs[5][2] = {
    {L"windows7-64", L"windows7"}, {L"windows9-64", L"windows9"},
    {L"ubuntu-64", L"ubuntu"}, {L"otherlinux-64", L"otherlinux"}, {L"other-64", L"other"}
};

static void error(const wchar_t *message) {
    MessageBoxW(window, message, L"VMX Lite", MB_OK | MB_ICONERROR);
}

static BOOL isFile(const wchar_t *path) {
    DWORD attr = GetFileAttributesW(path);
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

static HWND control(const wchar_t *kind, const wchar_t *text, DWORD style,
                    int x, int y, int width, int height, int id, int p) {
    HWND h = CreateWindowExW(wcscmp(kind, L"EDIT") == 0 ? WS_EX_CLIENTEDGE : 0,
        kind, text, WS_CHILD | WS_VISIBLE | style, S(x), S(y), S(width), S(height),
        window, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)font, TRUE);
    if (p >= 0) pages[p][pageCounts[p]++] = h;
    return h;
}

static void label(const wchar_t *text, int y, int p) {
    control(L"STATIC", text, 0, 24, y + 4, 145, 24, 0, p);
}

static HWND edit(const wchar_t *text, int y, int width, int p, int limit) {
    HWND h = control(L"EDIT", text, ES_AUTOHSCROLL | WS_TABSTOP, 175, y, width, 28, 0, p);
    SendMessageW(h, EM_SETLIMITTEXT, limit, 0);
    return h;
}

static HWND combo(const wchar_t **items, int count, int y, int p) {
    HWND h = control(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP,
                     175, y, 360, 220, 0, p);
    for (int i = 0; i < count; ++i) SendMessageW(h, CB_ADDSTRING, 0, (LPARAM)items[i]);
    SendMessageW(h, CB_SETCURSEL, 0, 0);
    return h;
}

static BOOL chooseFile(wchar_t *path, const wchar_t *filter, const wchar_t *title) {
    OPENFILENAMEW ofn = {0};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = window;
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrFilter = filter;
    ofn.lpstrTitle = title;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    return GetOpenFileNameW(&ofn);
}

static BOOL validVMXValue(const wchar_t *text) {
    if (!text[0]) return FALSE;
    for (; *text; ++text) if (*text < 32 || *text == L'"' || *text == L'%') return FALSE;
    return TRUE;
}

static BOOL validName(const wchar_t *text) {
    size_t length = wcslen(text);
    if (!validVMXValue(text) || wcspbrk(text, L"<>:/\\|?*")) return FALSE;
    if (text[0] == L' ' || text[length - 1] == L' ' || text[length - 1] == L'.') return FALSE;
    wchar_t base[101];
    wcscpy(base, text);
    wchar_t *dot = wcschr(base, L'.');
    if (dot) *dot = 0;
    if (!_wcsicmp(base, L"CON") || !_wcsicmp(base, L"PRN") ||
        !_wcsicmp(base, L"AUX") || !_wcsicmp(base, L"NUL") ||
        !_wcsicmp(base, L"CONIN$") || !_wcsicmp(base, L"CONOUT$")) return FALSE;
    if (wcslen(base) == 4 && (!_wcsnicmp(base, L"COM", 3) || !_wcsnicmp(base, L"LPT", 3)) &&
        base[3] >= L'1' && base[3] <= L'9') return FALSE;
    return TRUE;
}

static BOOL getNumber(HWND field, int minimum, int maximum, int *result) {
    wchar_t text[32], *end;
    GetWindowTextW(field, text, 32);
    long value = wcstol(text, &end, 10);
    if (!text[0] || *end || value < minimum || value > maximum) return FALSE;
    *result = (int)value;
    return TRUE;
}

static BOOL readFiles(void) {
    GetWindowTextW(isoEdit, iso, MAX_PATH);
    GetWindowTextW(nameEdit, name, 101);
    GetWindowTextW(folderEdit, parent, MAX_PATH);
    if (!validVMXValue(iso) || !isFile(iso)) { error(L"Choose an existing ISO file. Quotes and percent signs in the path are not supported."); return FALSE; }
    const wchar_t *extension = wcsrchr(iso, L'.');
    if (!extension || _wcsicmp(extension, L".iso")) { error(L"Choose a file ending in .iso."); return FALSE; }
    if (!validName(name)) { error(L"Enter a valid Windows folder name, without quotes, percent signs, or leading/trailing spaces."); return FALSE; }
    DWORD attr = GetFileAttributesW(parent);
    if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY)) { error(L"Choose an existing parent folder."); return FALSE; }
    if (wcslen(parent) + wcslen(name) + 50 >= MAX_PATH) { error(L"Choose a shorter VM name or output path."); return FALSE; }
    swprintf(output, MAX_PATH, L"%ls\\%ls", parent, name);
    if (GetFileAttributesW(output) != INVALID_FILE_ATTRIBUTES) { error(L"That VM folder already exists. Choose a new name; nothing has been overwritten."); return FALSE; }
    return TRUE;
}

static int winRead(void *ctx, uint64_t offset, void *buffer, uint32_t length) {
    LARGE_INTEGER position;
    DWORD got;
    position.QuadPart = (LONGLONG)offset;
    return SetFilePointerEx((HANDLE)ctx, position, NULL, FILE_BEGIN) &&
           ReadFile((HANDLE)ctx, buffer, length, &got, NULL) && got == length;
}

static void runDetect(void) {
    static const wchar_t *osNames[] = {L"Windows 7", L"Windows 10", L"Ubuntu", L"Other Linux", L"Other"};
    wchar_t text[1024], evidence[512], labelText[33];
    IsoInfo info;
    wcscpy(detectedIso, iso);
    HANDLE file = CreateFileW(iso, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    int ok = file != INVALID_HANDLE_VALUE && iso_detect(winRead, file, &info);
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    if (!ok) {
        SetWindowTextW(detectText, L"Auto-detect: couldn't read this ISO's disc information. Choose the settings below manually.");
        return;
    }
    MultiByteToWideChar(CP_ACP, 0, info.evidence, -1, evidence, 512);
    MultiByteToWideChar(CP_ACP, 0, info.label, -1, labelText, 33);
    if (info.os >= 0) SendMessageW(osChoice, CB_SETCURSEL, info.os, 0);
    if (info.arch == ARCH_X64 || info.arch == ARCH_X86) SendMessageW(archChoice, CB_SETCURSEL, info.arch, 0);
    SendMessageW(firmwareChoice, CB_SETCURSEL, info.uefi, 0);
    swprintf(text, 1024, L"Auto-detect: %ls, %ls, %ls.  Disc label \"%ls\". Found: %ls.  Check these and change anything that's wrong.",
        info.os >= 0 ? osNames[info.os] : L"OS not recognised (choose it below)",
        info.arch == ARCH_X64 ? L"64-bit" : info.arch == ARCH_X86 ? L"32-bit" :
        info.arch == ARCH_ARM ? L"ARM" : L"32/64-bit unknown",
        info.uefi ? L"UEFI" : L"BIOS", labelText[0] ? labelText : L"(none)", evidence);
    SetWindowTextW(detectText, text);
    if (info.arch == ARCH_ARM)
        MessageBoxW(window, L"This ISO looks like it's for ARM computers. VMware Workstation on an Intel/AMD PC can't run ARM operating systems.\r\n\r\nYou can continue, but the VM probably won't boot.", L"VMX Lite", MB_OK | MB_ICONWARNING);
}

static BOOL readSettings(void) {
    selectedOS = (int)SendMessageW(osChoice, CB_GETCURSEL, 0, 0);
    selectedArch = (int)SendMessageW(archChoice, CB_GETCURSEL, 0, 0);
    selectedFirmware = (int)SendMessageW(firmwareChoice, CB_GETCURSEL, 0, 0);
    networking = SendMessageW(networkCheck, BM_GETCHECK, 0, 0) == BST_CHECKED;
    if (!getNumber(ramEdit, 512, 65536, &ramMB) ||
        !getNumber(cpuEdit, 1, 8, &cpuCount) || !getNumber(diskEdit, 8, 120, &diskGB)) {
        error(L"Use 512-65536 MB RAM, 1-8 CPU cores, and an 8-120 GB disk."); return FALSE;
    }
    wchar_t os[80], summary[2048];
    GetWindowTextW(osChoice, os, 80);
    swprintf(summary, 2048,
        L"ISO: %ls\r\n\r\nVM: %ls\r\nSave to: %ls\r\n\r\n%ls / %ls / %ls\r\n"
        L"%d MB RAM / %d CPU cores / %d GB growable disk\r\n"
        L"Networking: %ls\r\n\r\n"
        L"Create writes a NEW VM folder and runs VMware's disk utility.\r\n"
        L"It does not install Windows, copy your ISO, or start the VM.\r\n"
        L"Your ISO must stay at the selected location through installation.",
        iso, name, output, os, selectedArch ? L"x86" : L"x64",
        selectedFirmware ? L"UEFI" : L"BIOS", ramMB, cpuCount, diskGB,
        networking ? L"NAT, connected" : L"disconnected");
    SetWindowTextW(review, summary);
    return TRUE;
}

static void showPage(int p) {
    page = p;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < pageCounts[i]; ++j)
            ShowWindow(pages[i][j], i == p ? SW_SHOW : SW_HIDE);
    SetWindowTextW(heading, p == 0 ? L"1. Select your installer" :
                              p == 1 ? L"2. Choose VM settings" : L"3. Review and create");
    EnableWindow(backButton, p > 0);
    SetWindowTextW(nextButton, p == 2 ? L"Create VM" : L"Next >");
    SetFocus(nextButton);
}

static BOOL locateManager(void) {
    const wchar_t *variables[] = { L"ProgramFiles(x86)", L"ProgramFiles" };
    for (int i = 0; i < 2; ++i) {
        wchar_t base[MAX_PATH];
        DWORD length = GetEnvironmentVariableW(variables[i], base, MAX_PATH);
        if (!length || length >= MAX_PATH - 65) continue;
        swprintf(manager, MAX_PATH, L"%ls\\VMware\\VMware Workstation\\vmware-vdiskmanager.exe", base);
        if (isFile(manager)) return TRUE;
    }
    manager[0] = 0;
    return chooseFile(manager, L"VMware disk utility\0vmware-vdiskmanager.exe\0\0",
                      L"Locate vmware-vdiskmanager.exe in your VMware Workstation folder");
}

static BOOL writeConfig(void) {
    wchar_t text[8192];
    swprintf(text, 8192,
        L".encoding = \"UTF-8\"\r\nconfig.version = \"8\"\r\nvirtualHW.version = \"14\"\r\n"
        L"displayName = \"%ls\"\r\nguestOS = \"%ls\"\r\nfirmware = \"%ls\"\r\n"
        L"memsize = \"%d\"\r\nnumvcpus = \"%d\"\r\ncpuid.coresPerSocket = \"%d\"\r\n"
        L"ide0:0.present = \"TRUE\"\r\nide0:0.fileName = \"disk.vmdk\"\r\nide0:0.deviceType = \"disk\"\r\n"
        L"ide1:0.present = \"TRUE\"\r\nide1:0.deviceType = \"cdrom-image\"\r\n"
        L"ide1:0.fileName = \"%ls\"\r\nide1:0.startConnected = \"TRUE\"\r\n"
        L"ethernet0.present = \"TRUE\"\r\nethernet0.connectionType = \"nat\"\r\n"
        L"ethernet0.virtualDev = \"e1000\"\r\nethernet0.addressType = \"generated\"\r\n"
        L"ethernet0.startConnected = \"%ls\"\r\nusb.present = \"TRUE\"\r\nehci.present = \"TRUE\"\r\n"
        L"sound.present = \"FALSE\"\r\nfloppy0.present = \"FALSE\"\r\nmks.enable3d = \"FALSE\"\r\n"
        L"isolation.tools.copy.disable = \"TRUE\"\r\nisolation.tools.paste.disable = \"TRUE\"\r\n"
        L"isolation.tools.hgfs.disable = \"TRUE\"\r\ntools.syncTime = \"FALSE\"\r\n"
        L"bios.bootOrder = \"hdd,cdrom\"\r\n",
        name, guestIDs[selectedOS][selectedArch], selectedFirmware ? L"efi" : L"bios",
        ramMB, cpuCount, cpuCount, iso, networking ? L"TRUE" : L"FALSE");
    char utf8[16384];
    int bytes = WideCharToMultiByte(CP_UTF8, 0, text, -1, utf8, sizeof(utf8), NULL, NULL);
    if (!bytes) return FALSE;
    HANDLE file = CreateFileW(vmxPath, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return FALSE;
    DWORD written;
    BOOL ok = WriteFile(file, utf8, (DWORD)bytes - 1, &written, NULL) && written == (DWORD)bytes - 1;
    CloseHandle(file);
    return ok;
}

static void beginCreation(void) {
    if (!readFiles() || !readSettings() || !locateManager()) return;
    if (!CreateDirectoryW(output, NULL)) { error(L"Could not create the new VM folder. Check permissions and free space."); return; }
    swprintf(diskPath, MAX_PATH, L"%ls\\disk.vmdk", output);
    swprintf(vmxPath, MAX_PATH, L"%ls\\machine.vmx", output);
    wchar_t logPath[MAX_PATH], command[1024];
    swprintf(logPath, MAX_PATH, L"%ls\\disk-creation.log", output);
    SECURITY_ATTRIBUTES security = { sizeof(security), NULL, TRUE };
    HANDLE log = CreateFileW(logPath, GENERIC_WRITE, FILE_SHARE_READ, &security, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    HANDLE input = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               &security, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (log == INVALID_HANDLE_VALUE || input == INVALID_HANDLE_VALUE) {
        if (log != INVALID_HANDLE_VALUE) CloseHandle(log);
        if (input != INVALID_HANDLE_VALUE) CloseHandle(input);
        error(L"Could not create the disk log. An empty or partial VM folder remains; inspect it before retrying.");
        return;
    }
    swprintf(command, 1024, L"\"%ls\" -c -s %dGB -a ide -t 0 \"%ls\"", manager, diskGB, diskPath);
    STARTUPINFOW startup = {0};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = input;
    startup.hStdOutput = startup.hStdError = log;
    PROCESS_INFORMATION process = {0};
    BOOL started = CreateProcessW(manager, command, NULL, NULL, TRUE, CREATE_NO_WINDOW,
                                  NULL, NULL, &startup, &process);
    CloseHandle(log);
    CloseHandle(input);
    if (!started) { error(L"VMware's disk utility could not start. Check your VMware installation. The new VM folder was retained."); return; }
    CloseHandle(process.hThread);
    diskProcess = process.hProcess;
    EnableWindow(nextButton, FALSE);
    EnableWindow(backButton, FALSE);
    SetWindowTextW(status, L"Creating the blank disk. Please wait...");
    if (!SetTimer(window, 1, 200, NULL)) {
        WaitForSingleObject(diskProcess, INFINITE);
        PostMessageW(window, WM_TIMER, 1, 0);
    }
}

static void checkCreation(void) {
    if (!diskProcess || WaitForSingleObject(diskProcess, 0) != WAIT_OBJECT_0) return;
    DWORD exitCode;
    GetExitCodeProcess(diskProcess, &exitCode);
    CloseHandle(diskProcess);
    diskProcess = NULL;
    KillTimer(window, 1);
    if (exitCode || !isFile(diskPath) || !writeConfig()) {
        SetWindowTextW(status, L"Creation failed. Inspect the new VM folder and disk-creation.log.");
        error(L"Could not finish the VM. Inspect disk-creation.log in the new folder. Partial files were kept; use a new VM name to retry.");
        EnableWindow(backButton, TRUE);
        return;
    }
    finished = TRUE;
    SetWindowTextW(status, L"Done. Open machine.vmx in VMware to install your OS.");
    SetWindowTextW(heading, L"Your virtual machine is ready to install");
    SetWindowTextW(review,
        L"Created machine.vmx and a blank, growable disk.vmdk.\r\n\r\n"
        L"Click Open folder, then open machine.vmx in VMware Workstation.\r\n\r\n"
        L"Power on to install your operating system from the selected ISO.\r\n\r\n"
        L"After the installer's first restart, do NOT press a key to boot from CD/DVD again.\r\n"
        L"Disconnect the ISO in VMware settings once installation is finished.\r\n\r\n"
        L"No operating system or license is included.");
    SetWindowTextW(nextButton, L"Open folder");
    EnableWindow(nextButton, TRUE);
}

static LRESULT CALLBACK windowProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ISO_PICK: {
            wchar_t path[MAX_PATH] = L"";
            if (chooseFile(path, L"ISO images (*.iso)\0*.iso\0\0", L"Choose installer ISO"))
                SetWindowTextW(isoEdit, path);
            return 0;
        }
        case FOLDER_PICK: {
            BROWSEINFOW info = {0};
            info.hwndOwner = window;
            info.lpszTitle = L"Choose a parent folder for the new VM";
            info.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
            PIDLIST_ABSOLUTE result = SHBrowseForFolderW(&info);
            wchar_t path[MAX_PATH];
            if (result) {
                if (SHGetPathFromIDListW(result, path)) SetWindowTextW(folderEdit, path);
                CoTaskMemFree(result);
            }
            return 0;
        }
        case BACK: if (!diskProcess && page > 0) showPage(page - 1); return 0;
        case NEXT:
            if (diskProcess) return 0;
            if (finished) { ShellExecuteW(window, L"open", output, NULL, NULL, SW_SHOWNORMAL); return 0; }
            if (page == 0 && readFiles()) { if (wcscmp(iso, detectedIso)) runDetect(); showPage(1); }
            else if (page == 1 && readSettings()) showPage(2);
            else if (page == 2) beginCreation();
            return 0;
        }
        break;
    case WM_TIMER: checkCreation(); return 0;
    case WM_CLOSE:
        if (diskProcess) { MessageBoxW(window, L"Please wait for disk creation to finish before closing.", L"VMX Lite", MB_OK); return 0; }
        DestroyWindow(h); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, PWSTR command, int show) {
    (void)previous; (void)command;
    SetProcessDPIAware();
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    WNDCLASSW wc = {0};
    wc.lpfnWndProc = windowProc;
    wc.hInstance = instance;
    wc.lpszClassName = L"VmxLiteWizard";
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hIcon = LoadIconW(NULL, IDI_APPLICATION);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    RegisterClassW(&wc);
    HDC screen = GetDC(NULL);
    dpi = GetDeviceCaps(screen, LOGPIXELSY);
    ReleaseDC(NULL, screen);
    if (dpi < 96) dpi = 96;
    RECT rect = {0, 0, S(660), S(595)};
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&rect, style, FALSE);
    int width = rect.right - rect.left, height = rect.bottom - rect.top;
    window = CreateWindowW(wc.lpszClassName, L"VMX Lite - VMware setup wizard", style,
        (GetSystemMetrics(SM_CXSCREEN) - width) / 2,
        (GetSystemMetrics(SM_CYSCREEN) - height) / 2, width, height, NULL, NULL, instance, NULL);
    if (!window) return 1;
    NONCLIENTMETRICSW metrics = {0};
    metrics.cbSize = sizeof(metrics);
    if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0)) {
        font = CreateFontIndirectW(&metrics.lfMessageFont);
    } else {
        font = CreateFontW(-MulDiv(9, dpi, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    }
    heading = control(L"STATIC", L"", 0, 24, 18, 612, 32, 0, -1);
    label(L"Installer ISO", 70, 0);
    isoEdit = edit(L"", 70, 355, 0, MAX_PATH - 1);
    control(L"BUTTON", L"Browse...", WS_TABSTOP, 542, 69, 94, 30, ISO_PICK, 0);
    label(L"VM name", 120, 0);
    nameEdit = edit(L"My VM", 120, 355, 0, 100);
    wchar_t documents[MAX_PATH] = L"";
    SHGetFolderPathW(NULL, CSIDL_PERSONAL, NULL, SHGFP_TYPE_CURRENT, documents);
    label(L"Save inside", 170, 0);
    folderEdit = edit(documents, 170, 355, 0, MAX_PATH - 1);
    control(L"BUTTON", L"Browse...", WS_TABSTOP, 542, 169, 94, 30, FOLDER_PICK, 0);
    control(L"STATIC",
        L"Creates a new VM folder inside the selected location.\r\n\r\n"
        L"On the next page, the wizard reads your ISO and fills in the OS, 32/64-bit and BIOS/UEFI settings for you to check.\r\n\r\n"
        L"Run this wizard on your main Windows PC, not inside the guest. Requires VMware Workstation and its disk utility. "
        L"ARM images are not supported.",
        0, 24, 230, 612, 180, 0, 0);
    const wchar_t *oses[] = {L"Windows 7", L"Windows 10", L"Ubuntu", L"Other Linux", L"Other"};
    const wchar_t *arches[] = {L"x64 (64-bit)", L"x86 (32-bit)"};
    const wchar_t *firmwares[] = {L"BIOS", L"UEFI"};
    detectText = control(L"STATIC", L"", 0, 24, 58, 612, 84, 0, 1);
    label(L"Guest OS", 150, 1); osChoice = combo(oses, 5, 150, 1);
    label(L"Architecture", 190, 1); archChoice = combo(arches, 2, 190, 1);
    label(L"Firmware", 230, 1); firmwareChoice = combo(firmwares, 2, 230, 1);
    label(L"RAM (MB)", 270, 1); ramEdit = edit(L"4096", 270, 150, 1, 5);
    label(L"CPU cores", 310, 1); cpuEdit = edit(L"2", 310, 150, 1, 1);
    label(L"Disk size (GB)", 350, 1); diskEdit = edit(L"60", 350, 150, 1, 3);
    networkCheck = control(L"BUTTON", L"Connect networking at startup (NAT)",
        BS_AUTOCHECKBOX | WS_TABSTOP, 175, 390, 445, 28, 0, 1);
    control(L"STATIC",
        L"Windows 7 media normally needs BIOS. Windows 11 TPM setup is not included. "
        L"Keep RAM and CPU within what your PC can spare.",
        0, 24, 428, 612, 52, 0, 1);
    review = control(L"EDIT", L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | WS_TABSTOP,
        24, 65, 612, 410, 0, 2);
    status = control(L"STATIC", L"No installer. No PowerShell. No administrator rights required.",
        0, 24, 490, 612, 44, 0, -1);
    backButton = control(L"BUTTON", L"< Back", WS_TABSTOP, 400, 545, 104, 32, BACK, -1);
    nextButton = control(L"BUTTON", L"Next >", WS_TABSTOP | BS_DEFPUSHBUTTON, 514, 545, 122, 32, NEXT, -1);
    int argCount = 0;
    LPWSTR *args = CommandLineToArgvW(GetCommandLineW(), &argCount);
    if (args) {
        if (argCount > 1 && wcslen(args[1]) < MAX_PATH) SetWindowTextW(isoEdit, args[1]);
        LocalFree(args);
    }
    showPage(0);
    ShowWindow(window, show);
    UpdateWindow(window);
    MSG message;
    while (GetMessageW(&message, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(window, &message)) { TranslateMessage(&message); DispatchMessageW(&message); }
    }
    DeleteObject(font);
    CoUninitialize();
    return 0;
}
