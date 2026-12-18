/* Antify Browser - a small native shell around the system WebView2 engine.
 * Plain C / Win32. Chrome (tabs, rail, toolbar) is drawn here; web pages are WebView2. */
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
#include <shellapi.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <math.h>
#include <WebView2.h>   /* from src/, as a system header to keep its warnings quiet */

/* ------------------------------------------------------------------ GDI+ (flat API) */
typedef struct { UINT32 ver; void *cb; BOOL noThread, noCodecs; } GpStartup;
typedef void GpGraphics, GpBrush, GpPen, GpPath, GpImage;
int WINAPI GdiplusStartup(ULONG_PTR *, const GpStartup *, void *);
int WINAPI GdipCreateFromHDC(HDC, GpGraphics **);
int WINAPI GdipDeleteGraphics(GpGraphics *);
int WINAPI GdipSetSmoothingMode(GpGraphics *, int);
int WINAPI GdipSetInterpolationMode(GpGraphics *, int);
int WINAPI GdipCreateSolidFill(UINT32, GpBrush **);
int WINAPI GdipDeleteBrush(GpBrush *);
int WINAPI GdipCreatePen1(UINT32, float, int, GpPen **);
int WINAPI GdipDeletePen(GpPen *);
int WINAPI GdipSetPenLineCap197819(GpPen *, int, int, int);
int WINAPI GdipCreatePath(int, GpPath **);
int WINAPI GdipDeletePath(GpPath *);
int WINAPI GdipAddPathArc(GpPath *, float, float, float, float, float, float);
int WINAPI GdipClosePathFigure(GpPath *);
int WINAPI GdipFillPath(GpGraphics *, GpBrush *, GpPath *);
int WINAPI GdipDrawPath(GpGraphics *, GpPen *, GpPath *);
int WINAPI GdipDrawLine(GpGraphics *, GpPen *, float, float, float, float);
int WINAPI GdipDrawArc(GpGraphics *, GpPen *, float, float, float, float, float, float);
int WINAPI GdipDrawEllipse(GpGraphics *, GpPen *, float, float, float, float);
int WINAPI GdipFillEllipse(GpGraphics *, GpBrush *, float, float, float, float);
int WINAPI GdipDrawPolygon(GpGraphics *, GpPen *, const POINTF *, int);
int WINAPI GdipFillPolygon(GpGraphics *, GpBrush *, const POINTF *, int, int);
int WINAPI GdipCreateBitmapFromStream(IStream *, GpImage **);
int WINAPI GdipDrawImageRect(GpGraphics *, GpImage *, float, float, float, float);
int WINAPI GdipDisposeImage(GpImage *);

/* ------------------------------------------------------------------ state */
#define APP_NAME L"Antify Browser"
#define HOME_URL L"https://home.antify/"
#define MAX_TABS 32
#define URL_MAX 4096
#define WM_APP_CMD (WM_APP + 1)

typedef struct {
    unsigned id;
    ICoreWebView2Controller *ctl;
    ICoreWebView2 *wv;
    wchar_t url[URL_MAX];      /* what the address bar shows */
    wchar_t page[URL_MAX];     /* current top-level document, used by the blocker */
    wchar_t title[256];
    int blocked, loading, canBack, canFwd;
    DWORD hiddenAt;
    GpImage *icon;
    IStream *iconStream;
    ICoreWebView2NewWindowRequestedEventArgs *popupArgs;
    ICoreWebView2Deferral *popupDeferral;
    struct { char host[48]; int n; } hits[5];   /* what the shields panel lists */
    int nhits;
    wchar_t script[64];      /* id of the injected youtube.js */
    int scriptAsked, waiting;
} Tab;

static HINSTANCE g_inst;
static HWND g_wnd, g_edit;
static HFONT g_font, g_small, g_editFont;
static HBRUSH g_editBrush;
static UINT g_dpi = 96;
static ICoreWebView2Environment *g_env;
static Tab *g_tabs[MAX_TABS];
static int g_count, g_active = -1;
static unsigned g_nextId = 1;
static int g_theme = -1;       /* -1 first run, 0 Orbital, 1 Zen */
static int g_adblock = 1, g_popups = 1, g_cosmetic = 1, g_strict;
static int g_ztabs, g_zrail, g_accent;      /* Zen: tabs on top, rail on the right; accent colour */
static const UINT32 ACCENTS[5] = { 0xFF4F8CFF, 0xFF34C38F, 0xFFA78BFA, 0xFFF59E5B, 0xFFE8EAF0 };
static HWND g_panel;
static int g_adv, g_panelWasOpen;
static DWORD g_panelClosedAt;
static HFONT g_title, g_big, g_body, g_bodyBold;
static unsigned long long g_total;
static wchar_t g_name[64], g_city[64], g_allow[4096];
static wchar_t g_dir[MAX_PATH], g_ini[MAX_PATH], g_marks[MAX_PATH], g_start[URL_MAX];
static int g_full;
static WINDOWPLACEMENT g_place = { sizeof(WINDOWPLACEMENT) };
static const uint64_t *g_block;
static size_t g_blockN;

enum { BT_NONE, BT_BACK, BT_FWD, BT_RELOAD, BT_NEW, BT_SHIELD, BT_STAR, BT_THEME, BT_MENU,
       BT_MIN, BT_MAX, BT_CLOSE, BT_HOME, BT_CUSTOM, BT_TAB = 100, BT_TABX = 200 };
enum { M_SETUP, M_MIN, M_SIDE, M_TOP };
enum { CMD_NEW = 1000, CMD_CLOSE, CMD_NEXT, CMD_PREV, CMD_FOCUSURL, CMD_RELOAD, CMD_BACK, CMD_FWD,
       CMD_FULL, CMD_THEME, CMD_CHOOSER, CMD_BLOCKER, CMD_PAUSE, CMD_MARK, CMD_DOWNLOADS, CMD_ABOUT,
       CMD_EXIT, CMD_HOME, CMD_CUSTOMISE, CMD_TOPTABS, CMD_MARKS = 2000 };
typedef struct { int id; RECT r; } Btn;
static Btn g_btn[96];
static int g_btnN, g_hot, g_down;
static RECT g_pill, g_content;

static void layout(void);
static void repaint(void);
static void new_tab(const wchar_t *url, int activate);
static void switch_tab(int i);
static void close_tab(int i);
static void command(int cmd);
static void panel_refresh(void);

static int S(int v) { return MulDiv(v, (int)g_dpi, 96); }
static int mode(void) { return g_theme < 0 ? M_SETUP : g_theme == 0 ? M_MIN : g_ztabs ? M_TOP : M_SIDE; }
static Tab *cur(void) { return (g_active >= 0 && g_active < g_count) ? g_tabs[g_active] : NULL; }
static int tab_index(unsigned id) { for (int i = 0; i < g_count; i++) if (g_tabs[i]->id == id) return i; return -1; }
static Tab *tab_by_id(void *ctx) { int i = tab_index((unsigned)(uintptr_t)ctx); return i < 0 ? NULL : g_tabs[i]; }
static int is_home(const wchar_t *u) { return !wcsncmp(u, HOME_URL, wcslen(HOME_URL)); }
static void copy(wchar_t *d, const wchar_t *s, size_t n) { if (!n) return; wcsncpy(d, s ? s : L"", n - 1); d[n - 1] = 0; }

/* ------------------------------------------------------------------ settings */
static void ini_set(const wchar_t *k, const wchar_t *v) { WritePrivateProfileStringW(L"app", k, v, g_ini); }
static void ini_int(const wchar_t *k, unsigned long long v) { wchar_t b[32]; swprintf(b, 32, L"%llu", v); ini_set(k, b); }

static void load_settings(void) {
    PWSTR base = NULL;
    if (SUCCEEDED(SHGetKnownFolderPath(&FOLDERID_LocalAppData, 0, NULL, &base))) {
        swprintf(g_dir, MAX_PATH, L"%ls\\AntifyBrowser", base);
        CoTaskMemFree(base);
    } else copy(g_dir, L".\\AntifyBrowser", MAX_PATH);
    CreateDirectoryW(g_dir, NULL);
    swprintf(g_ini, MAX_PATH, L"%ls\\settings.ini", g_dir);
    swprintf(g_marks, MAX_PATH, L"%ls\\bookmarks.txt", g_dir);
    if (GetFileAttributesW(g_ini) == INVALID_FILE_ATTRIBUTES) {   /* UTF-16 BOM keeps names intact */
        FILE *f = _wfopen(g_ini, L"wb");
        if (f) { fwrite("\xFF\xFE", 1, 2, f); fclose(f); }
    }
    g_theme = (int)GetPrivateProfileIntW(L"app", L"theme", -1, g_ini);
    if (g_theme > 1) g_theme = -1;
    g_adblock = (int)GetPrivateProfileIntW(L"app", L"adblock", 1, g_ini);
    g_popups = (int)GetPrivateProfileIntW(L"app", L"popups", 1, g_ini);
    g_cosmetic = (int)GetPrivateProfileIntW(L"app", L"cosmetic", 1, g_ini);
    g_strict = (int)GetPrivateProfileIntW(L"app", L"strict", 0, g_ini);
    g_ztabs = GetPrivateProfileIntW(L"app", L"ztabs", 0, g_ini) == 1;
    g_zrail = GetPrivateProfileIntW(L"app", L"zrail", 0, g_ini) == 1;
    g_accent = (int)GetPrivateProfileIntW(L"app", L"accent", 0, g_ini);
    if (g_accent < 0 || g_accent > 4) g_accent = 0;
    GetPrivateProfileStringW(L"app", L"name", L"", g_name, 64, g_ini);
    GetPrivateProfileStringW(L"app", L"city", L"", g_city, 64, g_ini);
    GetPrivateProfileStringW(L"app", L"allow", L"|", g_allow, 4096, g_ini);
    wchar_t t[32];
    GetPrivateProfileStringW(L"app", L"blocked", L"0", t, 32, g_ini);
    g_total = wcstoull(t, NULL, 10);
}

/* ------------------------------------------------------------------ resources */
static const void *res(int id, DWORD *len) {
    HRSRC r = FindResourceW(g_inst, MAKEINTRESOURCEW(id), RT_RCDATA);
    if (!r) { if (len) *len = 0; return NULL; }
    if (len) *len = SizeofResource(g_inst, r);
    return LockResource(LoadResource(g_inst, r));
}

/* ------------------------------------------------------------------ ad blocker */
static int host_of(const wchar_t *url, char *out, int cap) {
    const wchar_t *p = wcsstr(url, L"://");
    if (!p || (wcsncmp(url, L"http", 4) && wcsncmp(url, L"ws", 2))) { out[0] = 0; return 0; }
    p += 3;
    const wchar_t *end = p + wcscspn(p, L"/?#"), *at = p;
    for (const wchar_t *q = p; q < end; q++) if (*q == L'@') at = q + 1;
    int n = 0;
    for (; at < end && *at != L':' && n < cap - 1; at++) out[n++] = (char)((*at >= 'A' && *at <= 'Z') ? *at + 32 : *at);
    while (n && out[n - 1] == '.') n--;
    out[n] = 0;
    return n;
}
static const char *site_of(const char *host) {           /* example.co.in, example.com */
    int n = (int)strlen(host), dots = 0, want = 2;
    const char *last = strrchr(host, '.');
    if (!last) return host;
    if (strlen(last + 1) == 2) {
        const char *p = last - 1; while (p > host && p[-1] != '.') p--;
        int len = (int)(last - p);
        if (len <= 3) want = 3;
    }
    for (const char *p = host + n - 1; p > host; p--)
        if (*p == '.' && ++dots == want) return p + 1;
    return host;
}
static int in_blocklist(const char *host) {
    for (const char *p = host; p && strchr(p, '.'); p = strchr(p, '.') + 1) {
        uint64_t h = 0xcbf29ce484222325ULL;
        for (const char *c = p; *c; c++) h = (h ^ (unsigned char)*c) * 0x100000001b3ULL;
        size_t lo = 0, hi = g_blockN;
        while (lo < hi) { size_t m = (lo + hi) / 2; if (g_block[m] < h) lo = m + 1; else hi = m; }
        if (lo < g_blockN && g_block[lo] == h) return 1;
    }
    return 0;
}
static int site_paused(const wchar_t *page) {
    char h[256]; wchar_t key[280];
    if (!host_of(page, h, sizeof h)) return 0;
    swprintf(key, 280, L"|%hs|", site_of(h));
    return wcsstr(g_allow, key) != NULL;
}
static int should_block(const wchar_t *url, const wchar_t *page, int isDocument) {
    static const wchar_t *paths[] = { L"/pagead/", L"/pagead2/", L"/adsbygoogle.js", L"/gampad/ads", L"/pubads_impl" };
    if (!g_adblock || is_home(url) || site_paused(page)) return 0;
    if (isDocument) {                       /* never block the page the user asked for */
        size_t a = wcscspn(url, L"#"), b = wcscspn(page, L"#");
        if (a == b && !wcsncmp(url, page, a)) return 0;
    }
    char h[256], ph[256];
    if (!host_of(url, h, sizeof h)) return 0;
    /* YouTube breaks playback when requests are refused; youtube.js handles its ads instead */
    if (host_of(page, ph, sizeof ph) && (!strcmp(site_of(ph), "youtube.com") || !strcmp(site_of(ph), "youtube-nocookie.com")))
        return 0;
    if (!isDocument)
        for (size_t i = 0; i < sizeof paths / sizeof *paths; i++) if (wcsstr(url, paths[i])) return 1;
    if (host_of(page, ph, sizeof ph) && !strcmp(site_of(h), site_of(ph))) return 0;  /* first party */
    return in_blocklist(h);
}

/* Hides leftover ad boxes. YouTube video ads are handled by res/youtube.js. */
static const wchar_t *PAGE_SCRIPT =
    L"(()=>{if(window.__antify)return;window.__antify=1;"
    L"const s=document.createElement('style');s.textContent='ins.adsbygoogle,[id^=\"google_ads_\"],[id^=\"div-gpt-ad\"],"
    L"iframe[src*=\"doubleclick.net\"],.adsbox,.ad-banner,ytd-ad-slot-renderer,ytd-in-feed-ad-layout-renderer,"
    L"ytd-promoted-sparkles-web-renderer,#masthead-ad,.ytp-ad-overlay-container{display:none!important}';"
    L"(document.head||document.documentElement).appendChild(s);"
    L"})();";

/* ------------------------------------------------------------------ COM callbacks */
typedef struct { const void *vtbl; LONG ref; const IID *iid; void *ctx; } Handler;
static HRESULT STDMETHODCALLTYPE h_qi(Handler *h, REFIID r, void **out) {
    if (IsEqualIID(r, &IID_IUnknown) || IsEqualIID(r, h->iid)) { *out = h; InterlockedIncrement(&h->ref); return S_OK; }
    *out = NULL; return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE h_add(Handler *h) { return InterlockedIncrement(&h->ref); }
static ULONG STDMETHODCALLTYPE h_rel(Handler *h) { LONG n = InterlockedDecrement(&h->ref); if (!n) free(h); return n; }
static void *handler(const void *vtbl, const IID *iid, void *ctx) {
    Handler *h = (Handler *)calloc(1, sizeof *h);
    h->vtbl = vtbl; h->ref = 1; h->iid = iid; h->ctx = ctx; return h;
}
#define CALLBACK_TYPE(fn) static const void *fn##_vt[] = { (void *)h_qi, (void *)h_add, (void *)h_rel, (void *)fn };
#define MAKE(Iface, fn, ctx) ((I##Iface *)handler(fn##_vt, &IID_I##Iface, ctx))
#define LISTEN(obj, Call, Iface, fn, ctx) do { EventRegistrationToken tk; I##Iface *h_ = MAKE(Iface, fn, ctx); \
    Call(obj, h_, &tk); IUnknown_Release((IUnknown *)h_); } while (0)

static void take(wchar_t *d, size_t n, LPWSTR s) { copy(d, s, n); CoTaskMemFree(s); }

static void json_str(wchar_t *d, size_t n, const wchar_t *s) {
    size_t k = 0;
    for (; *s && k + 7 < n; s++) {
        if (*s == L'"' || *s == L'\\') { d[k++] = L'\\'; d[k++] = *s; }
        else if (*s < 32) k += swprintf(d + k, n - k, L"\\u%04x", *s);
        else d[k++] = *s;
    }
    d[k] = 0;
}
static void send_config(Tab *t, const wchar_t *open) {
    wchar_t n[400], c[400], j[1100];
    if (!t || !t->wv) return;
    json_str(n, 400, g_name); json_str(c, 400, g_city);
    swprintf(j, 1100, L"{\"theme\":%d,\"name\":\"%ls\",\"city\":\"%ls\",\"ztabs\":%d,\"zrail\":%d,\"accent\":%d,\"open\":\"%ls\"}",
             g_theme, n, c, g_ztabs, g_zrail, g_accent, open);
    ICoreWebView2_PostWebMessageAsJson(t->wv, j);
}
static void broadcast(void) {
    for (int i = 0; i < g_count; i++) if (is_home(g_tabs[i]->page)) send_config(g_tabs[i], L"");
}
static void set_theme(int theme) {
    g_theme = theme ? 1 : 0;
    ini_int(L"theme", g_theme);
    layout(); broadcast();
}
static void set_option(const wchar_t *key, int v) {
    if (!wcscmp(key, L"ztabs")) g_ztabs = v == 1;
    else if (!wcscmp(key, L"zrail")) g_zrail = v == 1;
    else if (!wcscmp(key, L"accent") && v >= 0 && v < 5) g_accent = v;
    else return;
    ini_int(key, v < 0 ? 0 : v);
    layout(); broadcast();
}

static HRESULT STDMETHODCALLTYPE on_message(Handler *h, ICoreWebView2 *wv, ICoreWebView2WebMessageReceivedEventArgs *a) {
    Tab *t = tab_by_id(h->ctx); LPWSTR src = NULL, msg = NULL;
    (void)wv;
    if (!t) return S_OK;
    ICoreWebView2WebMessageReceivedEventArgs_get_Source(a, &src);
    int ours = src && is_home(src);          /* web sites can never drive the shell */
    CoTaskMemFree(src);
    if (!ours || FAILED(ICoreWebView2WebMessageReceivedEventArgs_TryGetWebMessageAsString(a, &msg)) || !msg) return S_OK;
    wchar_t *x = wcschr(msg, L'\n'), *y = NULL;
    if (x) { *x++ = 0; y = wcschr(x, L'\n'); if (y) *y++ = 0; }
    if (!wcscmp(msg, L"ready")) send_config(t, L"");
    else if (!wcscmp(msg, L"set") && x && y) set_option(x, _wtoi(y));
    else if (!wcscmp(msg, L"theme") && x) set_theme(_wtoi(x));
    else if (!wcscmp(msg, L"profile") && x) {
        copy(g_name, x, 64); copy(g_city, y ? y : L"", 64);
        ini_set(L"name", g_name); ini_set(L"city", g_city);
    }
    CoTaskMemFree(msg);
    return S_OK;
}
CALLBACK_TYPE(on_message)

static void respond(ICoreWebView2WebResourceRequestedEventArgs *a, const void *data, DWORD len, int status, const wchar_t *headers) {
    IStream *s = data ? SHCreateMemStream((const BYTE *)data, len) : NULL;
    ICoreWebView2WebResourceResponse *r = NULL;
    if (SUCCEEDED(ICoreWebView2Environment_CreateWebResourceResponse(g_env, s, status, status == 200 ? L"OK" : L"Blocked", headers, &r)) && r) {
        ICoreWebView2WebResourceRequestedEventArgs_put_Response(a, r);
        ICoreWebView2WebResourceResponse_Release(r);
    }
    if (s) IStream_Release(s);
}

static void note_hit(Tab *t, const char *host) {
    for (int i = 0; i < t->nhits; i++) if (!strncmp(t->hits[i].host, host, 47)) { t->hits[i].n++; return; }
    if (t->nhits < 5) { snprintf(t->hits[t->nhits].host, 48, "%s", host); t->hits[t->nhits++].n = 1; }
}

static HRESULT STDMETHODCALLTYPE on_request(Handler *h, ICoreWebView2 *wv, ICoreWebView2WebResourceRequestedEventArgs *a) {
    Tab *t = tab_by_id(h->ctx); ICoreWebView2WebResourceRequest *rq = NULL; LPWSTR uri = NULL;
    COREWEBVIEW2_WEB_RESOURCE_CONTEXT ctx = COREWEBVIEW2_WEB_RESOURCE_CONTEXT_OTHER;
    (void)wv;
    if (!t || FAILED(ICoreWebView2WebResourceRequestedEventArgs_get_Request(a, &rq))) return S_OK;
    ICoreWebView2WebResourceRequest_get_Uri(rq, &uri);
    ICoreWebView2WebResourceRequest_Release(rq);
    if (!uri) return S_OK;
    ICoreWebView2WebResourceRequestedEventArgs_get_ResourceContext(a, &ctx);
    if (is_home(uri)) {
        static const struct { const wchar_t *path; int id; const wchar_t *type; } files[] = {
            { L"", 101, L"Content-Type: text/html; charset=utf-8" },
            { L"forest.jpg", 103, L"Content-Type: image/jpeg" }, { L"thumb0.jpg", 104, L"Content-Type: image/jpeg" },
            { L"thumb1.jpg", 105, L"Content-Type: image/jpeg" } };
        const wchar_t *p = uri + wcslen(HOME_URL);
        size_t n = wcscspn(p, L"?#");
        int found = 0;
        for (int i = 0; i < 4 && !found; i++)
            if (wcslen(files[i].path) == n && !wcsncmp(files[i].path, p, n)) {
                DWORD len; const void *d = res(files[i].id, &len);
                respond(a, d, len, 200, files[i].type); found = 1;
            }
        if (!found) respond(a, NULL, 0, 404, L"");
    } else if (should_block(uri, t->page, ctx == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_DOCUMENT)) {
        respond(a, NULL, 0, 403, L"Access-Control-Allow-Origin: *");
        char host[256];
        if (host_of(uri, host, sizeof host)) note_hit(t, host);
        t->blocked++; g_total++;
        if (t == cur()) repaint();
    }
    CoTaskMemFree(uri);
    return S_OK;
}
CALLBACK_TYPE(on_request)

static void show_url(int force) {
    Tab *t = cur();
    if (!t || !g_edit) return;
    if (!force && GetFocus() == g_edit && SendMessageW(g_edit, EM_GETMODIFY, 0, 0)) return;
    SetWindowTextW(g_edit, is_home(t->url) ? L"" : t->url);
}
static void show_title(void) {
    Tab *t = cur(); wchar_t b[320];
    swprintf(b, 320, L"%ls - %ls", t && t->title[0] ? t->title : L"New Tab", APP_NAME);
    SetWindowTextW(g_wnd, b);
}

static HRESULT STDMETHODCALLTYPE on_nav_start(Handler *h, ICoreWebView2 *wv, ICoreWebView2NavigationStartingEventArgs *a) {
    Tab *t = tab_by_id(h->ctx); LPWSTR u = NULL; (void)wv;
    if (!t) return S_OK;
    ICoreWebView2NavigationStartingEventArgs_get_Uri(a, &u);
    if (u) { take(t->page, URL_MAX, u); }
    t->blocked = 0; t->nhits = 0; t->loading = 1;
    if (t == cur()) repaint();
    return S_OK;
}
CALLBACK_TYPE(on_nav_start)

static HRESULT STDMETHODCALLTYPE on_nav_done(Handler *h, ICoreWebView2 *wv, ICoreWebView2NavigationCompletedEventArgs *a) {
    Tab *t = tab_by_id(h->ctx); (void)wv; (void)a;
    if (t) { t->loading = 0; repaint(); }
    return S_OK;
}
CALLBACK_TYPE(on_nav_done)

static HRESULT STDMETHODCALLTYPE on_source(Handler *h, ICoreWebView2 *wv, ICoreWebView2SourceChangedEventArgs *a) {
    Tab *t = tab_by_id(h->ctx); LPWSTR u = NULL; (void)a;
    if (!t) return S_OK;
    ICoreWebView2_get_Source(wv, &u);
    if (u) { take(t->url, URL_MAX, u); copy(t->page, t->url, URL_MAX); }
    if (t == cur()) { show_url(0); repaint(); }
    return S_OK;
}
CALLBACK_TYPE(on_source)

static HRESULT STDMETHODCALLTYPE on_history(Handler *h, ICoreWebView2 *wv, IUnknown *a) {
    Tab *t = tab_by_id(h->ctx); BOOL b = 0, f = 0; (void)a;
    if (!t) return S_OK;
    ICoreWebView2_get_CanGoBack(wv, &b); ICoreWebView2_get_CanGoForward(wv, &f);
    t->canBack = b; t->canFwd = f;
    if (t == cur()) repaint();
    return S_OK;
}
CALLBACK_TYPE(on_history)

static HRESULT STDMETHODCALLTYPE on_title(Handler *h, ICoreWebView2 *wv, IUnknown *a) {
    Tab *t = tab_by_id(h->ctx); LPWSTR s = NULL; (void)a;
    if (!t) return S_OK;
    ICoreWebView2_get_DocumentTitle(wv, &s);
    if (s) take(t->title, 256, s);
    if (t == cur()) show_title();
    repaint();
    return S_OK;
}
CALLBACK_TYPE(on_title)

static void drop_icon(Tab *t) {
    if (t->icon) GdipDisposeImage(t->icon);
    if (t->iconStream) IStream_Release(t->iconStream);
    t->icon = NULL; t->iconStream = NULL;
}
static HRESULT STDMETHODCALLTYPE on_icon_ready(Handler *h, HRESULT hr, IStream *s) {
    Tab *t = tab_by_id(h->ctx);
    if (!t) return S_OK;
    drop_icon(t);
    if (SUCCEEDED(hr) && s && !is_home(t->url)) {
        GpImage *img = NULL;
        if (!GdipCreateBitmapFromStream(s, &img) && img) { t->icon = img; t->iconStream = s; IStream_AddRef(s); }
    }
    repaint();
    return S_OK;
}
CALLBACK_TYPE(on_icon_ready)
static HRESULT STDMETHODCALLTYPE on_icon(Handler *h, ICoreWebView2 *wv, IUnknown *a) {
    ICoreWebView2_15 *w15 = NULL; (void)a;
    if (SUCCEEDED(ICoreWebView2_QueryInterface(wv, &IID_ICoreWebView2_15, (void **)&w15)) && w15) {
        ICoreWebView2GetFaviconCompletedHandler *c = MAKE(CoreWebView2GetFaviconCompletedHandler, on_icon_ready, h->ctx);
        ICoreWebView2_15_GetFavicon(w15, COREWEBVIEW2_FAVICON_IMAGE_FORMAT_PNG, c);
        ICoreWebView2GetFaviconCompletedHandler_Release(c);
        ICoreWebView2_15_Release(w15);
    }
    return S_OK;
}
CALLBACK_TYPE(on_icon)

static HRESULT STDMETHODCALLTYPE on_dom(Handler *h, ICoreWebView2 *wv, ICoreWebView2DOMContentLoadedEventArgs *a) {
    Tab *t = tab_by_id(h->ctx); (void)a;
    if (t && g_cosmetic && !is_home(t->page) && !site_paused(t->page)) ICoreWebView2_ExecuteScript(wv, PAGE_SCRIPT, NULL);
    return S_OK;
}
CALLBACK_TYPE(on_dom)

static Tab *add_tab(const wchar_t *url, int activate);
static void create_view(Tab *t);

static void finish_popup(Tab *t);
static wchar_t *g_ytScript;
static int yt_wanted(void) { return g_cosmetic && !site_paused(L"https://www.youtube.com/"); }
static void start_page(Tab *t) {
    if (t->popupArgs) finish_popup(t);       /* the pop-up starts loading now */
    else if (FAILED(ICoreWebView2_Navigate(t->wv, t->url))) ICoreWebView2_Navigate(t->wv, HOME_URL);
}
static void drop_script(Tab *t) {
    if (t->script[0]) ICoreWebView2_RemoveScriptToExecuteOnDocumentCreated(t->wv, t->script);
    t->script[0] = 0; t->scriptAsked = 0;
}
static HRESULT STDMETHODCALLTYPE on_script(Handler *h, HRESULT hr, LPCWSTR id) {
    Tab *t = tab_by_id(h->ctx);
    if (!t) return S_OK;
    if (SUCCEEDED(hr) && id) copy(t->script, id, 64);
    if (!yt_wanted()) drop_script(t);        /* switched off while it was being added */
    if (t->waiting) { t->waiting = 0; start_page(t); }
    return S_OK;
}
CALLBACK_TYPE(on_script)
static void sync_script(Tab *t) {
    if (!t->wv) return;
    if (!yt_wanted()) { drop_script(t); return; }
    if (t->scriptAsked || !g_ytScript) return;
    ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler *h =
        MAKE(CoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler, on_script, (void *)(uintptr_t)t->id);
    t->scriptAsked = SUCCEEDED(ICoreWebView2_AddScriptToExecuteOnDocumentCreated(t->wv, g_ytScript, h));
    ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler_Release(h);
}
static void sync_scripts(void) { for (int i = 0; i < g_count; i++) sync_script(g_tabs[i]); }

static void apply_tracking(Tab *t) {
    ICoreWebView2_13 *w13 = NULL; ICoreWebView2Profile *pr = NULL; ICoreWebView2Profile3 *p3 = NULL;
    if (!t->wv || FAILED(ICoreWebView2_QueryInterface(t->wv, &IID_ICoreWebView2_13, (void **)&w13)) || !w13) return;
    if (SUCCEEDED(ICoreWebView2_13_get_Profile(w13, &pr)) && pr) {
        if (SUCCEEDED(ICoreWebView2Profile_QueryInterface(pr, &IID_ICoreWebView2Profile3, (void **)&p3)) && p3) {
            ICoreWebView2Profile3_put_PreferredTrackingPreventionLevel(p3, g_strict ?
                COREWEBVIEW2_TRACKING_PREVENTION_LEVEL_STRICT : COREWEBVIEW2_TRACKING_PREVENTION_LEVEL_BALANCED);
            ICoreWebView2Profile3_Release(p3);
        }
        ICoreWebView2Profile_Release(pr);
    }
    ICoreWebView2_13_Release(w13);
}

static HRESULT STDMETHODCALLTYPE on_popup(Handler *h, ICoreWebView2 *wv, ICoreWebView2NewWindowRequestedEventArgs *a) {
    Tab *t = tab_by_id(h->ctx); LPWSTR u = NULL; BOOL user = 0; (void)wv;
    if (!t) return S_OK;
    ICoreWebView2NewWindowRequestedEventArgs_get_Uri(a, &u);
    ICoreWebView2NewWindowRequestedEventArgs_get_IsUserInitiated(a, &user);
    int bad = !site_paused(t->page) && ((g_popups && !user) || (u && should_block(u, t->page, 0)));
    ICoreWebView2NewWindowRequestedEventArgs_put_Handled(a, TRUE);
    if (bad) { note_hit(t, "pop-up window"); t->blocked++; g_total++; repaint(); }
    else if (g_count < MAX_TABS) {
        Tab *n = add_tab(u ? u : L"about:blank", 1);
        if (n) {      /* hand the new view back so sign-in pop-ups keep their opener */
            n->popupArgs = a; ICoreWebView2NewWindowRequestedEventArgs_AddRef(a);
            ICoreWebView2NewWindowRequestedEventArgs_GetDeferral(a, &n->popupDeferral);
            create_view(n);
        }
    }
    CoTaskMemFree(u);
    return S_OK;
}
CALLBACK_TYPE(on_popup)

static HRESULT STDMETHODCALLTYPE on_close_req(Handler *h, ICoreWebView2 *wv, IUnknown *a) {
    (void)wv; (void)a;
    PostMessageW(g_wnd, WM_APP_CMD, CMD_CLOSE, (LPARAM)h->ctx);
    return S_OK;
}
CALLBACK_TYPE(on_close_req)

static void set_full(int on) {
    if (on == g_full) return;
    g_full = on;
    DWORD st = (DWORD)GetWindowLongPtrW(g_wnd, GWL_STYLE);
    if (on) {
        MONITORINFO mi = { sizeof mi };
        GetWindowPlacement(g_wnd, &g_place);
        GetMonitorInfoW(MonitorFromWindow(g_wnd, MONITOR_DEFAULTTONEAREST), &mi);
        SetWindowLongPtrW(g_wnd, GWL_STYLE, st & ~WS_OVERLAPPEDWINDOW);
        SetWindowPos(g_wnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    } else {
        SetWindowLongPtrW(g_wnd, GWL_STYLE, st | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(g_wnd, &g_place);
        SetWindowPos(g_wnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
    layout();
}
static HRESULT STDMETHODCALLTYPE on_fullscreen(Handler *h, ICoreWebView2 *wv, IUnknown *a) {
    BOOL on = 0; (void)h; (void)a;
    ICoreWebView2_get_ContainsFullScreenElement(wv, &on);
    set_full(on);
    return S_OK;
}
CALLBACK_TYPE(on_fullscreen)

static HRESULT STDMETHODCALLTYPE on_failed(Handler *h, ICoreWebView2 *wv, ICoreWebView2ProcessFailedEventArgs *a) {
    COREWEBVIEW2_PROCESS_FAILED_KIND k; (void)h;
    ICoreWebView2ProcessFailedEventArgs_get_ProcessFailedKind(a, &k);
    if (k == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED) ICoreWebView2_Reload(wv);
    else if (k == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED)
        MessageBoxW(g_wnd, L"The web engine stopped. Please restart the browser.", APP_NAME, MB_ICONWARNING);
    return S_OK;
}
CALLBACK_TYPE(on_failed)

static int shortcut(UINT vk) {
    int ctrl = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0, alt = GetKeyState(VK_MENU) < 0;
    int c = 0;
    if (ctrl && !alt) {
        if (vk == 'T') c = CMD_NEW; else if (vk == 'W' || vk == VK_F4) c = CMD_CLOSE;
        else if (vk == VK_TAB) c = shift ? CMD_PREV : CMD_NEXT;
        else if (vk == 'L') c = CMD_FOCUSURL; else if (vk == 'D') c = CMD_MARK;
        else if (vk == 'J') c = CMD_DOWNLOADS;
    } else if (alt && !ctrl) {
        if (vk == VK_LEFT) c = CMD_BACK; else if (vk == VK_RIGHT) c = CMD_FWD;
        else if (vk == VK_HOME) c = CMD_HOME; else if (vk == 'D') c = CMD_FOCUSURL;
    } else if (!ctrl && !alt) {
        if (vk == VK_F11) c = CMD_FULL; else if (vk == VK_F6) c = CMD_FOCUSURL;
    }
    if (c) PostMessageW(g_wnd, WM_APP_CMD, c, 0);
    return c != 0;
}
static HRESULT STDMETHODCALLTYPE on_key(Handler *h, ICoreWebView2Controller *c, ICoreWebView2AcceleratorKeyPressedEventArgs *a) {
    COREWEBVIEW2_KEY_EVENT_KIND k; UINT vk = 0; (void)h; (void)c;
    ICoreWebView2AcceleratorKeyPressedEventArgs_get_KeyEventKind(a, &k);
    if (k != COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN && k != COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN) return S_OK;
    ICoreWebView2AcceleratorKeyPressedEventArgs_get_VirtualKey(a, &vk);
    if (shortcut(vk)) ICoreWebView2AcceleratorKeyPressedEventArgs_put_Handled(a, TRUE);
    return S_OK;
}
CALLBACK_TYPE(on_key)

static void finish_popup(Tab *t) {
    if (t->popupArgs) {
        ICoreWebView2NewWindowRequestedEventArgs_Release(t->popupArgs); t->popupArgs = NULL;
    }
    if (t->popupDeferral) {
        ICoreWebView2Deferral_Complete(t->popupDeferral);
        ICoreWebView2Deferral_Release(t->popupDeferral); t->popupDeferral = NULL;
    }
}

static HRESULT STDMETHODCALLTYPE on_controller(Handler *h, HRESULT hr, ICoreWebView2Controller *c) {
    Tab *t = tab_by_id(h->ctx);
    if (!t) { if (c) ICoreWebView2Controller_Close(c); return S_OK; }   /* closed while loading */
    if (FAILED(hr) || !c) {
        wchar_t m[200];
        swprintf(m, 200, L"Could not open a page view (error 0x%08lX).", (unsigned long)hr);
        MessageBoxW(g_wnd, m, APP_NAME, MB_ICONERROR);
        return S_OK;
    }
    void *ctx = h->ctx;
    t->ctl = c; ICoreWebView2Controller_AddRef(c);
    ICoreWebView2Controller_get_CoreWebView2(c, &t->wv);
    if (!t->wv) return S_OK;
    ICoreWebView2Controller2 *c2 = NULL;
    if (SUCCEEDED(ICoreWebView2Controller_QueryInterface(c, &IID_ICoreWebView2Controller2, (void **)&c2)) && c2) {
        COREWEBVIEW2_COLOR bg = { 255, 11, 12, 15 };
        ICoreWebView2Controller2_put_DefaultBackgroundColor(c2, bg);
        ICoreWebView2Controller2_Release(c2);
    }
    ICoreWebView2 *wv = t->wv;
    if (t->popupArgs) ICoreWebView2NewWindowRequestedEventArgs_put_NewWindow(t->popupArgs, wv);
    ICoreWebView2_22 *w22 = NULL;
    if (SUCCEEDED(ICoreWebView2_QueryInterface(wv, &IID_ICoreWebView2_22, (void **)&w22)) && w22) {
        /* also sees requests from iframes and service workers */
        ICoreWebView2_22_AddWebResourceRequestedFilterWithRequestSourceKinds(w22, L"*",
            COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL, COREWEBVIEW2_WEB_RESOURCE_REQUEST_SOURCE_KINDS_ALL);
        ICoreWebView2_22_Release(w22);
    } else ICoreWebView2_AddWebResourceRequestedFilter(wv, L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
    LISTEN(wv, ICoreWebView2_add_WebResourceRequested, CoreWebView2WebResourceRequestedEventHandler, on_request, ctx);
    LISTEN(wv, ICoreWebView2_add_NavigationStarting, CoreWebView2NavigationStartingEventHandler, on_nav_start, ctx);
    LISTEN(wv, ICoreWebView2_add_NavigationCompleted, CoreWebView2NavigationCompletedEventHandler, on_nav_done, ctx);
    LISTEN(wv, ICoreWebView2_add_SourceChanged, CoreWebView2SourceChangedEventHandler, on_source, ctx);
    LISTEN(wv, ICoreWebView2_add_HistoryChanged, CoreWebView2HistoryChangedEventHandler, on_history, ctx);
    LISTEN(wv, ICoreWebView2_add_DocumentTitleChanged, CoreWebView2DocumentTitleChangedEventHandler, on_title, ctx);
    LISTEN(wv, ICoreWebView2_add_NewWindowRequested, CoreWebView2NewWindowRequestedEventHandler, on_popup, ctx);
    LISTEN(wv, ICoreWebView2_add_WindowCloseRequested, CoreWebView2WindowCloseRequestedEventHandler, on_close_req, ctx);
    LISTEN(wv, ICoreWebView2_add_ContainsFullScreenElementChanged, CoreWebView2ContainsFullScreenElementChangedEventHandler, on_fullscreen, ctx);
    LISTEN(wv, ICoreWebView2_add_WebMessageReceived, CoreWebView2WebMessageReceivedEventHandler, on_message, ctx);
    LISTEN(wv, ICoreWebView2_add_ProcessFailed, CoreWebView2ProcessFailedEventHandler, on_failed, ctx);
    LISTEN(c, ICoreWebView2Controller_add_AcceleratorKeyPressed, CoreWebView2AcceleratorKeyPressedEventHandler, on_key, ctx);
    ICoreWebView2_2 *w2 = NULL;
    if (SUCCEEDED(ICoreWebView2_QueryInterface(wv, &IID_ICoreWebView2_2, (void **)&w2)) && w2) {
        LISTEN(w2, ICoreWebView2_2_add_DOMContentLoaded, CoreWebView2DOMContentLoadedEventHandler, on_dom, ctx);
        ICoreWebView2_2_Release(w2);
    }
    ICoreWebView2_15 *w15 = NULL;
    if (SUCCEEDED(ICoreWebView2_QueryInterface(wv, &IID_ICoreWebView2_15, (void **)&w15)) && w15) {
        LISTEN(w15, ICoreWebView2_15_add_FaviconChanged, CoreWebView2FaviconChangedEventHandler, on_icon, ctx);
        ICoreWebView2_15_Release(w15);
    }
    apply_tracking(t);
    t->waiting = 1;                 /* load only once youtube.js is in place */
    sync_script(t);
    if (!t->scriptAsked && t->waiting) { t->waiting = 0; start_page(t); }
    layout();
    if (t == cur() && GetFocus() != g_edit) ICoreWebView2Controller_MoveFocus(c, COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
    return S_OK;
}
CALLBACK_TYPE(on_controller)

static void create_view(Tab *t) {
    if (!g_env) return;
    ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *h =
        MAKE(CoreWebView2CreateCoreWebView2ControllerCompletedHandler, on_controller, (void *)(uintptr_t)t->id);
    ICoreWebView2Environment_CreateCoreWebView2Controller(g_env, g_wnd, h);
    ICoreWebView2CreateCoreWebView2ControllerCompletedHandler_Release(h);
}

/* ------------------------------------------------------------------ tabs */
static Tab *add_tab(const wchar_t *url, int activate) {
    if (g_count >= MAX_TABS) return NULL;
    Tab *t = (Tab *)calloc(1, sizeof *t);
    t->id = g_nextId++;
    copy(t->url, url, URL_MAX); copy(t->page, url, URL_MAX);
    copy(t->title, is_home(url) ? L"New Tab" : L"Loading...", 256);
    g_tabs[g_count++] = t;
    if (activate || g_active < 0) switch_tab(g_count - 1); else layout();
    return t;
}
static void new_tab(const wchar_t *url, int activate) {
    Tab *t = add_tab(url, activate);
    if (!t) return;
    create_view(t);
    if (activate && is_home(url) && g_theme >= 0) SetFocus(g_edit);
}
static void switch_tab(int i) {
    if (i < 0 || i >= g_count) return;
    Tab *old = cur();
    g_active = i;
    Tab *t = g_tabs[i];
    if (old && old != t) {
        old->hiddenAt = GetTickCount();
        if (old->ctl) ICoreWebView2Controller_put_IsVisible(old->ctl, FALSE);
    }
    t->hiddenAt = 0;
    if (t->ctl) ICoreWebView2Controller_put_IsVisible(t->ctl, TRUE);
    SendMessageW(g_edit, EM_SETMODIFY, FALSE, 0);
    show_url(1); show_title(); layout();
    if (t->ctl) ICoreWebView2Controller_MoveFocus(t->ctl, COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
}
static void free_tab(Tab *t) {
    finish_popup(t);
    drop_icon(t);
    if (t->wv) ICoreWebView2_Release(t->wv);
    if (t->ctl) { ICoreWebView2Controller_Close(t->ctl); ICoreWebView2Controller_Release(t->ctl); }
    free(t);
}
static void close_tab(int i) {
    if (i < 0 || i >= g_count) return;
    if (g_count == 1) { PostMessageW(g_wnd, WM_CLOSE, 0, 0); return; }
    Tab *t = g_tabs[i];
    memmove(&g_tabs[i], &g_tabs[i + 1], sizeof(Tab *) * (g_count - i - 1));
    g_count--;
    int next = g_active;
    if (i < g_active || g_active >= g_count) next--;
    g_active = -1;
    free_tab(t);
    switch_tab(next < 0 ? 0 : next);
}

/* Freeze background tabs after a minute to save RAM (never ones playing sound). */
static HRESULT STDMETHODCALLTYPE on_suspended(Handler *h, HRESULT hr, BOOL ok) { (void)h; (void)hr; (void)ok; return S_OK; }
CALLBACK_TYPE(on_suspended)
static void trim_tabs(void) {
    for (int i = 0; i < g_count; i++) {
        Tab *t = g_tabs[i];
        if (i == g_active || !t->wv || !t->hiddenAt || GetTickCount() - t->hiddenAt < 60000) continue;
        BOOL audio = 0;
        ICoreWebView2_8 *w8 = NULL;
        if (SUCCEEDED(ICoreWebView2_QueryInterface(t->wv, &IID_ICoreWebView2_8, (void **)&w8)) && w8) {
            ICoreWebView2_8_get_IsDocumentPlayingAudio(w8, &audio);
            ICoreWebView2_8_Release(w8);
        }
        ICoreWebView2_3 *w3 = NULL;
        if (!audio && SUCCEEDED(ICoreWebView2_QueryInterface(t->wv, &IID_ICoreWebView2_3, (void **)&w3)) && w3) {
            ICoreWebView2TrySuspendCompletedHandler *h = MAKE(CoreWebView2TrySuspendCompletedHandler, on_suspended, NULL);
            ICoreWebView2_3_TrySuspend(w3, h);
            ICoreWebView2TrySuspendCompletedHandler_Release(h);
            ICoreWebView2_3_Release(w3);
        }
    }
}

/* ------------------------------------------------------------------ address bar */
static void go(const wchar_t *in) {
    Tab *t = cur();
    wchar_t s[URL_MAX], u[URL_MAX];
    while (*in == L' ') in++;
    copy(s, in, URL_MAX);
    for (int n = (int)wcslen(s); n && s[n - 1] == L' '; n--) s[n - 1] = 0;
    if (!t || !t->wv || !s[0]) return;
    int direct = !_wcsnicmp(s, L"http://", 7) || !_wcsnicmp(s, L"https://", 8) || !_wcsnicmp(s, L"file:", 5) ||
                 !_wcsnicmp(s, L"about:", 6) || !_wcsnicmp(s, L"edge:", 5) || !_wcsnicmp(s, L"data:", 5);
    if (direct) copy(u, s, URL_MAX);
    else if (s[1] == L':' && s[2] == L'\\') swprintf(u, URL_MAX, L"file:///%ls", s);
    else if (!wcschr(s, L' ') && (wcschr(s, L'.') || !_wcsnicmp(s, L"localhost", 9)))
        swprintf(u, URL_MAX, L"%ls://%ls", _wcsnicmp(s, L"localhost", 9) ? L"https" : L"http", s);
    else u[0] = 0;
    if (!u[0] || FAILED(ICoreWebView2_Navigate(t->wv, u))) {
        char utf[URL_MAX];
        int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, utf, sizeof utf, NULL, NULL);
        wchar_t *o = u + swprintf(u, URL_MAX, L"https://www.google.com/search?q=");
        for (int i = 0; i < n - 1 && o < u + URL_MAX - 4; i++) {
            unsigned char c = (unsigned char)utf[i];
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || strchr("-_.~", c)) *o++ = c;
            else o += swprintf(o, 4, L"%%%02X", c);
        }
        *o = 0;
        ICoreWebView2_Navigate(t->wv, u);
    }
    SendMessageW(g_edit, EM_SETMODIFY, FALSE, 0);
    if (t->ctl) ICoreWebView2Controller_MoveFocus(t->ctl, COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
}

static WNDPROC g_editProc;
static LRESULT CALLBACK edit_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    static int selectOnUp;
    if (m == WM_KEYDOWN || m == WM_SYSKEYDOWN) {
        if (w == VK_RETURN) { wchar_t s[URL_MAX]; GetWindowTextW(h, s, URL_MAX); go(s); return 0; }
        if (w == VK_ESCAPE) { show_url(1); SendMessageW(h, EM_SETSEL, 0, -1); return 0; }
        if (w == 'A' && GetKeyState(VK_CONTROL) < 0) { SendMessageW(h, EM_SETSEL, 0, -1); return 0; }
        if (shortcut((UINT)w)) return 0;
    }
    if (m == WM_CHAR && (w == VK_RETURN || w == VK_ESCAPE || w == 1 || w == VK_TAB || w == 12 || w == 20 || w == 23 || w == 4 || w == 10)) return 0;
    if (m == WM_LBUTTONDOWN && GetFocus() != h) selectOnUp = 1;
    LRESULT r = CallWindowProcW(g_editProc, h, m, w, l);
    if (m == WM_SETFOCUS) PostMessageW(h, EM_SETSEL, 0, -1);
    if (m == WM_LBUTTONUP && selectOnUp) { selectOnUp = 0; SendMessageW(h, EM_SETSEL, 0, -1); }
    return r;
}

/* ------------------------------------------------------------------ bookmarks */
static int read_marks(wchar_t (*urls)[URL_MAX], wchar_t (*names)[128], int max) {
    FILE *f = _wfopen(g_marks, L"rt, ccs=UTF-8");
    int n = 0; wchar_t line[URL_MAX + 160];
    if (!f) return 0;
    while (n < max && fgetws(line, URL_MAX + 160, f)) {
        line[wcscspn(line, L"\r\n")] = 0;
        wchar_t *tab = wcschr(line, L'\t');
        if (tab) *tab++ = 0;
        if (!line[0]) continue;
        copy(urls[n], line, URL_MAX); copy(names[n], tab ? tab : line, 128); n++;
    }
    fclose(f);
    return n;
}
#define MARKS 60
static wchar_t m_url[MARKS][URL_MAX], m_name[MARKS][128];
static wchar_t g_markCache[MARKS * 512];
static void cache_marks(void) {
    int n = read_marks(m_url, m_name, MARKS);
    size_t k = 0; g_markCache[k++] = L'\n'; g_markCache[k] = 0;
    for (int i = 0; i < n; i++) {
        size_t len = wcslen(m_url[i]);
        if (k + len + 2 < MARKS * 512) { wcscpy(g_markCache + k, m_url[i]); k += len; g_markCache[k++] = L'\n'; g_markCache[k] = 0; }
    }
}
static int is_marked(const wchar_t *u) {
    wchar_t key[URL_MAX + 3];
    swprintf(key, URL_MAX + 3, L"\n%ls\n", u);
    return wcsstr(g_markCache, key) != NULL;
}
static void toggle_mark(void) {
    Tab *t = cur();
    if (!t || is_home(t->url)) return;
    int n = read_marks(m_url, m_name, MARKS), found = -1;
    for (int i = 0; i < n; i++) if (!wcscmp(m_url[i], t->url)) found = i;
    FILE *f = _wfopen(g_marks, L"wt, ccs=UTF-8");
    if (!f) return;
    for (int i = 0; i < n; i++) if (i != found && !(found < 0 && n == MARKS && i == 0)) fwprintf(f, L"%ls\t%ls\n", m_url[i], m_name[i]);
    if (found < 0) fwprintf(f, L"%ls\t%.127ls\n", t->url, t->title);
    fclose(f);
    cache_marks();
    repaint();
}

/* ------------------------------------------------------------------ menus and commands */
static void popup_menu(int btn, HMENU m) {
    POINT p = { 0, 0 };
    for (int i = 0; i < g_btnN; i++) if (g_btn[i].id == btn) { p.x = g_btn[i].r.left; p.y = g_btn[i].r.bottom + S(4); }
    ClientToScreen(g_wnd, &p);
    int c = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, g_wnd, NULL);
    DestroyMenu(m);
    if (c) command(c);
}
static void main_menu(void) {
    HMENU m = CreatePopupMenu(), bm = CreatePopupMenu();
    int n = read_marks(m_url, m_name, MARKS);
    for (int i = 0; i < n; i++) {
        wchar_t label[128]; copy(label, m_name[i], 60);
        for (wchar_t *p = label; *p; p++) if (*p == L'&' || *p == L'\t') *p = L' ';
        AppendMenuW(bm, MF_STRING, CMD_MARKS + i, label);
    }
    if (!n) AppendMenuW(bm, MF_STRING | MF_GRAYED, 0, L"No bookmarks yet");
    AppendMenuW(m, MF_STRING, CMD_NEW, L"New tab\tCtrl+T");
    AppendMenuW(m, MF_STRING, CMD_HOME, L"Home\tAlt+Home");
    AppendMenuW(m, MF_POPUP, (UINT_PTR)bm, L"Bookmarks");
    AppendMenuW(m, MF_STRING, CMD_DOWNLOADS, L"Downloads\tCtrl+J");
    AppendMenuW(m, MF_STRING, CMD_FULL, L"Full screen\tF11");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, CMD_CUSTOMISE, L"Customise...");
    if (g_theme == 1) AppendMenuW(m, MF_STRING | (g_ztabs ? MF_CHECKED : 0), CMD_TOPTABS, L"Tabs on top bar");
    AppendMenuW(m, MF_STRING, CMD_THEME, g_theme == 1 ? L"Switch to Minimal" : L"Switch to Zen Forest");
    AppendMenuW(m, MF_STRING, CMD_CHOOSER, L"Theme chooser...");
    AppendMenuW(m, MF_STRING | (g_adblock ? MF_CHECKED : 0), CMD_BLOCKER, L"Block ads and trackers");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, CMD_ABOUT, L"About");
    AppendMenuW(m, MF_STRING, CMD_EXIT, L"Exit");
    popup_menu(BT_MENU, m);
}
static void command(int c) {
    Tab *t = cur();
    if (c >= CMD_MARKS && c < CMD_MARKS + MARKS) {
        if (t && t->wv) ICoreWebView2_Navigate(t->wv, m_url[c - CMD_MARKS]);
        return;
    }
    switch (c) {
    case CMD_NEW: new_tab(HOME_URL, 1); break;
    case CMD_CLOSE: close_tab(g_active); break;
    case CMD_NEXT: switch_tab((g_active + 1) % g_count); break;
    case CMD_PREV: switch_tab((g_active + g_count - 1) % g_count); break;
    case CMD_FOCUSURL: if (g_theme >= 0) { set_full(0); SetFocus(g_edit); SendMessageW(g_edit, EM_SETSEL, 0, -1); } break;
    case CMD_RELOAD: if (t && t->wv) { if (t->loading) { ICoreWebView2_Stop(t->wv); t->loading = 0; repaint(); } else ICoreWebView2_Reload(t->wv); } break;
    case CMD_BACK: if (t && t->wv) ICoreWebView2_GoBack(t->wv); break;
    case CMD_FWD: if (t && t->wv) ICoreWebView2_GoForward(t->wv); break;
    case CMD_HOME: if (t && t->wv) ICoreWebView2_Navigate(t->wv, HOME_URL); break;
    case CMD_FULL: set_full(!g_full); break;
    case CMD_THEME: set_theme(g_theme == 1 ? 0 : 1); break;
    case CMD_TOPTABS: set_option(L"ztabs", !g_ztabs); break;
    case CMD_CUSTOMISE:
        if (t && t->wv && is_home(t->page)) send_config(t, L"customise");
        else new_tab(HOME_URL L"?customise", 1);
        break;
    case CMD_CHOOSER:
        new_tab(HOME_URL L"?setup", 1); break;
    case CMD_BLOCKER:
        g_adblock = !g_adblock; ini_int(L"adblock", g_adblock);
        if (t && t->wv && !is_home(t->page)) ICoreWebView2_Reload(t->wv);
        repaint(); break;
    case CMD_PAUSE: {
        char h[256]; wchar_t key[280];
        if (!t || !host_of(t->page, h, sizeof h)) break;
        swprintf(key, 280, L"|%hs|", site_of(h));
        wchar_t *at = wcsstr(g_allow, key);
        if (at) memmove(at + 1, at + wcslen(key), (wcslen(at + wcslen(key)) + 1) * sizeof(wchar_t));
        else if (wcslen(g_allow) + wcslen(key) < 4090) wcscat(g_allow, key + 1);
        ini_set(L"allow", g_allow);
        sync_scripts();
        if (t->wv) ICoreWebView2_Reload(t->wv);
        repaint(); break; }
    case CMD_MARK: toggle_mark(); break;
    case CMD_DOWNLOADS: {
        ICoreWebView2_9 *w9 = NULL;
        if (t && t->wv && SUCCEEDED(ICoreWebView2_QueryInterface(t->wv, &IID_ICoreWebView2_9, (void **)&w9)) && w9) {
            ICoreWebView2_9_OpenDefaultDownloadDialog(w9); ICoreWebView2_9_Release(w9);
        }
        break; }
    case CMD_ABOUT:
        MessageBoxW(g_wnd, L"Antify Browser 1.2\n\nNative C shell on the Microsoft Edge WebView2 engine.\n"
            L"Block list: StevenBlack/hosts (MIT).\nWeather: Open-Meteo.com (CC BY 4.0).",
            L"About", MB_OK); break;
    case CMD_EXIT: PostMessageW(g_wnd, WM_CLOSE, 0, 0); break;
    }
}

/* ------------------------------------------------------------------ layout */
static void add_btn(int id, int x, int y, int w, int h) {
    if (g_btnN < 96) { g_btn[g_btnN].id = id; SetRect(&g_btn[g_btnN].r, x, y, x + w, y + h); g_btnN++; }
}
static void add_tab_btns(int i, int x, int y, int w, int h) {
    if (w > S(64) || (i == g_active && w > S(40)))
        add_btn(BT_TABX + i, x + w - S(24), y + (h - S(20)) / 2, S(20), S(20));
    add_btn(BT_TAB + i, x, y, w, h);
}
static int bar_height(void) { int m = mode(); return m == M_MIN ? S(44) : m == M_SIDE ? S(46) : m == M_TOP ? S(40) : S(34); }
static void build_buttons(const RECT *c) {
    int W = c->right, H = c->bottom, m = mode(), b = S(32);
    Tab *t = cur();
    g_btnN = 0; SetRectEmpty(&g_pill);
    if (g_full) return;
    int th = bar_height();
    add_btn(BT_CLOSE, W - S(46), 0, S(46), th);
    add_btn(BT_MAX, W - S(92), 0, S(46), th);
    add_btn(BT_MIN, W - S(138), 0, S(46), th);
    if (m == M_MIN) {                        /* one slim bar: nav, address, tabs */
        int y = S(6), x = S(8), right = W - S(138) - S(8) - 3 * S(34);
        add_btn(BT_BACK, x, y, b, b); x += S(34);
        if (t && t->canFwd) { add_btn(BT_FWD, x, y, b, b); x += S(34); }
        add_btn(BT_RELOAD, x, y, b, b); x += S(42);
        add_btn(BT_SHIELD, right, y, b, b); add_btn(BT_THEME, right + S(34), y, b, b); add_btn(BT_MENU, right + S(68), y, b, b);
        int R = right - S(8), room = R - x, pw, px = x;
        if (g_count < 2) {                   /* a single tab: just a centred address field */
            pw = room - S(36); if (pw > S(560)) pw = S(560);
            px = (W - pw) / 2;
            if (px + pw + S(36) > R) px = R - S(36) - pw;
            if (px < x) px = x;
            add_btn(BT_NEW, px + pw + S(4), y, b, b);
        } else {
            pw = room * 2 / 5; if (pw > S(400)) pw = S(400);
            int need = g_count * S(40);
            if (room - pw - S(62) < need) pw = room - S(62) - need;
            if (pw < S(170)) pw = S(170);
            int tx = px + pw + S(10), area = R - tx - S(52), tw = area / g_count;
            if (tw > S(180)) tw = S(180);
            if (tw < 0) tw = 0;
            for (int i = 0; i < g_count; i++) add_tab_btns(i, tx + i * tw, S(7), tw > S(3) ? tw - S(3) : 0, S(30));
            add_btn(BT_NEW, tx + tw * g_count, y, b, b);
        }
        SetRect(&g_pill, px, y, px + pw, y + b);
    } else if (m == M_TOP) {                 /* Zen with a tab strip */
        int avail = W - S(138) - S(8) - S(36) - S(48), tw = g_count ? avail / g_count : 0;
        if (tw > S(220)) tw = S(220);
        for (int i = 0; i < g_count; i++) add_tab_btns(i, S(8) + i * tw, S(6), tw - S(2), S(34));
        add_btn(BT_NEW, S(12) + tw * g_count, S(8), S(28), S(28));
        int y = S(46);
        add_btn(BT_HOME, S(8), y, b, b); add_btn(BT_BACK, S(42), y, b, b); add_btn(BT_FWD, S(76), y, b, b);
        add_btn(BT_RELOAD, S(110), y, b, b);
        SetRect(&g_pill, S(150), y, W - S(150), y + b);
        add_btn(BT_SHIELD, W - S(142), y, b, b); add_btn(BT_CUSTOM, W - S(108), y, b, b);
        add_btn(BT_THEME, W - S(74), y, b, b); add_btn(BT_MENU, W - S(40), y, b, b);
    } else if (m == M_SIDE) {                /* Zen with a side rail */
        int y = S(7), x = S(54), rail = g_zrail ? W - S(48) : 0;
        add_btn(BT_HOME, S(8), y, b, b);
        add_btn(BT_BACK, x, y, b, b); x += S(34);
        if (t && t->canFwd) { add_btn(BT_FWD, x, y, b, b); x += S(34); }
        add_btn(BT_RELOAD, x, y, b, b); x += S(40);
        SetRect(&g_pill, x, y, W - S(222), y + b);
        add_btn(BT_SHIELD, W - S(214), y, b, b); add_btn(BT_MENU, W - S(178), y, b, b);
        int cell = S(36), room = H - S(54) - S(128);
        if (g_count && room / g_count < cell) cell = room / g_count;
        for (int i = 0; i < g_count; i++) add_btn(BT_TAB + i, rail + S(6), S(52) + i * cell, S(36), cell - S(2));
        add_btn(BT_NEW, rail + S(8), S(60) + cell * g_count, b, b);
        add_btn(BT_CUSTOM, rail + S(8), H - S(76), b, b);
        add_btn(BT_THEME, rail + S(8), H - S(40), b, b);
    }
    if (!IsRectEmpty(&g_pill)) add_btn(BT_STAR, g_pill.right - S(32), g_pill.top + S(2), S(28), S(28));
}
static void layout(void) {
    if (!g_wnd) return;
    RECT c; GetClientRect(g_wnd, &c);
    if (c.right <= 0 || c.bottom <= 0) return;
    build_buttons(&c);
    g_content = c;
    if (!g_full) {
        g_content.top = mode() == M_TOP ? S(84) : bar_height();
        if (mode() == M_SIDE) { if (g_zrail) g_content.right -= S(48); else g_content.left = S(48); }
    }
    if (!g_full && g_theme >= 0) {
        int h = S(19), left = g_pill.left + S(mode() == M_SIDE ? 36 : 16);
        SetWindowPos(g_edit, NULL, left, (g_pill.top + g_pill.bottom - h) / 2, g_pill.right - S(38) - left, h,
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    } else ShowWindow(g_edit, SW_HIDE);
    Tab *t = cur();
    if (t && t->ctl) ICoreWebView2Controller_put_Bounds(t->ctl, g_content);
    repaint();
}
static void repaint(void) {
    if (!g_wnd) return;
    RECT c; GetClientRect(g_wnd, &c);
    build_buttons(&c);
    InvalidateRect(g_wnd, NULL, FALSE);
    panel_refresh();
}

/* ------------------------------------------------------------------ drawing */
static GpGraphics *G;
static void rrect(RECT r, float rad, UINT32 argb) {
    GpPath *p; GpBrush *b; float x = r.left, y = r.top, w = r.right - r.left, h = r.bottom - r.top, d = rad * 2;
    if (d > w) d = w;
    if (d > h) d = h;
    if (d < 1) d = 1;              /* GDI+ rejects zero-sized arcs */
    GdipCreatePath(0, &p);
    GdipAddPathArc(p, x, y, d, d, 180, 90); GdipAddPathArc(p, x + w - d, y, d, d, 270, 90);
    GdipAddPathArc(p, x + w - d, y + h - d, d, d, 0, 90); GdipAddPathArc(p, x, y + h - d, d, d, 90, 90);
    GdipClosePathFigure(p);
    GdipCreateSolidFill(argb, &b); GdipFillPath(G, b, p);
    GdipDeleteBrush(b); GdipDeletePath(p);
}
static void dot(float cx, float cy, float r, UINT32 argb) {
    GpBrush *b; GdipCreateSolidFill(argb, &b); GdipFillEllipse(G, b, cx - r, cy - r, r * 2, r * 2); GdipDeleteBrush(b);
}
/* Icons are vectors on a 16x16 grid centred on (cx,cy), so no icon font is needed. */
static void icon(int what, float cx, float cy, UINT32 col, int on) {
    float k = g_dpi / 96.0f;
    GpPen *p; GdipCreatePen1(col, 1.4f * k, 2, &p); GdipSetPenLineCap197819(p, 2, 2, 2);
#define X(v) (cx + ((v) - 8) * k)
#define Y(v) (cy + ((v) - 8) * k)
#define LN(a, b, c, d) GdipDrawLine(G, p, X(a), Y(b), X(c), Y(d))
    switch (what) {
    case BT_BACK: LN(3, 8, 14, 8); LN(3, 8, 7.5f, 3.5f); LN(3, 8, 7.5f, 12.5f); break;
    case BT_FWD: LN(2, 8, 13, 8); LN(13, 8, 8.5f, 3.5f); LN(13, 8, 8.5f, 12.5f); break;
    case BT_RELOAD: GdipDrawArc(G, p, X(2.5f), Y(2.5f), 11 * k, 11 * k, -20, 310); LN(13, 1.8f, 13, 6); LN(13, 6, 8.8f, 6); break;
    case BT_CLOSE: LN(4, 4, 12, 12); LN(12, 4, 4, 12); break;
    case BT_NEW: LN(8, 2.5f, 8, 13.5f); LN(2.5f, 8, 13.5f, 8); break;
    case BT_MIN: LN(3, 8, 13, 8); break;
    case BT_MAX:
        if (on) { LN(3, 5.5f, 10.5f, 5.5f); LN(10.5f, 5.5f, 10.5f, 13); LN(10.5f, 13, 3, 13); LN(3, 13, 3, 5.5f);
                  LN(5.5f, 3, 13, 3); LN(13, 3, 13, 10.5f); }
        else { LN(3.5f, 3.5f, 12.5f, 3.5f); LN(12.5f, 3.5f, 12.5f, 12.5f); LN(12.5f, 12.5f, 3.5f, 12.5f); LN(3.5f, 12.5f, 3.5f, 3.5f); }
        break;
    case BT_STAR: {
        POINTF s[10];
        for (int i = 0; i < 10; i++) {
            float a = -1.5708f + i * 0.62832f, r = (i & 1) ? 3.0f : 7.0f;
            s[i].x = X(8 + r * cosf(a)); s[i].y = Y(8.5f + r * sinf(a));
        }
        if (on) { GpBrush *b; GdipCreateSolidFill(0xFFF7C948, &b); GdipFillPolygon(G, b, s, 10, 0); GdipDeleteBrush(b); }
        else GdipDrawPolygon(G, p, s, 10);
        break; }
    case BT_SHIELD: {
        POINTF s[7] = { { X(8), Y(1.2f) }, { X(14), Y(3.6f) }, { X(13.4f), Y(9.5f) }, { X(8), Y(15) },
                        { X(2.6f), Y(9.5f) }, { X(2), Y(3.6f) }, { X(8), Y(1.2f) } };
        GdipDrawPolygon(G, p, s, 6);
        if (on) { LN(5.2f, 7.8f, 7.2f, 9.8f); LN(7.2f, 9.8f, 11, 5.8f); }
        break; }
    case BT_MENU: dot(X(3), cy, 1.4f * k, col); dot(X(8), cy, 1.4f * k, col); dot(X(13), cy, 1.4f * k, col); break;
    case BT_THEME: {
        GpBrush *b; GdipCreateSolidFill(col, &b);
        POINTF half[10]; int n = 0;
        for (int i = 0; i <= 8; i++) { float a = -1.5708f + i * 0.3927f; half[n].x = X(8 + 6 * cosf(a)); half[n++].y = Y(8 + 6 * sinf(a)); }
        GdipFillPolygon(G, b, half, n, 0); GdipDeleteBrush(b);
        GdipDrawEllipse(G, p, X(2), Y(2), 12 * k, 12 * k);
        break; }
    case BT_HOME: LN(2, 8, 8, 2.5f); LN(8, 2.5f, 14, 8); LN(3.8f, 7, 3.8f, 13.5f); LN(3.8f, 13.5f, 12.2f, 13.5f); LN(12.2f, 13.5f, 12.2f, 7); break;
    case -1: /* globe */
        GdipDrawEllipse(G, p, X(2), Y(2), 12 * k, 12 * k); GdipDrawEllipse(G, p, X(5.3f), Y(2), 5.4f * k, 12 * k); LN(2, 8, 14, 8); break;
    case BT_CUSTOM:
        LN(2, 5, 8, 5); LN(12.5f, 5, 14, 5); GdipDrawEllipse(G, p, X(8.2f), Y(2.9f), 4.2f * k, 4.2f * k);
        LN(2, 11, 3.5f, 11); LN(8, 11, 14, 11); GdipDrawEllipse(G, p, X(3.7f), Y(8.9f), 4.2f * k, 4.2f * k); break;
    case -2: /* search */
        GdipDrawEllipse(G, p, X(2.5f), Y(2.5f), 8 * k, 8 * k); LN(9.6f, 9.6f, 13.5f, 13.5f); break;
    }
#undef X
#undef Y
#undef LN
    GdipDeletePen(p);
}
static void text(HDC dc, const wchar_t *s, RECT r, COLORREF col, HFONT f, UINT flags) {
    SelectObject(dc, f); SetTextColor(dc, col); SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, s, -1, &r, flags | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
}
static void tab_icon(Tab *t, float cx, float cy, UINT32 col) {
    float sz = (float)S(16);
    if (t->icon) GdipDrawImageRect(G, t->icon, cx - sz / 2, cy - sz / 2, sz, sz);
    else icon(is_home(t->url) ? BT_HOME : -1, cx, cy, col, 0);
}

static void paint(HDC out) {
    RECT c; GetClientRect(g_wnd, &c);
    if (c.right <= 0 || c.bottom <= 0) return;
    HDC dc = CreateCompatibleDC(out);
    HBITMAP bmp = CreateCompatibleBitmap(out, c.right, c.bottom), old = (HBITMAP)SelectObject(dc, bmp);
    int m = mode(), strip = m == M_MIN || m == M_TOP;
    HBRUSH br = CreateSolidBrush(m == M_MIN ? RGB(14, 14, 16) : m == M_SETUP ? RGB(11, 12, 15) : RGB(27, 30, 40));
    FillRect(dc, &c, br); DeleteObject(br);
    GdipCreateFromHDC(dc, &G); GdipSetSmoothingMode(G, 4); GdipSetInterpolationMode(G, 7);
    Tab *t = cur();
    UINT32 accent = ACCENTS[g_accent];
    float rad = (float)S(9);
    if (m == M_TOP && !g_full) { RECT tb = { 0, S(40), c.right, S(84) }; rrect(tb, 0, 0xFF262A36); }
    if (m != M_SETUP && !g_full)
        rrect(g_pill, (g_pill.bottom - g_pill.top) / 2.0f, m == M_MIN ? 0xFF1A1A1E : m == M_TOP ? 0xFF1B1E28 : 0xFF2A2E3B);

    /* tab backgrounds first so their close buttons stay on top, then everything else */
    for (int i = 0; i < g_btnN; i++) {
        Btn *b = &g_btn[i]; int id = b->id;
        if (id < BT_TAB || id >= BT_TABX) continue;
        Tab *x = g_tabs[id - BT_TAB];
        int on = id - BT_TAB == g_active, hot = g_hot == id || g_hot == id - BT_TAB + BT_TABX;
        int w = b->r.right - b->r.left;
        float cx = (b->r.left + b->r.right) / 2.0f, cy = (b->r.top + b->r.bottom) / 2.0f;
        if (m == M_SIDE) {
            if (on || hot) rrect(b->r, rad, on ? 0xFF353A4A : 0xFF2A2E3B);
            if (on) {
                int edge = g_zrail ? b->r.right + S(1) : b->r.left - S(4);
                RECT bar = { edge, b->r.top + S(8), edge + S(3), b->r.bottom - S(8) };
                rrect(bar, (float)S(1), accent);
            }
        } else if (m == M_TOP) {
            if (on) {
                RECT r = b->r; r.bottom += S(10); rrect(r, rad, 0xFF262A36);
                RECT bar = { b->r.left + S(10), b->r.top, b->r.right - S(10), b->r.top + S(2) };
                rrect(bar, (float)S(1), accent);
            } else if (hot) { RECT r = b->r; r.bottom -= S(4); rrect(r, rad, 0xFF232734); }
        } else {
            if (on || hot) rrect(b->r, rad, on ? 0xFF232328 : 0xFF19191D);
            if (on) { RECT bar = { b->r.left + S(10), b->r.bottom - S(2), b->r.left + S(26), b->r.bottom }; rrect(bar, (float)S(1), accent); }
        }
        if (m == M_SIDE) tab_icon(x, cx, cy, 0xFFD5D7DD);
        else if (w > S(34)) tab_icon(x, (float)(b->r.left + S(18)), cy, 0xFFB9BBC2);
        else if (w > S(18)) tab_icon(x, cx, cy, 0xFFB9BBC2);
    }
    for (int i = 0; i < g_btnN; i++) {
        Btn *b = &g_btn[i]; int id = b->id, hot = g_hot == id;
        float cx = (b->r.left + b->r.right) / 2.0f, cy = (b->r.top + b->r.bottom) / 2.0f;
        UINT32 col = 0xFFD5D7DD;
        if (id >= BT_TAB && id < BT_TABX) continue;
        if (id >= BT_TABX) {
            if (hot) dot(cx, cy, (float)S(9), 0xFF4A4D55);
            icon(BT_CLOSE, cx, cy, 0xFF9A9DA5, 0);
            continue;
        }
        if (hot) {
            if (id == BT_CLOSE) rrect(b->r, 0, 0xFFC42B1C);
            else if (id == BT_MIN || id == BT_MAX) rrect(b->r, 0, 0xFF33363F);
            else rrect(b->r, rad, 0x22FFFFFF);
        }
        if ((id == BT_BACK && !(t && t->canBack)) || (id == BT_FWD && !(t && t->canFwd))) col = 0xFF5C6069;
        int on = 0, what = id;
        if (id == BT_MAX) on = IsZoomed(g_wnd);
        if (id == BT_STAR) on = t && is_marked(t->url);
        if (id == BT_RELOAD && t && t->loading) what = BT_CLOSE;
        if (id == BT_SHIELD) {
            on = !(t && site_paused(t->page));
            col = on ? accent : 0xFF8A8D95;
        }
        icon(what, cx, cy, col, on);
    }
    if (m == M_SIDE && !g_full) {
        icon(-2, (float)(g_pill.left + S(19)), (g_pill.top + g_pill.bottom) / 2.0f, 0xFF9BA0AD, 0);
        int rail = g_zrail ? c.right - S(48) : 0;
        RECT sep = { rail + S(12), c.bottom - S(86), rail + S(36), c.bottom - S(85) }; rrect(sep, 0, 0xFF3A3F4F);
    }
    RECT badge = { 0, 0, 0, 0 }; wchar_t count[8] = L"";
    for (int i = 0; i < g_btnN; i++) if (g_btn[i].id == BT_SHIELD && t && t->blocked) {
        swprintf(count, 8, t->blocked > 99 ? L"99+" : L"%d", t->blocked);
        int w = S(8) + S(6) * (int)wcslen(count);
        SetRect(&badge, g_btn[i].r.right - w + S(2), g_btn[i].r.top - S(1), g_btn[i].r.right + S(2), g_btn[i].r.top + S(13));
        rrect(badge, (float)S(7), 0xFFE5484D);
    }
    GdipDeleteGraphics(G);
    if (count[0]) text(dc, count, badge, RGB(255, 255, 255), g_small, DT_CENTER);
    if (strip) for (int i = 0; i < g_btnN; i++) {
        int id = g_btn[i].id;
        if (id < BT_TAB || id >= BT_TABX) continue;
        RECT r = g_btn[i].r; r.left += S(32); r.right -= S(26);
        if (r.right - r.left > S(20))
            text(dc, g_tabs[id - BT_TAB]->title, r, id - BT_TAB == g_active ? RGB(240, 241, 244) : RGB(150, 153, 161), g_font, DT_END_ELLIPSIS);
    }
    if (m == M_SETUP && !g_full) { RECT r = { S(14), 0, S(300), S(34) }; text(dc, APP_NAME, r, RGB(150, 155, 168), g_font, DT_LEFT); }
    BitBlt(out, 0, 0, c.right, c.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, old); DeleteObject(bmp); DeleteDC(dc);
}

/* ------------------------------------------------------------------ shields panel */
#define OPTS 4
static RECT g_pSwitch, g_pAdv, g_pOpt[OPTS];
static int panel_height(void) {
    Tab *t = cur();
    int rows = t && t->nhits ? t->nhits : 1;
    return S(76 + 70 + 46 + 56) + (g_adv ? S(OPTS * 36 + 40 + rows * 20 + 30) : 0);
}
static void toggle_switch(RECT r, int on) {
    float h = (float)(r.bottom - r.top), k = h / 2 - S(4);
    rrect(r, h / 2, on ? ACCENTS[g_accent] : 0xFF4A4C55);
    dot(on ? r.right - h / 2 : r.left + h / 2, r.top + h / 2, k, on ? 0xFF1B1C22 : 0xFFE6E7EB);
}
static void panel_paint(HWND h, HDC out) {
    RECT c; GetClientRect(h, &c);
    HDC dc = CreateCompatibleDC(out);
    HBITMAP bmp = CreateCompatibleBitmap(out, c.right, c.bottom), old = (HBITMAP)SelectObject(dc, bmp);
    HBRUSH br = CreateSolidBrush(RGB(34, 35, 40)); FillRect(dc, &c, br); DeleteObject(br);
    GdipCreateFromHDC(dc, &G); GdipSetSmoothingMode(G, 4); GdipSetInterpolationMode(G, 7);
    Tab *t = cur();
    char hostA[256] = "";
    int site = t && !is_home(t->page) && host_of(t->page, hostA, sizeof hostA);
    int up = site && !site_paused(t->page), W = c.right, y;
    static const wchar_t *labels[OPTS] = { L"Block ads and trackers", L"Block pop-ups", L"Hide ad boxes and video ads",
                                           L"Strict tracking protection" };
    int vals[OPTS] = { g_adblock, g_popups, g_cosmetic, g_strict };

    dot((float)S(34), (float)S(38), (float)S(18), 0xFF2D2E35);
    if (t) tab_icon(t, (float)S(34), (float)S(38), 0xFFD5D7DD);
    SetRectEmpty(&g_pSwitch);
    if (site) { SetRect(&g_pSwitch, W - S(68), S(23), W - S(16), S(53)); toggle_switch(g_pSwitch, up); }
    RECT card = { S(12), S(76), W - S(12), S(132) };
    rrect(card, (float)S(14), 0xFF1A1B1F);
    y = S(146);
    RECT line = { 0, y, W, y + 1 }; rrect(line, 0, 0xFF3A3B42);
    SetRect(&g_pAdv, 0, y + 1, W, y + S(46));
    icon(BT_CUSTOM, (float)S(28), (float)(y + S(23)), 0xFFC8CAD0, 0);
    {   /* chevron */
        GpPen *pen; GdipCreatePen1(0xFFC8CAD0, 1.5f * g_dpi / 96, 2, &pen);
        float cx = (float)(W - S(28)), cy = (float)(y + S(23)), d = (float)(g_adv ? -S(3) : S(3));
        GdipDrawLine(G, pen, cx - S(5), cy - d, cx, cy + d); GdipDrawLine(G, pen, cx, cy + d, cx + S(5), cy - d);
        GdipDeletePen(pen);
    }
    y += S(46);
    for (int i = 0; i < OPTS; i++) SetRectEmpty(&g_pOpt[i]);
    int optY = y;
    if (g_adv) {
        for (int i = 0; i < OPTS; i++, y += S(36)) {
            SetRect(&g_pOpt[i], 0, y, W, y + S(36));
            RECT sw = { W - S(52), y + S(8), W - S(16), y + S(28) };
            toggle_switch(sw, vals[i]);
        }
    }
    int foot = c.bottom - S(56);
    RECT fl = { 0, foot, W, foot + 1 }; rrect(fl, 0, 0xFF3A3B42);
    GdipDeleteGraphics(G);

    /* text */
    wchar_t buf[300];
    RECT r = { S(62), S(15), W - S(76), S(39) };
    if (site) swprintf(buf, 300, L"%hs", !strncmp(hostA, "www.", 4) ? hostA + 4 : hostA);
    else copy(buf, L"New Tab", 300);
    text(dc, buf, r, RGB(245, 246, 248), g_title, DT_END_ELLIPSIS);
    SetRect(&r, S(62), S(39), W - S(72), S(61));
    if (!site) text(dc, L"Nothing to block here", r, RGB(180, 182, 190), g_body, DT_LEFT);
    else {
        const wchar_t *part[3] = { L"Shields ", up ? L"up" : L"down", L" for this site" };
        for (int i = 0; i < 3; i++) {
            SIZE sz; HFONT f = i == 1 ? g_bodyBold : g_body;
            SelectObject(dc, f); GetTextExtentPoint32W(dc, part[i], (int)wcslen(part[i]), &sz);
            text(dc, part[i], r, RGB(222, 224, 230), f, DT_LEFT);
            r.left += sz.cx;
        }
    }
    swprintf(buf, 300, L"%d", t ? t->blocked : 0);
    SIZE a, b; const wchar_t *tail = L"trackers, ads and more blocked";
    SelectObject(dc, g_big); GetTextExtentPoint32W(dc, buf, (int)wcslen(buf), &a);
    SelectObject(dc, g_body); GetTextExtentPoint32W(dc, tail, (int)wcslen(tail), &b);
    int x = (W - a.cx - S(10) - b.cx) / 2;
    SetRect(&r, x, S(76), W, S(132)); text(dc, buf, r, RGB(245, 246, 248), g_big, DT_LEFT);
    r.left = x + a.cx + S(10); text(dc, tail, r, RGB(214, 216, 222), g_body, DT_LEFT);
    SetRect(&r, S(48), S(147), W - S(48), S(192)); text(dc, L"Advanced options", r, RGB(232, 234, 240), g_body, DT_LEFT);
    if (g_adv) {
        for (int i = 0; i < OPTS; i++) {
            SetRect(&r, S(16), optY + i * S(36), W - S(60), optY + (i + 1) * S(36));
            text(dc, labels[i], r, RGB(222, 224, 230), g_body, DT_LEFT);
        }
        y = optY + OPTS * S(36) + S(8);
        SetRect(&r, S(16), y, W - S(16), y + S(22));
        text(dc, L"Blocked on this page", r, RGB(140, 143, 153), g_bodyBold, DT_LEFT);
        y += S(24);
        if (!t || !t->nhits) { SetRect(&r, S(16), y, W - S(16), y + S(20)); text(dc, L"Nothing yet", r, RGB(165, 168, 176), g_font, DT_LEFT); y += S(20); }
        else for (int i = 0; i < t->nhits; i++, y += S(20)) {
            SetRect(&r, S(16), y, W - S(56), y + S(20));
            swprintf(buf, 300, L"%hs", t->hits[i].host);
            text(dc, buf, r, RGB(190, 192, 200), g_font, DT_END_ELLIPSIS);
            SetRect(&r, W - S(56), y, W - S(16), y + S(20));
            swprintf(buf, 300, L"%d", t->hits[i].n);
            text(dc, buf, r, RGB(150, 153, 161), g_font, DT_RIGHT);
        }
        SetRect(&r, S(16), y + S(4), W - S(16), y + S(26));
        swprintf(buf, 300, L"%llu blocked since you started using it", g_total);
        text(dc, buf, r, RGB(140, 143, 153), g_font, DT_LEFT);
    }
    SetRect(&r, S(10), foot + S(9), W - S(10), foot + S(29));
    text(dc, site ? L"If this site seems broken, try shields down." : L"Shields work on websites you visit.",
         r, RGB(150, 153, 161), g_font, DT_CENTER);
    OffsetRect(&r, 0, S(18));
    text(dc, L"Changing a setting reloads the page.", r, RGB(120, 123, 133), g_font, DT_CENTER);
    BitBlt(out, 0, 0, c.right, c.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, old); DeleteObject(bmp); DeleteDC(dc);
}
static void panel_round(void) {
    int pref = 2;                                        /* Windows 11: rounded corners */
    if (FAILED(DwmSetWindowAttribute(g_panel, 33, &pref, sizeof pref))) {
        RECT r; GetWindowRect(g_panel, &r);
        SetWindowRgn(g_panel, CreateRoundRectRgn(0, 0, r.right - r.left + 1, r.bottom - r.top + 1, S(18), S(18)), TRUE);
    }
}
static void panel_refresh(void) {
    if (!g_panel) return;
    RECT r; GetWindowRect(g_panel, &r);
    if (r.bottom - r.top != panel_height()) {
        SetWindowPos(g_panel, NULL, 0, 0, S(330), panel_height(), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        panel_round();
    }
    InvalidateRect(g_panel, NULL, FALSE);
}
static void panel_option(int i) {
    Tab *t = cur();
    if (i == 0) { g_adblock = !g_adblock; ini_int(L"adblock", g_adblock); }
    else if (i == 1) { g_popups = !g_popups; ini_int(L"popups", g_popups); }
    else if (i == 2) { g_cosmetic = !g_cosmetic; ini_int(L"cosmetic", g_cosmetic); sync_scripts(); }
    else { g_strict = !g_strict; ini_int(L"strict", g_strict); if (t) apply_tracking(t); }
    if (t && t->wv && !is_home(t->page)) ICoreWebView2_Reload(t->wv);
    repaint();
}
static LRESULT CALLBACK panel_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); panel_paint(h, dc); EndPaint(h, &ps); return 0; }
    case WM_ACTIVATE:
        if (LOWORD(w) == WA_INACTIVE) { g_panelClosedAt = GetTickCount(); PostMessageW(h, WM_CLOSE, 0, 0); }
        return 0;
    case WM_KEYDOWN: if (w == VK_ESCAPE) PostMessageW(h, WM_CLOSE, 0, 0); return 0;
    case WM_LBUTTONUP: {
        POINT p = { GET_X_LPARAM(l), GET_Y_LPARAM(l) };
        if (PtInRect(&g_pSwitch, p)) command(CMD_PAUSE);
        else if (PtInRect(&g_pAdv, p)) { g_adv = !g_adv; panel_refresh(); }
        else for (int i = 0; i < OPTS; i++) if (PtInRect(&g_pOpt[i], p)) { panel_option(i); break; }
        return 0; }
    case WM_DESTROY: g_panel = NULL; return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static void close_panel(void) { if (g_panel) DestroyWindow(g_panel); }
static void open_panel(void) {
    RECT b = { 0, 0, 0, 0 };
    for (int i = 0; i < g_btnN; i++) if (g_btn[i].id == BT_SHIELD) b = g_btn[i].r;
    POINT p = { b.right + S(8), b.bottom + S(8) };
    ClientToScreen(g_wnd, &p);
    MONITORINFO mi = { sizeof mi };
    GetMonitorInfoW(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), &mi);
    int w = S(330), x = p.x - w;
    if (x < mi.rcWork.left + S(8)) x = mi.rcWork.left + S(8);
    if (x + w > mi.rcWork.right - S(8)) x = mi.rcWork.right - S(8) - w;
    g_panel = CreateWindowExW(WS_EX_TOOLWINDOW, L"AntifyShields", L"Shields", WS_POPUP, x, p.y, w, panel_height(),
                              g_wnd, NULL, g_inst, NULL);
    if (!g_panel) return;
    panel_round();
    ShowWindow(g_panel, SW_SHOW);
    SetFocus(g_panel);
}

static int hit(int x, int y) {
    POINT p = { x, y };
    for (int i = 0; i < g_btnN; i++) if (PtInRect(&g_btn[i].r, p)) return g_btn[i].id;
    return BT_NONE;
}
static void click(int id) {
    if (id >= BT_TABX) close_tab(id - BT_TABX);
    else if (id >= BT_TAB) switch_tab(id - BT_TAB);
    else switch (id) {
    case BT_BACK: command(CMD_BACK); break;
    case BT_FWD: command(CMD_FWD); break;
    case BT_RELOAD: command(CMD_RELOAD); break;
    case BT_NEW: command(CMD_NEW); break;
    case BT_HOME: command(CMD_HOME); break;
    case BT_STAR: command(CMD_MARK); break;
    case BT_THEME: command(CMD_THEME); break;
    case BT_SHIELD: if (g_panel) close_panel(); else if (!g_panelWasOpen) open_panel(); break;
    case BT_CUSTOM: command(CMD_CUSTOMISE); break;
    case BT_MENU: main_menu(); break;
    case BT_MIN: ShowWindow(g_wnd, SW_MINIMIZE); break;
    case BT_MAX: ShowWindow(g_wnd, IsZoomed(g_wnd) ? SW_RESTORE : SW_MAXIMIZE); break;
    case BT_CLOSE: PostMessageW(g_wnd, WM_CLOSE, 0, 0); break;
    }
}

static void make_fonts(void) {
    if (g_font) { DeleteObject(g_font); DeleteObject(g_small); DeleteObject(g_editFont); }
#define FONT(px, wt) CreateFontW(-S(px), 0, 0, 0, wt, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI")
    if (g_title) { DeleteObject(g_title); DeleteObject(g_big); DeleteObject(g_body); DeleteObject(g_bodyBold); }
    g_font = FONT(12, FW_NORMAL); g_small = FONT(10, FW_BOLD); g_editFont = FONT(14, FW_NORMAL);
    g_title = FONT(18, FW_BOLD); g_big = FONT(26, FW_SEMIBOLD); g_body = FONT(14, FW_NORMAL); g_bodyBold = FONT(14, FW_BOLD);
    if (g_edit) SendMessageW(g_edit, WM_SETFONT, (WPARAM)g_editFont, TRUE);
}

/* ------------------------------------------------------------------ window */
static LRESULT CALLBACK wnd_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_NCCALCSIZE:
        if (w) {
            if (g_full) return 0;
            NCCALCSIZE_PARAMS *p = (NCCALCSIZE_PARAMS *)l;
            LONG top = p->rgrc[0].top;
            LRESULT r = DefWindowProcW(h, m, w, l);       /* keeps native side and bottom borders */
            p->rgrc[0].top = top + (IsZoomed(h) ? GetSystemMetricsForDpi(SM_CYSIZEFRAME, g_dpi) +
                                                  GetSystemMetricsForDpi(SM_CXPADDEDBORDER, g_dpi) : 0);
            return r;
        }
        break;
    case WM_NCHITTEST: {
        LRESULT r = DefWindowProcW(h, m, w, l);
        if (r != HTCLIENT || g_full) return r;
        POINT p = { GET_X_LPARAM(l), GET_Y_LPARAM(l) };
        ScreenToClient(h, &p);
        RECT c; GetClientRect(h, &c);
        if (!IsZoomed(h) && p.y < S(4)) return p.x < S(10) ? HTTOPLEFT : p.x > c.right - S(10) ? HTTOPRIGHT : HTTOP;
        if (hit(p.x, p.y) || PtInRect(&g_pill, p)) return HTCLIENT;
        return p.y < bar_height() ? HTCAPTION : HTCLIENT;
    }
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mi = (MINMAXINFO *)l;
        mi->ptMinTrackSize.x = S(720); mi->ptMinTrackSize.y = S(440);
        return 0; }
    case WM_SIZE:
        close_panel();
        if (w == SIZE_MINIMIZED) { if (cur() && cur()->ctl) ICoreWebView2Controller_put_IsVisible(cur()->ctl, FALSE); }
        else { if (cur() && cur()->ctl) ICoreWebView2Controller_put_IsVisible(cur()->ctl, TRUE); layout(); }
        return 0;
    case WM_MOVE:
        close_panel();
        if (cur() && cur()->ctl) ICoreWebView2Controller_NotifyParentWindowPositionChanged(cur()->ctl);
        break;
    case WM_DPICHANGED: {
        RECT *r = (RECT *)l;
        g_dpi = HIWORD(w); make_fonts();
        SetWindowPos(h, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        layout(); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        paint(dc); EndPaint(h, &ps); return 0; }
    case WM_CTLCOLOREDIT: {
        COLORREF bg = mode() == M_SIDE ? RGB(42, 46, 59) : mode() == M_TOP ? RGB(27, 30, 40) : RGB(26, 26, 30);
        static COLORREF last;
        if (!g_editBrush || last != bg) { if (g_editBrush) DeleteObject(g_editBrush); g_editBrush = CreateSolidBrush(bg); last = bg; }
        SetBkColor((HDC)w, bg); SetTextColor((HDC)w, RGB(232, 234, 240));
        return (LRESULT)g_editBrush; }
    case WM_MOUSEMOVE: {
        int id = hit(GET_X_LPARAM(l), GET_Y_LPARAM(l));
        TRACKMOUSEEVENT tme = { sizeof tme, TME_LEAVE, h, 0 };
        TrackMouseEvent(&tme);
        if (id != g_hot) { g_hot = id; InvalidateRect(h, NULL, FALSE); }
        return 0; }
    case WM_MOUSELEAVE: g_hot = 0; InvalidateRect(h, NULL, FALSE); return 0;
    case WM_LBUTTONDOWN: {
        g_panelWasOpen = GetTickCount() - g_panelClosedAt < 150;
        g_down = hit(GET_X_LPARAM(l), GET_Y_LPARAM(l));
        if (!g_down && PtInRect(&g_pill, (POINT){ GET_X_LPARAM(l), GET_Y_LPARAM(l) })) SetFocus(g_edit);
        return 0; }
    case WM_LBUTTONUP: {
        int id = hit(GET_X_LPARAM(l), GET_Y_LPARAM(l));
        if (id && id == g_down) click(id);
        g_down = 0; return 0; }
    case WM_MBUTTONUP: {
        int id = hit(GET_X_LPARAM(l), GET_Y_LPARAM(l));
        if (id >= BT_TAB && id < BT_TABX) close_tab(id - BT_TAB);
        return 0; }
    case WM_RBUTTONUP: {
        int id = hit(GET_X_LPARAM(l), GET_Y_LPARAM(l));
        if (id >= BT_TAB && id < BT_TABX) {
            switch_tab(id - BT_TAB);
            HMENU mn = CreatePopupMenu();
            AppendMenuW(mn, MF_STRING, CMD_CLOSE, L"Close tab\tCtrl+W");
            AppendMenuW(mn, MF_STRING, CMD_NEW, L"New tab\tCtrl+T");
            popup_menu(BT_TAB + g_active, mn);
        } else if (!id && g_theme >= 0) {          /* empty chrome: quick access to the look */
            HMENU mn = CreatePopupMenu();
            if (g_theme == 1) AppendMenuW(mn, MF_STRING | (g_ztabs ? MF_CHECKED : 0), CMD_TOPTABS, L"Tabs on top bar");
            AppendMenuW(mn, MF_STRING, CMD_CUSTOMISE, L"Customise...");
            POINT pt; GetCursorPos(&pt);
            int cmd = TrackPopupMenu(mn, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, h, NULL);
            DestroyMenu(mn);
            if (cmd) command(cmd);
        }
        return 0; }
    case WM_KEYDOWN: case WM_SYSKEYDOWN:
        if (shortcut((UINT)w)) return 0;
        break;
    case WM_SETFOCUS:
        if (cur() && cur()->ctl) ICoreWebView2Controller_MoveFocus(cur()->ctl, COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
        return 0;
    case WM_APP_CMD:
        if (w == CMD_CLOSE && l) close_tab(tab_index((unsigned)l)); else command((int)w);
        return 0;
    case WM_TIMER:
        trim_tabs(); ini_int(L"blocked", g_total);
        return 0;
    case WM_DESTROY:
        ini_int(L"blocked", g_total);
        for (int i = 0; i < g_count; i++) free_tab(g_tabs[i]);
        g_count = 0; g_active = -1; g_wnd = NULL;
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

/* ------------------------------------------------------------------ engine start */
static HRESULT STDMETHODCALLTYPE on_env(Handler *h, HRESULT hr, ICoreWebView2Environment *env) {
    (void)h;
    if (FAILED(hr) || !env) {
        wchar_t m[240];
        swprintf(m, 240, L"The web engine could not start (error 0x%08lX).\nTry updating Microsoft Edge WebView2 Runtime.", (unsigned long)hr);
        MessageBoxW(g_wnd, m, APP_NAME, MB_ICONERROR);
        return S_OK;
    }
    g_env = env; ICoreWebView2Environment_AddRef(env);
    new_tab(g_theme >= 0 && g_start[0] ? g_start : HOME_URL, 1);
    return S_OK;
}
CALLBACK_TYPE(on_env)

/* Microsoft's signed loader is carried inside the exe and unpacked next to the settings. */
static HMODULE load_loader(void) {
    wchar_t path[MAX_PATH]; DWORD len, wrote;
    const void *data = res(107, &len);
    swprintf(path, MAX_PATH, L"%ls\\WebView2Loader.dll", g_dir);
    WIN32_FILE_ATTRIBUTE_DATA fa;
    int same = GetFileAttributesExW(path, GetFileExInfoStandard, &fa) && fa.nFileSizeLow == len;
    if (same) {                                     /* reuse only if byte-for-byte ours */
        HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        BYTE *buf = (BYTE *)malloc(len);
        same = f != INVALID_HANDLE_VALUE && buf && ReadFile(f, buf, len, &wrote, NULL) && wrote == len && !memcmp(buf, data, len);
        if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
        free(buf);
    }
    if (!same) {
        HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (f == INVALID_HANDLE_VALUE) return NULL;
        BOOL ok = WriteFile(f, data, len, &wrote, NULL) && wrote == len;
        CloseHandle(f);
        if (!ok) return NULL;
    }
    return LoadLibraryExW(path, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
}
static int start_engine(void) {
    typedef HRESULT (STDAPICALLTYPE *CreateFn)(PCWSTR, PCWSTR, ICoreWebView2EnvironmentOptions *,
                                               ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *);
    HMODULE lib = load_loader();
    CreateFn create = lib ? (CreateFn)(void *)GetProcAddress(lib, "CreateCoreWebView2EnvironmentWithOptions") : NULL;
    HRESULT hr = E_FAIL;
    if (create) {
        wchar_t profile[MAX_PATH];
        swprintf(profile, MAX_PATH, L"%ls\\Profile", g_dir);
        SetEnvironmentVariableW(L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS", L"--process-per-site");
        ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *h =
            MAKE(CoreWebView2CreateCoreWebView2EnvironmentCompletedHandler, on_env, NULL);
        hr = create(NULL, profile, NULL, h);
        ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler_Release(h);
    }
    if (SUCCEEDED(hr)) return 1;
    if (MessageBoxW(g_wnd, L"Antify Browser needs the free Microsoft Edge WebView2 Runtime "
                    L"(already part of Windows 11 and most Windows 10 PCs).\n\nOpen the download page?",
                    APP_NAME, MB_YESNO | MB_ICONINFORMATION) == IDYES)
        ShellExecuteW(NULL, L"open", L"https://developer.microsoft.com/microsoft-edge/webview2/", NULL, NULL, SW_SHOWNORMAL);
    return 0;
}

static void dark_menus(void) {     /* uxtheme ordinal 135: SetPreferredAppMode(ForceDark) */
    HMODULE ux = LoadLibraryExW(L"uxtheme.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!ux) return;
    int (WINAPI *mode)(int) = (int (WINAPI *)(int))(void *)GetProcAddress(ux, MAKEINTRESOURCEA(135));
    if (mode) mode(2);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show) {
    (void)prev; (void)cmd;
    g_inst = inst;
    if (FAILED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED))) return 1;
    GpStartup gs = { 1, NULL, 0, 0 }; ULONG_PTR token;
    GdiplusStartup(&token, &gs, NULL);
    load_settings();
    cache_marks();
    DWORD blen; g_block = (const uint64_t *)res(106, &blen); g_blockN = blen / 8;
    {
        DWORD n; const char *js = (const char *)res(108, &n);
        int w = js ? MultiByteToWideChar(CP_UTF8, 0, js, (int)n, NULL, 0) : 0;
        g_ytScript = w ? (wchar_t *)calloc(w + 1, sizeof(wchar_t)) : NULL;
        if (g_ytScript) MultiByteToWideChar(CP_UTF8, 0, js, (int)n, g_ytScript, w);
    }
    int argc = 0; wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv && argc > 1 && argv[1][0] != L'-') {
        if (wcsstr(argv[1], L"://")) copy(g_start, argv[1], URL_MAX);
        else if (GetFileAttributesW(argv[1]) != INVALID_FILE_ATTRIBUTES) {
            wchar_t full[MAX_PATH]; DWORD n = URL_MAX;
            if (GetFullPathNameW(argv[1], MAX_PATH, full, NULL)) UrlCreateFromPathW(full, g_start, &n, 0);
        }
    }
    LocalFree(argv);
    dark_menus();

    WNDCLASSEXW wc = { sizeof wc };
    wc.lpfnWndProc = wnd_proc; wc.hInstance = inst; wc.lpszClassName = L"AntifyBrowser";
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.hIconSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    RegisterClassExW(&wc);
    WNDCLASSEXW pc = { sizeof pc };
    pc.style = CS_DROPSHADOW; pc.lpfnWndProc = panel_proc; pc.hInstance = inst; pc.lpszClassName = L"AntifyShields";
    pc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    RegisterClassExW(&pc);
    HDC screen = GetDC(NULL); g_dpi = GetDeviceCaps(screen, LOGPIXELSX); ReleaseDC(NULL, screen);
    RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int ww = S(1200), wh = S(760);
    if (ww > wa.right - wa.left) ww = wa.right - wa.left;
    if (wh > wa.bottom - wa.top) wh = wa.bottom - wa.top;
    g_wnd = CreateWindowExW(0, wc.lpszClassName, APP_NAME, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                            wa.left + (wa.right - wa.left - ww) / 2, wa.top + (wa.bottom - wa.top - wh) / 2, ww, wh,
                            NULL, NULL, inst, NULL);
    g_dpi = GetDpiForWindow(g_wnd);
    BOOL dark = TRUE; DwmSetWindowAttribute(g_wnd, 20, &dark, sizeof dark);
    g_edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, g_wnd, NULL, inst, NULL);
    SendMessageW(g_edit, EM_SETLIMITTEXT, URL_MAX - 1, 0);
    SendMessageW(g_edit, EM_SETCUEBANNER, TRUE, (LPARAM)L"Search or enter web address");
    g_editProc = (WNDPROC)SetWindowLongPtrW(g_edit, GWLP_WNDPROC, (LONG_PTR)edit_proc);
    make_fonts();
    SetWindowPos(g_wnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    ShowWindow(g_wnd, show);
    layout();
    SetTimer(g_wnd, 1, 30000, NULL);
    if (!start_engine()) return 1;

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    if (g_env) ICoreWebView2Environment_Release(g_env);
    CoUninitialize();
    return 0;
}
