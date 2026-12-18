/* "Antor.exe --uninstall", run from Windows Settings > Apps. Included by main.c. */
static int uninstall(int quiet) {
    wchar_t exe[MAX_PATH], dir[MAX_PATH], reg[MAX_PATH], link[MAX_PATH];
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    copy(dir, exe, MAX_PATH);
    PathRemoveFileSpecW(dir);
    if (!installed_dir(reg) || _wcsicmp(reg, dir)) {
        if (!quiet) MessageBoxW(NULL, L"This copy was not installed by the Antor setup.", APP_NAME, MB_ICONINFORMATION);
        return 1;
    }
    int wipe = 0;
    if (!quiet) {
        if (MessageBoxW(NULL, L"Remove Antor from this PC?", APP_NAME, MB_YESNO | MB_ICONQUESTION) != IDYES) return 0;
        wipe = MessageBoxW(NULL, L"Also delete your bookmarks, history, sign-ins and settings?", APP_NAME,
                           MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES;
    }
    close_running_browser();
    shortcut_path(&FOLDERID_Programs, link); if (link[0]) DeleteFileW(link);
    shortcut_path(&FOLDERID_Desktop, link); if (link[0]) DeleteFileW(link);
    RegDeleteKeyW(HKEY_CURRENT_USER, UNINSTALL_KEY);
    unregister_browser();
    if (wipe) {
        load_paths();
        wchar_t from[MAX_PATH + 1] = { 0 };
        copy(from, g_dir, MAX_PATH);                  /* double-NUL terminated, our folder only */
        SHFILEOPSTRUCTW op = { 0 };
        op.wFunc = FO_DELETE; op.pFrom = from; op.fFlags = FOF_NO_UI;
        Sleep(1500);
        SHFileOperationW(&op);
    }
    /* say goodbye first: the file stays locked while this process waits for a click */
    if (!quiet) MessageBoxW(NULL, L"Antor has been removed.", APP_NAME, MB_ICONINFORMATION);
    /* a running program cannot delete itself, so a hidden command finishes the job */
    wchar_t sys[MAX_PATH], tmp[MAX_PATH], cmd[MAX_PATH * 5];
    GetSystemDirectoryW(sys, MAX_PATH);
    GetTempPathW(MAX_PATH, tmp);
    swprintf(cmd, MAX_PATH * 5, L"\"%ls\\cmd.exe\" /d /c ping 127.0.0.1 -n 3 >nul & del /f /q \"%ls\" \"%ls\\%ls\" & rmdir \"%ls\"",
             sys, exe, dir, APP_DLL, dir);
    STARTUPINFOW si = { sizeof si };
    PROCESS_INFORMATION pi;
    if (CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, tmp, &si, &pi)) {
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    }
    return 0;
}
