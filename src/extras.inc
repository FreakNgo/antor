/* Developer tools, print, find in page, per-site zoom, update check, bookmark import.
 * Nothing in here runs until it is used (or, for the update check, once a day for a second),
 * so it adds no memory to a browser that is just showing pages. */

/* ------------------------------------------------------------------ developer tools and print */
static void cmd_devtools(void) {
    Tab *t = cur();
    if (t && t->wv) ICoreWebView2_OpenDevToolsWindow(t->wv);
}
static void cmd_print(void) {
    Tab *t = cur();
    if (!t || !t->wv) return;
    ICoreWebView2_16 *p = NULL;
    if (SUCCEEDED(ICoreWebView2_QueryInterface(t->wv, &IID_ICoreWebView2_16, (void **)&p)) && p) {
        ICoreWebView2_16_ShowPrintUI(p, COREWEBVIEW2_PRINT_DIALOG_KIND_BROWSER);
        ICoreWebView2_16_Release(p);
    } else ICoreWebView2_ExecuteScript(t->wv, L"window.print()", NULL);
}

/* ------------------------------------------------------------------ find in page
 * A small bar inside the page. Matches are painted with the browser's own highlight API, so the
 * text box keeps the keyboard, the count is exact and the page is left untouched. */
static const wchar_t FIND_SCRIPT[] =
    L"(()=>{const ID='__antor_find';let host=document.getElementById(ID);"
    L"if(host&&host.__f){host.__f();return;}"
    L"host=document.createElement('div');host.id=ID;"
    L"const st=(e,o)=>{for(const k in o)e.style.setProperty(k,o[k]);return e;};"
    L"st(host,{'all':'initial','position':'fixed','top':'12px','right':'16px','z-index':'2147483647'});"
    L"const root=host.attachShadow({mode:'closed'});"
    L"const box=st(document.createElement('div'),{display:'flex','align-items':'center',gap:'2px',background:'#1b1d24',color:'#e8eaf0',"
    L"border:'1px solid #343848','border-radius':'10px',padding:'5px 6px 5px 12px',font:'13px Segoe UI,system-ui,sans-serif',"
    L"'box-shadow':'0 8px 28px rgba(0,0,0,.45)'});"
    L"const inp=st(document.createElement('input'),{background:'transparent',border:'0',outline:'0',color:'#e8eaf0',width:'170px',font:'13px Segoe UI,system-ui,sans-serif'});"
    L"inp.placeholder='Find in page';"
    L"const cnt=st(document.createElement('span'),{color:'#8a8f9c','min-width':'62px','text-align':'right','font-size':'12px','margin-right':'4px'});"
    L"const btn=(t,tip)=>{const b=st(document.createElement('button'),{background:'transparent',border:'0',color:'#e8eaf0',cursor:'pointer',"
    L"padding:'4px 8px','border-radius':'6px',font:'14px Segoe UI,system-ui,sans-serif'});b.textContent=t;b.title=tip;"
    L"b.onmouseenter=()=>b.style.setProperty('background','#2d3140');b.onmouseleave=()=>b.style.setProperty('background','transparent');return b;};"
    L"const up=btn('\\u2191','Previous (Shift+Enter)'),dn=btn('\\u2193','Next (Enter)'),x=btn('\\u2715','Close (Esc)');"
    L"box.append(inp,cnt,up,dn,x);root.append(box);document.documentElement.append(host);"
    L"let ranges=[],idx=0;"
    L"const hl=(n,r,p)=>{if(!(window.CSS&&CSS.highlights))return;if(r.length){const h=new Highlight(...r);h.priority=p;CSS.highlights.set(n,h);}else CSS.highlights.delete(n);};"
    L"const sheet=new CSSStyleSheet();"
    L"sheet.replaceSync('::highlight(antorf){background-color:#ffe066;color:#000}::highlight(antorfc){background-color:#ff9f43;color:#000}');"
    L"document.adoptedStyleSheets=[...document.adoptedStyleSheets,sheet];"
    L"const show=d=>{if(!ranges.length){hl('antorfc',[],1);cnt.textContent=inp.value?'Not found':'';return;}"
    L"idx=(idx+d+ranges.length)%ranges.length;hl('antorfc',[ranges[idx]],1);"
    L"cnt.textContent=(idx+1)+' of '+ranges.length+(ranges.length>=5000?'+':'');"
    L"const e=ranges[idx].startContainer.parentElement;if(e)e.scrollIntoView({block:'center',inline:'nearest'});};"
    L"const search=()=>{ranges=[];idx=0;const q=inp.value.toLowerCase();"
    L"if(q){const w=document.createTreeWalker(document.body||document.documentElement,NodeFilter.SHOW_TEXT);let n;"
    L"while((n=w.nextNode())&&ranges.length<5000){const p=n.parentElement;"
    L"if(!p||/^(SCRIPT|STYLE|NOSCRIPT|TEXTAREA)$/.test(p.tagName)||(p.checkVisibility&&!p.checkVisibility()))continue;"
    L"const t=n.nodeValue.toLowerCase();let i=0;"
    L"while((i=t.indexOf(q,i))>=0&&ranges.length<5000){const r=document.createRange();r.setStart(n,i);r.setEnd(n,i+q.length);ranges.push(r);i+=q.length;}}}"
    L"hl('antorf',ranges,0);show(0);};"
    L"const close=()=>{if(window.CSS&&CSS.highlights){CSS.highlights.delete('antorf');CSS.highlights.delete('antorfc');}"
    L"document.adoptedStyleSheets=document.adoptedStyleSheets.filter(s=>s!==sheet);host.remove();};"
    L"inp.addEventListener('input',search);"
    L"inp.addEventListener('keydown',e=>{if(e.key==='Enter'){e.preventDefault();show(e.shiftKey?-1:1);}else if(e.key==='Escape'){e.preventDefault();close();}});"
    L"['keydown','keyup','keypress'].forEach(k=>host.addEventListener(k,e=>e.stopPropagation()));"
    L"up.onclick=()=>show(-1);dn.onclick=()=>show(1);x.onclick=close;"
    L"host.__f=()=>{inp.focus();inp.select();};"
    L"const sel=String(getSelection()).trim();if(sel&&sel.length<100&&sel.indexOf('\\n')<0){inp.value=sel;search();}"
    L"inp.focus();inp.select();})();";

static void cmd_find(void) {
    Tab *t = cur();
    if (t && t->wv) ICoreWebView2_ExecuteScript(t->wv, FIND_SCRIPT, NULL);
}

/* ------------------------------------------------------------------ zoom, remembered for each site */
#define ZOOM_MAX 200
typedef struct { char host[64]; float z; } ZoomRec;
static ZoomRec g_zoom[ZOOM_MAX];
static int g_zoomN, g_zoomLoaded;
static wchar_t g_zoomFile[MAX_PATH];

static void zoom_load(void) {
    if (g_zoomLoaded) return;
    g_zoomLoaded = 1;
    swprintf(g_zoomFile, MAX_PATH, L"%ls\\zoom.txt", g_dir);
    wchar_t *text = read_text(g_zoomFile);
    for (wchar_t *p = text; p && *p && g_zoomN < ZOOM_MAX;) {
        wchar_t *end = p + wcscspn(p, L"\r\n"), *tab = wmemchr(p, L'\t', (size_t)(end - p));
        if (tab) {
            *tab = 0; *end = 0;
            double z = wcstod(tab + 1, NULL);
            if (z >= 0.25 && z <= 5.0 && wcslen(p) < 64) {
                for (int i = 0; p[i]; i++) g_zoom[g_zoomN].host[i] = (char)p[i], g_zoom[g_zoomN].host[i + 1] = 0;
                g_zoom[g_zoomN++].z = (float)z;
            }
        }
        p = end + 1; p += wcsspn(p, L"\r\n");
    }
    free(text);
}
static void zoom_save(void) {
    Buf b = { 0 };
    for (int i = 0; i < g_zoomN; i++) {
        wchar_t line[100];
        swprintf(line, 100, L"%hs\t%.2f\n", g_zoom[i].host, g_zoom[i].z);
        put(&b, line);
    }
    write_text(g_zoomFile, b.p ? b.p : L"", 0);
    free(b.p);
}
static double zoom_for(const char *host) {
    zoom_load();
    for (int i = 0; i < g_zoomN; i++) if (!strcmp(g_zoom[i].host, host)) return g_zoom[i].z;
    return 1.0;
}
static void zoom_remember(const char *host, double z) {
    if (g_incog || !host[0] || strlen(host) >= 64) return;
    zoom_load();
    int at = -1;
    for (int i = 0; i < g_zoomN; i++) if (!strcmp(g_zoom[i].host, host)) { at = i; break; }
    int back = z > 0.99 && z < 1.01;
    if (back) {
        if (at < 0) return;
        memmove(&g_zoom[at], &g_zoom[at + 1], sizeof *g_zoom * (size_t)(g_zoomN - at - 1)); g_zoomN--;
    } else {
        if (at < 0) {
            if (g_zoomN == ZOOM_MAX) { memmove(&g_zoom[0], &g_zoom[1], sizeof *g_zoom * (ZOOM_MAX - 1)); g_zoomN--; }
            at = g_zoomN++;
            strcpy(g_zoom[at].host, host);
        } else if (fabs(g_zoom[at].z - z) < 0.005) return;
        g_zoom[at].z = (float)z;
    }
    zoom_save();
}
/* a page gets the zoom of its own site: the stored one, or normal size */
static void zoom_apply(Tab *t) {
    if (!t || !t->ctl) return;
    char host[64] = "";
    if (!is_home(t->page)) host_of(t->page, host, sizeof host);
    double want = host[0] ? zoom_for(host) : 1.0, now = 1.0;
    ICoreWebView2Controller_get_ZoomFactor(t->ctl, &now);
    if (fabs(now - want) > 0.001) ICoreWebView2Controller_put_ZoomFactor(t->ctl, want);
}
static HRESULT STDMETHODCALLTYPE on_zoom(Handler *h, ICoreWebView2Controller *c, IUnknown *a) {
    Tab *t = tab_by_id(h->ctx); double f = 1.0; (void)a;
    if (!t || is_home(t->page)) return S_OK;
    char host[64];
    if (!host_of(t->page, host, sizeof host)) return S_OK;
    ICoreWebView2Controller_get_ZoomFactor(c, &f);
    zoom_remember(host, f);
    return S_OK;
}
CALLBACK_TYPE(on_zoom)
static int zoom_percent(void) {
    Tab *t = cur(); double f = 1.0;
    if (t && t->ctl) ICoreWebView2Controller_get_ZoomFactor(t->ctl, &f);
    return (int)(f * 100.0 + 0.5);
}
static void zoom_reset(void) {
    Tab *t = cur();
    if (t && t->ctl) ICoreWebView2Controller_put_ZoomFactor(t->ctl, 1.0);
}

/* ------------------------------------------------------------------ update check
 * Once a day, one small request to the GitHub releases page of this project. Only the version
 * number in the answer is looked at; nothing about the person or the PC is sent. */
static int ver_parts(const char *s, int v[3]) {
    v[0] = v[1] = v[2] = 0;
    if (*s == 'v' || *s == 'V') s++;
    return sscanf(s, "%d.%d.%d", &v[0], &v[1], &v[2]) >= 2;
}
static int ver_newer(const char *tag, const char *mine) {
    int a[3], b[3];
    if (!ver_parts(tag, a) || !ver_parts(mine, b)) return 0;
    for (int i = 0; i < 3; i++) if (a[i] != b[i]) return a[i] > b[i];
    return 0;
}
static void update_known(const char *tag) {
    char mine[24];
    WideCharToMultiByte(CP_UTF8, 0, APP_VERSION, -1, mine, sizeof mine, NULL, NULL);
    if (tag[0] && ver_newer(tag, mine)) {
        const char *n = (*tag == 'v' || *tag == 'V') ? tag + 1 : tag;
        MultiByteToWideChar(CP_UTF8, 0, n, -1, g_newVer, 24);
        g_newVer[23] = 0;
    } else g_newVer[0] = 0;
}
static DWORD WINAPI update_thread(LPVOID unused) {
    (void)unused;
    static char body[48 * 1024];
    DWORD total = 0;
    HINTERNET s = WinHttpOpen(L"Antor/" APP_VERSION, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, NULL, NULL, 0);
    if (!s) s = WinHttpOpen(L"Antor/" APP_VERSION, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, NULL, NULL, 0);
    if (!s) return 0;
    WinHttpSetTimeouts(s, 5000, 5000, 8000, 8000);
    HINTERNET c = WinHttpConnect(s, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", L"/repos/" APP_REPO L"/releases/latest", NULL, WINHTTP_NO_REFERER,
                                         WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : NULL;
    if (r && WinHttpSendRequest(r, L"Accept: application/vnd.github+json\r\n", (DWORD)-1, NULL, 0, 0, 0) && WinHttpReceiveResponse(r, NULL)) {
        DWORD code = 0, sz = sizeof code;
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &code, &sz, NULL);
        for (DWORD got = 1; code == 200 && got && total < sizeof body - 1;) {
            got = 0;
            if (!WinHttpReadData(r, body + total, (DWORD)(sizeof body - 1 - total), &got)) break;
            total += got;
        }
        body[total] = 0;
        char *k = strstr(body, "\"tag_name\"");
        if (k) {
            k = strchr(k + 10, '"');
            char *e = k ? strchr(k + 1, '"') : NULL;
            if (e && e - k - 1 < 20) {
                char tag[24];
                memcpy(tag, k + 1, (size_t)(e - k - 1)); tag[e - k - 1] = 0;
                wchar_t w[24];
                MultiByteToWideChar(CP_UTF8, 0, tag, -1, w, 24);
                ini_set(L"newver", w);
                update_known(tag);
            }
        }
    }
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    if (total) {
        FILETIME ft; ULARGE_INTEGER u;
        GetSystemTimeAsFileTime(&ft); u.LowPart = ft.dwLowDateTime; u.HighPart = ft.dwHighDateTime;
        ini_int(L"updcheck", u.QuadPart / 10000000ULL);
    }
    return 0;
}
/* called a little after start-up and then at most once a day */
static void update_check(void) {
    if (g_incog || !g_updates) return;
    FILETIME ft; ULARGE_INTEGER u;
    GetSystemTimeAsFileTime(&ft); u.LowPart = ft.dwLowDateTime; u.HighPart = ft.dwHighDateTime;
    unsigned long long now = u.QuadPart / 10000000ULL, last = (unsigned long long)GetPrivateProfileIntW(L"app", L"updcheck", 0, g_ini);
    if (last && now > last && now - last < 20 * 3600) return;
    HANDLE th = CreateThread(NULL, 0, update_thread, NULL, 0, NULL);
    if (th) CloseHandle(th);
}
static void update_load(void) {
    wchar_t w[24] = L""; char tag[24];
    g_updates = (int)GetPrivateProfileIntW(L"app", L"updates", 1, g_ini);
    GetPrivateProfileStringW(L"app", L"newver", L"", w, 24, g_ini);
    WideCharToMultiByte(CP_UTF8, 0, w, -1, tag, sizeof tag, NULL, NULL);
    update_known(tag);
}

/* ------------------------------------------------------------------ bookmark import
 * Reads the bookmarks file of Chrome, Edge or Brave (JSON) or an exported bookmarks page (HTML,
 * made by every browser). Folders are flattened and addresses already in the list are skipped. */
static const wchar_t *json_string(const wchar_t *p, wchar_t *out, size_t cap) {      /* p is after the opening quote */
    size_t n = 0;
    for (; *p && *p != L'"'; p++) {
        wchar_t c = *p;
        if (c == L'\\' && p[1]) {
            c = *++p;
            if (c == L'u') {
                unsigned v = 0;
                if (swscanf(p + 1, L"%4x", &v) == 1) { c = (wchar_t)v; p += 4; } else c = L'?';
            } else if (c == L'n' || c == L't' || c == L'r') c = L' ';
        }
        if (n + 1 < cap) out[n++] = c;
    }
    out[n] = 0;
    return *p ? p + 1 : p;
}
static void import_json(const wchar_t *text) {
    wchar_t name[300] = L"", val[URL_MAX];
    for (const wchar_t *p = text; (p = wcschr(p, L'"')) != NULL;) {
        wchar_t key[40];
        p = json_string(p + 1, key, 40);
        const wchar_t *q = p + wcsspn(p, L" \t\r\n");
        if (*q != L':') continue;                              /* it was a value, not a key */
        q += 1 + wcsspn(q + 1, L" \t\r\n");
        if (*q != L'"') continue;
        int isName = !wcscmp(key, L"name"), isUrl = !wcscmp(key, L"url");
        if (!isName && !isUrl) continue;
        p = json_string(q + 1, isName ? name : val, isName ? 300 : URL_MAX);
        if (isUrl) mark_add(val, name);
    }
}
static void html_unescape(wchar_t *s) {
    static const struct { const wchar_t *e; wchar_t c; } T[] = { { L"&amp;", L'&' }, { L"&quot;", L'"' }, { L"&#39;", L'\'' },
                                                                 { L"&lt;", L'<' }, { L"&gt;", L'>' } };
    wchar_t *o = s;
    while (*s) {
        int hit = 0;
        if (*s == L'&') for (int i = 0; i < 5 && !hit; i++) {
            size_t n = wcslen(T[i].e);
            if (!wcsncmp(s, T[i].e, n)) { *o++ = T[i].c; s += n; hit = 1; }
        }
        if (!hit) *o++ = *s++;
    }
    *o = 0;
}
static void import_html(wchar_t *text) {
    wchar_t *low = _wcsdup(text);
    if (!low) return;
    _wcslwr(low);
    for (wchar_t *a = low; (a = wcsstr(a, L"<a ")) != NULL; a += 3) {
        size_t at = (size_t)(a - low);
        wchar_t *close = wcsstr(a, L"</a>"), *gt = wcschr(a, L'>');
        wchar_t *href = wcsstr(a, L"href=");
        if (!close || !gt || !href || href > gt) continue;
        wchar_t quote = href[5];
        if (quote != L'"' && quote != L'\'') continue;
        wchar_t *end = wcschr(href + 6, quote);
        if (!end || end > gt) continue;
        size_t n = (size_t)(end - (href + 6));
        if (n == 0 || n >= URL_MAX) continue;
        wchar_t url[URL_MAX], title[300];
        wmemcpy(url, text + (href + 6 - low), n); url[n] = 0;
        size_t tn = (size_t)(close - (gt + 1));
        if (tn >= 300) tn = 299;
        wmemcpy(title, text + (gt + 1 - low), tn); title[tn] = 0;
        for (wchar_t *r = title, *w = title; ; r++) {                /* drop tags such as <b> inside the name */
            if (*r == L'<') { wchar_t *e = wcschr(r, L'>'); if (e) { r = e; continue; } }
            *w++ = *r;
            if (!*r) break;
        }
        html_unescape(url); html_unescape(title);
        (void)at;
        mark_add(url, title);
    }
    free(low);
}
static void import_file(const wchar_t *path) {
    wchar_t *text = read_text(path);
    if (!text) return;
    const wchar_t *s = text + wcsspn(text, L" \t\r\n");
    if (*s == L'{') import_json(text); else import_html(text);
    free(text);
}
static void import_bookmarks(int fromBrowsers) {
    static const wchar_t *const where[] = { L"Google\\Chrome\\User Data\\Default\\Bookmarks",
        L"Microsoft\\Edge\\User Data\\Default\\Bookmarks", L"BraveSoftware\\Brave-Browser\\User Data\\Default\\Bookmarks" };
    int before = 0, found = 0;
    marks_sync();
    before = g_markN;
    if (fromBrowsers) {
        PWSTR base = NULL;
        if (SUCCEEDED(SHGetKnownFolderPath(&FOLDERID_LocalAppData, 0, NULL, &base))) {
            for (int i = 0; i < 3; i++) {
                wchar_t p[MAX_PATH];
                swprintf(p, MAX_PATH, L"%ls\\%ls", base, where[i]);
                if (GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES) { found++; import_file(p); }
            }
            CoTaskMemFree(base);
        }
        if (!found) {
            MessageBoxW(g_wnd, L"No bookmarks of Chrome, Edge or Brave were found on this PC.\n\n"
                        L"Use \"Import from file\" with an exported bookmarks file instead.", APP_NAME, MB_OK | MB_ICONINFORMATION);
            return;
        }
    } else {
        wchar_t path[MAX_PATH] = L"";
        OPENFILENAMEW o = { sizeof o };
        o.hwndOwner = g_wnd;
        o.lpstrFilter = L"Bookmark files\0*.html;*.htm;*.json;Bookmarks\0All files\0*.*\0";
        o.lpstrFile = path; o.nMaxFile = MAX_PATH;
        o.lpstrTitle = L"Import bookmarks";
        o.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
        if (!GetOpenFileNameW(&o)) return;
        import_file(path);
    }
    int added = g_markN - before;
    if (added > 0) marks_changed();
    wchar_t msg[160];
    if (added > 0) swprintf(msg, 160, L"Imported %d bookmark%ls.", added, added == 1 ? L"" : L"s");
    else copy(msg, L"No new bookmarks were found (they may all be in your list already).", 160);
    MessageBoxW(g_wnd, msg, APP_NAME, MB_OK | MB_ICONINFORMATION);
}

