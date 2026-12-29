#include "app.h"
#include "crop.h"
#include <commdlg.h>
#include <dwmapi.h>
#include <shellscalingapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include "resource.h"

App* gApp = nullptr;

// ================================================================= window
static LRESULT CALLBACK wndProc(HWND h, UINT m, WPARAM w, LPARAM l) { if (gApp) { if (!gApp->h) gApp->h = h; return gApp->proc(m, w, l); } return DefWindowProcW(h, m, w, l); }

bool App::create(bool quick) {
    gApp = this; ql = quick; wheelMode = regGet(L"Wheel", 0); plOn = regGet(L"List", 1) != 0; shuffle = regGet(L"Shuffle", 0) != 0; rep = regGet(L"Repeat", 0) == 1; loadEq(); rng.seed((unsigned)GetTickCount64() ^ GetCurrentProcessId());
    devReady_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    WNDCLASSEXW wc = {sizeof wc}; wc.style = CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW; wc.lpfnWndProc = wndProc; wc.hInstance = GetModuleHandleW(nullptr); wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(wc.hInstance, MAKEINTRESOURCEW(IDI_APP)); wc.lpszClassName = ql ? QL_CLASS : L"Optron.Window";
    RegisterClassExW(&wc);
    HWND w = CreateWindowExW(ql ? WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE : 0, wc.lpszClassName, L"OPTRON", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 960, 640, nullptr, nullptr, wc.hInstance, nullptr);
    if (!w) return false;
    static const GUID screen = {0x2B84C20E, 0xAD23, 0x4DDF, {0x93, 0xDB, 0x05, 0xFF, 0xBD, 0x7E, 0xFC, 0xA5}}; RegisterPowerSettingNotification(w, &screen, DEVICE_NOTIFY_WINDOW_HANDLE);      // tells when the display goes off
    h = w; S = GetDpiForWindow(h) / 96.f; if (S <= 0) S = 1;
    setupWindow();
    return true;
}
void App::setupWindow() {
    MARGINS m = {0, 0, 0, 1}; DwmExtendFrameIntoClientArea(h, &m);
    BOOL dark = TRUE; DwmSetWindowAttribute(h, 20, &dark, sizeof dark);
    int square = 1; DwmSetWindowAttribute(h, 33, &square, sizeof square);      // straight corners like everything else here
    COLORREF rim = RGB(30, 48, 104); DwmSetWindowAttribute(h, 34, &rim, sizeof rim);       // a thin cobalt edge keeps dark glass apart from a dark desktop
    SetWindowPos(h, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    DragAcceptFiles(h, TRUE);
}
static HMONITOR startMonitor(HWND h, bool ql, bool shown) {
    if (ql) if (HWND f = GetForegroundWindow()) return MonitorFromWindow(f, MONITOR_DEFAULTTOPRIMARY);
    if (shown) return MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
    POINT p; GetCursorPos(&p); return MonitorFromPoint(p, MONITOR_DEFAULTTOPRIMARY);
}
void App::placeWindow(double w, double hh, bool center) {      // client size in pixels, limited to the screen
    if (full || IsZoomed(h)) return;
    HMONITOR mon = startMonitor(h, ql, shown); MONITORINFO mi = {sizeof mi}; GetMonitorInfoW(mon, &mi); RECT a = mi.rcWork; double aw = a.right - a.left, ah = a.bottom - a.top, k = ql ? .72 : .86;
    double s = std::min(1.0, std::min(aw * k / w, ah * k / hh)); w *= s; hh *= s;
    if (kind == K_VIDEO) { double q = std::max(1.0, std::max(D(360) / w, D(200) / hh)); w *= q; hh *= q; }        // small clips are enlarged, never framed with black bars
    else { w = std::max(w, (double)D(kind == K_AUDIO ? (listOpen() ? LISTW + 20 : 420) : 520)); hh = std::max(hh, (double)D(kind == K_AUDIO ? 540 : 360)); } w = std::min(w, aw * .96); hh = std::min(hh, ah * .96);
    RECT r; GetWindowRect(h, &r); double cx = (r.left + r.right) / 2.0, cy = (r.top + r.bottom) / 2.0; if (center || !shown) { cx = (a.left + a.right) / 2.0; cy = (a.top + a.bottom) / 2.0; }
    int x = (int)clampv(cx - w / 2, (double)a.left, a.right - w), y = (int)clampv(cy - hh / 2, (double)a.top, a.bottom - hh);
    SetWindowPos(h, nullptr, x, y, (int)w, (int)hh, SWP_NOZORDER | SWP_NOACTIVATE);
}
void App::showFirst(double w, double hh, bool px) {
    if (shown) return;
    placeWindow(px ? w : w * S, px ? hh : hh * S, true);
    RECT r; GetClientRect(h, &r); g.resize(r.right, r.bottom);
    shown = true; KillTimer(h, T_SHOW); dirty = true; last = nowSec(); ign = ql ? -10 : last;
    maxed = regGet(L"Max", 0) != 0; if (!ql && maxed && kind != K_AUDIO && kind != K_NONE) { ShowWindow(h, SW_SHOWMAXIMIZED); GetClientRect(h, &r); g.resize(r.right, r.bottom); if (canvasMode()) { layout(); tgt = cur = fitView(); } }
    frame();                                              // first picture is ready before the window appears
    ShowWindow(h, ql ? SW_SHOWNOACTIVATE : IsZoomed(h) ? SW_SHOWMAXIMIZED : SW_SHOW);
    if (ql) SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); else { SetForegroundWindow(h); SetFocus(h); }
    olog("window shown");
}
void App::toggleFull() {
    if (!shown) return;
    bool wasFit = fit;
    if (!full) {
        GetWindowPlacement(h, &wpl); MONITORINFO mi = {sizeof mi}; GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi);
        full = true;
        SetWindowLongW(h, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(h, ql ? HWND_TOPMOST : HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED | SWP_NOOWNERZORDER | (ql ? SWP_NOACTIVATE : 0));
    } else {
        full = false;
        SetWindowLongW(h, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE); SetWindowPlacement(h, &wpl);
        SetWindowPos(h, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | (ql ? SWP_NOACTIVATE : 0));
    }
    if (canvasMode() && wasFit) { tgt = cur = fitView(); fit = true; }
    mouseT = nowSec(); invalidate();
}
void App::detach() {                                      // Quick Look becomes an ordinary window
    if (!ql) return;
    ql = false; SetPropW(h, L"OptronDetached", (HANDLE)1); SetPropW(h, L"OptronGroup", (HANDLE)(INT_PTR)(reuseGroup(path) + 1)); KillTimer(h, T_QLEXIT);
    SetWindowLongW(h, GWL_EXSTYLE, GetWindowLongW(h, GWL_EXSTYLE) & ~(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE)); SetWindowPos(h, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_FRAMECHANGED);
    ComPtr<ITaskbarList> tb; if (SUCCEEDED(CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_ALL, IID_PPV_ARGS(tb.GetAddressOf()))) && SUCCEEDED(tb->HrInit())) tb->AddTab(h);
    SetForegroundWindow(h); SetFocus(h); mediaState(); if (kind == K_AUDIO && !listBusy) folderReady(); invalidate();
}
void App::hideQl() {                                      // stay warm for a minute so the next preview is instant, then leave
    if (full) toggleFull();
    shown = false; ShowWindow(h, SW_HIDE); olog("quick look: hidden"); closeDoc(); cache.clear(); cacheOrder.clear(); tx.trim(); SetTimer(h, T_QLEXIT, 45000, nullptr);
    if (md.alive()) md.stop();
    mediaState();
}

// ================================================================= opening files
void App::closeDoc() {
    gen++; pic.reset(); vec.reset(); vecPreview.reset(); pst.clear(); raster_.clear(); failed = askPw = card = false; lay.clear(); selClear(); endFind(); rot = 0; lum = -1; animDue = 0; loupe = false; page = 0; vidOk = false; sized = false; scrub = false; scrubT = -1; menuOn = false; confirmDel = false; prevTex.reset(); prevFade = 0; cardTex.reset(); loading = false; fr.on = fr.busy = fr.pan = false; fr.grab = 0;
}
void App::open(const wstring& p0, bool keep, bool running) {      // running: the player has gone on to this file by itself
    wchar_t fp[4096]; wstring p = p0; bool url = p.find(L"://") != wstring::npos; if (!url && GetFullPathNameW(p0.c_str(), 4096, fp, nullptr)) p = fp;
    if (!url && !ql) { DWORD at = GetFileAttributesW(p.c_str()); if (at != INVALID_FILE_ATTRIBUTES && (at & FILE_ATTRIBUTE_DIRECTORY)) { wstring q = firstIn(p); if (!q.empty()) p = q; } }
    bool wasMedia = kind == K_VIDEO || kind == K_AUDIO; if (wasMedia && md.alive()) md.saveResume();
    PicPtr oldPic = pic; RectF oldR = pic && !lay.empty() ? pageRect(0, cur) : RectF(); int oldRot = rot;
    Kind k = url ? K_VIDEO : kindOf(p);
    bool media = k == K_VIDEO || k == K_AUDIO;
    if (wasMedia && !media && md.alive()) md.stop();
    // keep showing the old picture until the new one is decoded
    if (oldPic && oldPic->texScale == 1 && !media) { prevTex = oldPic->tex; prevRect = oldR; prevRot = oldRot; prevOpt = ImgOpt(); prevOpt.alpha = oldPic->alpha; prevOpt.draft = true; prevOpt.checkPx = D(9); prevOpt.ox = oldR.x; prevOpt.oy = oldR.y; if (oldPic->light) { prevOpt.checkA = .17f; prevOpt.checkB = .21f; } }
    GTex pt = prevTex; RectF pr = prevRect; int prr = prevRot; ImgOpt po = prevOpt; bool art = kind == K_AUDIO && k == K_AUDIO && vidOk;
    closeDoc(); if (art) vidOk = true;              // the old cover stays until the next track shows its own
    if (pt) { prevTex = pt; prevRect = pr; prevRot = prr; prevOpt = po; prevFade = 1; }
    path = p; kind = k; if (!ql) SetPropW(h, L"OptronGroup", (HANDLE)(INT_PTR)(reuseGroup(p) + 1)); loading = true; openT = nowSec(); skipDir = 0; pw.clear(); pwBad = false; fit = true; if (!media) mediaState();
    SetWindowTextW(h, (nameOf(p) + (ql ? L"" : L" – OPTRON")).c_str());
    if (!keep) { if (url) { list.clear(); idx = -1; listBusy = false; } else scanFolder(); }
    olog("open kind=%d %ls", k, nameOf(p).c_str());
    if (!fileExists(p) && !url) { card = false; fail(T(W_not_found)); return; }
    switch (k) { case K_IMAGE: openPicture(); break; case K_VECTOR: openVectorDoc(); break; case K_VIDEO: case K_AUDIO: openMedia(running); break; default: openUnknown(); }
    if (!shown) SetTimer(h, T_SHOW, 220, nullptr);
    invalidate();
}
void App::openPicture() {
    PicPtr c; if (page == 0 && cached(path, c)) { Loaded* l = new Loaded{gen, path, c, {}, false}; picReady(l); delete l; return; }
    int G = gen, pg = page; wstring p = path; HWND w = h; Gfx* gg = &g; HANDLE rdy = devReady_; load_.clear();
    load_.post([=, this] {
        LoadOpt o; o.page = pg; o.cancelled = [=, this] { WaitForSingleObject(rdy, INFINITE); return gen != G; };
        Loaded* l = new Loaded{G, p, loadPicture(p, gg, o), {}, false}; PostMessageW(w, WM_PIC, 0, (LPARAM)l);
    });
}
void App::openVectorDoc() {
    int G = gen; wstring p = path; HWND w = h; string q = narrow(pw); load_.clear();
    load_.post([=, this] { Loaded* l = new Loaded{G, p, nullptr, openVector(p, q, [=, this] { return gen != G; }), false}; PostMessageW(w, WM_VEC, 0, (LPARAM)l); });
}
bool App::ensureDevice() {
    if (g.dev) return true;
    if (!g.create(h)) return false;
    tx.create(&g); SetEvent(devReady_); olog("device ready");
    return true;
}
void App::openMedia(bool running) {
    if (!ensureDevice()) return;
    bool first = !md.alive(); if (!md.create(&g, h, WM_MPVEV, WM_MPVFR)) { fail(T(W_no_media)); return; }
    if (first) md.setVol(regGet(L"Volume", 100)); applyLoop(); md.setEq(kind == K_AUDIO && eqOn, eqG, false); if (!running) md.load(path);
}
void App::openUnknown() {                                 // not a known type: text, then the picture decoders, then a file card
    if (isTextFile(path)) { int G = gen; wstring p = path; HWND w = h; load_.clear(); load_.post([=] { Loaded* l = new Loaded{G, p, nullptr, {}, false}; Bytes d; if (readFile(p, d, 600000)) l->vec.src = openText(d); l->vec.err = l->vec.src ? VE_NONE : VE_FAIL; PostMessageW(w, WM_VEC, 0, (LPARAM)l); }); return; }
    int G = gen; wstring p = path; HWND w = h; Gfx* gg = &g; HANDLE rdy = devReady_; load_.clear(); bool small = fileSize(path) < (64 << 20) && !(GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_DIRECTORY);
    static const wchar_t* no[] = {L"txt", L"doc", L"docx", L"xls", L"xlsx", L"ppt", L"pptx", L"zip", L"rar", L"7z", L"exe", L"dll", L"msi", L"lnk", L"json", L"xml", L"html", L"htm", L"css", L"js", L"ini", L"log", L"md", L"csv", L"iso", L"ttf", L"otf"};
    wstring e = extOf(path); for (auto x : no) if (e == x) small = false;
    load_.post([=, this] { LoadOpt o; o.cancelled = [=, this] { WaitForSingleObject(rdy, INFINITE); return gen != G; }; Loaded* l = new Loaded{G, p, small ? loadPicture(p, gg, o) : nullptr, {}, false}; PostMessageW(w, WM_PIC, 0, (LPARAM)l); });
}
void App::contentReady(double w, double hh, bool px) {
    loading = false; layout();
    if (!shown) { showFirst(w, hh, px); }
    else if (provisional && !full && !IsZoomed(h)) placeWindow(px ? w : w * S, px ? hh : hh * S, true);
    else if (ql) { if (!full) placeWindow(px ? w : w * S, px ? hh : hh * S, true); }
    provisional = false; tgt = cur = fitView(); fit = true; invalidate();
}
void App::picReady(Loaded* l) {
    if (l->preload) { if (l->pic) putCache(l->path, l->pic); return; }
    if (l->gen != gen) return;
    if (!l->pic) {
        if (kind == K_NONE) { loading = false; drawCard(); return; }
        // a picture the program cannot decode: Explorer may have its own codec
        Bytes b; int w, hh; if (shellThumb(path, 2048, b, w, hh, false)) { auto p = std::make_shared<Picture>(); p->w = w; p->h = hh; p->alpha = false; p->tex = g.makeMipped(w, hh, b.data(), w * 4); p->format = T(W_thumb); p->info.push_back({T(W_dims), ltr(fmt(L"%d × %d", w, hh))}); l->pic = p; }
        else { fail(T(W_broken)); return; }
    }
    if (kind == K_NONE) kind = K_IMAGE;
    pic = l->pic; page = pic->page; if (!pic->anim && page == 0) putCache(path, pic);
    if (pic->anim || ql) prevFade = 0;
    contentReady(pic->w, pic->h, true); preload();
    if (prevFade > 0 && (!prevTex || pic->alpha || prevOpt.alpha)) { prevFade = 0; prevTex.reset(); }
}
void App::vecReady(Loaded* l) {
    if (l->gen != gen) return;
    prevFade = 0; prevTex.reset(); vecErr = l->vec.err;
    if (!l->vec.src) {
        if (vecErr == VE_PASSWORD) { loading = false; askPw = true; pwBad = !pw.empty(); pw.clear(); if (!shown) showFirst(760, 520, false); if (ql) { SetWindowLongW(h, GWL_EXSTYLE, GetWindowLongW(h, GWL_EXSTYLE) & ~WS_EX_NOACTIVATE); SetForegroundWindow(h); } invalidate(); return; }
        if (l->vec.preview) { LoadOpt o; if (PicPtr p = pictureFromMemory(l->vec.preview->data(), l->vec.preview->size(), l->vec.previewExt.c_str(), &g, o)) { p->format = T(W_built_in); pic = p; contentReady(pic->w, pic->h, true); toast(T(W_built_in_shown), I_INFO); return; } }
        fail(vecErr == VE_ENGINE ? T(W_no_engine) : T(W_broken_version)); return;
    }
    askPw = false; vec = l->vec.src; pst.assign(vec->pages.size(), PageState()); kind = K_VECTOR; lum = -1;
    double w = vec->pages[0].w, hh = vec->pages[0].h;
    if (multi()) { hh = std::min(hh, w * 1.25); w *= 1.12; } else if (!vec->paper) { double k = std::max(1.0, 520 / std::max(w, hh)); w *= k; hh *= k; } else { double k = std::max(1.35, 780 / std::max(w, hh)); w = (w * k + 52) / 1.35; hh = (hh * k + BAR + 26) / 1.35; }
    contentReady(w * 1.35, hh * 1.35, false);
}
void App::fail(const wstring& why) { loading = false; failed = true; failText = why; prevFade = 0; prevTex.reset(); if (!shown) { if (kind == K_AUDIO) audioReady(); else showFirst(640, 420, false); } invalidate(); }
void App::drawCard() {                                    // file card: Explorer's thumbnail or icon plus facts
    card = true; Bytes b; int w = 0, hh = 0;
    if (shellThumb(path, (int)D(200), b, w, hh, true)) cardTex = g.makeMipped(w, hh, b.data(), w * 4);
    SHFILEINFOW fi = {}; if (SHGetFileInfoW(path.c_str(), 0, &fi, sizeof fi, SHGFI_TYPENAME)) cardType = fi.szTypeName;
    WIN32_FILE_ATTRIBUTE_DATA fa; if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa)) cardTime = fa.ftLastWriteTime;
    if (!shown) showFirst(560, 420, false); else if (ql && !full) placeWindow(D(560), D(420), true);
    invalidate();
}
void App::reload() { if (!path.empty()) { cache.erase(path); wstring p = path; open(p, true); } }

// ================================================================= folder
struct FolderMsg { int gen; std::vector<wstring> files; wstring dir; int fam; };
void App::scanFolder() {
    wstring d = dirOf(path); int fam = family(kind);
    if (d == listDir && fam == listFam && !list.empty()) { for (size_t i = 0; i < list.size(); i++) if (!_wcsicmp(list[i].c_str(), path.c_str())) { idx = (int)i; return; } }
    list.clear(); idx = -1; listDir = d; listFam = fam; listBusy = fam != 0; int G = ++listGen; if (!fam) return;
    HWND w = h; misc_.post([=] { FolderMsg* m = new FolderMsg{G, listFolder(d, fam), d, fam}; PostMessageW(w, WM_FOLDER, 0, (LPARAM)m); });
}
bool App::cached(const wstring& p, PicPtr& o) { auto i = cache.find(p); if (i == cache.end()) return false; o = i->second; return true; }
void App::putCache(const wstring& p, PicPtr x) {
    if (!x || x->anim || x->px) return;
    cache[p] = x; cacheOrder.erase(std::remove(cacheOrder.begin(), cacheOrder.end(), p), cacheOrder.end()); cacheOrder.push_back(p);
    size_t sum = 0; for (auto& c : cache) sum += c.second->bytes;
    while (cacheOrder.size() > 1 && (cacheOrder.size() > 3 || sum > (size_t(400) << 20))) { auto it = cache.find(cacheOrder[0]); if (it != cache.end()) { sum -= it->second->bytes; cache.erase(it); } cacheOrder.erase(cacheOrder.begin()); }
}
void App::preload() {
    if (kind != K_IMAGE || idx < 0 || ql) return;
    pre_.clear(); int n = (int)list.size(); HWND w = h; Gfx* gg = &g;
    for (int d : {dirn, -dirn}) {
        int i = idx + d; if (i < 0 || i >= n) continue;
        wstring p = list[i]; PicPtr c; if (kindByExt(p) != K_IMAGE || cached(p, c) || fileSize(p) > (90 << 20)) continue;
        int G = gen; pre_.post([=, this] { if (gen != G) return; LoadOpt o; o.cancelled = [=, this] { return gen != G; }; Loaded* l = new Loaded{G, p, loadPicture(p, gg, o), {}, true}; PostMessageW(w, WM_PIC, 0, (LPARAM)l); });
        if (d == dirn && fileSize(p) > (30 << 20)) break;
    }
}
void App::goTo(int i) { if (i < 0 || i >= (int)list.size() || i == idx) return; dirn = i > idx ? 1 : -1; idx = i; wstring p = list[i]; open(p, true); }
void App::go(int d) {
    if (list.size() < 2 || idx < 0) return;
    int i = nextIndex(d); if (i < 0) { toast(T(kind == K_AUDIO ? d > 0 ? W_last_track : W_first_track : d > 0 ? W_last_file : W_first_file)); return; }
    goTo(i); skipDir = d;
}
void App::setPage(int p) { if (!pic || pic->pages < 2) return; p = clampv(p, 0, pic->pages - 1); if (p == page) return; PicPtr o = pic; int pg = p; gen++; page = pg; loading = true; openT = nowSec(); openPicture(); toast(fmt(T(W_page_of), p + 1, o->pages)); }

// ================================================================= actions
void App::doTrash() {
    wstring p = path; int i = idx; bool media = kind == K_VIDEO || kind == K_AUDIO;
    if (media) { md.stop(); for (int k = 0; k < 20; k++) { Sleep(10); md.pump(); } }
    cache.erase(p); closeDoc();
    if (!trashFile(h, p)) { toast(T(W_delete_failed)); open(p, true); return; }
    if (i >= 0 && i < (int)list.size()) list.erase(list.begin() + i); order.clear(); plFor = -1;
    if (list.empty()) { path.clear(); kind = K_NONE; idx = -1; loading = false; SetWindowTextW(h, L"OPTRON"); toast(T(W_binned), I_TRASH); return; }
    idx = std::min(i, (int)list.size() - 1); if (idx < 0) idx = 0; wstring q = list[idx]; open(q, true); if (kind == K_AUDIO) fitList(); toast(T(W_binned), I_TRASH);
}
void App::doCopy() {
    if (vec && selA.page >= 0) { wstring s = selText(); if (!s.empty()) { copyText(h, s); toast(T(W_text_copied), I_COPY); return; } }
    if (pic && !pic->anim) {
        wstring p = path; HWND w = h; int R = rot, pg = page; misc_.post([=] { LoadOpt o; o.keepPixels = true; o.page = pg; PicPtr q = loadPicture(p, nullptr, o); if (q && q->keep) { const uint32_t* s = (const uint32_t*)q->keep->data(); int W = R & 1 ? q->h : q->w, H = R & 1 ? q->w : q->h; std::vector<uint32_t> t; if (R) { t.resize((size_t)W * H); for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { int X = R == 1 ? y : R == 2 ? q->w - 1 - x : q->w - 1 - y, Y = R == 1 ? q->h - 1 - x : R == 2 ? q->h - 1 - y : x; t[(size_t)y * W + x] = s[(size_t)Y * q->w + X]; } s = t.data(); } copyToClipboard(w, (const uint8_t*)s, W, H, p); } else copyToClipboard(w, nullptr, 0, 0, p); });
        toast(T(W_image_copied), I_COPY); return;
    }
    if (!path.empty()) { copyToClipboard(h, nullptr, 0, 0, path); toast(T(W_file_copied), I_COPY); }
}
void App::doSaveFrame() {
    if (!md.hasVideo()) return;
    wstring n = nameOf(path); size_t d = n.find_last_of(L'.'); if (d != wstring::npos) n.resize(d); wstring t = timeText(md.pos, true); std::replace(t.begin(), t.end(), L':', L'-');
    bool was = md.paused; md.setPause(true); wstring p = saveDialog(h, n + L" " + t + L".png", L"png", T(W_png_image)); if (!p.empty()) { md.saveFrame(p); toast(T(W_frame_saved), I_CAMERA); } if (!was) md.setPause(false);
}

void App::toggleSlide() {
    if (!slide && (kind != K_IMAGE || list.size() < 2)) return;
    slide = !slide; slideT = nowSec() + 4; mouseT = 0; if (slide != full) toggleFull();
    SetThreadExecutionState(slide ? ES_CONTINUOUS | ES_DISPLAY_REQUIRED : ES_CONTINUOUS); invalidate();
}
struct PrintCaps { int w, h, dx, dy; };                    // printable area and resolution
static bool printPage(HDC dc, const PrintCaps& c, const VecPtr& v, int i, const wstring& p, int pg) {
    std::vector<uint32_t> px; int w = 0, hh = 0; double q = std::min(1.0, 300.0 / c.dx), k;    // 300 dpi is plenty for a raster page
    if (v) {
        const SizeD& s = v->pages[i]; double inW = s.w / 96, inH = s.h / 96, pW = (double)c.w / c.dx, pH = (double)c.h / c.dy; if ((inW > inH) != (pW > pH)) std::swap(pW, pH);
        k = std::min(pW / inW, pH / inH); if (v->paper) k = std::min(1.0, k);           // documents keep their size, drawings fill the sheet
        double sc = k * c.dx * q / 96; w = std::max(1, (int)(s.w * sc)); hh = std::max(1, (int)(s.h * sc)); px.assign((size_t)w * hh, 0xFFFFFFFFu); v->render(i, (double)w / s.w, 0, 0, w, hh, px.data());
    } else { LoadOpt o; o.keepPixels = true; o.page = pg; PicPtr x = loadPicture(p, nullptr, o); if (!x || !x->keep) return false; w = x->w; hh = x->h; px.assign((uint32_t*)x->keep->data(), (uint32_t*)x->keep->data() + (size_t)w * hh); }
    for (auto& x : px) { uint32_t A = 255 - (x >> 24); x += A * 0x01010101u; }                 // transparent parts print as paper
    if ((w > hh) != (c.w > c.h)) { std::vector<uint32_t> t(px.size()); for (int y = 0; y < w; y++) for (int x = 0; x < hh; x++) t[(size_t)y * hh + x] = px[(size_t)(hh - 1 - x) * w + y]; px.swap(t); std::swap(w, hh); }
    double ar = (double)c.dy / c.dx; k = std::min((double)c.w / w, c.h / (hh * ar)); if (v && v->paper) k = std::min(k, 1 / q); int tw = (int)(w * k), th = (int)(hh * k * ar);
    BITMAPINFO bi = {}; bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -hh, 1, 32, BI_RGB};
    SetStretchBltMode(dc, HALFTONE); SetBrushOrgEx(dc, 0, 0, nullptr); StretchDIBits(dc, (c.w - tw) / 2, (c.h - th) / 2, tw, th, 0, 0, w, hh, px.data(), &bi, DIB_RGB_COLORS, SRCCOPY); return true;
}
void App::doPrint() {
    if (!canvasMode() || (pic && pic->anim)) return;
#ifdef OPTRON_TEST
    { HDC d = CreateCompatibleDC(nullptr); BITMAPINFO bi = {}; bi.bmiHeader = {sizeof(BITMAPINFOHEADER), 1240, -1754, 1, 32, BI_RGB}; void* bits = nullptr; HBITMAP b = CreateDIBSection(d, &bi, 0, &bits, nullptr, 0); SelectObject(d, b); memset(bits, 0xFF, 1240 * 1754 * 4);
      printPage(d, {1240, 1754, 150, 150}, vec, 0, path, page); GdiFlush(); if (FILE* f = _wfopen(L"Z:\\tmp\\print.raw", L"wb")) { fwrite(bits, 4, 1240 * 1754, f); fclose(f); } DeleteDC(d); DeleteObject(b); return; }
#endif
    int n = vec ? (int)vec->pages.size() : 1; PRINTDLGW pd = {sizeof pd}; pd.hwndOwner = h; pd.Flags = PD_RETURNDC | PD_NOSELECTION | PD_USEDEVMODECOPIESANDCOLLATE | (n > 1 ? 0 : PD_NOPAGENUMS); pd.nMinPage = pd.nFromPage = 1; pd.nMaxPage = pd.nToPage = (WORD)std::min(n, 65535); pd.nCopies = 1;
    if (!PrintDlgW(&pd) || !pd.hDC) return;
    int a = pd.Flags & PD_PAGENUMS ? std::max(1, (int)pd.nFromPage) - 1 : 0, b = pd.Flags & PD_PAGENUMS ? std::min<int>(pd.nToPage, n) : n; HDC dc = pd.hDC; VecPtr v = vec; wstring p = path; int pg = page; if (pd.hDevMode) GlobalFree(pd.hDevMode); if (pd.hDevNames) GlobalFree(pd.hDevNames);
    toast(T(W_printing));
    misc_.post([=] {
        DOCINFOW di = {sizeof di}; wstring nm = nameOf(p); di.lpszDocName = nm.c_str(); if (StartDocW(dc, &di) <= 0) { DeleteDC(dc); return; }
        PrintCaps c = {GetDeviceCaps(dc, HORZRES), GetDeviceCaps(dc, VERTRES), std::max(1, GetDeviceCaps(dc, LOGPIXELSX)), std::max(1, GetDeviceCaps(dc, LOGPIXELSY))};
        for (int i = a; i < b; i++) { if (StartPage(dc) <= 0) break; bool ok = printPage(dc, c, v, i, p, pg); EndPage(dc); if (!ok) break; }
        EndDoc(dc); DeleteDC(dc);
    });
}

// ================================================================= media
RectF App::vidRect() {                                    // picture area inside the window
    float W0 = W(), H0 = H(); if (md.vw <= 0 || md.vh <= 0) return {0, 0, W0, H0};
    double k = std::min((double)W0 / md.vw, (double)H0 / md.vh); float w = (float)round(md.vw * k), hh = (float)round(md.vh * k); if (fabs(w - W0) < 3) w = W0; if (fabs(hh - H0) < 3) hh = H0; return RectF{(W0 - w) / 2, (H0 - hh) / 2, w, hh}.snap();
}
void App::mediaState() {                                 // the screen stays on during a film; Windows learns what is playing
    bool media = (kind == K_VIDEO || kind == K_AUDIO) && md.loaded, play = media && !md.paused && !md.eof, keep = play && kind == K_VIDEO;
    if (keep != awake) { awake = keep; SetThreadExecutionState(ES_CONTINUOUS | (keep ? ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED : 0)); }
    if (media && !ql) smtc.update(h, WM_SMTC, play, kind == K_VIDEO, hasNext(-1), hasNext(1), kind == K_AUDIO ? trackTitle(path) : md.title.empty() ? nameOf(path) : md.title, md.artist); else if (!media || ql) smtc.close();
}
void App::mediaEvents() {
    unsigned f = md.pump(); if (!f) { if (md.paused || md.eof) dirty = true; return; }      // while playing, the frame timer shows the position
    dirty = true;
    if (kind != K_VIDEO && kind != K_AUDIO) return;
    if (f & Media::ME_NEXT) { for (size_t i = 0; i < list.size(); i++) if (list[i] == md.playing) { idx = (int)i; break; } open(md.playing, true, true); skipDir = 1; }
    if (f & Media::ME_ERROR) { if (skipBroken()) return; fail(T(W_bad_codec)); if (kind == K_AUDIO && listOpen() && paneW() <= 0) toast(failText); return; }
    if (f & Media::ME_LOADED) { loading = false; openT = nowSec(); badRun = 0; }
    if (md.loaded && !md.tracks.empty() && !sized) {
        bool v = md.hasVideo();
        if (v && md.vw > 0 && md.vh > 0) {
            sized = true; plWas = false; if (kind != K_VIDEO) { kind = K_VIDEO; setEq(false); }
            if (!shown) showFirst(md.vw, md.vh, true);
            else if (!full && !IsZoomed(h)) { bool pv = provisional; provisional = false; RECT r; GetWindowRect(h, &r); double a = double(r.right - r.left) * (r.bottom - r.top), q = (double)md.vw / md.vh, w = sqrt(a * q), hh = w / q; if (ql || pv || r.right - r.left < D(640)) { w = md.vw; hh = md.vh; } placeWindow(w, hh, ql || pv); }
        } else if (!v && (md.sel('a') || !md.hasArt())) {
            sized = true; if (kind != K_AUDIO) { kind = K_AUDIO; applyLoop(); if (eqOn) setEq(false); } if (!md.hasArt()) vidOk = false; audioReady(); if (!audioWait) provisional = false;
        }
    }
    if (f & (Media::ME_LOADED | Media::ME_STATE | Media::ME_TRACKS) && md.loaded) mediaState();
    if (md.loaded && kind == K_AUDIO) queueNext();
    if (f & Media::ME_EOF && !md.queued()) { int i = kind == K_AUDIO && !ql && rep != 2 ? nextIndex(1) : -1; if (i >= 0) { goTo(i); skipDir = 1; } else if (!loop) mouseT = nowSec(); }
}

// ================================================================= input
void App::poke() { mouseT = nowSec(); uiWant = true; invalidate(); }
void App::arm() {                                         // one timer for both: a whole frame at wakeT, the clock at tickT
    double n = std::min(wakeT, tickT); if (n > 1e17) { KillTimer(h, T_WAKE); return; }
    double d = n - nowSec(); if (d <= .001) (wakeT <= tickT ? dirty : tick) = true; else SetTimer(h, T_WAKE, (UINT)std::max(1.0, ceil(d * 1000)), nullptr);
}
bool App::covered() {                                     // nobody can see the window: another desktop, the screen is off, or a window lies over all of it
    if (asleep) return true;
    int c = 0; if (SUCCEEDED(DwmGetWindowAttribute(h, 14, &c, sizeof c)) && c) return true;
    RECT r, q, x; GetWindowRect(h, &r); int n = 0;
    for (HWND w = GetWindow(h, GW_HWNDPREV); w && n < 200; w = GetWindow(w, GW_HWNDPREV), n++) {
        if (!IsWindowVisible(w) || IsIconic(w) || (GetWindowLongW(w, GWL_EXSTYLE) & (WS_EX_LAYERED | WS_EX_TRANSPARENT)) || !GetWindowRect(w, &q)) continue;
        if (!IntersectRect(&x, &r, &q) || !EqualRect(&x, &r)) continue;
        c = 0; if (SUCCEEDED(DwmGetWindowAttribute(w, 14, &c, sizeof c)) && c) continue;
        HRGN g0 = CreateRectRgn(0, 0, 0, 0); int k = GetWindowRgn(w, g0); DeleteObject(g0); if (k == ERROR || k == SIMPLEREGION) return true;      // windows of other shapes may have holes
    }
    return false;
}
void App::forget() {                                      // the pictures before and after this one are decoded again when the window is used again
    for (auto i = cache.begin(); i != cache.end();) if (i->second != pic) i = cache.erase(i); else ++i;
    cacheOrder.erase(std::remove_if(cacheOrder.begin(), cacheOrder.end(), [&](const wstring& p) { return !cache.count(p); }), cacheOrder.end());
    rested = true; olog("neighbours forgotten");
}
void App::relax() {                                       // out of sight for a while: keep only what is on the screen
    forget();
    tx.trim(); tx.trim(); g.trim(); quiet = false; seen = 0; vid.reset(); vidOk = kind == K_AUDIO ? false : vidOk; vidDirty = true;
    if (g.dev) { g.ctx->ClearState(); g.ctx->Flush(); ComPtr<IDXGIDevice3> d; if (SUCCEEDED(g.dev.As(&d))) d->Trim(); }
    HeapCompact(GetProcessHeap(), 0); SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1); olog("memory given back");
}
void App::track(bool nc) { if (inside && trackNc == nc) return; inside = true; trackNc = nc; TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE | (nc ? (DWORD)TME_NONCLIENT : 0), h, 0}; TrackMouseEvent(&t); }
void App::mouseLeft(bool nc) {                             // the maximise button counts as window frame: crossing its border is not leaving the window
    POINT p; if (inside && nc != trackNc) return;
    if (GetCursorPos(&p) && WindowFromPoint(p) == h && SendMessageW(h, WM_NCHITTEST, 0, MAKELPARAM(p.x, p.y)) == (nc ? HTCLIENT : HTMAXBUTTON)) { ScreenToClient(h, &p); mouseMove((float)p.x, (float)p.y, !nc); return; }
    inside = false; if (GetCapture() == h) return;           // something is being dragged past the edge: its place still counts
    mx = my = -1; mouseT = std::min(mouseT, nowSec() - 1.8); invalidate();
}
void App::mouseMove(float x, float y, bool nc) {
    bool was = inside; track(nc); if (x == mx && y == my && was) return;
    float ox = mx, oy = my; mx = x; my = y;
    if (curHidden) curHidden = false;
    if (loupe) { double z = cur.z; tgt.x = W() / 2 - (mx - loupeBack.x) / loupeBack.z * z; tgt.y = H() / 2 - (my - loupeBack.y) / loupeBack.z * z; double kx = (mx - loupeBack.x) / loupeBack.z, ky = (my - loupeBack.y) / loupeBack.z; tgt.x = mx - kx * tgt.z; tgt.y = my - ky * tgt.z; clampView(tgt); cur.x = tgt.x; cur.y = tgt.y; invalidate(); return; }
    if (fr.pan) { fit = false; scrollBy(x - ox, y - oy, false); poke(); return; }
    if (fr.grab) { if (fr.moved || fabsf(x - fr.px) + fabsf(y - fr.py) > D(3)) { fr.moved = true; cropDrag(); } poke(); return; }
    if (selecting) { Pos p = posAt(x, y, 2); if (p.page >= 0) selB = p; if (y < D(40)) scrollBy(0, D(24)); if (y > H() - D(40)) scrollBy(0, -D(24)); poke(); return; }
    if (drag.on) {
        if (!drag.moved && fabsf(x - drag.x0) + fabsf(y - drag.y0) > D(4)) { drag.moved = true; KillTimer(h, T_HOLD); if (drag.win) { drag.on = false; lb = false; ReleaseCapture(); if (!full) { SendMessageW(h, WM_NCLBUTTONDOWN, HTCAPTION, 0); } return; } }
        if (drag.moved && !drag.win) { fit = false; tgt.x += x - ox; tgt.y += y - oy; clampView(tgt); cur.x = tgt.x; cur.y = tgt.y; cur.z = tgt.z; invalidate(); }
    }
    poke();
}
void App::lbDown(float x, float y) {
    mx = x; my = y; lb = true; evDown = true; SetCapture(h); poke();
    bool ui = false; for (auto& b : blocks) if (b.has(x, y)) ui = true;
    if (menuOn || confirmDel || askPw || helpOn || ui) return;
    if (fr.on && (y >= D(CAPH) || cropAt(x, y) != 32)) { cropGrab(x, y); return; }
    if (slide) { toggleSlide(); return; }
    if (!canvasMode() && kind == K_NONE && !card && !failed) return;                    // start screen
    wstring uri; int dest; int p; double a, b;
    if (vec && screenToPage(x, y, p, a, b) && vec->linkAt(p, a, b, uri, dest)) return;     // handled on release
    if (vec && vec->hasText() && y >= D(48)) { Pos q = posAt(x, y, 1); if (q.page >= 0) { selecting = true; selA = selB = q; return; } if (selA.page >= 0) { selClear(); } }
    drag = {}; drag.on = true; drag.x0 = x; drag.y0 = y; drag.t = nowSec(); drag.win = !canPan() || y < D(48);
    if (pic && !pic->anim && !fr.on && fit && tgt.z < 0.98) SetTimer(h, T_HOLD, 230, nullptr);       // press and hold: look at 100 %
}
void App::lbUp(float x, float y) {
    bool wasDrag = drag.on, moved = drag.moved; lb = false; evUp = true; drag.on = false; KillTimer(h, T_HOLD); if (GetCapture() == h) ReleaseCapture();
    if (fr.grab) { fr.grab = 0; poke(); return; }
    if (loupe) { loupe = false; tgt = loupeBack; fit = loupeFit; invalidate(); return; }
    if (selecting) { selecting = false; if (selA.page == selB.page && selA.ch == selB.ch) selClear(); invalidate(); return; }
    bool ui = false; for (auto& b : blocks) if (b.has(x, y)) ui = true;
    if (!ui && !menuOn && vec && !wasDrag) { int p, dest; double a, b; wstring uri; if (screenToPage(x, y, p, a, b) && vec->linkAt(p, a, b, uri, dest)) { if (dest >= 0) toPage(dest); else if (!uri.compare(0, 4, L"http") || !uri.compare(0, 7, L"mailto:")) ShellExecuteW(h, L"open", uri.c_str(), nullptr, nullptr, SW_SHOWNORMAL); } }
    if (wasDrag && !moved && !ui && kind == K_VIDEO && md.loaded && nowSec() - drag.t < 0.4) SetTimer(h, T_CLICK, 230, nullptr);
    poke();
}
void App::dbl(float x, float y) {
    KillTimer(h, T_CLICK); KillTimer(h, T_HOLD); if (eqBand(x, y) >= 0 && kind == K_AUDIO && !menuOn && !confirmDel) { eqG[eqBand(x, y)] = 0; setEq(true); return; } for (auto& b : blocks) if (b.has(x, y)) { lb = true; evDown = true; SetCapture(h); poke(); return; }
    if (menuOn || confirmDel || askPw || (kind == K_NONE && !card)) return;
    if (fr.on && y >= D(CAPH)) {
        if (cropAt(x, y) < 16) { lbDown(x, y); return; }          // two quick pulls at a handle are not a double click
        if (!fr.busy) { fr.x = fr.y = 0; fr.w = cw; fr.h = ch; if (fr.ratio) cropRatio(fr.ratio); else cropSettle(false); } return;      // the whole picture again
    }
    if (y < D(48) && !full && !ql) { ShowWindow(h, IsZoomed(h) ? SW_RESTORE : SW_MAXIMIZE); return; }
    if (vec && vec->hasText()) { Pos q = posAt(x, y, 0); if (q.page >= 0) { int a, b; vec->wordAt(q.page, q.ch, a, b); selA = {q.page, a}; selB = {q.page, b}; invalidate(); return; } }
    toggleFull();
}
void App::wheel(float n, bool ctrl, bool shift, bool horiz) {
    poke(); if (menuOn || confirmDel || askPw) return;
    if (kind == K_VIDEO || kind == K_AUDIO) { if (!musicWheel(n, horiz) && md.loaded) changeVol(md.vol + n * 5); return; }
    if (!canvasMode()) return;
    if (fr.on) { if (!horiz && !fr.busy) { zoomAt(exp(n * 0.22), mx, my); if (fr.grab && fr.moved) { cur = tgt; cropDrag(); } } return; }
    if (multi() && !ctrl) { if (horiz || shift) scrollBy((horiz ? -n : n) * D(90), 0); else scrollBy(0, n * D(110)); return; }
    if (horiz) { if (canPan()) scrollBy(-n * D(90), 0); return; }
    if (wheelMode == 1 && !ctrl && kind == K_IMAGE) { wheelAcc += (int)(n * 120); if (abs(wheelAcc) >= 120) { go(wheelAcc > 0 ? -1 : 1); wheelAcc = 0; } return; }
    if (wheelMode == 0 || ctrl || kind == K_VECTOR) zoomAt(exp(n * 0.22), mx, my);
}
void App::chr(wchar_t c) {
    wstring* s = askPw ? &pw : finding ? &findText : nullptr; if (!s) return;
    if (c == 8) { if (!s->empty()) s->pop_back(); } else if (c >= 32 && c != 127) { if (s->size() < 200) *s += c; } else return;
    if (finding && !findText.empty()) { findPos = Pos(); findLen = 0; findNext(0); } else if (finding) { findId++; findBusy = false; findPos = Pos(); findLen = 0; }
    pwBad = false; invalidate();
}
void App::pasteText() {
    wstring t; if (OpenClipboard(h)) { if (HANDLE d = GetClipboardData(CF_UNICODETEXT)) { if (auto* s = (const wchar_t*)GlobalLock(d)) t = s; GlobalUnlock(d); } CloseClipboard(); }
    for (wchar_t c : t) if (c >= 32) chr(c); else if (c == '\r' || c == '\n') break;
}
void App::key(WPARAM k, bool ctrl, bool shift, bool alt) {
    bool media = kind == K_VIDEO || kind == K_AUDIO;
    invalidate();
    if (confirmDel) { if (k == VK_RETURN) { confirmDel = false; doTrash(); } else if (k == VK_ESCAPE) confirmDel = false; return; }
    if (menuOn) { if (k == VK_ESCAPE) { if (menuPage != menuRoot) goMenu(menuPage == 5 ? 4 : menuRoot); else menuOn = false; } else if (k == VK_UP || k == VK_DOWN) { int n = (int)menu.size(), d = k == VK_UP ? n - 1 : 1; for (int i = 0; i < n; i++) { menuSel = menuSel < 0 ? (d == 1 ? 0 : n - 1) : (menuSel + d) % n; if (!menu[menuSel].sep && !menu[menuSel].dis) break; } } else if (k == VK_RETURN && menuSel >= 0) runMenu(menu[menuSel].id); return; }
    if (askPw) { if (k == VK_RETURN && !pw.empty()) { askPw = false; loading = true; openT = nowSec(); openVectorDoc(); } else if (k == VK_ESCAPE) DestroyWindow(h); else if (ctrl && k == 'V') pasteText(); return; }
    if (finding) { if (k == VK_ESCAPE) { endFind(); return; } if (k == VK_RETURN || k == VK_F3) { findNext(shift ? -1 : 1); return; } if (ctrl && k == 'V') { pasteText(); return; } if (ctrl && k == 'F') { findText.clear(); findId++; findBusy = false; findPos = Pos(); findLen = 0; return; } if (!ctrl && k != VK_PRIOR && k != VK_NEXT && k != VK_UP && k != VK_DOWN) return; }
    if (helpOn) { helpOn = false; if (k == VK_ESCAPE || k == VK_F1) return; }
    if (fr.on) { cropKey(k, ctrl, shift); return; }
    if (rtl() && !media && (k == VK_LEFT || k == VK_RIGHT)) k = k == VK_LEFT ? VK_RIGHT : VK_LEFT;      // there the next one is on the left
    if (slide) { if (k == VK_LEFT || k == VK_RIGHT || k == VK_SPACE) { slideT = nowSec() + 4; go(k == VK_LEFT ? -1 : 1); } else toggleSlide(); return; }
    if (k == VK_ESCAPE) { if (full) toggleFull(); else if (ql) hideQl(); else DestroyWindow(h); return; }
    if (ctrl) switch (k) {
        case 'O': { wstring p = openDialog(h, dirOf(path)); if (!p.empty()) open(p); return; }
        case 'W': case 'Q': DestroyWindow(h); return;
        case 'C': doCopy(); return;
        case 'V': { wstring p = clipboardPath(h); if (!p.empty()) open(p); return; }
        case 'F': if (vec && vec->hasText()) { finding = true; poke(); } return;
        case 'A': if (vec && vec->hasText()) { selA = {0, 0}; int n = (int)vec->pages.size() - 1; selB = {n, vec->charCount(n)}; } return;
        case 'S': if (media) doSaveFrame(); return;
        case 'P': doPrint(); return;
        case VK_OEM_PLUS: case VK_ADD: zoomAt(1.25, W() / 2, H() / 2); return; case VK_OEM_MINUS: case VK_SUBTRACT: zoomAt(0.8, W() / 2, H() / 2); return; case '0': case VK_NUMPAD0: doFit(); return; case '1': case VK_NUMPAD1: setZoom(1); return;
        case VK_LEFT: if (media) md.seekBy(-30); else go(-1); return; case VK_RIGHT: if (media) md.seekBy(30); else go(1); return;
        case VK_HOME: if (vec) toPage(0); return; case VK_END: if (vec) toPage((int)lay.size() - 1); return;
        default: return;
    }
    switch (k) {
        case VK_F11: case 'F': toggleFull(); return; case VK_RETURN: toggleFull(); return;
        case 'I': infoOn = !infoOn; poke(); return; case VK_F1: case VK_OEM_2: helpOn = true; return; case VK_F5: toggleSlide(); return;
        case VK_DELETE: if (!path.empty() && !ql && path.find(L"://") == wstring::npos) confirmDel = true; return;
    }
    if (media) {
        switch (k) {
            case VK_SPACE: case 'K': case VK_MEDIA_PLAY_PAUSE: md.playPause(); poke(); return;
            case VK_LEFT: md.seekBy(shift ? -1 : -5); poke(); return; case VK_RIGHT: md.seekBy(shift ? 1 : 5); poke(); return;
            case VK_UP: if (md.loaded) changeVol(md.vol + 5); return; case VK_DOWN: if (md.loaded) changeVol(md.vol - 5); return;
            case 'E': if (kind == K_AUDIO && !ql) toggleEqView(); return; case 'T': if (kind == K_AUDIO && !ql) toggleList(); return;
            case 'M': md.setMute(!md.mute); toast(md.mute ? T(W_muted) : T(W_unmuted), md.mute ? I_VOL0 : I_VOL2); return;
            case VK_PRIOR: case VK_MEDIA_PREV_TRACK: case 'P': go(-1); return; case VK_NEXT: case VK_MEDIA_NEXT_TRACK: case 'N': go(1); return;
            case VK_HOME: md.seekTo(0, true); return; case VK_END: md.seekTo(md.dur, true); return;
            case VK_OEM_PERIOD: md.step(1); return; case VK_OEM_COMMA: md.step(-1); return;
            case VK_OEM_6: md.setSpeed(md.speed + .25); toast(decimal(fmt(T(W_speed_x), md.speed)), I_SPEED); return; case VK_OEM_4: md.setSpeed(md.speed - .25); toast(decimal(fmt(T(W_speed_x), md.speed)), I_SPEED); return;
            case 'L': toggleLoop(); return;
            case 'S': case 'A': { char t = k == 'S' ? 's' : 'a'; std::vector<int> ids; int c = 0; for (auto& x : md.tracks) if (x.type == t) { ids.push_back(x.id); if (x.selected) c = x.id; } if (ids.empty()) return; if (t == 's') ids.insert(ids.begin(), 0); size_t i = 0; while (i < ids.size() && ids[i] != c) i++; int n = ids[(i + 1) % ids.size()]; md.setTrack(t, n); wstring nm; for (auto& x : md.tracks) if (x.type == t && x.id == n) nm = !x.title.empty() ? x.title : !x.lang.empty() ? x.lang : fmt(L"%d", n); toast(n ? nm : T(W_subs_off), t == 's' ? I_SUBS : I_TRACK); return; }
        }
        return;
    }
    if (!canvasMode()) { if (k == VK_LEFT) go(-1); if (k == VK_RIGHT) go(1); if (kind == K_NONE && k == VK_SPACE && ql) hideQl(); return; }
    bool mp = multi(), tp = pic && pic->pages > 1;
    switch (k) {
        case VK_LEFT: case VK_BACK: if (mp) toPage(pageAtCenter() - 1); else go(-1); return;
        case VK_RIGHT: if (mp) toPage(pageAtCenter() + 1); else go(1); return;
        case VK_SPACE: if (mp) scrollBy(0, shift ? H() * .85 : -H() * .85); else go(shift ? -1 : 1); return;
        case VK_PRIOR: if (tp) setPage(page - 1); else if (mp) scrollBy(0, H() * .85); else go(-1); return;
        case VK_NEXT: if (tp) setPage(page + 1); else if (mp) scrollBy(0, -H() * .85); else go(1); return;
        case VK_UP: if (canPan()) scrollBy(0, D(90)); return; case VK_DOWN: if (canPan()) scrollBy(0, -D(90)); return;
        case VK_HOME: if (mp) toPage(0); else goTo(0); return; case VK_END: if (mp) toPage((int)lay.size() - 1); else goTo((int)list.size() - 1); return;
        case VK_OEM_PLUS: case VK_ADD: zoomAt(1.25, W() / 2, H() / 2); return; case VK_OEM_MINUS: case VK_SUBTRACT: zoomAt(0.8, W() / 2, H() / 2); return;
        case '0': case VK_NUMPAD0: case 'B': doFit(); return; case '1': case VK_NUMPAD1: case 'A': setZoom(1); return; case '2': case VK_NUMPAD2: setZoom(2); return;
        case 'R': rotate(shift ? -1 : 1); return; case 'L': rotate(-1); return; case 'C': startCrop(); return;
    }
}

LRESULT App::proc(UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_NCCALCSIZE:
        if (w) {
            if (IsZoomed(h) && !full) {                   // a maximised window hangs over the screen edge by the frame width
                NCCALCSIZE_PARAMS* p = (NCCALCSIZE_PARAMS*)l; int d = GetDpiForWindow(h), fx = GetSystemMetricsForDpi(SM_CXFRAME, d) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, d), fy = GetSystemMetricsForDpi(SM_CYFRAME, d) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, d);
                p->rgrc[0].left += fx; p->rgrc[0].right -= fx; p->rgrc[0].top += fy; p->rgrc[0].bottom -= fy;
                APPBARDATA ab = {sizeof ab}; if (SHAppBarMessage(ABM_GETSTATE, &ab) & ABS_AUTOHIDE) p->rgrc[0].bottom -= 2;
            }
            return 0;
        }
        break;
    case WM_NCACTIVATE: if (!w) SetTimer(h, T_REST, 60000, nullptr); else { KillTimer(h, T_REST); if (rested) { rested = false; preload(); } } invalidate(); return DefWindowProcW(h, m, w, -1);
    case WM_NCPAINT: if (full) return 0; break;
    case WM_ERASEBKGND: return 1;
    case WM_NCHITTEST: {
        POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)}, q = p; ScreenToClient(h, &q); int cap = capAt((float)q.x, (float)q.y); LRESULT in = cap == 2 && !full && !ql ? HTMAXBUTTON : HTCLIENT;
        if (full || IsZoomed(h)) return in;
        RECT r; GetWindowRect(h, &r); int b = (int)D(cap ? 4 : 6), c = (int)D(cap ? 6 : 12);                     // a thinner edge next to the window buttons
        bool L = p.x < r.left + b, R = p.x >= r.right - b, T = p.y < r.top + b, B = p.y >= r.bottom - b, cl = p.x < r.left + c, cr = p.x >= r.right - c, ct = p.y < r.top + c, cb = p.y >= r.bottom - c;
        if ((T && cl) || (L && ct)) return HTTOPLEFT; if ((T && cr) || (R && ct)) return HTTOPRIGHT; if ((B && cl) || (L && cb)) return HTBOTTOMLEFT; if ((B && cr) || (R && cb)) return HTBOTTOMRIGHT;
        return L ? HTLEFT : R ? HTRIGHT : T ? HTTOP : B ? HTBOTTOM : in; }
    case WM_GETMINMAXINFO: { MINMAXINFO* i = (MINMAXINFO*)l; i->ptMinTrackSize = {(LONG)D(kind == K_AUDIO ? 340 : kind == K_VIDEO ? 320 : kind == K_NONE ? 520 : 420), (LONG)D(kind == K_AUDIO ? 460 : kind == K_VIDEO ? 180 : kind == K_NONE ? 420 : 280)}; return 0; }
    case WM_SIZING:
        if (kind == K_VIDEO && md.vw > 0 && md.vh > 0 && !(GetKeyState(VK_SHIFT) & 0x8000)) {     // keep the picture's proportions
            RECT* r = (RECT*)l; double q = (double)md.vw / md.vh; int W0 = r->right - r->left, H0 = r->bottom - r->top; bool hor = w == WMSZ_LEFT || w == WMSZ_RIGHT, ver = w == WMSZ_TOP || w == WMSZ_BOTTOM;
            if (ver) r->right = r->left + (LONG)lround(H0 * q); else { int nh = (int)lround(W0 / q); if (w == WMSZ_TOPLEFT || w == WMSZ_TOPRIGHT) r->top = r->bottom - nh; else r->bottom = r->top + nh; } (void)hor; return TRUE;
        }
        break;
    case WM_SIZE:
        if (w == SIZE_MINIMIZED) { SetTimer(h, T_RELAX, 10000, nullptr); return 0; } KillTimer(h, T_RELAX);
        if (g.dev) { g.resize(LOWORD(l), HIWORD(l)); if (canvasMode()) { if (fit) { tgt = cur = fitView(); } else { clampView(tgt); cur = tgt; } } vidDirty = true; if (shown) { dirty = true; frame(); } if (!full && shown && !ql && maxed != (w == SIZE_MAXIMIZED)) { maxed = w == SIZE_MAXIMIZED; regSet(L"Max", maxed); } }
        return 0;
    case WM_ENTERSIZEMOVE: provisional = false; SetTimer(h, T_LIVE, 8, nullptr); return 0;
    case WM_EXITSIZEMOVE: KillTimer(h, T_LIVE); return 0;
    case WM_DPICHANGED: { S = HIWORD(w) / 96.f; tx.reset(); RECT* r = (RECT*)l; if (!full) SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); if (canvasMode()) doFit(); invalidate(); return 0; }
    case WM_PAINT: { PAINTSTRUCT p; BeginPaint(h, &p); EndPaint(h, &p); if (shown && !inFrame) { g.force(); dirty = true; frame(); } return 0; }
    case WM_TIMER:
        if (w == T_LIVE) { if (live || dirty) frame(); }
        else if (w == T_WAKE) { KillTimer(h, T_WAKE); if (nowSec() + .002 >= wakeT) invalidate(); else tick = true; }
        else if (w == T_RELAX) { KillTimer(h, T_RELAX); if (IsIconic(h)) relax(); }
        else if (w == T_REST) { KillTimer(h, T_REST); forget(); }
        else if (w == T_DEVICE) { KillTimer(h, T_DEVICE); invalidate(); }
        else if (w == T_CLICK) { KillTimer(h, T_CLICK); if (md.loaded) { md.playPause(); poke(); } }
        else if (w == T_HOLD) { KillTimer(h, T_HOLD); if (drag.on && !drag.moved && pic) { loupe = true; loupeBack = tgt; loupeFit = fit; drag.on = false; double z = std::max(1.0, tgt.z * 2 > 1 ? 1.0 : 1.0); double kx = (mx - tgt.x) / tgt.z, ky = (my - tgt.y) / tgt.z; tgt.z = z; tgt.x = mx - kx * z; tgt.y = my - ky * z; clampView(tgt); fit = false; invalidate(); } }
        else if (w == T_SHOW) { KillTimer(h, T_SHOW); if (!shown) { bool known = kind == K_AUDIO && sized; if (kind == K_AUDIO) audioReady(); else showFirst(960, 620, false); if (shown) provisional = !known; } }
        else if (w == T_QLEXIT) { if (!shown) DestroyWindow(h); }
        return 0;
    case WM_MOUSEMOVE: mouseMove((float)GET_X_LPARAM(l), (float)GET_Y_LPARAM(l)); return 0;
    case WM_MOUSELEAVE: mouseLeft(false); return 0;
    case WM_NCMOUSELEAVE: mouseLeft(true); break;
    case WM_NCMOUSEMOVE: case WM_NCLBUTTONDOWN: case WM_NCLBUTTONDBLCLK: case WM_NCLBUTTONUP:
        if (w == HTMAXBUTTON) {                            // Windows sends the maximise button's mouse messages as frame messages
            POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)}; ScreenToClient(h, &p); float x = (float)p.x, y = (float)p.y;
            if (m == WM_NCMOUSEMOVE) mouseMove(x, y, true); else { if (m == WM_NCLBUTTONUP) lbUp(x, y); else lbDown(x, y); frame(); }
            return 0;
        }
        break;
    case WM_LBUTTONDOWN: lbDown((float)GET_X_LPARAM(l), (float)GET_Y_LPARAM(l)); frame(); return 0;
    case WM_LBUTTONUP: lbUp((float)GET_X_LPARAM(l), (float)GET_Y_LPARAM(l)); frame(); return 0;
    case WM_LBUTTONDBLCLK: dbl((float)GET_X_LPARAM(l), (float)GET_Y_LPARAM(l)); frame(); return 0;
    case WM_RBUTTONDOWN: if (fr.on && canPan() && !fr.grab) { fr.pan = true; SetCapture(h); } return 0;
    case WM_MBUTTONUP: if (fr.pan) { fr.pan = false; ReleaseCapture(); } return 0;
    case WM_RBUTTONUP: if (fr.on) { if (fr.pan) { fr.pan = false; ReleaseCapture(); } return 0; } if (!askPw && !confirmDel) { mx = (float)GET_X_LPARAM(l); my = (float)GET_Y_LPARAM(l); openMenu(rtl() ? W() - mx : mx, my); } return 0;
    case WM_MBUTTONDOWN: if (fr.on) { if (canPan() && !fr.grab) { fr.pan = true; SetCapture(h); } } else toggleFull(); return 0;
    case WM_XBUTTONUP: if (fr.on) return TRUE; go(HIWORD(w) == XBUTTON1 ? -1 : 1); return TRUE;
    case WM_CAPTURECHANGED: if ((HWND)l != h) { if (loupe) { loupe = false; tgt = loupeBack; fit = loupeFit; } drag.on = false; lb = false; fr.grab = 0; fr.pan = false; invalidate(); } return 0;
    case WM_MOUSEWHEEL: { POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)}; ScreenToClient(h, &p); mx = (float)p.x; my = (float)p.y; wheel(GET_WHEEL_DELTA_WPARAM(w) / 120.f, GET_KEYSTATE_WPARAM(w) & MK_CONTROL, GET_KEYSTATE_WPARAM(w) & MK_SHIFT, false); return 0; }
    case WM_MOUSEHWHEEL: wheel(GET_WHEEL_DELTA_WPARAM(w) / 120.f, false, false, true); return 0;
    case WM_SETCURSOR: if (!IsWindowEnabled(h) && HIWORD(l) == WM_LBUTTONDOWN) if (HWND q = GetWindow(h, GW_ENABLEDPOPUP)) if (wchar_t c[32]; GetClassNameW(q, c, 32) && !wcscmp(c, L"PlateAbout")) { PostMessageW(q, WM_CLOSE, 0, 0); return TRUE; } if (LOWORD(l) == HTCLIENT) { SetCursor(curHidden ? nullptr : LoadCursorW(nullptr, cursor)); return TRUE; } break;
    case WM_MOUSEACTIVATE: if (ql && !askPw) return MA_NOACTIVATE; break;
    case WM_SYSKEYDOWN: if (w == VK_RETURN) { toggleFull(); return 0; } break;
    case WM_SYSCHAR: if (w == VK_RETURN) return 0; break;
    case WM_KEYDOWN: { bool c = GetKeyState(VK_CONTROL) & 0x8000, s = GetKeyState(VK_SHIFT) & 0x8000; if ((l & 0x40000000) && (w == VK_SPACE || w == 'F' || w == VK_RETURN || w == VK_ESCAPE || w == 'I' || w == 'M')) return 0; key(w, c, s, false); return 0; }
    case WM_CHAR: chr((wchar_t)w); return 0;
    case WM_APPCOMMAND: { int c = GET_APPCOMMAND_LPARAM(l); if (kind == K_VIDEO || kind == K_AUDIO) { if (c == APPCOMMAND_MEDIA_PLAY_PAUSE) { md.playPause(); poke(); return TRUE; } if (c == APPCOMMAND_MEDIA_PLAY) { md.setPause(false); return TRUE; } if (c == APPCOMMAND_MEDIA_PAUSE || c == APPCOMMAND_MEDIA_STOP) { md.setPause(true); return TRUE; } if (c == APPCOMMAND_MEDIA_NEXTTRACK) { go(1); return TRUE; } if (c == APPCOMMAND_MEDIA_PREVIOUSTRACK) { go(-1); return TRUE; } } break; }
    case WM_DROPFILES: { HDROP d = (HDROP)w; std::vector<wstring> f; for (UINT i = 0, n = DragQueryFileW(d, 0xFFFFFFFF, nullptr, 0); i < n; i++) { UINT z = DragQueryFileW(d, i, nullptr, 0); wstring s(z, 0); if (z && DragQueryFileW(d, i, &s[0], z + 1)) f.push_back(s); } if (!f.empty()) { wstring p = f[0], e = extOf(p); bool sub = e == L"srt" || e == L"ass" || e == L"ssa" || e == L"vtt" || e == L"sub" || e == L"idx" || e == L"sup"; if (sub && kind == K_VIDEO) { md.addSub(p); toast(T(W_subs_added), I_SUBS); } else openMany(f); if (!ql) SetForegroundWindow(h); } DragFinish(d); return 0; }
#ifdef OPTRON_TEST
    case WM_APP + 97: g.lost = true; invalidate(); return 0;      // as after a driver reset
    case WM_APP + 98: { FILE* f = _wfopen(L"Z:\\tmp\\drop.txt", L"rb"); if (!f) return 0; string b; char q[4096]; size_t n; while ((n = fread(q, 1, sizeof q, f)) > 0) b.append(q, n); fclose(f); wstring t = widen(b); for (auto& c : t) if (c == L'\n') c = 0; t += L'\0'; HGLOBAL g0 = GlobalAlloc(GHND, sizeof(DROPFILES) + t.size() * 2); DROPFILES* d = (DROPFILES*)GlobalLock(g0); d->pFiles = sizeof *d; d->fWide = TRUE; memcpy(d + 1, t.data(), t.size() * 2); GlobalUnlock(g0); return proc(WM_DROPFILES, (WPARAM)g0, 0); }
#endif
    case WM_COPYDATA: { COPYDATASTRUCT* c = (COPYDATASTRUCT*)l; if (c->dwData == OPEN_COPYDATA && c->cbData >= 2) { wstring p((const wchar_t*)c->lpData, c->cbData / 2); while (!p.empty() && !p.back()) p.pop_back(); if (IsIconic(h)) ShowWindow(h, SW_RESTORE); SetForegroundWindow(h); size_t z = p.find(L'\0'); uint64_t t = z == wstring::npos ? 0 : _wcstoui64(p.c_str() + z + 1, nullptr, 10); if (z != wstring::npos) p.resize(z); later.push_back([=, this] { opened(p, t); }); invalidate(); if (!shown) { auto q = std::move(later); later.clear(); for (auto& f : q) f(); } return TRUE; } if (c->dwData == QL_COPYDATA && c->cbData >= 2) { wstring p((const wchar_t*)c->lpData, c->cbData / 2); while (!p.empty() && !p.back()) p.pop_back(); KillTimer(h, T_QLEXIT); if (loadLang()) tx.reset(); if (p != path || !shown) { path = L""; open(p); } return TRUE; } break; }
    case WM_QL_CLOSE: olog("quick look: close"); if (ql) hideQl(); return 0;
    case WM_QL_TOPMOST: if (ql && shown) SetWindowPos(h, w ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); return 0;
    case WM_PIC: { Loaded* p = (Loaded*)l; picReady(p); delete p; return 0; }
    case WM_VEC: { Loaded* p = (Loaded*)l; vecReady(p); delete p; return 0; }
    case WM_TILE: { TileMsg* t = (TileMsg*)l; if (t->gen == gen && t->page < (int)pst.size()) { PageState& p = pst[t->page]; p.busy = false; if (t->t.t) { if (t->hi) p.hi = t->t; else { p.base = t->t; } } else if (!t->hi && !p.base.t) { p.busy = true; } if (t->lum >= 0) lum = t->lum; } delete t; invalidate(); return 0; }
    case WM_SMTC: if (md.loaded) switch (w) { case 0: md.setPause(false); break; case 1: case 2: md.setPause(true); break; case 4: md.seekBy(10); break; case 5: md.seekBy(-10); break; case 6: go(1); break; case 7: go(-1); break; } poke(); return 0;
    case WM_FOUND: { Found* r = (Found*)l; found(r); delete r; return 0; }
    case WM_FOLDER: { FolderMsg* f = (FolderMsg*)l; if (f->gen == listGen) { list = std::move(f->files); idx = -1; for (size_t i = 0; i < list.size(); i++) if (!_wcsicmp(list[i].c_str(), path.c_str())) idx = (int)i; if (idx < 0 && !path.empty()) { list.insert(list.begin(), path); idx = 0; } if (pic) preload(); folderReady(); invalidate(); } delete f; return 0; }
    case WM_TAGS: { TagMsg* t = (TagMsg*)l; gotTags(t); delete t; return 0; }
    case WM_CROP: { CropDone* d = (CropDone*)l; cropSaved((int)w, d); delete d; return 0; }
    case WM_MPVEV: mediaEvents(); return 0;
    case WM_MPVFR: if (md.frameReady()) { vidDirty = true; if (kind == K_VIDEO && nowSec() - coverT > .25) { coverT = nowSec(); unseen = covered(); } if (shown && !IsIconic(h) && !unseen) vidPend = dirty = true; else md.skip(); } return 0;
    case WM_POWERBROADCAST: if (w == PBT_POWERSETTINGCHANGE && l && ((POWERBROADCAST_SETTING*)l)->DataLength >= 4) { DWORD on = 1; memcpy(&on, ((POWERBROADCAST_SETTING*)l)->Data, 4); asleep = on == 0; if (on) invalidate(); } return TRUE;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: {
        if (eqSaveT > 0) setEq(true); RemovePropW(h, L"OptronGroup"); shown = false; ShowWindow(h, SW_HIDE); olog("closing"); gen++; smtc.close();
        if (md.alive()) { md.saveResume(); md.destroy(); olog("player closed"); }
        for (int i = 0; i < 2400 && saving; i++) Sleep(50);      // a photo that is being saved is saved to the end
        findId++; tagGen++; tags_.stop(); load_.stop(); pre_.stop(); raster_.stop(); misc_.stop(); find_.stop(); olog("threads stopped"); pic.reset(); vec.reset(); cache.clear();
        PostQuitMessage(0); return 0; }
    }
    return DefWindowProcW(h, m, w, l);
}

int App::run() {
    // the device is created after loading has started, so decoding and driver start-up overlap
    if (!ensureDevice()) { MessageBoxW(nullptr, T(W_no_d3d), L"OPTRON", MB_ICONERROR | (rtl() ? MB_RTLREADING | MB_RIGHT : 0)); return 1; }
    if (path.empty() && !ql) showFirst(880, 560, false);
    MSG m; last = nowSec();
    for (;;) {
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { if (m.message == WM_QUIT) return 0; TranslateMessage(&m); DispatchMessageW(&m); if (live && shown && !IsIconic(h) && nowSec() - last > 0.012) frame(); }
        if (shown && (live || dirty || tick) && !IsIconic(h)) frame(); else MsgWaitForMultipleObjectsEx(0, nullptr, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    }
}
