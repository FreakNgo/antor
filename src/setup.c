/* Antor-Setup.exe: a small dark wizard that copies the browser to this PC,
 * adds Start menu / desktop shortcuts and registers it under Settings > Apps.
 * Per user, no administrator rights. "/quiet" installs without any window. */
#define COBJMACROS
#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <windowsx.h>
#include <objbase.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <dwmapi.h>
#include <stdio.h>
#include <wchar.h>
#include "shared.h"

enum { P_WELCOME, P_OPTIONS, P_WORKING, P_DONE };
enum { H_NONE, H_NEXT, H_BACK, H_CANCEL, H_CHANGE, H_START, H_DESK, H_LAUNCH };
static HINSTANCE g_inst;
static HWND g_wnd;
static int g_page, g_start = 1, g_desk = 1, g_launch = 1, g_update, g_step, g_hot;
static wchar_t g_dir[MAX_PATH], g_error[400];
static UINT g_dpi = 96;
static HFONT g_font, g_bold, g_head;
static struct { int id; RECT r; } g_hit[8];
static int g_hits;
static int S(int v) { return MulDiv(v, (int)g_dpi, 96); }

/* ------------------------------------------------------------------ installing */
static int write_resource(int id, const wchar_t *name, DWORD *size) {
    HRSRC r = FindResourceW(g_inst, MAKEINTRESOURCEW(id), RT_RCDATA);
    if (!r) return 0;
    DWORD len = SizeofResource(g_inst, r), wrote = 0;
    const void *data = LockResource(LoadResource(g_inst, r));
    wchar_t path[MAX_PATH], tmp[MAX_PATH + 8];
    swprintf(path, MAX_PATH, L"%ls\\%ls", g_dir, name);
    swprintf(tmp, MAX_PATH + 8, L"%ls.new", path);
    HANDLE f = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    int ok = WriteFile(f, data, len, &wrote, NULL) && wrote == len;
    CloseHandle(f);
    for (int i = 0; ok && i < 40; i++) {               /* the old file may still be closing */
        if (MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING)) { *size += len; return 1; }
        Sleep(150);
    }
    DeleteFileW(tmp);
    return 0;
}
static int make_shortcut(const KNOWNFOLDERID *folder) {
    wchar_t link[MAX_PATH], exe[MAX_PATH];
    IShellLinkW *sl = NULL; IPersistFile *pf = NULL;
    int ok = 0;
    shortcut_path(folder, link);
    if (!link[0]) return 0;
    swprintf(exe, MAX_PATH, L"%ls\\%ls", g_dir, APP_EXE);
    if (FAILED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&sl))) return 0;
    IShellLinkW_SetPath(sl, exe);
    IShellLinkW_SetWorkingDirectory(sl, g_dir);
    IShellLinkW_SetDescription(sl, L"Lightweight web browser with ad blocker");
    IShellLinkW_SetIconLocation(sl, exe, 0);
    if (SUCCEEDED(IShellLinkW_QueryInterface(sl, &IID_IPersistFile, (void **)&pf))) {
        ok = SUCCEEDED(IPersistFile_Save(pf, link, TRUE));
        IPersistFile_Release(pf);
    }
    IShellLinkW_Release(sl);
    return ok;
}
static void reg_text(HKEY k, const wchar_t *name, const wchar_t *v) {
    RegSetValueExW(k, name, 0, REG_SZ, (const BYTE *)v, (DWORD)((wcslen(v) + 1) * sizeof *v));
}
static void reg_num(HKEY k, const wchar_t *name, DWORD v) { RegSetValueExW(k, name, 0, REG_DWORD, (const BYTE *)&v, sizeof v); }
static void step(int n) {
    g_step = n;
    if (g_wnd) { InvalidateRect(g_wnd, NULL, FALSE); UpdateWindow(g_wnd); Sleep(160); }
}
static int install(void) {
    wchar_t old[MAX_PATH], path[MAX_PATH], cmd[MAX_PATH + 40], link[MAX_PATH];
    DWORD size = 0;
    int had = installed_dir(old);
    step(1);
    close_running_browser();
    legacy_remove();                                   /* "Antify Browser" 2.6 and older */
    legacy_move_data();
    int made = SHCreateDirectoryExW(NULL, g_dir, NULL);
    if (made != ERROR_SUCCESS && made != ERROR_ALREADY_EXISTS && made != ERROR_FILE_EXISTS) {
        swprintf(g_error, 400, L"Could not create the folder. Choose another one.");
        return 0;
    }
    step(2);
    if (!write_resource(201, APP_EXE, &size) || !write_resource(202, APP_DLL, &size)) {
        swprintf(g_error, 400, L"Could not copy the files. Close Antor, check free space and try again.");
        return 0;
    }
    step(3);
    PWSTR local = NULL;                                /* version 1 kept its loader with the settings */
    if (SUCCEEDED(SHGetKnownFolderPath(&FOLDERID_LocalAppData, 0, NULL, &local))) {
        swprintf(path, MAX_PATH, L"%ls\\Antor\\%ls", local, APP_DLL);
        CoTaskMemFree(local);
        wchar_t same[MAX_PATH];
        swprintf(same, MAX_PATH, L"%ls\\%ls", g_dir, APP_DLL);
        if (_wcsicmp(path, same)) DeleteFileW(path);
    }
    if (had && _wcsicmp(old, g_dir)) {                 /* moved: remove the previous copy */
        swprintf(path, MAX_PATH, L"%ls\\%ls", old, APP_EXE); DeleteFileW(path);
        swprintf(path, MAX_PATH, L"%ls\\%ls", old, APP_DLL); DeleteFileW(path);
        RemoveDirectoryW(old);                         /* only succeeds if empty */
    }
    if (g_start) make_shortcut(&FOLDERID_Programs);
    else { shortcut_path(&FOLDERID_Programs, link); DeleteFileW(link); }
    if (g_desk) make_shortcut(&FOLDERID_Desktop);
    step(4);
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, UNINSTALL_KEY, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL) == ERROR_SUCCESS) {
        reg_text(k, L"DisplayName", APP_NAME);
        reg_text(k, L"DisplayVersion", APP_VERSION);
        reg_text(k, L"Publisher", L"Antify");
        reg_text(k, L"InstallLocation", g_dir);
        swprintf(path, MAX_PATH, L"%ls\\%ls", g_dir, APP_EXE);
        reg_text(k, L"DisplayIcon", path);
        swprintf(cmd, MAX_PATH + 40, L"\"%ls\" --uninstall", path);
        reg_text(k, L"UninstallString", cmd);
        swprintf(cmd, MAX_PATH + 40, L"\"%ls\" --uninstall --quiet", path);
        reg_text(k, L"QuietUninstallString", cmd);
        reg_num(k, L"EstimatedSize", size / 1024);
        reg_num(k, L"NoModify", 1);
        reg_num(k, L"NoRepair", 1);
        RegCloseKey(k);
    }
    register_browser(path);
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);   /* make Windows redraw cached icons */
    step(5);
    return 1;
}

/* ------------------------------------------------------------------ wizard window */
static void fill(HDC dc, int x, int y, int w, int h, COLORREF c) {
    RECT r = { x, y, x + w, y + h }; HBRUSH b = CreateSolidBrush(c); FillRect(dc, &r, b); DeleteObject(b);
}
static void say(HDC dc, const wchar_t *s, int x, int y, int w, int h, HFONT f, COLORREF c, UINT flags) {
    RECT r = { x, y, x + w, y + h };
    SelectObject(dc, f); SetTextColor(dc, c); DrawTextW(dc, s, -1, &r, flags | DT_NOPREFIX);
}
static void add_hit(int id, int x, int y, int w, int h) {
    if (g_hits < 8) { g_hit[g_hits].id = id; SetRect(&g_hit[g_hits].r, x, y, x + w, y + h); g_hits++; }
}
static void button(HDC dc, int id, const wchar_t *label, int x, int y, int w, int primary) {
    COLORREF c = primary ? (g_hot == id ? RGB(111, 163, 255) : RGB(79, 140, 255)) : (g_hot == id ? RGB(52, 55, 64) : RGB(38, 40, 47));
    HBRUSH b = CreateSolidBrush(c); HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, GetStockObject(NULL_PEN));
    RoundRect(dc, x, y, x + w, y + S(32), S(10), S(10));
    SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(b);
    say(dc, label, x, y, w, S(32), g_bold, primary ? RGB(12, 14, 20) : RGB(225, 227, 233), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    add_hit(id, x, y, w, S(32));
}
static void check(HDC dc, int id, const wchar_t *label, int x, int y, int on) {
    fill(dc, x, y + S(3), S(18), S(18), on ? RGB(79, 140, 255) : RGB(58, 61, 70));
    if (on) {
        HPEN p = CreatePen(PS_SOLID, S(2), RGB(12, 14, 20)); HGDIOBJ o = SelectObject(dc, p);
        MoveToEx(dc, x + S(4), y + S(12), NULL); LineTo(dc, x + S(8), y + S(16)); LineTo(dc, x + S(14), y + S(8));
        SelectObject(dc, o); DeleteObject(p);
    }
    say(dc, label, x + S(28), y, S(320), S(24), g_font, RGB(225, 227, 233), DT_VCENTER | DT_SINGLELINE);
    add_hit(id, x, y, S(330), S(24));
}
static void paint(HDC out) {
    RECT c; GetClientRect(g_wnd, &c);
    HDC dc = CreateCompatibleDC(out);
    HBITMAP bmp = CreateCompatibleBitmap(out, c.right, c.bottom), old = (HBITMAP)SelectObject(dc, bmp);
    SetBkMode(dc, TRANSPARENT);
    fill(dc, 0, 0, c.right, c.bottom, RGB(22, 23, 28));
    fill(dc, 0, 0, S(160), c.bottom, RGB(15, 16, 20));
    HICON ic = (HICON)LoadImageW(g_inst, MAKEINTRESOURCEW(1), IMAGE_ICON, S(64), S(64), 0);
    if (ic) { DrawIconEx(dc, S(48), S(40), ic, S(64), S(64), 0, NULL, DI_NORMAL); DestroyIcon(ic); }
    say(dc, L"Antor", 0, S(114), S(160), S(36), g_head, RGB(235, 237, 242), DT_CENTER);
    say(dc, L"Version " APP_VERSION, 0, c.bottom - S(34), S(160), S(20), g_font, RGB(110, 114, 126), DT_CENTER);
    int x = S(188), w = c.right - S(216), foot = c.bottom - S(52);
    g_hits = 0;
    const wchar_t *head = g_page == P_WELCOME ? (g_update ? L"Update Antor" : L"Welcome")
                        : g_page == P_OPTIONS ? L"Choose your options"
                        : g_page == P_WORKING ? L"Installing..." : g_error[0] ? L"Setup did not finish" : L"You're all set";
    say(dc, head, x, S(28), w, S(36), g_head, RGB(245, 246, 250), DT_SINGLELINE);
    if (g_page == P_WELCOME) {
        say(dc, g_update ? L"A copy is already installed. Setup will replace it and keep your bookmarks, history and settings."
                         : L"Setup will copy Antor to this PC and add it to the Start menu.\n\nAfter that you can delete this setup file. The browser keeps working.",
            x, S(78), w, S(110), g_font, RGB(185, 188, 198), DT_WORDBREAK);
        say(dc, L"Installs for your account only. No administrator password needed.", x, S(200), w, S(40), g_font, RGB(120, 124, 136), DT_WORDBREAK);
        button(dc, H_NEXT, L"Next", c.right - S(120), foot, S(100), 1);
        button(dc, H_CANCEL, L"Cancel", c.right - S(228), foot, S(100), 0);
    } else if (g_page == P_OPTIONS) {
        say(dc, L"Install folder", x, S(78), w, S(20), g_bold, RGB(200, 203, 212), DT_SINGLELINE);
        fill(dc, x, S(102), w - S(92), S(32), RGB(32, 34, 41));
        say(dc, g_dir, x + S(10), S(102), w - S(112), S(32), g_font, RGB(200, 203, 212), DT_VCENTER | DT_SINGLELINE | DT_PATH_ELLIPSIS);
        button(dc, H_CHANGE, L"Change", x + w - S(84), S(102), S(84), 0);
        check(dc, H_START, L"Add to the Start menu", x, S(156), g_start);
        check(dc, H_DESK, L"Add a desktop shortcut", x, S(188), g_desk);
        check(dc, H_LAUNCH, L"Open Antor when finished", x, S(220), g_launch);
        button(dc, H_NEXT, g_update ? L"Update" : L"Install", c.right - S(120), foot, S(100), 1);
        button(dc, H_BACK, L"Back", c.right - S(228), foot, S(100), 0);
        button(dc, H_CANCEL, L"Cancel", c.right - S(336), foot, S(100), 0);
    } else if (g_page == P_WORKING) {
        static const wchar_t *what[] = { L"Starting", L"Closing the running browser", L"Copying files", L"Creating shortcuts", L"Registering", L"Done" };
        say(dc, what[g_step], x, S(110), w, S(24), g_font, RGB(185, 188, 198), DT_SINGLELINE);
        fill(dc, x, S(142), w, S(8), RGB(38, 40, 47));
        fill(dc, x, S(142), w * g_step / 5, S(8), RGB(79, 140, 255));
    } else {
        say(dc, g_error[0] ? g_error : L"Antor is installed. Find it in the Start menu by searching \"Antor\".\n\nYou can now delete the setup file.\n\nTo remove the browser later, use Windows Settings > Apps.",
            x, S(78), w, S(150), g_font, RGB(185, 188, 198), DT_WORDBREAK);
        button(dc, H_NEXT, g_error[0] ? L"Close" : L"Finish", c.right - S(120), foot, S(100), 1);
    }
    BitBlt(out, 0, 0, c.right, c.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, old); DeleteObject(bmp); DeleteDC(dc);
}
static void choose_folder(void) {
    BROWSEINFOW bi = { 0 };
    bi.hwndOwner = g_wnd; bi.lpszTitle = L"Where should Antor go?";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE pid = SHBrowseForFolderW(&bi);
    wchar_t p[MAX_PATH];
    if (pid && SHGetPathFromIDListW(pid, p)) {
        PathRemoveBackslashW(p);
        if (!_wcsicmp(PathFindFileNameW(p), L"Antor")) swprintf(g_dir, MAX_PATH, L"%ls", p);
        else if (wcslen(p) < MAX_PATH - 40) swprintf(g_dir, MAX_PATH, L"%ls\\Antor", p);
    }
    if (pid) CoTaskMemFree(pid);
}
static void launch(void) {
    wchar_t exe[MAX_PATH], cmd[MAX_PATH + 4];
    swprintf(exe, MAX_PATH, L"%ls\\%ls", g_dir, APP_EXE);
    swprintf(cmd, MAX_PATH + 4, L"\"%ls\"", exe);
    STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi;
    if (CreateProcessW(exe, cmd, NULL, NULL, FALSE, 0, NULL, g_dir, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
}
static void next(void) {
    if (g_page == P_WELCOME) g_page = P_OPTIONS;
    else if (g_page == P_OPTIONS) {
        g_page = P_WORKING; g_step = 0;
        InvalidateRect(g_wnd, NULL, FALSE); UpdateWindow(g_wnd);
        install();
        g_page = P_DONE;
    } else if (g_page == P_DONE) {
        if (g_launch && !g_error[0]) launch();
        DestroyWindow(g_wnd);
        return;
    }
    g_hot = 0;
    InvalidateRect(g_wnd, NULL, FALSE);
}
static int hit(LPARAM l) {
    POINT p = { GET_X_LPARAM(l), GET_Y_LPARAM(l) };
    for (int i = 0; i < g_hits; i++) if (PtInRect(&g_hit[i].r, p)) return g_hit[i].id;
    return H_NONE;
}
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); paint(dc); EndPaint(h, &ps); return 0; }
    case WM_MOUSEMOVE: { int id = hit(l); if (id != g_hot) { g_hot = id; InvalidateRect(h, NULL, FALSE); } return 0; }
    case WM_LBUTTONUP:
        if (g_page == P_WORKING) return 0;
        switch (hit(l)) {
        case H_NEXT: next(); return 0;
        case H_BACK: g_page = P_WELCOME; break;
        case H_CANCEL: DestroyWindow(h); return 0;
        case H_CHANGE: choose_folder(); break;
        case H_START: g_start = !g_start; break;
        case H_DESK: g_desk = !g_desk; break;
        case H_LAUNCH: g_launch = !g_launch; break;
        default: return 0;
        }
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_KEYDOWN:
        if (w == VK_RETURN && g_page != P_WORKING) next();
        else if (w == VK_ESCAPE && g_page != P_WORKING) DestroyWindow(h);
        return 0;
    case WM_CLOSE: if (g_page == P_WORKING) return 0; break;
    case WM_DESTROY: g_wnd = NULL; PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show) {
    (void)prev;
    g_inst = inst;
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    g_update = installed_dir(g_dir);
    if (!g_update) {
        PWSTR base = NULL;
        if (FAILED(SHGetKnownFolderPath(&FOLDERID_LocalAppData, 0, NULL, &base))) return 1;
        swprintf(g_dir, MAX_PATH, L"%ls\\Programs\\Antor", base);
        CoTaskMemFree(base);
        if (legacy_installed()) { g_update = 1; g_desk = legacy_desktop_link(); }   /* upgrading from "Antify Browser" */
    } else {                                           /* keep the choice made last time */
        wchar_t link[MAX_PATH];
        shortcut_path(&FOLDERID_Desktop, link);
        g_desk = link[0] && GetFileAttributesW(link) != INVALID_FILE_ATTRIBUTES;
    }
    if (wcsstr(cmd, L"/quiet")) return install() ? 0 : 1;

    WNDCLASSEXW wc = { sizeof wc };
    wc.lpfnWndProc = proc; wc.hInstance = inst; wc.lpszClassName = L"AntorSetup";
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    RegisterClassExW(&wc);
    HDC screen = GetDC(NULL); g_dpi = GetDeviceCaps(screen, LOGPIXELSX); ReleaseDC(NULL, screen);
#define FONT(px, wt) CreateFontW(-S(px), 0, 0, 0, wt, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI")
    g_font = FONT(13, FW_NORMAL); g_bold = FONT(13, FW_BOLD); g_head = FONT(24, FW_SEMIBOLD);
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT r = { 0, 0, S(600), S(340) };
    AdjustWindowRect(&r, style, FALSE);
    int w = r.right - r.left, h = r.bottom - r.top;
    g_wnd = CreateWindowExW(0, wc.lpszClassName, L"Antor Setup", style,
                            (GetSystemMetrics(SM_CXSCREEN) - w) / 2, (GetSystemMetrics(SM_CYSCREEN) - h) / 2, w, h,
                            NULL, NULL, inst, NULL);
    BOOL dark = TRUE; DwmSetWindowAttribute(g_wnd, 20, &dark, sizeof dark);
    ShowWindow(g_wnd, show);
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    CoUninitialize();
    return 0;
}
