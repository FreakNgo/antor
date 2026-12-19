/* Names shared by the browser and its setup program. */
#define APP_NAME L"Antor"
#define APP_VERSION L"2.9.1"
#define APP_REPO L"FreakNgo/antor"
#define APP_CLASS L"Antor"
#define APP_CLASS_PRIVATE L"AntorIncognito"
#define APP_EXE L"Antor.exe"
#define APP_DLL L"WebView2Loader.dll"
#define APP_LINK L"Antor.lnk"
#define UNINSTALL_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Antor"

/* Ask every running browser window to close and wait for it. */
static HWND find_browser_window(void) {
    static const wchar_t *const classes[] = { APP_CLASS, APP_CLASS_PRIVATE, L"AntifyBrowser", L"AntifyIncognito" };   /* last two: before the rename */
    for (int i = 0; i < 4; i++) { HWND w = FindWindowW(classes[i], NULL); if (w) return w; }
    return NULL;
}
static void close_running_browser(void) {
    for (int i = 0; i < 80; i++) {
        HWND w = find_browser_window();
        if (!w) return;
        if (i % 20 == 0) PostMessageW(w, WM_CLOSE, 0, 0xA17);   /* 0xA17: skip the "download running" question */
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

/* ---- listing the browser in Windows (Settings > Default apps). Windows only lets the person
 * choose the default, so this registers the browser and the settings page does the rest. ---- */
#define DEFAULT_URL_ID L"AntorURL"
#define DEFAULT_HTML_ID L"AntorHTML"
#define CAPS_KEY L"Software\\Clients\\StartMenuInternet\\Antor"
#define REGAPP_NAME L"Antor"
static void reg_put(const wchar_t *key, const wchar_t *name, const wchar_t *value) {
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, key, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL) != ERROR_SUCCESS) return;
    RegSetValueExW(k, name, 0, REG_SZ, (const BYTE *)value, (DWORD)((wcslen(value) + 1) * sizeof *value));
    RegCloseKey(k);
}
static void register_browser(const wchar_t *exe) {
    wchar_t key[300], val[MAX_PATH + 40];
    const wchar_t *ids[2] = { DEFAULT_URL_ID, DEFAULT_HTML_ID };
    for (int i = 0; i < 2; i++) {
        swprintf(key, 300, L"Software\\Classes\\%ls", ids[i]);
        reg_put(key, NULL, i ? L"Antor document" : L"Antor URL");
        if (!i) reg_put(key, L"URL Protocol", L"");
        swprintf(key, 300, L"Software\\Classes\\%ls\\DefaultIcon", ids[i]);
        swprintf(val, MAX_PATH + 40, L"\"%ls\",0", exe); reg_put(key, NULL, val);
        swprintf(key, 300, L"Software\\Classes\\%ls\\shell\\open\\command", ids[i]);
        swprintf(val, MAX_PATH + 40, L"\"%ls\" \"%%1\"", exe); reg_put(key, NULL, val);
    }
    reg_put(CAPS_KEY, NULL, REGAPP_NAME);
    reg_put(CAPS_KEY L"\\Capabilities", L"ApplicationName", REGAPP_NAME);
    reg_put(CAPS_KEY L"\\Capabilities", L"ApplicationDescription", L"A lightweight browser with a built-in ad blocker");
    swprintf(val, MAX_PATH + 40, L"%ls,0", exe); reg_put(CAPS_KEY L"\\Capabilities", L"ApplicationIcon", val);
    reg_put(CAPS_KEY L"\\Capabilities\\URLAssociations", L"http", DEFAULT_URL_ID);
    reg_put(CAPS_KEY L"\\Capabilities\\URLAssociations", L"https", DEFAULT_URL_ID);
    reg_put(CAPS_KEY L"\\Capabilities\\FileAssociations", L".htm", DEFAULT_HTML_ID);
    reg_put(CAPS_KEY L"\\Capabilities\\FileAssociations", L".html", DEFAULT_HTML_ID);
    reg_put(CAPS_KEY L"\\Capabilities\\FileAssociations", L".xhtml", DEFAULT_HTML_ID);
    swprintf(val, MAX_PATH + 40, L"\"%ls\"", exe); reg_put(CAPS_KEY L"\\shell\\open\\command", NULL, val);
    reg_put(L"Software\\RegisteredApplications", REGAPP_NAME, CAPS_KEY L"\\Capabilities");
}
static void unregister_browser(void) {
    HKEY k;
    SHDeleteKeyW(HKEY_CURRENT_USER, L"Software\\Classes\\" DEFAULT_URL_ID);
    SHDeleteKeyW(HKEY_CURRENT_USER, L"Software\\Classes\\" DEFAULT_HTML_ID);
    SHDeleteKeyW(HKEY_CURRENT_USER, CAPS_KEY);
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\RegisteredApplications", 0, KEY_SET_VALUE, &k) == ERROR_SUCCESS) {
        RegDeleteValueW(k, REGAPP_NAME); RegCloseKey(k);
    }
}
static int is_default_browser(void) {
    wchar_t id[80]; DWORD n = sizeof id;
    return RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\Shell\\Associations\\UrlAssociations\\https\\UserChoice",
                        L"ProgId", RRF_RT_REG_SZ, NULL, id, &n) == ERROR_SUCCESS && !wcscmp(id, DEFAULT_URL_ID);
}

/* ---- coming from "Antify Browser" (versions up to 2.6): the same program under its new name.
 * Setup removes the old files, shortcuts and Windows entries and moves the data folder over,
 * so bookmarks, history, settings and sign-ins carry on. ---- */
#define OLD_UNINSTALL_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\AntifyBrowser"
static void legacy_remove(void) {
    wchar_t dir[MAX_PATH] = L"", p[MAX_PATH + 40];
    DWORD n = sizeof dir;
    int had = RegGetValueW(HKEY_CURRENT_USER, OLD_UNINSTALL_KEY, L"InstallLocation", RRF_RT_REG_SZ, NULL, dir, &n) == ERROR_SUCCESS && dir[0];
    if (had) {
        swprintf(p, MAX_PATH + 40, L"%ls\\AntifyBrowser.exe", dir); DeleteFileW(p);
        swprintf(p, MAX_PATH + 40, L"%ls\\%ls", dir, APP_DLL); DeleteFileW(p);
        RemoveDirectoryW(dir);                                  /* only succeeds when empty */
    }
    for (int i = 0; i < 2; i++) {
        PWSTR base = NULL;
        if (SUCCEEDED(SHGetKnownFolderPath(i ? &FOLDERID_Desktop : &FOLDERID_Programs, 0, NULL, &base))) {
            swprintf(p, MAX_PATH + 40, L"%ls\\Antify Browser.lnk", base); DeleteFileW(p);
            CoTaskMemFree(base);
        }
    }
    RegDeleteKeyW(HKEY_CURRENT_USER, OLD_UNINSTALL_KEY);
    SHDeleteKeyW(HKEY_CURRENT_USER, L"Software\\Classes\\AntifyBrowserURL");
    SHDeleteKeyW(HKEY_CURRENT_USER, L"Software\\Classes\\AntifyBrowserHTML");
    SHDeleteKeyW(HKEY_CURRENT_USER, L"Software\\Clients\\StartMenuInternet\\AntifyBrowser");
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\RegisteredApplications", 0, KEY_SET_VALUE, &k) == ERROR_SUCCESS) {
        RegDeleteValueW(k, L"Antify Browser"); RegCloseKey(k);
    }
}
static int legacy_desktop_link(void) {
    PWSTR base = NULL; wchar_t p[MAX_PATH + 40]; int yes = 0;
    if (SUCCEEDED(SHGetKnownFolderPath(&FOLDERID_Desktop, 0, NULL, &base))) {
        swprintf(p, MAX_PATH + 40, L"%ls\\Antify Browser.lnk", base);
        yes = GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES;
        CoTaskMemFree(base);
    }
    return yes;
}
static int legacy_installed(void) {
    return RegGetValueW(HKEY_CURRENT_USER, OLD_UNINSTALL_KEY, L"InstallLocation", RRF_RT_REG_SZ, NULL, NULL, NULL) == ERROR_SUCCESS;
}
/* %LOCALAPPDATA%\\AntifyBrowser -> %LOCALAPPDATA%\\Antor, once, only when the new folder is not there yet */
static void legacy_move_data(void) {
    PWSTR base = NULL; wchar_t from[MAX_PATH], to[MAX_PATH];
    if (FAILED(SHGetKnownFolderPath(&FOLDERID_LocalAppData, 0, NULL, &base))) return;
    swprintf(from, MAX_PATH, L"%ls\\AntifyBrowser", base);
    swprintf(to, MAX_PATH, L"%ls\\Antor", base);
    CoTaskMemFree(base);
    if (GetFileAttributesW(from) == INVALID_FILE_ATTRIBUTES || GetFileAttributesW(to) != INVALID_FILE_ATTRIBUTES) return;
    for (int i = 0; i < 20; i++) {                              /* the old engine processes may need a moment to let go */
        if (MoveFileExW(from, to, 0)) return;
        Sleep(250);
    }
}
