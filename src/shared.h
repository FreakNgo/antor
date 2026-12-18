/* Names shared by the browser and its setup program. */
#define APP_NAME L"Antify Browser"
#define APP_VERSION L"2.5.0"
#define APP_CLASS L"AntifyBrowser"
#define APP_CLASS_PRIVATE L"AntifyIncognito"
#define APP_EXE L"AntifyBrowser.exe"
#define APP_DLL L"WebView2Loader.dll"
#define APP_LINK L"Antify Browser.lnk"
#define UNINSTALL_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\AntifyBrowser"

/* Ask every running browser window to close and wait for it. */
static void close_running_browser(void) {
    for (int i = 0; i < 80; i++) {
        HWND w = FindWindowW(APP_CLASS, NULL);
        if (!w) w = FindWindowW(APP_CLASS_PRIVATE, NULL);
        if (!w) return;
        if (i % 20 == 0) PostMessageW(w, WM_CLOSE, 0, 0);
        Sleep(100);
    }
}
static void shortcut_path(const KNOWNFOLDERID *folder, wchar_t *out) {
    PWSTR base = NULL;
    out[0] = 0;
    if (SUCCEEDED(SHGetKnownFolderPath(folder, 0, NULL, &base))) { swprintf(out, MAX_PATH, L"%ls\\%ls", base, APP_LINK); CoTaskMemFree(base); }
}
static int installed_dir(wchar_t *out) {
    DWORD n = MAX_PATH * sizeof(wchar_t);
    out[0] = 0;
    return RegGetValueW(HKEY_CURRENT_USER, UNINSTALL_KEY, L"InstallLocation", RRF_RT_REG_SZ, NULL, out, &n) == ERROR_SUCCESS && out[0];
}
