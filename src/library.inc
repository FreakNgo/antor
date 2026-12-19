/* Bookmarks, history and the saved session: small UTF-8 text files, one record per line.
 * Included by main.c. */

typedef struct { wchar_t *url, *title; int width; } Mark;
#define MARK_MAX 2000
static Mark *g_mark;
static int g_markN, g_markCap;

static uint64_t text_hash(const wchar_t *s) {
    uint64_t h = 0xcbf29ce484222325ULL;
    for (; *s; s++) h = (h ^ *s) * 0x100000001b3ULL;
    return h;
}
static void clean(wchar_t *s) { for (; *s; s++) if (*s == L'\t' || *s == L'\r' || *s == L'\n') *s = L' '; }
/* only addresses that are safe to open from the browser's own pages */
static int web_url(const wchar_t *u) {
    return (!_wcsnicmp(u, L"http://", 7) || !_wcsnicmp(u, L"https://", 8) || !_wcsnicmp(u, L"file:", 5)) &&
           !is_home(u) && wcslen(u) < URL_MAX && !wcspbrk(u, L"\t\r\n");
}

static wchar_t *read_text(const wchar_t *path) {
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return NULL;
    DWORD n = GetFileSize(f, NULL), got = 0;
    char *raw = n < 8u << 20 ? (char *)malloc(n + 1) : NULL;
    wchar_t *out = NULL;
    if (raw && ReadFile(f, raw, n, &got, NULL)) {
        int skip = got >= 3 && !memcmp(raw, "\xEF\xBB\xBF", 3) ? 3 : 0;
        int w = MultiByteToWideChar(CP_UTF8, 0, raw + skip, (int)got - skip, NULL, 0);
        out = (wchar_t *)calloc(w + 1, sizeof *out);
        if (out && w) MultiByteToWideChar(CP_UTF8, 0, raw + skip, (int)got - skip, out, w);
    }
    free(raw); CloseHandle(f);
    return out;
}
static void write_text(const wchar_t *path, const wchar_t *text, int append) {
    int n = WideCharToMultiByte(CP_UTF8, 0, text, -1, NULL, 0, NULL, NULL);
    char *raw = n > 0 ? (char *)malloc(n) : NULL;
    if (!raw) return;
    WideCharToMultiByte(CP_UTF8, 0, text, -1, raw, n, NULL, NULL);
    HANDLE f = CreateFileW(path, append ? FILE_APPEND_DATA : GENERIC_WRITE, FILE_SHARE_READ, NULL,
                           append ? OPEN_ALWAYS : CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD wrote;
    if (f != INVALID_HANDLE_VALUE) { WriteFile(f, raw, n - 1, &wrote, NULL); CloseHandle(f); }
    free(raw);
}

/* growable string, also used to build the JSON sent to the list pages */
typedef struct { wchar_t *p; size_t n, cap; } Buf;
static void put_n(Buf *b, const wchar_t *s, size_t len) {
    if (b->n + len + 1 > b->cap) {
        size_t cap = (b->cap + len + 1024) * 2;
        wchar_t *p = (wchar_t *)realloc(b->p, cap * sizeof *p);
        if (!p) return;
        b->p = p; b->cap = cap;
    }
    memcpy(b->p + b->n, s, len * sizeof *s);
    b->n += len; b->p[b->n] = 0;
}
static void put(Buf *b, const wchar_t *s) { put_n(b, s, wcslen(s)); }
static void put_json(Buf *b, const wchar_t *s) {
    put(b, L"\"");
    for (; *s; s++) {
        if (*s == L'"' || *s == L'\\') { put(b, L"\\"); put_n(b, s, 1); }
        else if (*s < 32) put(b, L" ");
        else put_n(b, s, 1);
    }
    put(b, L"\"");
}

static void each_line(wchar_t *text, void (*fn)(wchar_t *));
/* ---- downloads: this session's list plus the finished ones from earlier sessions ---- */
typedef struct {
    int id, state;                       /* 0 running, 1 paused, 2 done, 3 failed, 4 cancelled */
    ICoreWebView2DownloadOperation *op;  /* kept while it can still be paused, resumed or cancelled */
    wchar_t name[260], path[MAX_PATH], url[600];
    unsigned long long total, got; long long when;
} Dl;
#define DL_MAX 300
static Dl *g_dl[DL_MAX];
static int g_dlN, g_dlNext = 1;
static int dl_active(void) { int n = 0; for (int i = 0; i < g_dlN; i++) if (g_dl[i]->state < 2) n++; return n; }
static Dl *dl_find(int id) { for (int i = 0; i < g_dlN; i++) if (g_dl[i]->id == id) return g_dl[i]; return NULL; }
static void dl_drop(int i) {
    if (g_dl[i]->op) ICoreWebView2DownloadOperation_Release(g_dl[i]->op);
    free(g_dl[i]);
    memmove(g_dl + i, g_dl + i + 1, (g_dlN - i - 1) * sizeof *g_dl); g_dlN--;
}
static Dl *dl_new(void) {
    if (g_dlN == DL_MAX) { int i = 0; while (i < g_dlN && g_dl[i]->state < 2) i++; if (i == g_dlN) return NULL; dl_drop(i); }
    Dl *d = (Dl *)calloc(1, sizeof *d);
    if (!d) return NULL;
    d->id = g_dlNext++; d->when = (long long)time(NULL);
    g_dl[g_dlN++] = d;
    return d;
}
static void dl_save(void) {
    if (g_incog) return;
    Buf b = { 0 };
    for (int i = 0; i < g_dlN; i++) {
        Dl *d = g_dl[i]; wchar_t n[64];
        if (d->state != 2) continue;
        swprintf(n, 64, L"\t%llu\t%lld\n", d->total ? d->total : d->got, d->when);
        wchar_t name[260], path[MAX_PATH], url[600];
        copy(name, d->name, 260); copy(path, d->path, MAX_PATH); copy(url, d->url, 600);
        clean(name); clean(path); clean(url);
        put(&b, name); put(&b, L"\t"); put(&b, path); put(&b, L"\t"); put(&b, url); put(&b, n);
    }
    if (b.p) write_text(g_dlFile, b.p, 0); else DeleteFileW(g_dlFile);
    free(b.p);
}
static void dl_line(wchar_t *s) {
    wchar_t *f[5] = { s }; int k = 1;
    for (wchar_t *p = s; *p && k < 5; p++) if (*p == L'\t') { *p = 0; f[k++] = p + 1; }
    if (k < 5) return;
    Dl *d = dl_new();
    if (!d) return;
    copy(d->name, f[0], 260); copy(d->path, f[1], MAX_PATH); copy(d->url, f[2], 600);
    d->total = d->got = _wcstoui64(f[3], NULL, 10); d->when = _wcstoi64(f[4], NULL, 10); d->state = 2;
}
static void dl_load(void) {
    if (g_incog) return;
    wchar_t *text = read_text(g_dlFile);
    each_line(text, dl_line);
    free(text);
}

/* ---- bookmarks ---- */
static int mark_index(const wchar_t *u) {
    for (int i = 0; i < g_markN; i++) if (!wcscmp(g_mark[i].url, u)) return i;
    return -1;
}
static int is_marked(const wchar_t *u) { return mark_index(u) >= 0; }
static void mark_set(int i, const wchar_t *url, const wchar_t *title) {
    free(g_mark[i].url); free(g_mark[i].title);
    g_mark[i].url = _wcsdup(url); g_mark[i].title = _wcsdup(title && title[0] ? title : url);
    if (wcslen(g_mark[i].title) > 200) g_mark[i].title[200] = 0;
    clean(g_mark[i].title); g_mark[i].width = 0;
}
static void mark_add(const wchar_t *url, const wchar_t *title) {
    if (!web_url(url) || is_marked(url) || g_markN >= MARK_MAX) return;
    if (g_markN == g_markCap) {
        int cap = g_markCap ? g_markCap * 2 : 32;
        Mark *m = (Mark *)realloc(g_mark, cap * sizeof *m);
        if (!m) return;
        g_mark = m; g_markCap = cap;
    }
    g_mark[g_markN].url = g_mark[g_markN].title = NULL;
    mark_set(g_markN++, url, title);
}
static void mark_remove(int i) {
    if (i < 0 || i >= g_markN) return;
    free(g_mark[i].url); free(g_mark[i].title);
    memmove(&g_mark[i], &g_mark[i + 1], sizeof *g_mark * (g_markN - i - 1));
    g_markN--;
}
static FILETIME g_marksTime;               /* to notice edits made by the other window */
static FILETIME marks_time(void) {
    WIN32_FILE_ATTRIBUTE_DATA fa = { 0 };
    GetFileAttributesExW(g_marks, GetFileExInfoStandard, &fa);
    return fa.ftLastWriteTime;
}
static void marks_save(void) {
    Buf b = { 0 };
    for (int i = 0; i < g_markN; i++) { put(&b, g_mark[i].url); put(&b, L"\t"); put(&b, g_mark[i].title); put(&b, L"\n"); }
    write_text(g_marks, b.p ? b.p : L"", 0);
    free(b.p);
    g_marksTime = marks_time();
}
/* calls fn(line) for every non-empty line; the text is modified in place */
static void each_line(wchar_t *text, void (*fn)(wchar_t *)) {
    while (text && *text) {
        wchar_t *end = text + wcscspn(text, L"\r\n"), *next = end + wcsspn(end, L"\r\n");
        *end = 0;
        if (*text) fn(text);
        text = next;
    }
}
static void mark_line(wchar_t *s) {
    wchar_t *t = wcschr(s, L'\t');
    if (t) *t++ = 0;
    mark_add(s, t);
}
/* (re)reads the file if it changed; keeps what we have if it cannot be read right now */
static int marks_sync(void) {
    FILETIME now = marks_time();
    if (!CompareFileTime(&now, &g_marksTime)) return 0;
    wchar_t *t = read_text(g_marks);
    if (!t && GetFileAttributesW(g_marks) != INVALID_FILE_ATTRIBUTES) return 0;
    while (g_markN) mark_remove(g_markN - 1);
    each_line(t, mark_line);
    free(t);
    g_marksTime = now;
    return 1;
}

/* ---- history ---- */
static void hist_add(Tab *t) {
    if (g_incog || !g_keepHist || !web_url(t->url) || !t->wv) return;
    uint64_t h = text_hash(t->url);
    if (h == t->logged) return;
    t->logged = h;
    wchar_t title[256], when[32];
    copy(title, t->title, 256); clean(title);
    swprintf(when, 32, L"%lld\t", (long long)_time64(NULL));
    Buf b = { 0 };
    put(&b, when); put(&b, t->url); put(&b, L"\t"); put(&b, title); put(&b, L"\n");
    if (b.p) write_text(g_hist, b.p, 1);
    free(b.p);
}
static void hist_trim(void) {                     /* keep the file small */
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (!GetFileAttributesExW(g_hist, GetFileExInfoStandard, &fa) || fa.nFileSizeLow < 600000) return;
    wchar_t *t = read_text(g_hist);
    if (!t) return;
    size_t n = wcslen(t);
    wchar_t *from = t + n / 2;
    from += wcscspn(from, L"\n");
    if (*from) from++;
    write_text(g_hist, from, 0);
    free(t);
}
static void hist_remove(const wchar_t *when, const wchar_t *url) {
    wchar_t *t = read_text(g_hist), *p = t;
    if (!t) return;
    Buf b = { 0 };
    size_t a = wcslen(when), u = wcslen(url);
    while (*p) {
        size_t len = wcscspn(p, L"\n");
        int match = !wcsncmp(p, when, a) && p[a] == L'\t' && !wcsncmp(p + a + 1, url, u) && p[a + 1 + u] == L'\t';
        if (!match && len) { put_n(&b, p, len); put(&b, L"\n"); }
        p += len + (p[len] ? 1 : 0);
    }
    write_text(g_hist, b.p ? b.p : L"", 0);
    free(b.p); free(t);
}

/* ---- lists shown by the bookmarks and history pages ---- */
static void send_list(Tab *t, const wchar_t *name) {
    if (!t || !t->wv) return;
    Buf b = { 0 };
    if (!wcscmp(name, L"bookmarks")) {
        put(&b, L"{\"list\":\"bookmarks\",\"items\":[");
        for (int i = 0; i < g_markN; i++) {
            put(&b, i ? L",[" : L"["); put_json(&b, g_mark[i].url); put(&b, L","); put_json(&b, g_mark[i].title); put(&b, L"]");
        }
    } else if (!wcscmp(name, L"downloads")) {
        put(&b, L"{\"list\":\"downloads\",\"items\":[");
        for (int i = g_dlN - 1; i >= 0; i--) {
            Dl *d = g_dl[i]; wchar_t n[160], dir[MAX_PATH];
            copy(dir, d->path, MAX_PATH); PathRemoveFileSpecW(dir);
            swprintf(n, 160, L"%ls[%d,", i == g_dlN - 1 ? L"" : L",", d->id);
            put(&b, n); put_json(&b, d->name); put(&b, L","); put_json(&b, d->url);
            swprintf(n, 160, L",%llu,%llu,%d,%lld,%d,", d->total, d->got, d->state, d->when, d->state == 2 ? PathFileExistsW(d->path) : 1);
            put(&b, n); put_json(&b, dir); put(&b, L"]");
        }
    } else if (!wcscmp(name, L"history")) {
        put(&b, g_keepHist ? L"{\"list\":\"history\",\"keep\":true,\"items\":[" : L"{\"list\":\"history\",\"keep\":false,\"items\":[");
        wchar_t *text = read_text(g_hist);
        size_t end = text ? wcslen(text) : 0;
        for (int count = 0; end && count < 2000;) {      /* newest first */
            while (end && text[end - 1] == L'\n') end--;
            size_t start = end;
            while (start && text[start - 1] != L'\n') start--;
            if (start == end) break;
            text[end] = 0;
            wchar_t *when = text + start, *url = wcschr(when, L'\t'), *title = NULL;
            if (url) { *url++ = 0; title = wcschr(url, L'\t'); if (title) *title++ = 0; }
            if (url && title && when[0] && wcsspn(when, L"0123456789") == wcslen(when)) {
                put(&b, count++ ? L",[" : L"["); put_json(&b, url); put(&b, L","); put_json(&b, title);
                put(&b, L","); put(&b, when); put(&b, L"]");
            }
            end = start;
        }
        free(text);
    } else if (!wcscmp(name, L"settings")) {
        wchar_t n[760]; unsigned mem, procs; browser_memory(&mem, &procs);
        swprintf(n, 760, L"{\"list\":\"settings\",\"theme\":%d,\"ztabs\":%d,\"zrail\":%d,\"accent\":%d,\"bar\":%d,\"restore\":%d,"
                 L"\"isdefault\":%d,\"autofill\":%d,\"cookies\":%d,\"mem\":%u,\"procs\":%u,\"asksave\":%d,\"lowram\":%d,\"savermin\":%d,\"keephist\":%d,\"adblock\":%d,\"popups\":%d,\"cosmetic\":%d,\"strict\":%d,\"search\":%d,\"updates\":%d,"
                 L"\"blocked\":%llu,\"version\":", g_theme, g_ztabs, g_zrail, g_accent, g_bar, g_restore, is_default_browser(), g_autofill, g_cookies, mem, procs, g_askSave, g_lowRam, g_saverMin,
                 g_keepHist, g_adblock, g_popups, g_cosmetic, g_strict, g_search, g_updates, g_total);
        put(&b, n); put_json(&b, APP_VERSION);
        put(&b, L",\"name\":"); put_json(&b, g_name);
        put(&b, L",\"city\":"); put_json(&b, g_city);
        put(&b, L",\"allow\":[");                   /* stored as |site|site| */
        int first = 1;
        for (const wchar_t *p = g_allow; *p;) {
            size_t len = wcscspn(p, L"|");
            if (len && len < 200) {
                wchar_t site[200];
                copy(site, p, len + 1);
                if (!first) put(&b, L",");
                put_json(&b, site); first = 0;
            }
            p += len + (p[len] ? 1 : 0);
        }
        put(&b, L"]}");
        if (b.p) ICoreWebView2_PostWebMessageAsJson(t->wv, b.p);
        free(b.p);
        return;
    } else return;
    put(&b, L"]}");
    if (b.p) ICoreWebView2_PostWebMessageAsJson(t->wv, b.p);
    free(b.p);
}
static void refresh_lists(void) {
    for (int i = 0; i < g_count; i++) {
        if (!is_home(g_tabs[i]->url)) continue;
        if (wcsstr(g_tabs[i]->url, L"page=bookmarks")) send_list(g_tabs[i], L"bookmarks");
        else if (wcsstr(g_tabs[i]->url, L"page=history")) send_list(g_tabs[i], L"history");
        else if (wcsstr(g_tabs[i]->url, L"page=downloads")) send_list(g_tabs[i], L"downloads");
        else if (wcsstr(g_tabs[i]->url, L"page=settings")) send_list(g_tabs[i], L"settings");
    }
}
static void marks_changed(void) { marks_save(); layout(); refresh_lists(); }
static void toggle_mark(void) {
    Tab *t = cur();
    if (!t || is_home(t->url)) return;
    marks_sync();
    int i = mark_index(t->url);
    if (i >= 0) mark_remove(i); else mark_add(t->url, t->title);
    marks_changed();
}

/* ---- session ---- */
static void session_save(void) {
    if (!g_count || g_incog) return;
    static uint64_t last;                        /* nothing to write when the tabs are the same as last time */
    if (!g_restore) { DeleteFileW(g_sess); last = 0; return; }
    Buf b = { 0 };
    wchar_t n[16];
    int active = 0, kept = 0;
    for (int i = 0; i < g_count; i++) {
        Tab *t = g_tabs[i];
        if (!web_url(t->url) && wcscmp(t->url, HOME_URL)) continue;
        if (i == g_active) active = kept;
        wchar_t title[256];
        copy(title, t->title, 256); clean(title);
        put(&b, t->url); put(&b, L"\t"); put(&b, title); put(&b, L"\n"); kept++;
    }
    swprintf(n, 16, L"#%d\n", active);
    put(&b, n);
    if (b.p) {
        uint64_t hash = text_hash(b.p);
        if (hash != last) { write_text(g_sess, b.p, 0); last = hash; }
    }
    free(b.p);
}
static int g_wantActive;
static void session_line(wchar_t *s) {
    if (s[0] == L'#') { g_wantActive = _wtoi(s + 1); return; }
    wchar_t *title = wcschr(s, L'\t');
    if (title) *title++ = 0;
    if (g_count >= MAX_TABS || (!web_url(s) && wcscmp(s, HOME_URL))) return;
    Tab *t = (Tab *)calloc(1, sizeof *t);
    if (!t) return;
    t->id = g_nextId++; t->asleep = 1;           /* loads only when first opened */
    copy(t->url, s, URL_MAX); copy(t->page, s, URL_MAX);
    copy(t->title, title && title[0] ? title : L"New Tab", 256);
    g_tabs[g_count++] = t;
}
static int session_restore(void) {
    if (!g_restore || g_incog) return 0;
    wchar_t *text = read_text(g_sess);
    each_line(text, session_line);
    free(text);
    if (g_count) switch_tab(g_wantActive >= 0 && g_wantActive < g_count ? g_wantActive : 0);
    return g_count;
}
