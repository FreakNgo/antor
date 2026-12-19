/* Antor - a small native shell around the system WebView2 engine.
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
#include <winhttp.h>
#include <commctrl.h>
#include <commdlg.h>
#include <tlhelp32.h>
#include <time.h>
#include <dwmapi.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <math.h>
#include <time.h>
#include <WebView2.h>   /* from src/, as a system header to keep its warnings quiet */
#include "shared.h"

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
#define HOME_URL L"https://home.antify/"
#define INCOGNITO_URL HOME_URL L"?page=incognito"
#define MAX_TABS 32
#define URL_MAX 4096
#define WM_APP_CMD (WM_APP + 1)
#define WM_APP_SAVEAS (WM_APP + 20)
#define WM_APP_SHOT (WM_APP + 21)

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
    int asleep;                /* no web view yet: loaded when the tab is opened */
    int keep;                  /* never unload: pop-up pairs and tabs that downloaded */
    uint64_t logged;           /* address already written to history */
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
static wchar_t g_dir[MAX_PATH], g_ini[MAX_PATH], g_marks[MAX_PATH], g_hist[MAX_PATH], g_dlFile[MAX_PATH], g_sess[MAX_PATH], g_start[URL_MAX];
static int g_bar = 1, g_keepHist = 1, g_restore, g_saverMin = 15, g_lowRam, g_askSave = 1, g_autofill = 1, g_cookies = 1, g_search, g_lastClosed, g_updates = 1;
static wchar_t g_newVer[24];     /* newer version found on GitHub, shown in the menu */
static void update_check(void);
static int g_incog;            /* this process is the private window: nothing about it is saved */
#define CLOSED_MAX 12
static wchar_t *g_closed[CLOSED_MAX];
static int g_closedN;
static int g_full;
static WINDOWPLACEMENT g_place = { sizeof(WINDOWPLACEMENT) };
static const unsigned char *g_block;   /* sorted 5-byte hashes */
static size_t g_blockN;

enum { BT_NONE, BT_BACK, BT_FWD, BT_RELOAD, BT_NEW, BT_SHIELD, BT_STAR, BT_THEME, BT_MENU,
       BT_MIN, BT_MAX, BT_CLOSE, BT_HOME, BT_CUSTOM, BT_MORE, BT_INCOG, BT_TAB = 100, BT_TABX = 200, BT_MARK0 = 1000 };
#define IS_TAB(id) ((id) >= BT_TAB && (id) < BT_TAB + MAX_TABS)
#define IS_TABX(id) ((id) >= BT_TABX && (id) < BT_TABX + MAX_TABS)
enum { M_SETUP, M_MIN, M_SIDE, M_TOP };
enum { CMD_NEW = 1000, CMD_CLOSE, CMD_NEXT, CMD_PREV, CMD_FOCUSURL, CMD_RELOAD, CMD_BACK, CMD_FWD,
       CMD_FULL, CMD_THEME, CMD_PAUSE, CMD_MARK, CMD_DOWNLOADS, CMD_ABOUT,
       CMD_EXIT, CMD_HOME, CMD_CUSTOMISE, CMD_TOPTABS, CMD_REOPEN, CMD_BAR, CMD_MANAGE, CMD_HISTORY, CMD_CLEAR,
       CMD_INCOGNITO, CMD_SETTINGS, CMD_SHOT, CMD_DUP, CMD_OTHERS, CMD_DEVTOOLS, CMD_FIND, CMD_PRINT, CMD_ZOOM0,
       CMD_IMPORT, CMD_IMPORTFILE, CMD_UPDATE, CMD_MARKS = 2000 };
#define MENU_MARKS 40
typedef struct { int id; RECT r; } Btn;
static Btn g_btn[192];
static int g_btnN, g_hot, g_down;
static RECT g_pill, g_content;

static void layout(void);
static void repaint(void);
static void new_tab(const wchar_t *url, int activate);
static void switch_tab(int i);
static void close_tab(int i);
static void command(int cmd);
static void panel_refresh(void);
static void sync_scripts(void);
static void apply_autofill(Tab *t);
static void page_download(const wchar_t *what, const wchar_t *idText);
static void browser_memory(unsigned *mb, unsigned *procs);
static void apply_tracking(Tab *t);
static void zoom_apply(Tab *t);

static int S(int v) { return MulDiv(v, (int)g_dpi, 96); }
static int mode(void) { return g_theme < 0 ? M_SETUP : g_theme == 0 ? M_MIN : g_ztabs ? M_TOP : M_SIDE; }
static Tab *cur(void) { return (g_active >= 0 && g_active < g_count) ? g_tabs[g_active] : NULL; }
static int tab_index(unsigned id) { for (int i = 0; i < g_count; i++) if (g_tabs[i]->id == id) return i; return -1; }
static Tab *tab_by_id(void *ctx) { int i = tab_index((unsigned)(uintptr_t)ctx); return i < 0 ? NULL : g_tabs[i]; }
static int is_home(const wchar_t *u) { return !wcsncmp(u, HOME_URL, wcslen(HOME_URL)); }
static void copy(wchar_t *d, const wchar_t *s, size_t n) { if (!n) return; wcsncpy(d, s ? s : L"", n - 1); d[n - 1] = 0; }

/* ------------------------------------------------------------------ settings */
static void ini_set(const wchar_t *k, const wchar_t *v) { if (!g_incog) WritePrivateProfileStringW(L"app", k, v, g_ini); }
static void ini_int(const wchar_t *k, unsigned long long v) { wchar_t b[32]; swprintf(b, 32, L"%llu", v); ini_set(k, b); }

/* 6 GB of memory or less */
static int small_pc(void) {
    MEMORYSTATUSEX m = { sizeof m };
    return GlobalMemoryStatusEx(&m) && m.ullTotalPhys <= 6656ULL * 1024 * 1024;
}

static void load_paths(void) {
    PWSTR base = NULL;
    legacy_move_data();                                /* data of "Antify Browser" 2.6 and older */
    if (SUCCEEDED(SHGetKnownFolderPath(&FOLDERID_LocalAppData, 0, NULL, &base))) {
        swprintf(g_dir, MAX_PATH, L"%ls\\Antor", base);
        CoTaskMemFree(base);
    } else copy(g_dir, L".\\Antor", MAX_PATH);
    swprintf(g_ini, MAX_PATH, L"%ls\\settings.ini", g_dir);
    swprintf(g_marks, MAX_PATH, L"%ls\\bookmarks.txt", g_dir);
    swprintf(g_hist, MAX_PATH, L"%ls\\history.txt", g_dir);
    swprintf(g_sess, MAX_PATH, L"%ls\\session.txt", g_dir);
    swprintf(g_dlFile, MAX_PATH, L"%ls\\downloads.txt", g_dir);
}
static void load_settings(void) {
    load_paths();
    CreateDirectoryW(g_dir, NULL);
    if (GetFileAttributesW(g_ini) == INVALID_FILE_ATTRIBUTES) {   /* UTF-16 BOM keeps names intact */
        FILE *f = _wfopen(g_ini, L"wb");
        if (f) { fwrite("\xFF\xFE", 1, 2, f); fclose(f); }
    }
    g_bar = (int)GetPrivateProfileIntW(L"app", L"bar", 1, g_ini);
    g_keepHist = (int)GetPrivateProfileIntW(L"app", L"keephist", 1, g_ini);
    g_restore = (int)GetPrivateProfileIntW(L"app", L"restore", 0, g_ini);
    g_saverMin = (int)GetPrivateProfileIntW(L"app", L"savermin",
                     GetPrivateProfileIntW(L"app", L"saver", 1, g_ini) ? 15 : 0, g_ini);
    if (g_saverMin < 0 || g_saverMin > 60) g_saverMin = 15;
    g_autofill = (int)GetPrivateProfileIntW(L"app", L"autofill", 1, g_ini);
    g_cookies = (int)GetPrivateProfileIntW(L"app", L"cookies", 1, g_ini);
    g_askSave = (int)GetPrivateProfileIntW(L"app", L"asksave", 1, g_ini);
    g_lowRam = (int)GetPrivateProfileIntW(L"app", L"lowram", small_pc(), g_ini);
    g_search = (int)GetPrivateProfileIntW(L"app", L"search", 0, g_ini);
    if (g_search < 0 || g_search > 3) g_search = 0;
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
        unsigned char key[5];
        for (int i = 0; i < 5; i++) key[i] = (unsigned char)(h >> (56 - 8 * i));
        size_t lo = 0, hi = g_blockN;
        while (lo < hi) { size_t m = (lo + hi) / 2; if (memcmp(g_block + m * 5, key, 5) < 0) lo = m + 1; else hi = m; }
        if (lo < g_blockN && !memcmp(g_block + lo * 5, key, 5)) return 1;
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
    /* Google's own pages (search, sign-in, consent) check that their beacons load; refused ones look like a robot */
    if (host_of(page, ph, sizeof ph) && !strncmp(site_of(ph), "google.", 7)) return 0;
    if (!isDocument)
        for (size_t i = 0; i < sizeof paths / sizeof *paths; i++) if (wcsstr(url, paths[i])) return 1;
    if (host_of(page, ph, sizeof ph) && !strcmp(site_of(h), site_of(ph))) return 0;  /* first party */
    return in_blocklist(h);
}

/* Hides leftover ad boxes. YouTube video ads are handled by res/youtube.js. */
/* Hides cookie banners of the common consent tools and gives back page scrolling. */
static const wchar_t *COOKIE_SCRIPT =
    L"(()=>{if(window.__antifyCk)return;window.__antifyCk=1;const q='#onetrust-consent-sdk,#onetrust-banner-sdk,.onetrust-pc-dark-filter,#CybotCookiebotDial"
    L"og,#CybotCookiebotDialogBodyUnderlay,#usercentrics-root,#didomi-host,.didomi-popup-backdrop,#truste-consent-track,.truste_overlay,.truste_box_overlay,"
    L".fc-consent-root,[id^=\"sp_message_container_\"],.qc-cmp2-container,#qc-cmp2-container,.osano-cm-window,.osano-cm-dialog,.cc-window,.cc-banner,#cookie-l"
    L"aw-info-bar,#cookie-notice,#cookieNotice,#CookieConsent,#cookiescript_injected,#cookiescript_injected_wrapper,.iubenda-cs-container,#iubenda-cs-banner"
    L",#cmpbox,#cmpbox2,#gdpr-cookie-message,.gdpr-cookie-notice,#moove_gdpr_cookie_info_bar,.cky-consent-container,.cky-overlay,#cookie-consent,.cookie-con"
    L"sent,#cookie-banner,.cookie-banner,.eu-cookie-compliance-banner,#sliding-popup,.js-cookie-consent,#hs-eu-cookie-confirmation,#cookieConsentContainer,y"
    L"td-consent-bump-v2-lightbox,[role=\"dialog\"][aria-label*=\"cookie\" i],[role=\"dialog\"][aria-label*=\"consent\" i]';const st=document.createElement('style')"
    L";st.textContent=q+'{display:none!important}';(document.head||document.documentElement).appendChild(st);let w=0;const fix=()=>{w=0;if(document.querySel"
    L"ector(q)){for(const e of [document.documentElement,document.body]){if(e)e.style.setProperty('overflow','auto','important');}}};const mo=new MutationOb"
    L"server(()=>{if(!w)w=setTimeout(fix,300);});mo.observe(document.documentElement,{childList:true,subtree:true});fix();setTimeout(()=>mo.disconnect(),200"
    L"00);})();";

static const wchar_t *PAGE_SCRIPT =
    L"(()=>{if(window.__antify)return;window.__antify=1;"
    L"const s=document.createElement('style');s.textContent='ins.adsbygoogle,[id^=\"google_ads_\"],[id^=\"div-gpt-ad\"],"
    L"iframe[src*=\"doubleclick.net\"],.adsbox,.ad-banner,ytd-ad-slot-renderer,ytd-in-feed-ad-layout-renderer,"
    L"ytd-promoted-sparkles-web-renderer,#masthead-ad,.ytp-ad-overlay-container{display:none!important}';"
    L"(document.head||document.documentElement).appendChild(s);"
    L"})();";

#include "library.inc"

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
    swprintf(j, 1100, L"{\"theme\":%d,\"name\":\"%ls\",\"city\":\"%ls\",\"ztabs\":%d,\"zrail\":%d,\"accent\":%d,\"search\":%d,\"open\":\"%ls\"}",
             g_theme, n, c, g_ztabs, g_zrail, g_accent, g_search, open);
    ICoreWebView2_PostWebMessageAsJson(t->wv, j);
}
static void broadcast(void) {
    for (int i = 0; i < g_count; i++) if (is_home(g_tabs[i]->page)) send_config(g_tabs[i], L"");
}
static void set_theme(int theme) {
    g_theme = theme ? 1 : 0;
    ini_int(L"theme", g_theme);
    layout(); broadcast(); refresh_lists();
}
static void set_option(const wchar_t *key, int v) {
    if (!wcscmp(key, L"bar")) g_bar = v == 1;
    else if (!wcscmp(key, L"keephist")) g_keepHist = v == 1;
    else if (!wcscmp(key, L"restore")) g_restore = v == 1;
    else if (!wcscmp(key, L"savermin") && v >= 0 && v <= 60) g_saverMin = v;
    else if (!wcscmp(key, L"lowram")) g_lowRam = v == 1;
    else if (!wcscmp(key, L"asksave")) g_askSave = v == 1;
    else if (!wcscmp(key, L"autofill")) { g_autofill = v == 1; for (int i = 0; i < g_count; i++) apply_autofill(g_tabs[i]); }
    else if (!wcscmp(key, L"cookies")) g_cookies = v == 1;
    else if (!wcscmp(key, L"updates")) { g_updates = v == 1; if (g_updates) update_check(); else g_newVer[0] = 0; }
    else if (!wcscmp(key, L"search") && v >= 0 && v <= 3) g_search = v;
    else if (!wcscmp(key, L"adblock")) g_adblock = v == 1;
    else if (!wcscmp(key, L"popups")) g_popups = v == 1;
    else if (!wcscmp(key, L"cosmetic")) { g_cosmetic = v == 1; sync_scripts(); }
    else if (!wcscmp(key, L"strict")) { g_strict = v == 1; for (int i = 0; i < g_count; i++) apply_tracking(g_tabs[i]); }
    else if (!wcscmp(key, L"ztabs")) g_ztabs = v == 1;
    else if (!wcscmp(key, L"zrail")) g_zrail = v == 1;
    else if (!wcscmp(key, L"accent") && v >= 0 && v < 5) g_accent = v;
    else return;
    ini_int(key, v < 0 ? 0 : v);
    layout(); broadcast(); refresh_lists();
}

/* g_allow is a |site|site| list of places with shields off */
static void allow_remove(const wchar_t *site) {
    wchar_t key[280];
    if (!site[0] || wcslen(site) > 270 || wcschr(site, L'|')) return;
    swprintf(key, 280, L"|%ls|", site);
    wchar_t *at = wcsstr(g_allow, key);
    if (!at) return;
    memmove(at + 1, at + wcslen(key), (wcslen(at + wcslen(key)) + 1) * sizeof(wchar_t));
    ini_set(L"allow", g_allow);
    sync_scripts();
}
/* edits made on the bookmarks page */
static void page_bookmark(const wchar_t *op, wchar_t *data) {
    marks_sync();
    if (!wcscmp(op, L"import")) {
        each_line(data, mark_line);
    } else if (!wcscmp(op, L"del")) {
        mark_remove(mark_index(data));
    } else if (!wcscmp(op, L"set")) {             /* old address, new address, title */
        wchar_t *url = wcschr(data, L'\n'), *title;
        if (!url) return;
        *url++ = 0;
        title = wcschr(url, L'\n');
        if (title) *title++ = 0;
        if (!web_url(url)) return;
        int i = mark_index(data), other = mark_index(url);
        if (i >= 0 && (other < 0 || other == i)) mark_set(i, url, title);
        else if (i < 0) { if (other >= 0) mark_set(other, url, title); else mark_add(url, title); }
        else mark_remove(i);                       /* renamed onto an existing bookmark */
    } else return;
    marks_changed();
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
    else if (!wcscmp(msg, L"list") && x) send_list(t, x);
    else if (!wcscmp(msg, L"bm") && x && y) page_bookmark(x, y);
    else if (!wcscmp(msg, L"hist") && x) {
        wchar_t *url = y ? wcschr(y, L'\n') : NULL;
        if (url) *url++ = 0;
        if (!wcscmp(x, L"del") && y && url) hist_remove(y, url);
        else if (!wcscmp(x, L"clear")) DeleteFileW(g_hist);
        send_list(t, L"history");
    }
    else if (!wcscmp(msg, L"dl") && x) page_download(x, y);
    else if (!wcscmp(msg, L"data")) PostMessageW(g_wnd, WM_APP_CMD, CMD_CLEAR, 0);
    else if (!wcscmp(msg, L"allow") && x && y && !wcscmp(x, L"del")) { allow_remove(y); refresh_lists(); }
    else if (!wcscmp(msg, L"open") && x) {
        if (!wcscmp(x, L"downloads")) PostMessageW(g_wnd, WM_APP_CMD, CMD_DOWNLOADS, 0);
        else if (!wcscmp(x, L"customise")) PostMessageW(g_wnd, WM_APP_CMD, CMD_CUSTOMISE, 0);
        else if (!wcscmp(x, L"incognito")) PostMessageW(g_wnd, WM_APP_CMD, CMD_INCOGNITO, 0);
        else if (!wcscmp(x, L"data")) ShellExecuteW(g_wnd, L"open", g_dir, NULL, NULL, SW_SHOWNORMAL);
        else if (!wcscmp(x, L"default")) {         /* list the browser, then let Windows ask the person */
            wchar_t exe[MAX_PATH];
            GetModuleFileNameW(NULL, exe, MAX_PATH);
            register_browser(exe);
            ShellExecuteW(g_wnd, L"open", L"ms-settings:defaultapps?registeredAppUser=Antor", NULL, NULL, SW_SHOWNORMAL);
        }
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
            { L"", 101, L"Content-Type: text/html; charset=utf-8\r\nX-Frame-Options: DENY" },
            { L"forest.jpg", 103, L"Content-Type: image/jpeg" }, { L"thumb0.jpg", 104, L"Content-Type: image/jpeg" },
            { L"thumb1.jpg", 105, L"Content-Type: image/jpeg" }, { L"logo.png", 111, L"Content-Type: image/png" } };
        const wchar_t *p = uri + wcslen(HOME_URL);
        size_t n = wcscspn(p, L"?#");
        int found = 0;
        for (int i = 0; i < 5 && !found; i++)
            if (wcslen(files[i].path) == n && !wcsncmp(files[i].path, p, n)) {
                int id = files[i].id;
                if (!n && !wcsncmp(p, L"?page=", 6))
                    id = !wcsncmp(p + 6, L"settings", 8) ? 109 : !wcsncmp(p + 6, L"incognito", 9) ? 110 : 102;
                DWORD len; const void *d = res(id, &len);
                respond(a, d, len, 200, files[i].type); found = 1;
            }
        if (!found && n >= 6 && n <= 7 && (p[0] == L'w' || p[0] == L't') && !wcsncmp(p + n - 4, L".jpg", 4)) {
            int k = 0, ok = 1;      /* wallpapers: w0.jpg to w15.jpg, small previews t0.jpg to t15.jpg */
            for (size_t i = 1; i < n - 4; i++) { if (p[i] < L'0' || p[i] > L'9') ok = 0; else k = k * 10 + (p[i] - L'0'); }
            DWORD len = 0; const void *d = ok && k < 16 ? res((p[0] == L'w' ? 200 : 300) + k, &len) : NULL;
            if (d) { respond(a, d, len, 200, L"Content-Type: image/jpeg"); found = 1; }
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
    swprintf(b, 320, L"%ls - %ls%ls", t && t->title[0] ? t->title : L"New Tab", APP_NAME, g_incog ? L" (Incognito)" : L"");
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

/* Google sometimes asks busy or shared connections (mobile data, hostels) to prove they are human.
 * Take the same words to DuckDuckGo instead of stopping the person on a "verify" page. */
static int google_sorry_fallback(Tab *t) {
    const wchar_t *u = t->url;
    if ((wcsncmp(u, L"https://www.google.", 19) && wcsncmp(u, L"https://google.", 15)) || !wcsstr(u, L"/sorry/")) return 0;
    const wchar_t *c = wcsstr(u, L"continue=");
    if (!c) return 0;
    c += 9;
    size_t n = wcscspn(c, L"&");
    wchar_t dec[URL_MAX]; size_t o = 0;
    for (size_t i = 0; i < n && o < URL_MAX - 1; i++) {          /* undo one level of %XX */
        unsigned v = 0;
        if (c[i] == L'%' && i + 2 < n && swscanf(c + i + 1, L"%2x", &v) == 1) { dec[o++] = (wchar_t)v; i += 2; }
        else dec[o++] = c[i];
    }
    dec[o] = 0;
    if (!wcsstr(dec, L"/search?")) return 0;
    const wchar_t *q = wcsstr(dec, L"?q=");
    if (!q) q = wcsstr(dec, L"&q=");
    if (!q) return 0;
    q += 3;
    size_t qn = wcscspn(q, L"&");
    if (!qn || qn > 1500) return 0;
    wchar_t go[URL_MAX];
    swprintf(go, URL_MAX, L"https://duckduckgo.com/?q=%.*ls", (int)qn, q);
    return SUCCEEDED(ICoreWebView2_Navigate(t->wv, go));
}

static HRESULT STDMETHODCALLTYPE on_nav_done(Handler *h, ICoreWebView2 *wv, ICoreWebView2NavigationCompletedEventArgs *a) {
    Tab *t = tab_by_id(h->ctx); BOOL ok = 0; (void)wv;
    if (t) {
        t->loading = 0;
        ICoreWebView2NavigationCompletedEventArgs_get_IsSuccess(a, &ok);
        if (ok && google_sorry_fallback(t)) { repaint(); return S_OK; }
        if (ok) hist_add(t); else t->logged = text_hash(t->url);
        repaint();
    }
    return S_OK;
}
CALLBACK_TYPE(on_nav_done)

static HRESULT STDMETHODCALLTYPE on_source(Handler *h, ICoreWebView2 *wv, ICoreWebView2SourceChangedEventArgs *a) {
    Tab *t = tab_by_id(h->ctx); LPWSTR u = NULL; (void)a;
    if (!t) return S_OK;
    ICoreWebView2_get_Source(wv, &u);
    if (u) { take(t->url, URL_MAX, u); copy(t->page, t->url, URL_MAX); }
    zoom_apply(t);
    if (t == cur()) { show_url(0); layout(); }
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
    if (!t->loading) hist_add(t);             /* sites that change page without reloading */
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
    if (t && g_cookies && !is_home(t->page) && !site_paused(t->page)) ICoreWebView2_ExecuteScript(wv, COOKIE_SCRIPT, NULL);
    return S_OK;
}
CALLBACK_TYPE(on_dom)

static Tab *add_tab(const wchar_t *url, int activate);
static void create_view(Tab *t);

static void finish_popup(Tab *t);
static wchar_t *g_ytScript;
static int yt_wanted(void) { return g_cosmetic && !site_paused(L"https://www.youtube.com/"); }
static const wchar_t *home_url(void) { return g_incog ? INCOGNITO_URL : HOME_URL; }
static void start_page(Tab *t) {
    if (t->popupArgs) finish_popup(t);       /* the pop-up starts loading now */
    else if (FAILED(ICoreWebView2_Navigate(t->wv, t->url))) ICoreWebView2_Navigate(t->wv, home_url());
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

/* Saving passwords and filling in forms. Never in incognito. */
static void apply_autofill(Tab *t) {
    ICoreWebView2Settings *st = NULL; ICoreWebView2Settings4 *s4 = NULL;
    if (!t->wv || FAILED(ICoreWebView2_get_Settings(t->wv, &st)) || !st) return;
    if (SUCCEEDED(ICoreWebView2Settings_QueryInterface(st, &IID_ICoreWebView2Settings4, (void **)&s4)) && s4) {
        BOOL on = g_autofill && !g_incog;
        ICoreWebView2Settings4_put_IsPasswordAutosaveEnabled(s4, on);
        ICoreWebView2Settings4_put_IsGeneralAutofillEnabled(s4, on);
        ICoreWebView2Settings4_Release(s4);
    }
    ICoreWebView2Settings_Release(st);
}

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
            ICoreWebView2WindowFeatures *wf = NULL; BOOL sized = 0;
            if (SUCCEEDED(ICoreWebView2NewWindowRequestedEventArgs_get_WindowFeatures(a, &wf)) && wf) {
                ICoreWebView2WindowFeatures_get_HasSize(wf, &sized);
                ICoreWebView2WindowFeatures_Release(wf);
            }
            if (sized) n->keep = t->keep = 1;       /* sign-in style window talking to its opener */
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

/* ---- the Downloads page: every download is followed here ---- */
static int g_dlTimer;
static void refresh_downloads(void) {
    for (int i = 0; i < g_count; i++)
        if (g_tabs[i]->wv && is_home(g_tabs[i]->url) && wcsstr(g_tabs[i]->url, L"page=downloads")) send_list(g_tabs[i], L"downloads");
}
static void refresh_downloads_soon(void) {      /* progress arrives often; the page is refreshed a few times a second */
    if (!g_dlTimer && g_wnd) { g_dlTimer = 1; SetTimer(g_wnd, 2, 400, NULL); }
}
static HRESULT STDMETHODCALLTYPE on_dl_bytes(Handler *h, ICoreWebView2DownloadOperation *op, IUnknown *a) {
    Dl *d = dl_find((int)(INT_PTR)h->ctx); INT64 got = 0, total = 0; (void)a;
    if (d) {
        ICoreWebView2DownloadOperation_get_BytesReceived(op, &got); ICoreWebView2DownloadOperation_get_TotalBytesToReceive(op, &total);
        d->got = got > 0 ? (unsigned long long)got : 0; d->total = total > 0 ? (unsigned long long)total : 0;
        refresh_downloads_soon();
    }
    return S_OK;
}
CALLBACK_TYPE(on_dl_bytes)
static HRESULT STDMETHODCALLTYPE on_dl_state(Handler *h, ICoreWebView2DownloadOperation *op, IUnknown *a) {
    Dl *d = dl_find((int)(INT_PTR)h->ctx); COREWEBVIEW2_DOWNLOAD_STATE st; (void)a;
    if (!d || FAILED(ICoreWebView2DownloadOperation_get_State(op, &st))) return S_OK;
    INT64 got = 0, total = 0;
    ICoreWebView2DownloadOperation_get_BytesReceived(op, &got); ICoreWebView2DownloadOperation_get_TotalBytesToReceive(op, &total);
    d->got = got > 0 ? (unsigned long long)got : 0; d->total = total > 0 ? (unsigned long long)total : 0;
    if (st == COREWEBVIEW2_DOWNLOAD_STATE_COMPLETED) {
        d->state = 2; d->when = (long long)time(NULL);
        if (!d->total) d->total = d->got;
        ICoreWebView2DownloadOperation_Release(d->op); d->op = NULL;
        dl_save();
        if (GetForegroundWindow() != g_wnd) {      /* tell them from the taskbar */
            FLASHWINFO f = { sizeof f, g_wnd, FLASHW_TRAY | FLASHW_TIMERNOFG, 3, 0 };
            FlashWindowEx(&f);
        }
    } else if (st == COREWEBVIEW2_DOWNLOAD_STATE_INTERRUPTED) {
        COREWEBVIEW2_DOWNLOAD_INTERRUPT_REASON why = COREWEBVIEW2_DOWNLOAD_INTERRUPT_REASON_NONE;
        ICoreWebView2DownloadOperation_get_InterruptReason(op, &why);
        if (why == COREWEBVIEW2_DOWNLOAD_INTERRUPT_REASON_USER_PAUSED) d->state = 1;
        else if (why == COREWEBVIEW2_DOWNLOAD_INTERRUPT_REASON_USER_CANCELED) {
            d->state = 4; ICoreWebView2DownloadOperation_Release(d->op); d->op = NULL;
        } else d->state = 3;
    } else d->state = 0;
    refresh_downloads();
    return S_OK;
}
CALLBACK_TYPE(on_dl_state)
static void track_download(ICoreWebView2DownloadStartingEventArgs *a) {
    ICoreWebView2DownloadOperation *op = NULL; LPWSTR s = NULL; INT64 n = 0;
    if (FAILED(ICoreWebView2DownloadStartingEventArgs_get_DownloadOperation(a, &op)) || !op) return;
    Dl *d = dl_new();
    if (!d) { ICoreWebView2DownloadOperation_Release(op); return; }
    d->op = op;
    if (SUCCEEDED(ICoreWebView2DownloadOperation_get_Uri(op, &s)) && s) take(d->url, 600, s);
    s = NULL;
    if (SUCCEEDED(ICoreWebView2DownloadOperation_get_ResultFilePath(op, &s)) && s) take(d->path, MAX_PATH, s);
    copy(d->name, PathFindFileNameW(d->path), 260);
    if (SUCCEEDED(ICoreWebView2DownloadOperation_get_TotalBytesToReceive(op, &n)) && n > 0) d->total = (unsigned long long)n;
    LISTEN(op, ICoreWebView2DownloadOperation_add_BytesReceivedChanged, CoreWebView2BytesReceivedChangedEventHandler, on_dl_bytes, (void *)(INT_PTR)d->id);
    LISTEN(op, ICoreWebView2DownloadOperation_add_StateChanged, CoreWebView2StateChangedEventHandler, on_dl_state, (void *)(INT_PTR)d->id);
    refresh_downloads();
}
/* buttons on the Downloads page */
static void page_download(const wchar_t *what, const wchar_t *idText) {
    int id = _wtoi(idText ? idText : L"");
    if (!wcscmp(what, L"clear")) {
        for (int i = g_dlN - 1; i >= 0; i--) if (g_dl[i]->state >= 2) dl_drop(i);
        dl_save(); refresh_downloads(); return;
    }
    Dl *d = dl_find(id);
    if (!d) return;
    if (!wcscmp(what, L"pause") && d->op) ICoreWebView2DownloadOperation_Pause(d->op);
    else if (!wcscmp(what, L"resume") && d->op) ICoreWebView2DownloadOperation_Resume(d->op);
    else if (!wcscmp(what, L"cancel") && d->op) ICoreWebView2DownloadOperation_Cancel(d->op);
    else if (!wcscmp(what, L"open") && d->state == 2 && PathFileExistsW(d->path)) ShellExecuteW(g_wnd, L"open", d->path, NULL, NULL, SW_SHOWNORMAL);
    else if (!wcscmp(what, L"folder")) {
        wchar_t arg[MAX_PATH + 16], dir[MAX_PATH];
        if (PathFileExistsW(d->path)) { swprintf(arg, MAX_PATH + 16, L"/select,\"%ls\"", d->path); ShellExecuteW(g_wnd, L"open", L"explorer.exe", arg, NULL, SW_SHOWNORMAL); }
        else { copy(dir, d->path, MAX_PATH); PathRemoveFileSpecW(dir); if (PathIsDirectoryW(dir)) ShellExecuteW(g_wnd, L"open", dir, NULL, NULL, SW_SHOWNORMAL); }
    } else if (!wcscmp(what, L"remove")) {
        if (d->op && d->state < 2) ICoreWebView2DownloadOperation_Cancel(d->op);
        for (int i = 0; i < g_dlN; i++) if (g_dl[i] == d) { dl_drop(i); break; }
        dl_save(); refresh_downloads();
    }
}

/* ---- "Save As" for downloads. The download waits (deferred) while the window is open. */
typedef struct SaveAsk {
    ICoreWebView2DownloadStartingEventArgs *args; ICoreWebView2Deferral *wait; struct SaveAsk *next;
} SaveAsk;
static SaveAsk *g_asks;

/* A file already aimed somewhere else was chosen by the user, for example with "Save image as". */
static int to_default_folder(ICoreWebView2 *wv, const wchar_t *path) {
    ICoreWebView2_13 *w13 = NULL; ICoreWebView2Profile *pr = NULL; LPWSTR dir = NULL; int yes = 1;
    if (SUCCEEDED(ICoreWebView2_QueryInterface(wv, &IID_ICoreWebView2_13, (void **)&w13)) && w13) {
        if (SUCCEEDED(ICoreWebView2_13_get_Profile(w13, &pr)) && pr) {
            if (SUCCEEDED(ICoreWebView2Profile_get_DefaultDownloadFolderPath(pr, &dir)) && dir) {
                const wchar_t *slash = wcsrchr(path, L'\\');
                size_t n = wcslen(dir);
                while (n && dir[n - 1] == L'\\') n--;
                yes = slash && (size_t)(slash - path) == n && !_wcsnicmp(path, dir, n);
                CoTaskMemFree(dir);
            }
            ICoreWebView2Profile_Release(pr);
        }
        ICoreWebView2_13_Release(w13);
    }
    return yes;
}
static int ask_where(SaveAsk *q) {
    int accepted = 0;
    wchar_t file[MAX_PATH] = L"", folder[MAX_PATH] = L""; LPWSTR suggested = NULL;
    ICoreWebView2DownloadStartingEventArgs_get_ResultFilePath(q->args, &suggested);
    if (suggested) {
        copy(file, PathFindFileNameW(suggested), MAX_PATH);
        copy(folder, suggested, MAX_PATH);
        PathRemoveFileSpecW(folder);
        CoTaskMemFree(suggested);
    }
    wchar_t last[MAX_PATH];
    GetPrivateProfileStringW(L"app", L"savedir", L"", last, MAX_PATH, g_ini);
    if (last[0] && PathIsDirectoryW(last)) copy(folder, last, MAX_PATH);
    const wchar_t *ext = PathFindExtensionW(file);
    OPENFILENAMEW o = { sizeof o };
    o.hwndOwner = g_wnd; o.lpstrFile = file; o.nMaxFile = MAX_PATH; o.lpstrInitialDir = folder;
    o.lpstrFilter = L"All files\0*.*\0"; o.lpstrTitle = L"Save download as";
    o.lpstrDefExt = *ext ? ext + 1 : NULL;
    o.Flags = OFN_EXPLORER | OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    if (GetSaveFileNameW(&o)) {
        ICoreWebView2DownloadStartingEventArgs_put_ResultFilePath(q->args, file);
        PathRemoveFileSpecW(file);
        ini_set(L"savedir", file);
        accepted = 1;
    } else ICoreWebView2DownloadStartingEventArgs_put_Cancel(q->args, TRUE);
    return accepted;
}
/* One window at a time; downloads that arrive meanwhile wait their turn. */
static void ask_downloads(void) {
    static int open;
    if (open) return;
    open = 1;
    while (g_asks) {
        SaveAsk *q = g_asks;
        if (ask_where(q)) track_download(q->args);
        g_asks = q->next;
        ICoreWebView2Deferral_Complete(q->wait);
        ICoreWebView2Deferral_Release(q->wait);
        ICoreWebView2DownloadStartingEventArgs_Release(q->args);
        free(q);
    }
    open = 0;
}
static HRESULT STDMETHODCALLTYPE on_download(Handler *h, ICoreWebView2 *wv, ICoreWebView2DownloadStartingEventArgs *a) {
    Tab *t = tab_by_id(h->ctx);
    if (t) t->keep = 1;
    if (!g_askSave) { track_download(a); return S_OK; }
    LPWSTR path = NULL;
    ICoreWebView2DownloadStartingEventArgs_get_ResultFilePath(a, &path);
    int ask = !path || to_default_folder(wv, path);
    CoTaskMemFree(path);
    if (!ask) { track_download(a); return S_OK; }
    SaveAsk *q = (SaveAsk *)calloc(1, sizeof *q), **end = &g_asks;
    if (!q || FAILED(ICoreWebView2DownloadStartingEventArgs_GetDeferral(a, &q->wait)) || !q->wait) { free(q); return S_OK; }
    q->args = a; ICoreWebView2DownloadStartingEventArgs_AddRef(a);
    while (*end) end = &(*end)->next;
    *end = q;
    PostMessageW(g_wnd, WM_APP_SAVEAS, 0, 0);
    return S_OK;
}
CALLBACK_TYPE(on_download)

/* ---- Screenshot of the visible page, saved through a Save As window. */
static HRESULT STDMETHODCALLTYPE on_shot(Handler *h, HRESULT hr) {
    IStream *s = (IStream *)h->ctx;
    if (SUCCEEDED(hr)) PostMessageW(g_wnd, WM_APP_SHOT, 0, (LPARAM)s);
    else { IStream_Release(s); MessageBoxW(g_wnd, L"Could not take the screenshot.", APP_NAME, MB_ICONERROR); }
    return S_OK;
}
CALLBACK_TYPE(on_shot)
static void take_shot(void) {
    Tab *t = cur(); IStream *s = NULL;
    if (!t || !t->wv) return;
    if (FAILED(CreateStreamOnHGlobal(NULL, TRUE, &s)) || !s) return;
    ICoreWebView2CapturePreviewCompletedHandler *h = MAKE(CoreWebView2CapturePreviewCompletedHandler, on_shot, s);
    if (FAILED(ICoreWebView2_CapturePreview(t->wv, COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_PNG, s, h))) IStream_Release(s);
    ICoreWebView2CapturePreviewCompletedHandler_Release(h);
}
static void save_shot(IStream *s) {
    STATSTG st; LARGE_INTEGER z = { 0 };
    wchar_t file[MAX_PATH], dir[MAX_PATH] = L"";
    SYSTEMTIME tm; GetLocalTime(&tm);
    swprintf(file, MAX_PATH, L"Antor screenshot %04d-%02d-%02d %02d-%02d-%02d.png", tm.wYear, tm.wMonth, tm.wDay, tm.wHour, tm.wMinute, tm.wSecond);
    GetPrivateProfileStringW(L"app", L"shotdir", L"", dir, MAX_PATH, g_ini);
    if (!dir[0] || !PathIsDirectoryW(dir)) {
        PWSTR pics = NULL;
        if (SUCCEEDED(SHGetKnownFolderPath(&FOLDERID_Pictures, 0, NULL, &pics))) { copy(dir, pics, MAX_PATH); CoTaskMemFree(pics); }
    }
    OPENFILENAMEW o = { sizeof o };
    o.hwndOwner = g_wnd; o.lpstrFile = file; o.nMaxFile = MAX_PATH; o.lpstrInitialDir = dir;
    o.lpstrFilter = L"PNG image\0*.png\0"; o.lpstrTitle = L"Save screenshot"; o.lpstrDefExt = L"png";
    o.Flags = OFN_EXPLORER | OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    if (GetSaveFileNameW(&o) && SUCCEEDED(IStream_Stat(s, &st, STATFLAG_NONAME)) && st.cbSize.QuadPart < (1ULL << 28)) {
        size_t n = (size_t)st.cbSize.QuadPart; ULONG got = 0;
        unsigned char *buf = (unsigned char *)malloc(n ? n : 1);
        IStream_Seek(s, z, STREAM_SEEK_SET, NULL);
        if (buf && SUCCEEDED(IStream_Read(s, buf, (ULONG)n, &got)) && got == n) {
            FILE *f = _wfopen(file, L"wb");
            if (f && fwrite(buf, 1, n, f) == n) { fclose(f); PathRemoveFileSpecW(file); ini_set(L"shotdir", file); }
            else { if (f) fclose(f); MessageBoxW(g_wnd, L"Could not save the file there.", APP_NAME, MB_ICONERROR); }
        }
        free(buf);
    }
    IStream_Release(s);
}

/* This program and every engine process it started (children, grandchildren...). */
enum { MAXP = 512 };
static int tree_pids(DWORD *out, int max) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    static DWORD pid[MAXP], par[MAXP]; int n = 0;
    PROCESSENTRY32W e = { sizeof e };
    for (BOOL ok = Process32FirstW(snap, &e); ok && n < MAXP; ok = Process32NextW(snap, &e)) { pid[n] = e.th32ProcessID; par[n] = e.th32ParentProcessID; n++; }
    CloseHandle(snap);
    char in[MAXP] = { 0 };
    for (int i = 0; i < n; i++) if (pid[i] == GetCurrentProcessId()) in[i] = 1;
    for (int again = 1; again;) {
        again = 0;
        for (int i = 0; i < n; i++) if (!in[i]) for (int j = 0; j < n; j++) if (in[j] && par[i] == pid[j] && pid[i] != pid[j]) { in[i] = 1; again = 1; break; }
    }
    int c = 0;
    for (int i = 0; i < n && c < max; i++) if (in[i]) out[c++] = pid[i];
    return c;
}

/* Memory used by this window: the browser and every engine process it started. */
typedef struct { DWORD cb, faults; SIZE_T peak, ws, a, b, c, d, pf, peakpf, priv, privws; ULONGLONG shared; } MEMCOUNTERS2;
static void browser_memory(unsigned *mb, unsigned *procs) {
    typedef BOOL (WINAPI *InfoFn)(HANDLE, void *, DWORD);
    static InfoFn info; static int looked;
    if (!looked) { looked = 1; HMODULE k = GetModuleHandleW(L"kernel32.dll"); if (k) info = (InfoFn)(void *)GetProcAddress(k, "K32GetProcessMemoryInfo"); }
    *mb = 0; *procs = 0;
    static DWORD pid[MAXP];
    int n = info ? tree_pids(pid, MAXP) : 0;
    unsigned long long total = 0;
    for (int i = 0; i < n; i++) {
        HANDLE h = pid[i] == GetCurrentProcessId() ? GetCurrentProcess() : OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid[i]);
        if (!h) continue;
        MEMCOUNTERS2 m = { sizeof m };
        if (info(h, &m, sizeof m)) { total += m.privws ? m.privws : m.ws; (*procs)++; }
        if (h != GetCurrentProcess()) CloseHandle(h);
    }
    *mb = (unsigned)(total / (1024 * 1024));
}

#include "extras.inc"

static int shortcut(UINT vk) {
    int ctrl = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0, alt = GetKeyState(VK_MENU) < 0;
    int c = 0;
    if (ctrl && !alt && shift) {
        if (vk == 'T') c = CMD_REOPEN; else if (vk == 'B') c = CMD_BAR; else if (vk == 'S') c = CMD_SHOT;
        else if (vk == 'O') c = CMD_MANAGE; else if (vk == VK_DELETE) c = CMD_CLEAR;
        else if (vk == 'N') c = CMD_INCOGNITO; else if (vk == 'I') c = CMD_DEVTOOLS;
        else if (vk == VK_TAB) c = CMD_PREV;
    } else if (ctrl && !alt) {
        if (vk == 'T') c = CMD_NEW; else if (vk == 'W' || vk == VK_F4) c = CMD_CLOSE;
        else if (vk == VK_TAB) c = CMD_NEXT;
        else if (vk == 'L') c = CMD_FOCUSURL; else if (vk == 'D') c = CMD_MARK;
        else if (vk == 'J') c = CMD_DOWNLOADS; else if (vk == 'H') c = CMD_HISTORY;
        else if (vk == VK_OEM_COMMA) c = CMD_SETTINGS;
        else if (vk == 'F') c = CMD_FIND; else if (vk == 'P') c = CMD_PRINT;
    } else if (alt && !ctrl) {
        if (vk == VK_LEFT) c = CMD_BACK; else if (vk == VK_RIGHT) c = CMD_FWD;
        else if (vk == VK_HOME) c = CMD_HOME; else if (vk == 'D') c = CMD_FOCUSURL;
    } else if (!ctrl && !alt) {
        if (vk == VK_F11) c = CMD_FULL; else if (vk == VK_F6) c = CMD_FOCUSURL; else if (vk == VK_F12) c = CMD_DEVTOOLS;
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

static void unload_tab(Tab *t);
static void private_failed(void) {
    static int told;
    if (told) return;
    told = 1;
    MessageBoxW(g_wnd, L"Incognito needs a newer Microsoft Edge WebView2 Runtime.\nUpdate Microsoft Edge and try again.",
                APP_NAME, MB_ICONWARNING);
    PostMessageW(g_wnd, WM_CLOSE, 0, 0);
}
static int is_private(ICoreWebView2 *wv) {
    ICoreWebView2_13 *w13 = NULL; ICoreWebView2Profile *pr = NULL; BOOL yes = FALSE;
    if (SUCCEEDED(ICoreWebView2_QueryInterface(wv, &IID_ICoreWebView2_13, (void **)&w13)) && w13) {
        if (SUCCEEDED(ICoreWebView2_13_get_Profile(w13, &pr)) && pr) {
            if (FAILED(ICoreWebView2Profile_get_IsInPrivateModeEnabled(pr, &yes))) yes = FALSE;
            ICoreWebView2Profile_Release(pr);
        }
        ICoreWebView2_13_Release(w13);
    }
    return yes;
}
static int create_private(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *h) {
    ICoreWebView2Environment10 *e = NULL; ICoreWebView2ControllerOptions *o = NULL; int ok = 0;
    if (FAILED(ICoreWebView2Environment_QueryInterface(g_env, &IID_ICoreWebView2Environment10, (void **)&e)) || !e) return 0;
    if (SUCCEEDED(ICoreWebView2Environment10_CreateCoreWebView2ControllerOptions(e, &o)) && o) {
        if (SUCCEEDED(ICoreWebView2ControllerOptions_put_IsInPrivateModeEnabled(o, TRUE)))
            ok = SUCCEEDED(ICoreWebView2Environment10_CreateCoreWebView2ControllerWithOptions(e, g_wnd, o, h));
        ICoreWebView2ControllerOptions_Release(o);
    }
    ICoreWebView2Environment10_Release(e);
    return ok;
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
    apply_autofill(t);
    if (g_incog && !is_private(t->wv)) {          /* never browse "privately" in the normal profile */
        unload_tab(t); ICoreWebView2Controller_Close(c);
        private_failed();
        return S_OK;
    }
    ICoreWebView2Controller2 *c2 = NULL;
    if (SUCCEEDED(ICoreWebView2Controller_QueryInterface(c, &IID_ICoreWebView2Controller2, (void **)&c2)) && c2) {
        COREWEBVIEW2_COLOR bg = { 255, 11, 12, 15 };
        ICoreWebView2Controller2_put_DefaultBackgroundColor(c2, bg);
        ICoreWebView2Controller2_Release(c2);
    }
    ICoreWebView2 *wv = t->wv;
    if (t->popupArgs) ICoreWebView2NewWindowRequestedEventArgs_put_NewWindow(t->popupArgs, wv);
    /* One filter for every request type. Registering them type by type left the built-in
       home screen unserved on some PCs, so the engine looked for it on the internet. */
    ICoreWebView2_22 *w22 = NULL;
    HRESULT watched = E_FAIL;
    if (SUCCEEDED(ICoreWebView2_QueryInterface(wv, &IID_ICoreWebView2_22, (void **)&w22)) && w22) {
        /* also sees requests from iframes and service workers */
        watched = ICoreWebView2_22_AddWebResourceRequestedFilterWithRequestSourceKinds(w22, L"*",
            COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL, COREWEBVIEW2_WEB_RESOURCE_REQUEST_SOURCE_KINDS_ALL);
        ICoreWebView2_22_Release(w22);
    }
    if (FAILED(watched)) ICoreWebView2_AddWebResourceRequestedFilter(wv, L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
    /* the app's own pages are registered on their own as well */
    ICoreWebView2_AddWebResourceRequestedFilter(wv, HOME_URL L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
    ICoreWebView2_4 *w4 = NULL;
    if (SUCCEEDED(ICoreWebView2_QueryInterface(wv, &IID_ICoreWebView2_4, (void **)&w4)) && w4) {
        LISTEN(w4, ICoreWebView2_4_add_DownloadStarting, CoreWebView2DownloadStartingEventHandler, on_download, ctx);
        ICoreWebView2_4_Release(w4);
    }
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
    LISTEN(c, ICoreWebView2Controller_add_ZoomFactorChanged, CoreWebView2ZoomFactorChangedEventHandler, on_zoom, ctx);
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
    if (t != cur()) { ICoreWebView2Controller_put_IsVisible(c, FALSE); t->hiddenAt = GetTickCount(); }
    layout();
    if (t == cur() && GetFocus() != g_edit) ICoreWebView2Controller_MoveFocus(c, COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
    return S_OK;
}
CALLBACK_TYPE(on_controller)

static void create_view(Tab *t) {
    if (!g_env) return;
    ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *h =
        MAKE(CoreWebView2CreateCoreWebView2ControllerCompletedHandler, on_controller, (void *)(uintptr_t)t->id);
    if (!g_incog) ICoreWebView2Environment_CreateCoreWebView2Controller(g_env, g_wnd, h);
    else if (!create_private(h)) private_failed();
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
static void memory_level(Tab *t, int low) {
    ICoreWebView2_19 *w19 = NULL;
    if (t->wv && SUCCEEDED(ICoreWebView2_QueryInterface(t->wv, &IID_ICoreWebView2_19, (void **)&w19)) && w19) {
        ICoreWebView2_19_put_MemoryUsageTargetLevel(w19, low ? COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_LOW
                                                             : COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_NORMAL);
        ICoreWebView2_19_Release(w19);
    }
}
static void unload_tab(Tab *t) {          /* drop the page; it reloads when the tab is opened again */
    if (t->wv) ICoreWebView2_Release(t->wv);
    if (t->ctl) { ICoreWebView2Controller_Close(t->ctl); ICoreWebView2Controller_Release(t->ctl); }
    t->wv = NULL; t->ctl = NULL; t->script[0] = 0;
    t->scriptAsked = t->waiting = t->loading = t->canBack = t->canFwd = 0;
    t->asleep = 1; t->hiddenAt = 0;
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
    memory_level(t, 0);
    if (t->ctl) ICoreWebView2Controller_put_IsVisible(t->ctl, TRUE);
    if (t->asleep && g_env) { t->asleep = 0; t->loading = 1; create_view(t); }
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
    Tab *t = g_tabs[i];
    hist_add(t);
    if (web_url(t->url)) {                    /* remember it for Ctrl+Shift+T */
        if (g_closedN == CLOSED_MAX) { free(g_closed[0]); memmove(g_closed, g_closed + 1, sizeof *g_closed * --g_closedN); }
        g_closed[g_closedN++] = _wcsdup(t->url);
    }
    if (g_count == 1) { g_lastClosed = 1; PostMessageW(g_wnd, WM_CLOSE, 0, 0); return; }
    memmove(&g_tabs[i], &g_tabs[i + 1], sizeof(Tab *) * (g_count - i - 1));
    g_count--;
    int next = g_active;
    if (i < g_active || g_active >= g_count) next--;
    g_active = -1;
    free_tab(t);
    switch_tab(next < 0 ? 0 : next);
}

/* Background tabs: after 30 s freeze them and lower their memory; after 15 min
 * (memory saver) unload them completely. Never one that is playing sound. */
static HRESULT STDMETHODCALLTYPE on_suspended(Handler *h, HRESULT hr, BOOL ok) { (void)h; (void)hr; (void)ok; return S_OK; }
CALLBACK_TYPE(on_suspended)
static int playing_audio(Tab *t) {
    BOOL audio = 0; ICoreWebView2_8 *w8 = NULL;
    if (t->wv && SUCCEEDED(ICoreWebView2_QueryInterface(t->wv, &IID_ICoreWebView2_8, (void **)&w8)) && w8) {
        ICoreWebView2_8_get_IsDocumentPlayingAudio(w8, &audio);
        ICoreWebView2_8_Release(w8);
    }
    return audio;
}
static void freeze_tab(Tab *t) {          /* only works on a hidden page */
    ICoreWebView2_3 *w3 = NULL;
    if (t->wv && SUCCEEDED(ICoreWebView2_QueryInterface(t->wv, &IID_ICoreWebView2_3, (void **)&w3)) && w3) {
        ICoreWebView2TrySuspendCompletedHandler *h = MAKE(CoreWebView2TrySuspendCompletedHandler, on_suspended, NULL);
        ICoreWebView2_3_TrySuspend(w3, h);
        ICoreWebView2TrySuspendCompletedHandler_Release(h);
        ICoreWebView2_3_Release(w3);
    }
    memory_level(t, 1);
}
/* Low RAM mode keeps one recently used page loaded behind the current one. */
static int newer_loaded(Tab *t, DWORD now) {
    int n = 0;
    for (int i = 0; i < g_count; i++) {
        Tab *o = g_tabs[i];
        if (i != g_active && o != t && o->wv && o->hiddenAt && now - o->hiddenAt < now - t->hiddenAt) n++;
    }
    return n;
}
static void trim_tabs(void) {
    for (int i = 0; i < g_count; i++) {
        Tab *t = g_tabs[i];
        if (i == g_active || !t->wv || !t->hiddenAt) continue;
        DWORD now = GetTickCount(), age = now - t->hiddenAt;
        if (age < 30000 || t->loading || playing_audio(t)) continue;
        int old = g_saverMin && age > (DWORD)g_saverMin * 60000;
        int spare = g_lowRam && age > 60000 && newer_loaded(t, now) >= 1;
        if (!t->keep && (old || spare)) { hist_add(t); unload_tab(t); continue; }
        freeze_tab(t);
    }
}
/* A minimised window needs almost nothing, unless it is playing something. */
static void minimised(void) {
    Tab *t = cur();
    if (!t || !t->ctl) return;
    ICoreWebView2Controller_put_IsVisible(t->ctl, FALSE);
    if (!t->loading && !playing_audio(t)) freeze_tab(t);
}

/* A window left minimised hands its memory back and asks Windows to run the engine on its
 * efficiency settings (EcoQoS): lower clocks, efficiency cores. Nothing changes while anything
 * is loading, playing sound or downloading. Both are undone the moment the window comes back. */
static int busy_somewhere(void) {
    if (dl_active()) return 1;
    for (int i = 0; i < g_count; i++) if (g_tabs[i]->loading || (g_tabs[i]->wv && playing_audio(g_tabs[i]))) return 1;
    return 0;
}
static void power_tree(int low) {
    typedef BOOL (WINAPI *SetInfoFn)(HANDLE, int, LPVOID, DWORD);
    static SetInfoFn setinfo; static int looked;
    if (!looked) { looked = 1; HMODULE k = GetModuleHandleW(L"kernel32.dll"); if (k) setinfo = (SetInfoFn)(void *)GetProcAddress(k, "SetProcessInformation"); }
    if (!setinfo) return;
    struct { ULONG version, control, state; } st = { 1, low ? 1 : 0, low ? 1 : 0 };   /* 1 = ProcessPowerThrottling, execution speed */
    static DWORD pid[MAXP];
    int n = tree_pids(pid, MAXP);
    for (int i = 0; i < n; i++) {
        HANDLE h = pid[i] == GetCurrentProcessId() ? GetCurrentProcess() : OpenProcess(PROCESS_SET_INFORMATION, FALSE, pid[i]);
        if (!h) continue;
        setinfo(h, 4, &st, sizeof st);
        if (h != GetCurrentProcess()) CloseHandle(h);
    }
}
static void trim_memory(void) {
    typedef BOOL (WINAPI *EmptyFn)(HANDLE);
    static EmptyFn empty; static int looked;
    if (!looked) { looked = 1; HMODULE k = GetModuleHandleW(L"kernel32.dll"); if (k) empty = (EmptyFn)(void *)GetProcAddress(k, "K32EmptyWorkingSet"); }
    if (!empty) return;
    static DWORD pid[MAXP];
    int n = tree_pids(pid, MAXP);
    for (int i = 0; i < n; i++) {
        HANDLE h = pid[i] == GetCurrentProcessId() ? GetCurrentProcess() : OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_SET_QUOTA, FALSE, pid[i]);
        if (!h) continue;
        empty(h);
        if (h != GetCurrentProcess()) CloseHandle(h);
    }
}
static int g_eco;
static void window_hidden(void) {
    if (!busy_somewhere()) { power_tree(1); g_eco = 1; }
    SetTimer(g_wnd, 3, 20000, NULL);
}
static void window_back(void) {
    KillTimer(g_wnd, 3);
    if (g_eco) { power_tree(0); g_eco = 0; }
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
        static const wchar_t *engines[4] = { L"https://www.google.com/search?q=", L"https://duckduckgo.com/?q=",
                                             L"https://www.bing.com/search?q=", L"https://search.brave.com/search?q=" };
        wchar_t *o = u + swprintf(u, URL_MAX, L"%ls", engines[g_search]);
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
    if (m == WM_CHAR && (w == VK_RETURN || w == VK_ESCAPE || w == 1 || w == VK_TAB || w == 12 || w == 20 || w == 23 || w == 4 || w == 10 ||
        w == 2 || w == 14 || w == 15 || (w == 8 && GetKeyState(VK_CONTROL) < 0))) return 0;
    if (m == WM_LBUTTONDOWN && GetFocus() != h) selectOnUp = 1;
    LRESULT r = CallWindowProcW(g_editProc, h, m, w, l);
    if (m == WM_SETFOCUS) PostMessageW(h, EM_SETSEL, 0, -1);
    if (m == WM_LBUTTONUP && selectOnUp) { selectOnUp = 0; SendMessageW(h, EM_SETSEL, 0, -1); }
    return r;
}

/* ------------------------------------------------------------------ menus and commands */
/* ---- menus drawn in the browser's own flat style instead of the old Windows look ---- */
typedef struct { wchar_t text[120], key[40]; int sep, off, check, popup, gutter; } MenuItem;
static HFONT g_menuFont;
static HBRUSH g_menuBrush;
#define MENU_BG RGB(24, 26, 33)
static void style_menu(HMENU m) {
    int n = GetMenuItemCount(m), gutter = 0;
    if (!g_menuBrush) g_menuBrush = CreateSolidBrush(MENU_BG);
    for (int i = 0; i < n; i++) {
        MENUITEMINFOW q = { sizeof q, MIIM_STATE };
        if (GetMenuItemInfoW(m, i, TRUE, &q) && (q.fState & MFS_CHECKED)) gutter = 1;
    }
    for (int i = 0; i < n; i++) {
        wchar_t buf[200] = L"";
        MENUITEMINFOW mi = { sizeof mi, MIIM_FTYPE | MIIM_STATE | MIIM_SUBMENU | MIIM_STRING };
        mi.dwTypeData = buf; mi.cch = 199;
        if (!GetMenuItemInfoW(m, i, TRUE, &mi)) continue;
        MenuItem *it = (MenuItem *)calloc(1, sizeof *it);
        if (!it) continue;
        it->sep = (mi.fType & MFT_SEPARATOR) != 0;
        it->off = (mi.fState & (MFS_GRAYED | MFS_DISABLED)) != 0;
        it->check = (mi.fState & MFS_CHECKED) != 0;
        it->popup = mi.hSubMenu != NULL;
        it->gutter = gutter;
        wchar_t *tab = wcschr(buf, L'\t');
        if (tab) { *tab = 0; copy(it->key, tab + 1, 40); }
        copy(it->text, buf, 120);
        MENUITEMINFOW set = { sizeof set, MIIM_FTYPE | MIIM_DATA | MIIM_STATE };
        set.fType = MFT_OWNERDRAW;
        set.fState = (mi.fState & ~MFS_CHECKED) | (it->sep ? MFS_DISABLED : 0);
        set.dwItemData = (ULONG_PTR)it;
        SetMenuItemInfoW(m, i, TRUE, &set);
        if (mi.hSubMenu) style_menu(mi.hSubMenu);
    }
    MENUINFO info = { sizeof info, MIM_BACKGROUND | MIM_APPLYTOSUBMENUS, 0, 0, g_menuBrush };
    SetMenuInfo(m, &info);
}
static void free_menu_items(HMENU m) {
    int n = GetMenuItemCount(m);
    for (int i = 0; i < n; i++) {
        MENUITEMINFOW mi = { sizeof mi, MIIM_DATA | MIIM_SUBMENU };
        if (!GetMenuItemInfoW(m, i, TRUE, &mi)) continue;
        if (mi.hSubMenu) free_menu_items(mi.hSubMenu);
        free((void *)mi.dwItemData);
    }
}
static int track_menu(HMENU m, int x, int y) {
    if (g_menuFont) DeleteObject(g_menuFont);
    g_menuFont = CreateFontW(-S(14), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    style_menu(m);
    int c = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, x, y, 0, g_wnd, NULL);
    free_menu_items(m);
    return c;
}
/* rounded corners for the menu window itself (the system gives square ones before Windows 11) */
static BOOL CALLBACK round_menu_enum(HWND w, LPARAM l) {
    wchar_t cls[16]; (void)l;
    if (!GetClassNameW(w, cls, 16) || wcscmp(cls, L"#32768") || !IsWindowVisible(w)) return TRUE;
    RECT r; GetWindowRect(w, &r);
    int cw = r.right - r.left, ch = r.bottom - r.top;
    /* the system reuses menu windows, so remember the size we shaped and redo it when it changes */
    HANDLE done = GetPropW(w, L"antor_round");
    HANDLE now = (HANDLE)(INT_PTR)((cw << 16) | ch);
    if (done == now) return TRUE;
    int corner = S(14);
    HRGN rg = CreateRoundRectRgn(0, 0, cw + 1, ch + 1, corner * 2, corner * 2);
    if (rg) { SetWindowRgn(w, rg, TRUE); SetPropW(w, L"antor_round", now); }
    DWORD pref = 2;                                   /* DWMWCP_ROUND, Windows 11 */
    DwmSetWindowAttribute(w, 33, &pref, sizeof pref);
    ULONG_PTR st = GetClassLongPtrW(w, GCL_STYLE);    /* drop the square drop-shadow */
    if (st & 0x20000) SetClassLongPtrW(w, GCL_STYLE, st & ~(ULONG_PTR)0x20000);
    return TRUE;
}
static void round_menus(void) { EnumThreadWindows(GetCurrentThreadId(), round_menu_enum, 0); }

static LRESULT menu_measure(HWND h, MEASUREITEMSTRUCT *mi) {
    MenuItem *it = (MenuItem *)mi->itemData;
    if (!it) return FALSE;
    if (it->sep) { mi->itemWidth = S(10); mi->itemHeight = S(11); return TRUE; }
    HDC dc = GetDC(h); HFONT old = (HFONT)SelectObject(dc, g_menuFont);
    SIZE a = { 0, 0 }, k = { 0, 0 };
    GetTextExtentPoint32W(dc, it->text, (int)wcslen(it->text), &a);
    if (it->key[0]) GetTextExtentPoint32W(dc, it->key, (int)wcslen(it->key), &k);
    SelectObject(dc, old); ReleaseDC(h, dc);
    mi->itemWidth = S(16) + (it->gutter ? S(24) : 0) + a.cx + (it->key[0] ? S(36) + k.cx : 0) + (it->popup ? S(30) : S(16)) - GetSystemMetrics(SM_CXMENUCHECK);
    mi->itemHeight = S(34);
    return TRUE;
}
static LRESULT menu_draw(DRAWITEMSTRUCT *d) {
    MenuItem *it = (MenuItem *)d->itemData;
    if (!it) return FALSE;
    HDC dc = d->hDC; RECT r = d->rcItem;
    HBRUSH bg = CreateSolidBrush(MENU_BG);
    FillRect(dc, &r, bg); DeleteObject(bg);
    if (it->sep) {
        RECT ln = { r.left + S(12), (r.top + r.bottom) / 2, r.right - S(12), (r.top + r.bottom) / 2 + 1 };
        HBRUSH lb = CreateSolidBrush(RGB(46, 49, 60)); FillRect(dc, &ln, lb); DeleteObject(lb);
        return TRUE;
    }
    if ((d->itemState & ODS_SELECTED) && !it->off) {
        HBRUSH hb = CreateSolidBrush(RGB(45, 49, 64));
        HGDIOBJ ob = SelectObject(dc, hb), op = SelectObject(dc, GetStockObject(NULL_PEN));
        RoundRect(dc, r.left + S(5), r.top + S(2), r.right - S(4), r.bottom - S(1), S(9), S(9));
        SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(hb);
    }
    HFONT old = (HFONT)SelectObject(dc, g_menuFont);
    SetBkMode(dc, TRANSPARENT);
    COLORREF fg = it->off ? RGB(98, 102, 116) : RGB(232, 234, 240);
    int mid = (r.top + r.bottom) / 2, tx = r.left + S(16) + (it->gutter ? S(24) : 0);
    if (it->check) {
        HPEN pen = CreatePen(PS_SOLID, S(2) > 2 ? S(2) : 2, RGB(110, 160, 255)); HGDIOBJ o = SelectObject(dc, pen);
        int x = r.left + S(15);
        MoveToEx(dc, x, mid, NULL); LineTo(dc, x + S(4), mid + S(4)); LineTo(dc, x + S(11), mid - S(4));
        SelectObject(dc, o); DeleteObject(pen);
    }
    RECT tr = { tx, r.top, r.right - S(12), r.bottom };
    SetTextColor(dc, fg);
    DrawTextW(dc, it->text, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    if (it->key[0]) {
        RECT kr = { r.left, r.top, r.right - S(16), r.bottom };
        SetTextColor(dc, it->off ? RGB(88, 92, 105) : RGB(135, 140, 156));
        DrawTextW(dc, it->key, -1, &kr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    if (it->popup) {
        HPEN pen = CreatePen(PS_SOLID, 2, fg); HGDIOBJ o = SelectObject(dc, pen);
        int x = r.right - S(20);
        MoveToEx(dc, x, mid - S(4), NULL); LineTo(dc, x + S(4), mid); LineTo(dc, x, mid + S(4));
        SelectObject(dc, o); DeleteObject(pen);
    }
    SelectObject(dc, old);
    return TRUE;
}

static void popup_menu(int btn, HMENU m) {
    POINT p = { 0, 0 };
    for (int i = 0; i < g_btnN; i++) if (g_btn[i].id == btn) { p.x = g_btn[i].r.left; p.y = g_btn[i].r.bottom + S(4); }
    ClientToScreen(g_wnd, &p);
    int c = track_menu(m, p.x, p.y);
    DestroyMenu(m);
    if (c) command(c);
}
static void open_url(const wchar_t *u, int newTab) {
    Tab *t = cur();
    if (newTab) new_tab(u, 0);
    else if (t && t->wv) {
        ICoreWebView2_Navigate(t->wv, u);
        if (t->ctl) ICoreWebView2Controller_MoveFocus(t->ctl, COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
    }
}
/* the bookmarks and history pages reuse a tab already showing one of our pages */
static void open_page(const wchar_t *query) {
    wchar_t u[128];
    swprintf(u, 128, L"%ls%ls", HOME_URL, query);
    Tab *t = cur();
    if (t && t->wv && is_home(t->page)) ICoreWebView2_Navigate(t->wv, u);
    else new_tab(u, 1);
}
static void menu_label(wchar_t *d, size_t n, const wchar_t *s) {
    copy(d, s, n);
    for (; *d; d++) if (*d == L'&' || *d == L'\t') *d = L' ';
}
static void append_marks(HMENU m, int from, int to) {
    for (int i = from; i < g_markN && i < to; i++) {
        wchar_t label[64];
        menu_label(label, 64, g_mark[i].title);
        AppendMenuW(m, MF_STRING, CMD_MARKS + i, label);
    }
}
static void check_item(HMENU m, int cmd, const wchar_t *label, int on) {
    AppendMenuW(m, MF_STRING | (on ? MF_CHECKED : 0), cmd, label);
}
static void main_menu(void) {
    HMENU m = CreatePopupMenu(), bm = CreatePopupMenu();
    AppendMenuW(bm, MF_STRING, CMD_MARK, L"Bookmark this page\tCtrl+D");
    AppendMenuW(bm, MF_STRING, CMD_MANAGE, L"Manage bookmarks\tCtrl+Shift+O");
    if (!g_incog) {
        AppendMenuW(bm, MF_STRING, CMD_IMPORT, L"Import from Chrome, Edge or Brave");
        AppendMenuW(bm, MF_STRING, CMD_IMPORTFILE, L"Import from file...");
    }
    check_item(bm, CMD_BAR, L"Show the bar on websites too\tCtrl+Shift+B", g_bar);
    if (g_markN) AppendMenuW(bm, MF_SEPARATOR, 0, NULL);
    append_marks(bm, 0, MENU_MARKS);

    if (g_newVer[0]) {
        wchar_t u[64]; swprintf(u, 64, L"Update available: %ls", g_newVer);
        AppendMenuW(m, MF_STRING, CMD_UPDATE, u);
        AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    }
    AppendMenuW(m, MF_STRING, CMD_NEW, L"New tab\tCtrl+T");
    AppendMenuW(m, MF_STRING, CMD_INCOGNITO, g_incog ? L"New incognito tab\tCtrl+Shift+N" : L"New incognito window\tCtrl+Shift+N");
    AppendMenuW(m, MF_STRING | (g_closedN ? 0 : MF_GRAYED), CMD_REOPEN, L"Reopen closed tab\tCtrl+Shift+T");
    AppendMenuW(m, MF_STRING, CMD_HOME, L"Home\tAlt+Home");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_POPUP, (UINT_PTR)bm, L"Bookmarks");
    AppendMenuW(m, MF_STRING, CMD_HISTORY, L"History\tCtrl+H");
    {
        wchar_t dn[64]; int act = dl_active();
        if (act) swprintf(dn, 64, L"Downloads (%d active)\tCtrl+J", act); else copy(dn, L"Downloads\tCtrl+J", 64);
        AppendMenuW(m, MF_STRING, CMD_DOWNLOADS, dn);
    }
    AppendMenuW(m, MF_STRING, CMD_SHOT, L"Save screenshot\tCtrl+Shift+S");
    AppendMenuW(m, MF_STRING, CMD_FULL, L"Full screen\tF11");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, CMD_FIND, L"Find in page\tCtrl+F");
    AppendMenuW(m, MF_STRING, CMD_PRINT, L"Print...\tCtrl+P");
    {
        int z = zoom_percent();
        if (z != 100) { wchar_t zl[48]; swprintf(zl, 48, L"Reset zoom (%d%%)\tCtrl+0", z); AppendMenuW(m, MF_STRING, CMD_ZOOM0, zl); }
    }
    AppendMenuW(m, MF_STRING, CMD_DEVTOOLS, L"Developer tools\tF12");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, CMD_SETTINGS, L"Settings\tCtrl+,");
    if (!g_incog) AppendMenuW(m, MF_STRING, CMD_CLEAR, L"Clear browsing data...\tCtrl+Shift+Del");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, CMD_ABOUT, L"About");
    AppendMenuW(m, MF_STRING, CMD_EXIT, g_incog ? L"Close incognito" : L"Exit");
    popup_menu(BT_MENU, m);
}
/* starts this program again, for the incognito window and for pages that belong to the normal one */
static void spawn_self(const wchar_t *flag, const wchar_t *url) {
    wchar_t exe[MAX_PATH], cmd[URL_MAX + MAX_PATH + 40];
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    if (url && (wcschr(url, L'"') || !web_url(url))) url = NULL;
    swprintf(cmd, URL_MAX + MAX_PATH + 40, url ? L"\"%ls\" %ls \"%ls\"" : L"\"%ls\" %ls", exe, flag, url);
    STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi;
    AllowSetForegroundWindow(ASFW_ANY);
    if (CreateProcessW(exe, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
}
/* right-click on a bookmark in the bar */
static void mark_menu(int i) {
    if (i < 0 || i >= g_markN) return;
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, 1, L"Open");
    AppendMenuW(m, MF_STRING, 2, L"Open in new tab");
    AppendMenuW(m, MF_STRING, 5, L"Open in incognito");
    AppendMenuW(m, MF_STRING, 3, L"Edit...");
    AppendMenuW(m, MF_STRING, 4, L"Delete");
    POINT p; GetCursorPos(&p);
    int c = track_menu(m, p.x, p.y);
    DestroyMenu(m);
    if (i >= g_markN) return;
    if (c == 1) open_url(g_mark[i].url, 0);
    else if (c == 2) open_url(g_mark[i].url, 1);
    else if (c == 3) { wchar_t q[48]; swprintf(q, 48, L"?page=bookmarks&edit=%d", i); open_page(q); }
    else if (c == 5) { if (g_incog) open_url(g_mark[i].url, 1); else spawn_self(L"--incognito", g_mark[i].url); }
    else if (c == 4) {
        wchar_t *u = _wcsdup(g_mark[i].url);
        marks_sync(); mark_remove(mark_index(u)); marks_changed();
        free(u);
    }
}
static HRESULT STDMETHODCALLTYPE on_cleared(Handler *h, HRESULT hr) { (void)h; (void)hr; return S_OK; }
CALLBACK_TYPE(on_cleared)
static void clear_data(void) {
    if (g_incog) return;
    if (MessageBoxW(g_wnd, L"Delete history, cache, cookies and saved site data?\n\n"
                    L"You will be signed out of websites. Bookmarks are kept.", APP_NAME,
                    MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return;
    DeleteFileW(g_hist);
    DeleteFileW(g_sess);
    while (g_closedN) free(g_closed[--g_closedN]);
    Tab *t = cur();
    ICoreWebView2_13 *w13 = NULL; ICoreWebView2Profile *pr = NULL; ICoreWebView2Profile2 *p2 = NULL;
    if (t && t->wv && SUCCEEDED(ICoreWebView2_QueryInterface(t->wv, &IID_ICoreWebView2_13, (void **)&w13)) && w13) {
        if (SUCCEEDED(ICoreWebView2_13_get_Profile(w13, &pr)) && pr) {
            if (SUCCEEDED(ICoreWebView2Profile_QueryInterface(pr, &IID_ICoreWebView2Profile2, (void **)&p2)) && p2) {
                ICoreWebView2ClearBrowsingDataCompletedHandler *h = MAKE(CoreWebView2ClearBrowsingDataCompletedHandler, on_cleared, NULL);
                ICoreWebView2Profile2_ClearBrowsingDataAll(p2, h);
                ICoreWebView2ClearBrowsingDataCompletedHandler_Release(h);
                ICoreWebView2Profile2_Release(p2);
            }
            ICoreWebView2Profile_Release(pr);
        }
        ICoreWebView2_13_Release(w13);
    }
    refresh_lists();
}
static void command(int c) {
    Tab *t = cur();
    if (c >= CMD_MARKS && c < CMD_MARKS + g_markN) {
        open_url(g_mark[c - CMD_MARKS].url, 0);
        return;
    }
    switch (c) {
    case CMD_NEW: new_tab(home_url(), 1); break;
    case CMD_CLOSE: close_tab(g_active); break;
    case CMD_NEXT: switch_tab((g_active + 1) % g_count); break;
    case CMD_PREV: switch_tab((g_active + g_count - 1) % g_count); break;
    case CMD_FOCUSURL: if (g_theme >= 0) { set_full(0); SetFocus(g_edit); SendMessageW(g_edit, EM_SETSEL, 0, -1); } break;
    case CMD_RELOAD: if (t && t->wv) { if (t->loading) { ICoreWebView2_Stop(t->wv); t->loading = 0; repaint(); } else ICoreWebView2_Reload(t->wv); } break;
    case CMD_BACK: if (t && t->wv) ICoreWebView2_GoBack(t->wv); break;
    case CMD_FWD: if (t && t->wv) ICoreWebView2_GoForward(t->wv); break;
    case CMD_HOME: if (t && t->wv) ICoreWebView2_Navigate(t->wv, home_url()); break;
    case CMD_FULL: set_full(!g_full); break;
    case CMD_THEME: set_theme(g_theme == 1 ? 0 : 1); break;
    case CMD_TOPTABS: set_option(L"ztabs", !g_ztabs); break;
    case CMD_CUSTOMISE:
        if (t && t->wv && is_home(t->page) && !wcsstr(t->page, L"page=")) send_config(t, L"customise");
        else new_tab(HOME_URL L"?customise", 1);
        break;
    case CMD_PAUSE: {
        char h[256]; wchar_t key[280];
        if (!t || !host_of(t->page, h, sizeof h)) break;
        swprintf(key, 280, L"|%hs|", site_of(h));
        wchar_t *at = wcsstr(g_allow, key);
        if (at) memmove(at + 1, at + wcslen(key), (wcslen(at + wcslen(key)) + 1) * sizeof(wchar_t));
        else if (wcslen(g_allow) + wcslen(key) < 4090) wcscat(g_allow, key + 1);
        ini_set(L"allow", g_allow);
        sync_scripts();
        refresh_lists();
        if (t->wv) ICoreWebView2_Reload(t->wv);
        repaint(); break; }
    case CMD_MARK: toggle_mark(); break;
    case CMD_REOPEN:
        if (g_closedN) { wchar_t *u = g_closed[--g_closedN]; new_tab(u, 1); free(u); }
        break;
    case CMD_BAR: set_option(L"bar", !g_bar); break;
    case CMD_MANAGE: open_page(L"?page=bookmarks"); break;
    case CMD_HISTORY:
        if (g_incog) { spawn_self(L"--history", NULL); break; }
        if (t) hist_add(t);
        open_page(L"?page=history"); break;
    case CMD_SETTINGS:
        if (g_theme < 0) break;
        if (g_incog) spawn_self(L"--settings", NULL); else open_page(L"?page=settings");
        break;
    case CMD_INCOGNITO:
        if (g_theme < 0) break;
        if (g_incog) new_tab(INCOGNITO_URL, 1); else spawn_self(L"--incognito", NULL);
        break;
    case CMD_CLEAR: clear_data(); break;
    case CMD_DUP: if (t) new_tab(t->url, 1); break;
    case CMD_OTHERS:
        for (int i = g_count - 1; i >= 0; i--) if (g_tabs[i] != t) close_tab(i);
        break;
    case CMD_DOWNLOADS: open_page(L"?page=downloads"); break;
    case CMD_SHOT: take_shot(); break;
    case CMD_DEVTOOLS: cmd_devtools(); break;
    case CMD_FIND: cmd_find(); break;
    case CMD_PRINT: cmd_print(); break;
    case CMD_ZOOM0: zoom_reset(); break;
    case CMD_IMPORT: import_bookmarks(1); break;
    case CMD_IMPORTFILE: import_bookmarks(0); break;
    case CMD_UPDATE: open_url(L"https://github.com/" APP_REPO L"/releases/latest", 1); break;
    case CMD_ABOUT:
        MessageBoxW(g_wnd, L"Antor " APP_VERSION L"\n\nNative C shell on the Microsoft Edge WebView2 engine.\n"
            L"Block list: StevenBlack/hosts (MIT).\nWeather: Open-Meteo.com (CC BY 4.0).",
            L"About", MB_OK); break;
    case CMD_EXIT: PostMessageW(g_wnd, WM_CLOSE, 0, 0); break;
    }
}

/* ------------------------------------------------------------------ layout */
static void add_btn(int id, int x, int y, int w, int h) {
    if (g_btnN < 192) { g_btn[g_btnN].id = id; SetRect(&g_btn[g_btnN].r, x, y, x + w, y + h); g_btnN++; }
}
static void add_tab_btns(int i, int x, int y, int w, int h) {
    if (w > S(64) || (i == g_active && w > S(40)))
        add_btn(BT_TABX + i, x + w - S(24), y + (h - S(20)) / 2, S(20), S(20));
    add_btn(BT_TAB + i, x, y, w, h);
}
static int bar_height(void) { int m = mode(); return m == M_MIN ? S(44) : m == M_SIDE ? S(46) : m == M_TOP ? S(40) : S(34); }
static int chrome_height(void) { return mode() == M_TOP ? S(84) : bar_height(); }
/* The home screen always has the bookmarks bar; websites have it when the option is on. */
static int on_home_screen(void) {
    Tab *t = cur();
    return t && is_home(t->url) && !wcsstr(t->url, L"setup") && (!wcsstr(t->url, L"page=") || wcsstr(t->url, L"page=incognito"));
}
static int marks_height(void) {
    if (g_theme < 0 || g_full) return 0;
    return on_home_screen() || (g_bar && g_markN) ? S(30) : 0;
}
static void add_mark_btns(int W) {
    int m = mode(), y = chrome_height() + S(2), x = S(8), right = W - S(8);
    if (m == M_SIDE) { if (g_zrail) right -= S(48); else x += S(48); }
    HDC dc = GetDC(g_wnd);
    HGDIOBJ old = SelectObject(dc, g_font);
    for (int i = 0; i < g_markN && g_btnN < 180; i++) {
        if (!g_mark[i].width) {
            SIZE sz; GetTextExtentPoint32W(dc, g_mark[i].title, (int)wcslen(g_mark[i].title), &sz);
            g_mark[i].width = sz.cx + S(36) < S(160) ? sz.cx + S(36) : S(160);
        }
        int w = g_mark[i].width;
        if (x + w > right - (i + 1 < g_markN ? S(32) : 0)) {
            add_btn(BT_MORE, right - S(28), y, S(28), S(26));
            break;
        }
        add_btn(BT_MARK0 + i, x, y, w, S(26));
        x += w + S(2);
    }
    SelectObject(dc, old);
    ReleaseDC(g_wnd, dc);
}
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
    if (marks_height()) add_mark_btns(W);
}
static void layout(void) {
    if (!g_wnd) return;
    RECT c; GetClientRect(g_wnd, &c);
    if (c.right <= 0 || c.bottom <= 0) return;
    build_buttons(&c);
    g_content = c;
    if (!g_full) {
        g_content.top = chrome_height() + marks_height();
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
/* dark chrome colours turn violet in the incognito window */
static UINT32 tint(UINT32 c) {
    UINT32 r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
    if (!g_incog || (c >> 24) != 255 || r > 90 || g > 90 || b > 90) return c;
    return 0xFF000000 | ((r * 78 + 92 * 22) / 100) << 16 | ((g * 78 + 44 * 22) / 100) << 8 | ((b * 78 + 150 * 22) / 100);
}
static COLORREF tint_ref(int r, int g, int b) {
    UINT32 c = tint(0xFF000000 | r << 16 | g << 8 | b);
    return RGB((c >> 16) & 255, (c >> 8) & 255, c & 255);
}
static void rrect(RECT r, float rad, UINT32 argb) {
    argb = tint(argb);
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
    case BT_MENU: dot(X(3), cy, 1.4f * k, col); dot(X(8), cy, 1.4f * k, col); dot(X(13), cy, 1.4f * k, col);
        if (g_newVer[0]) dot(X(14.5f), Y(2.5f), 2.4f * k, 0xFFFF8A3D);   /* an update is waiting */
        break;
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
    case BT_INCOG:
        LN(1.5f, 6.5f, 14.5f, 6.5f); LN(4, 6.5f, 5.2f, 2); LN(5.2f, 2, 10.8f, 2); LN(10.8f, 2, 12, 6.5f);
        GdipDrawEllipse(G, p, X(2), Y(9), 4.6f * k, 4.6f * k); GdipDrawEllipse(G, p, X(9.4f), Y(9), 4.6f * k, 4.6f * k);
        LN(6.6f, 10.8f, 9.4f, 10.8f); break;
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
    HBRUSH br = CreateSolidBrush(m == M_MIN ? tint_ref(14, 14, 16) : m == M_SETUP ? RGB(11, 12, 15) : tint_ref(27, 30, 40));
    FillRect(dc, &c, br); DeleteObject(br);
    GdipCreateFromHDC(dc, &G); GdipSetSmoothingMode(G, 4); GdipSetInterpolationMode(G, 7);
    Tab *t = cur();
    UINT32 accent = g_incog ? 0xFFB794F6 : ACCENTS[g_accent];
    float rad = (float)S(9);
    if (m == M_TOP && !g_full) { RECT tb = { 0, S(40), c.right, S(84) + marks_height() }; rrect(tb, 0, 0xFF262A36); }
    if (m != M_SETUP && !g_full)
        rrect(g_pill, (g_pill.bottom - g_pill.top) / 2.0f, m == M_MIN ? 0xFF1A1A1E : m == M_TOP ? 0xFF1B1E28 : 0xFF2A2E3B);

    /* tab backgrounds first so their close buttons stay on top, then everything else */
    for (int i = 0; i < g_btnN; i++) {
        Btn *b = &g_btn[i]; int id = b->id;
        if (!IS_TAB(id)) continue;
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
        if (IS_TAB(id)) continue;
        if (id >= BT_MARK0) {
            static const UINT32 tone[6] = { 0xFF4F8CFF, 0xFF34C38F, 0xFFA78BFA, 0xFFF59E5B, 0xFFE5637A, 0xFF38BDF8 };
            if (hot) rrect(b->r, (float)S(7), 0x1EFFFFFF);
            RECT tile = { b->r.left + S(7), (int)cy - S(8), b->r.left + S(23), (int)cy + S(8) };
            if (id - BT_MARK0 < g_markN) rrect(tile, (float)S(5), tone[text_hash(g_mark[id - BT_MARK0].url) % 6]);
            continue;
        }
        if (IS_TABX(id)) {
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
        if (id == BT_MORE) {
            icon(BT_FWD, cx - S(3), cy, col, 0);
            continue;
        }
        if (id == BT_MAX) on = IsZoomed(g_wnd);
        if (id == BT_STAR) on = t && is_marked(t->url);
        if (id == BT_THEME && g_incog) { what = BT_INCOG; col = accent; }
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
    for (int i = 0; i < g_btnN; i++) {
        int k = g_btn[i].id - BT_MARK0;
        if (k < 0 || k >= g_markN) continue;
        RECT r = g_btn[i].r, tile = { r.left + S(7), r.top, r.left + S(23), r.bottom };
        const wchar_t *p = g_mark[k].title;
        wchar_t first[3] = { (wchar_t)towupper(p[0]), 0, 0 };
        if (IS_HIGH_SURROGATE(p[0])) { first[0] = p[0]; first[1] = p[1]; }
        text(dc, first, tile, RGB(16, 18, 24), g_small, DT_CENTER);
        r.left += S(29); r.right -= S(6);
        text(dc, p, r, RGB(205, 207, 214), g_font, DT_END_ELLIPSIS);
    }
    if (marks_height() && !g_markN) {
        RECT r = { S(16), chrome_height() + S(2), c.right - S(16), chrome_height() + S(28) };
        if (m == M_SIDE) { if (g_zrail) r.right -= S(48); else r.left += S(48); }
        text(dc, L"Your bookmarks will appear here. Open a website and press the star to add it.",
             r, RGB(128, 132, 144), g_font, DT_LEFT | DT_END_ELLIPSIS);
    }
    if (strip) for (int i = 0; i < g_btnN; i++) {
        int id = g_btn[i].id;
        if (!IS_TAB(id)) continue;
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
    refresh_lists();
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
    g_panel = CreateWindowExW(WS_EX_TOOLWINDOW, L"AntorShields", L"Shields", WS_POPUP, x, p.y, w, panel_height(),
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
    if (IS_TABX(id)) close_tab(id - BT_TABX);
    else if (IS_TAB(id)) switch_tab(id - BT_TAB);
    else if (id >= BT_MARK0) { if (id - BT_MARK0 < g_markN) open_url(g_mark[id - BT_MARK0].url, GetKeyState(VK_CONTROL) < 0); }
    else switch (id) {
    case BT_MORE: {
        int shown = 0;
        for (int i = 0; i < g_btnN; i++) if (g_btn[i].id >= BT_MARK0) shown++;
        HMENU mn = CreatePopupMenu();
        append_marks(mn, shown, shown + MENU_MARKS);
        AppendMenuW(mn, MF_SEPARATOR, 0, NULL);
        AppendMenuW(mn, MF_STRING, CMD_MANAGE, L"Manage bookmarks");
        popup_menu(BT_MORE, mn);
        break; }
    case BT_BACK: command(CMD_BACK); break;
    case BT_FWD: command(CMD_FWD); break;
    case BT_RELOAD: command(CMD_RELOAD); break;
    case BT_NEW: command(CMD_NEW); break;
    case BT_HOME: command(CMD_HOME); break;
    case BT_STAR: command(CMD_MARK); break;
    case BT_THEME: command(g_incog ? CMD_HOME : CMD_THEME); break;
    case BT_SHIELD: if (g_panel) close_panel(); else if (!g_panelWasOpen) open_panel(); break;
    case BT_CUSTOM: command(CMD_SETTINGS); break;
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
    for (int i = 0; i < g_markN; i++) g_mark[i].width = 0;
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
        if (w == SIZE_MINIMIZED) { minimised(); window_hidden(); }
        else { window_back(); if (cur() && cur()->ctl) { memory_level(cur(), 0); ICoreWebView2Controller_put_IsVisible(cur()->ctl, TRUE); } layout(); }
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
    case WM_SYSCOMMAND:       /* releasing Alt after Alt+Home etc. must not open the window menu */
        if ((w & 0xFFF0) == SC_KEYMENU && !l) return 0;
        break;
    case WM_ACTIVATE:           /* the other window may have changed the bookmarks */
        if (LOWORD(w) != WA_INACTIVE) { KillTimer(h, 6); if (marks_sync()) { layout(); refresh_lists(); } }
        else SetTimer(h, 6, 60000, NULL);          /* left alone for a minute: give memory back */
        break;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        paint(dc); EndPaint(h, &ps); return 0; }
    case WM_CTLCOLOREDIT: {
        COLORREF bg = mode() == M_SIDE ? tint_ref(42, 46, 59) : mode() == M_TOP ? tint_ref(27, 30, 40) : tint_ref(26, 26, 30);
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
        if (IS_TAB(id)) close_tab(id - BT_TAB);
        else if (id >= BT_MARK0 && id - BT_MARK0 < g_markN) open_url(g_mark[id - BT_MARK0].url, 1);
        return 0; }
    case WM_INITMENUPOPUP: SetTimer(h, 7, 10, NULL); break;
    case WM_MEASUREITEM:
        if (((MEASUREITEMSTRUCT *)l)->CtlType == ODT_MENU) return menu_measure(h, (MEASUREITEMSTRUCT *)l);
        break;
    case WM_DRAWITEM:
        if (((DRAWITEMSTRUCT *)l)->CtlType == ODT_MENU) return menu_draw((DRAWITEMSTRUCT *)l);
        break;
    case WM_RBUTTONUP: {
        int id = hit(GET_X_LPARAM(l), GET_Y_LPARAM(l));
        if (id >= BT_MARK0) mark_menu(id - BT_MARK0);
        else if (IS_TAB(id)) {
            switch_tab(id - BT_TAB);
            HMENU mn = CreatePopupMenu();
            AppendMenuW(mn, MF_STRING, CMD_NEW, L"New tab\tCtrl+T");
            AppendMenuW(mn, MF_STRING, CMD_DUP, L"Duplicate tab");
            AppendMenuW(mn, MF_STRING, CMD_MARK, L"Bookmark tab\tCtrl+D");
            AppendMenuW(mn, MF_STRING | (g_closedN ? 0 : MF_GRAYED), CMD_REOPEN, L"Reopen closed tab\tCtrl+Shift+T");
            AppendMenuW(mn, MF_SEPARATOR, 0, NULL);
            AppendMenuW(mn, MF_STRING, CMD_CLOSE, L"Close tab\tCtrl+W");
            AppendMenuW(mn, MF_STRING | (g_count > 1 ? 0 : MF_GRAYED), CMD_OTHERS, L"Close other tabs");
            popup_menu(BT_TAB + g_active, mn);
        } else if (!id && g_theme >= 0) {          /* empty chrome: quick access to the look */
            HMENU mn = CreatePopupMenu();
            if (g_theme == 1) AppendMenuW(mn, MF_STRING | (g_ztabs ? MF_CHECKED : 0), CMD_TOPTABS, L"Tabs on top bar");
            check_item(mn, CMD_BAR, L"Bookmarks bar on websites", g_bar);
            AppendMenuW(mn, MF_STRING, CMD_MANAGE, L"Manage bookmarks");
            AppendMenuW(mn, MF_STRING, CMD_SETTINGS, L"Settings\tCtrl+,");
            POINT pt; GetCursorPos(&pt);
            int cmd = track_menu(mn, pt.x, pt.y);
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
    case WM_APP_SHOT:
        save_shot((IStream *)l);
        return 0;
    case WM_APP_SAVEAS:
        ask_downloads();
        return 0;
    case WM_APP_CMD:
        if (w == CMD_CLOSE && l) close_tab(tab_index((unsigned)l)); else command((int)w);
        return 0;
    case WM_CLOSE:
        if (l != 0xA17 && dl_active() && MessageBoxW(h, L"A download is still running. Quit and stop it?", APP_NAME, MB_YESNO | MB_ICONQUESTION) != IDYES) return 0;
        break;
    case WM_TIMER: {
        if (w == 2) { KillTimer(h, 2); g_dlTimer = 0; refresh_downloads(); return 0; }
        if (w == 7) { KillTimer(h, 7); round_menus(); SetTimer(h, 8, 60, NULL); return 0; }
        if (w == 8) { KillTimer(h, 8); round_menus(); return 0; }
        if (w == 5) { KillTimer(h, 5); SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1); update_check(); return 0; }
        if (w == 6) { KillTimer(h, 6); if (GetForegroundWindow() != h && !IsIconic(h) && !busy_somewhere()) trim_memory(); return 0; }
        if (w == 3) { KillTimer(h, 3); if (IsIconic(h) && !busy_somewhere()) { power_tree(1); g_eco = 1; trim_memory(); } return 0; }
        trim_tabs();
        for (int i = 0; i < g_count; i++) if (!g_tabs[i]->loading) hist_add(g_tabs[i]);
        if (g_restore) session_save();
        static unsigned long long saved;
        if (saved != g_total) { saved = g_total; ini_int(L"blocked", g_total); }
        return 0; }
    case WM_COPYDATA: {                       /* a second copy was started: show this one */
        COPYDATASTRUCT *cd = (COPYDATASTRUCT *)l;
        if (cd->dwData != 0xA17 || cd->cbData < sizeof(wchar_t) || cd->cbData > URL_MAX * sizeof(wchar_t)) break;
        const wchar_t *u = (const wchar_t *)cd->lpData;
        if (u[cd->cbData / sizeof(wchar_t) - 1]) break;
        if (IsIconic(h)) ShowWindow(h, SW_RESTORE);
        SetForegroundWindow(h);
        if (u[0] && !g_env) copy(g_start, u, URL_MAX);
        else if (g_theme >= 0 && g_env) new_tab(u[0] ? u : home_url(), 1);
        return TRUE; }
    case WM_ENDSESSION:
        if (w) { session_save(); ini_int(L"blocked", g_total); }
        return 0;
    case WM_DESTROY:
        while (g_dlN) dl_drop(0);
        for (int i = 0; i < g_count; i++) hist_add(g_tabs[i]);
        if (g_lastClosed && !g_incog) DeleteFileW(g_sess); else session_save();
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
    int restored = g_theme >= 0 ? session_restore() : 0;
    if (g_theme >= 0 && g_start[0]) new_tab(g_start, 1);
    else if (!restored) new_tab(home_url(), 1);
    return S_OK;
}
CALLBACK_TYPE(on_env)

/* Setup puts Microsoft's signed loader next to the program. */
static HMODULE load_loader(void) {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(NULL, path, MAX_PATH);
    PathRemoveFileSpecW(path);
    PathAppendW(path, APP_DLL);
    return LoadLibraryExW(path, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
}
static int start_engine(void) {
    typedef HRESULT (STDAPICALLTYPE *CreateFn)(PCWSTR, PCWSTR, ICoreWebView2EnvironmentOptions *,
                                               ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *);
    HMODULE lib = load_loader();
    if (!lib) {
        MessageBoxW(g_wnd, L"A file is missing (WebView2Loader.dll).\nRun Antor-Setup.exe again to repair.",
                    APP_NAME, MB_ICONERROR);
        return 0;
    }
    CreateFn create = lib ? (CreateFn)(void *)GetProcAddress(lib, "CreateCoreWebView2EnvironmentWithOptions") : NULL;
    HRESULT hr = E_FAIL;
    if (create) {
        wchar_t profile[MAX_PATH];
        swprintf(profile, MAX_PATH, L"%ls\\Profile", g_dir);
        /* Chosen by the PC's memory, not by a setting: the normal and incognito windows share
           one engine, which refuses to start a second window with different arguments. */
        SetEnvironmentVariableW(L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS", small_pc()
            ? L"--process-per-site --renderer-process-limit=4 --enable-features=ParallelDownloading,BackForwardCache "
              L"--disable-features=msWebOOUI,msPdfOOUI,MediaRouter,OptimizationHints,Translate"
            : L"--process-per-site --enable-features=ParallelDownloading,BackForwardCache "
              L"--disable-features=MediaRouter,OptimizationHints,Translate");
        ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *h =
            MAKE(CoreWebView2CreateCoreWebView2EnvironmentCompletedHandler, on_env, NULL);
        hr = create(NULL, profile, NULL, h);
        ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler_Release(h);
    }
    if (SUCCEEDED(hr)) return 1;
    if (MessageBoxW(g_wnd, L"Antor needs the free Microsoft Edge WebView2 Runtime "
                    L"(already part of Windows 11 and most Windows 10 PCs).\n\nOpen the download page?",
                    APP_NAME, MB_YESNO | MB_ICONINFORMATION) == IDYES)
        ShellExecuteW(NULL, L"open", L"https://developer.microsoft.com/microsoft-edge/webview2/", NULL, NULL, SW_SHOWNORMAL);
    return 0;
}

#include "uninstall.inc"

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
    /* switches are matched exactly, so an address can never be mistaken for one */
    int argc = 0; wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    const wchar_t *arg = NULL, *page = NULL;
    int remove = 0, quiet = 0;
    for (int i = 1; argv && i < argc; i++) {
        if (!wcscmp(argv[i], L"--uninstall")) remove = 1;
        else if (!wcscmp(argv[i], L"--quiet")) quiet = 1;
        else if (!wcscmp(argv[i], L"--incognito")) g_incog = 1;
        else if (!wcscmp(argv[i], L"--settings")) page = HOME_URL L"?page=settings";
        else if (!wcscmp(argv[i], L"--history")) page = HOME_URL L"?page=history";
        else if (argv[i][0] != L'-' && !arg) arg = argv[i];
    }
    if (remove) return uninstall(quiet);
    load_settings();
    if (g_incog && g_theme < 0) g_theme = 0;
    marks_sync();
    if (!g_incog) hist_trim();
    dl_load();
    DWORD blen; g_block = (const unsigned char *)res(106, &blen); g_blockN = blen / 5;
    {
        DWORD n; const char *js = (const char *)res(108, &n);
        int w = js ? MultiByteToWideChar(CP_UTF8, 0, js, (int)n, NULL, 0) : 0;
        g_ytScript = w ? (wchar_t *)calloc(w + 1, sizeof(wchar_t)) : NULL;
        if (g_ytScript) MultiByteToWideChar(CP_UTF8, 0, js, (int)n, g_ytScript, w);
    }
    if (page) copy(g_start, page, URL_MAX);
    else if (arg) {
        if (wcsstr(arg, L"://")) copy(g_start, arg, URL_MAX);
        else if (GetFileAttributesW(arg) != INVALID_FILE_ATTRIBUTES) {
            wchar_t full[MAX_PATH]; DWORD n = URL_MAX;
            if (GetFullPathNameW(arg, MAX_PATH, full, NULL)) UrlCreateFromPathW(full, g_start, &n, 0);
        }
    }
    LocalFree(argv);
    const wchar_t *cls = g_incog ? APP_CLASS_PRIVATE : APP_CLASS;
    HWND other = FindWindowW(cls, NULL);             /* one window of each kind: hand over and leave */
    if (other) {
        COPYDATASTRUCT cd = { 0xA17, (DWORD)((wcslen(g_start) + 1) * sizeof(wchar_t)), g_start };
        DWORD pid = 0; DWORD_PTR taken = 0;
        GetWindowThreadProcessId(other, &pid);
        AllowSetForegroundWindow(pid);
        if (SendMessageTimeoutW(other, WM_COPYDATA, 0, (LPARAM)&cd, SMTO_ABORTIFHUNG, 5000, &taken) && taken) return 0;
    }
    dark_menus();

    WNDCLASSEXW wc = { sizeof wc };
    wc.lpfnWndProc = wnd_proc; wc.hInstance = inst; wc.lpszClassName = cls;
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.hIconSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    RegisterClassExW(&wc);
    WNDCLASSEXW pc = { sizeof pc };
    pc.style = CS_DROPSHADOW; pc.lpfnWndProc = panel_proc; pc.hInstance = inst; pc.lpszClassName = L"AntorShields";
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
    SetTimer(g_wnd, 1, 15000, NULL);
    if (!g_incog) { update_load(); SetTimer(g_wnd, 5, 40000, NULL); }
    if (!start_engine()) return 1;

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    if (g_env) ICoreWebView2Environment_Release(g_env);
    CoUninitialize();
    return 0;
}
