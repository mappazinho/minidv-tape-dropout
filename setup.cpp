// Setup program for MiniDV Tape Dropout: one file with the plugin inside. Installs, updates and removes it.
#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>
#include <string>
#pragma comment(lib, "comctl32")
#pragma comment(lib, "shell32")
#pragma comment(lib, "ole32")
#pragma comment(lib, "user32")
using std::wstring;

static const wchar_t *NAME = L"MiniDV Tape Dropout";
enum { INSTALL = 101, REMOVE_IT = 102 };

static int ask(PCWSTR heading, const wstring &text, PCWSTR icon, const TASKDIALOG_BUTTON *own = nullptr, UINT count = 0, int standard = TDCBF_CLOSE_BUTTON) {
    TASKDIALOGCONFIG c = {sizeof c};
    c.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_SIZE_TO_CONTENT;
    c.pszWindowTitle = NAME; c.pszMainInstruction = heading; c.pszContent = text.c_str(); c.pszMainIcon = icon;
    c.pButtons = own; c.cButtons = count; c.dwCommonButtons = standard;
    int pressed = IDCANCEL;
    TaskDialogIndirect(&c, &pressed, nullptr, nullptr);
    return pressed;
}

static wstring why(DWORD error) {
    if (error == ERROR_SHARING_VIOLATION || error == ERROR_ACCESS_DENIED || error == ERROR_USER_MAPPED_FILE)
        return L"The plugin is probably in use. Close your video editor, then try again.";
    wchar_t s[512] = L"Unknown error.";
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, error, 0, s, 512, nullptr);
    return s;
}

static DWORD install(const wstring &folder, const wstring &file) {
    HRSRC r = FindResourceW(nullptr, L"PLUGIN", RT_RCDATA);
    HGLOBAL g = r ? LoadResource(nullptr, r) : nullptr;
    if (!g) return ERROR_RESOURCE_DATA_NOT_FOUND;
    int made = SHCreateDirectoryExW(nullptr, folder.c_str(), nullptr);
    if (made != ERROR_SUCCESS && made != ERROR_ALREADY_EXISTS) return made;
    wstring part = file + L".part";                                        // the old plugin stays until the new one is complete
    HANDLE h = CreateFileW(part.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return GetLastError();
    DWORD size = SizeofResource(nullptr, r), written = 0, error = 0;
    if (!WriteFile(h, LockResource(g), size, &written, nullptr)) error = GetLastError(); else if (written != size) error = ERROR_WRITE_FAULT;
    CloseHandle(h);
    if (!error && !MoveFileExW(part.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) error = GetLastError();
    if (error) DeleteFileW(part.c_str());
    return error;
}

static DWORD removeIt(const wstring &bundle, const wstring &file) {
    if (!DeleteFileW(file.c_str())) return GetLastError();
    for (PCWSTR d : {L"\\Contents\\Win64", L"\\Contents", L""}) RemoveDirectoryW((bundle + d).c_str());   // only goes if it is empty
    return 0;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    wstring plugins;
#ifdef TEST_DIR
    plugins = TEST_DIR;
#else
    PWSTR common = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_ProgramFilesCommon, 0, nullptr, &common))) { ask(L"Setup cannot find the Program Files folder", L"", TD_ERROR_ICON); return 1; }
    plugins = wstring(common) + L"\\OFX\\Plugins";
    CoTaskMemFree(common);
#endif
    wstring bundle = plugins + L"\\MiniDVDropout.ofx.bundle", folder = bundle + L"\\Contents\\Win64", file = folder + L"\\MiniDVDropout.ofx";
    bool there = GetFileAttributesW(file.c_str()) != INVALID_FILE_ATTRIBUTES;

    TASKDIALOG_BUTTON first[] = {{INSTALL, L"Install"}}, again[] = {{INSTALL, L"Update"}, {REMOVE_IT, L"Remove"}};
    int what = there ? ask(L"MiniDV Tape Dropout is already installed", L"Do you want to update it with this version, or remove it?\n\nClose your video editor first.", TD_INFORMATION_ICON, again, 2, TDCBF_CANCEL_BUTTON)
                     : ask(L"Install MiniDV Tape Dropout?", L"It goes in the folder where VEGAS Pro and other OFX video editors look for effects:\n" + plugins + L"\n\nClose your video editor first.", TD_INFORMATION_ICON, first, 1, TDCBF_CANCEL_BUTTON);
    if (what != INSTALL && what != REMOVE_IT) return 2;
    while (DWORD error = what == INSTALL ? install(folder, file) : removeIt(bundle, file))
        if (ask(what == INSTALL ? L"The plugin could not be installed" : L"The plugin could not be removed", why(error), TD_ERROR_ICON, nullptr, 0, TDCBF_RETRY_BUTTON | TDCBF_CANCEL_BUTTON) != IDRETRY) return 1;
    if (what == INSTALL) ask(L"Installed", L"Open your video editor and look for \"MiniDV Tape Dropout\" in the video effects.", TD_INFORMATION_ICON);
    else ask(L"Removed", L"MiniDV Tape Dropout is no longer on this computer.", TD_INFORMATION_ICON);
    return 0;
}
