#include "vec.h"
#include <fpdf_doc.h>
#include <fpdf_formfill.h>
#include <fpdf_edit.h>
#include <fpdf_text.h>
#include <fpdfview.h>

// ================================================================= PDFium
#define PDF_FUNCS(X) X(FPDF_InitLibraryWithConfig) X(FPDF_LoadMemDocument64) X(FPDF_CloseDocument) X(FPDF_GetLastError) X(FPDF_GetPageCount) X(FPDF_GetPageSizeByIndexF) \
    X(FPDF_LoadPage) X(FPDF_ClosePage) X(FPDFPage_CountObjects) X(FPDF_RenderPageBitmap) X(FPDFBitmap_CreateEx) X(FPDFBitmap_Destroy) X(FPDFBitmap_FillRect) X(FPDF_GetMetaText) X(FPDF_GetFileVersion) \
    X(FPDFDOC_InitFormFillEnvironment) X(FPDFDOC_ExitFormFillEnvironment) X(FPDF_FFLDraw) X(FPDF_SetFormFieldHighlightAlpha) \
    X(FPDFText_LoadPage) X(FPDFText_ClosePage) X(FPDFText_CountChars) X(FPDFText_GetCharIndexAtPos) X(FPDFText_GetCharBox) X(FPDFText_GetUnicode) X(FPDFText_GetText) X(FPDFText_CountRects) X(FPDFText_GetRect) \
    X(FPDFText_FindStart) X(FPDFText_FindNext) X(FPDFText_GetSchResultIndex) X(FPDFText_GetSchCount) X(FPDFText_FindClose) \
    X(FPDFLink_GetLinkAtPoint) X(FPDFLink_GetAction) X(FPDFLink_GetDest) X(FPDFAction_GetType) X(FPDFAction_GetURIPath) X(FPDFAction_GetDest) X(FPDFDest_GetDestPageIndex)
namespace {
struct Pdf {
#define X(n) decltype(&::n) n = nullptr;
    PDF_FUNCS(X)
#undef X
    bool ok = false;
    std::recursive_mutex m;                           // PDFium is single threaded
};
Pdf& pdf() {
    static Pdf p; static std::once_flag f;
    std::call_once(f, [] {
        HMODULE h = LoadLibraryExW((exeDir() + L"\\pdfium.dll").c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (!h) { olog("pdfium.dll: error %lu", GetLastError()); return; }
        bool all = true;
#define X(n) (FARPROC&)p.n = GetProcAddress(h, #n); if (!p.n) { olog("pdfium: no " #n); all = false; }
        PDF_FUNCS(X)
#undef X
        if (!all) return;
        FPDF_LIBRARY_CONFIG c = {}; c.version = 2;
        p.FPDF_InitLibraryWithConfig(&c); p.ok = true;
    });
    return p;
}
const double K = 96.0 / 72.0;

class PdfSource : public VecSource {
  public:
    std::shared_ptr<Bytes> data; FPDF_DOCUMENT doc = nullptr; FPDF_FORMHANDLE form = nullptr; FPDF_FORMFILLINFO ffi = {};
    struct Pg { int i; FPDF_PAGE p; FPDF_TEXTPAGE t; unsigned use; };
    std::vector<Pg> open; unsigned tick = 0;

    ~PdfSource() override {
        auto& L = pdf(); std::lock_guard<std::recursive_mutex> g(L.m);
        for (auto& p : open) { if (p.t) L.FPDFText_ClosePage(p.t); L.FPDF_ClosePage(p.p); }
        if (form) L.FPDFDOC_ExitFormFillEnvironment(form);
        if (doc) L.FPDF_CloseDocument(doc);
    }
    wstring meta(const char* k) { auto& L = pdf(); wchar_t b[512] = {}; L.FPDF_GetMetaText(doc, k, b, sizeof b - 2); return b; }
    VecErr load(std::shared_ptr<Bytes> d, const string& pw) {
        auto& L = pdf(); if (!L.ok) return VE_ENGINE;
        std::lock_guard<std::recursive_mutex> g(L.m);
        data = d;
        doc = L.FPDF_LoadMemDocument64(d->data(), d->size(), pw.empty() ? nullptr : pw.c_str());
        if (!doc) return L.FPDF_GetLastError() == FPDF_ERR_PASSWORD ? VE_PASSWORD : VE_FAIL;
        int n = L.FPDF_GetPageCount(doc);
        for (int i = 0; i < n; i++) { FS_SIZEF s = {}; if (!L.FPDF_GetPageSizeByIndexF(doc, i, &s) || s.width < 1 || s.height < 1) s = {612, 792}; pages.push_back({s.width * K, s.height * K}); }
        if (!n) return VE_FAIL;
        ffi.version = 1; form = L.FPDFDOC_InitFormFillEnvironment(doc, &ffi); if (form) L.FPDF_SetFormFieldHighlightAlpha(form, 0);
        info.push_back({T(W_pages), fmt(L"%d", n)});
        double mm = 25.4 / 96; info.push_back({T(W_paper), fmt(T(W_paper_mm), pages[0].w * mm, pages[0].h * mm)});
        int v = 0; L.FPDF_GetFileVersion(doc, &v); format = v ? fmt(L"PDF %d.%d", v / 10, v % 10) : L"PDF";
        for (auto& x : std::vector<std::pair<const char*, const wchar_t*>>{{"Title", T(W_title)}, {"Author", T(W_author)}, {"Creator", T(W_made_in)}}) { wstring s = meta(x.first); if (!s.empty()) info.push_back({x.second, s}); }
        return VE_NONE;
    }
    Pg* page(int i, bool text) {
        auto& L = pdf();
        for (auto& p : open) if (p.i == i) { p.use = ++tick; if (text && !p.t) p.t = L.FPDFText_LoadPage(p.p); return &p; }
        if (open.size() >= 6) { size_t k = 0; for (size_t j = 1; j < open.size(); j++) if (open[j].use < open[k].use) k = j; if (open[k].t) L.FPDFText_ClosePage(open[k].t); L.FPDF_ClosePage(open[k].p); open.erase(open.begin() + k); }
        FPDF_PAGE q = L.FPDF_LoadPage(doc, i); if (!q) return nullptr;
        open.push_back({i, q, text ? L.FPDFText_LoadPage(q) : nullptr, ++tick});
        return &open.back();
    }
    bool render(int i, double s, int ox, int oy, int w, int h, uint32_t* px) override {
        auto& L = pdf(); std::lock_guard<std::recursive_mutex> g(L.m);
        Pg* p = page(i, false); if (!p) return false;
        FPDF_BITMAP b = L.FPDFBitmap_CreateEx(w, h, FPDFBitmap_BGRx, px, w * 4); if (!b) return false;
        L.FPDFBitmap_FillRect(b, 0, 0, w, h, 0xFFFFFFFF);
        int W = (int)lround(pages[i].w * s), H = (int)lround(pages[i].h * s);
        L.FPDF_RenderPageBitmap(b, p->p, -ox, -oy, W, H, 0, FPDF_ANNOT);
        if (form) L.FPDF_FFLDraw(form, b, p->p, -ox, -oy, W, H, 0, FPDF_ANNOT);
        L.FPDFBitmap_Destroy(b);
        for (size_t k = 0, n = (size_t)w * h; k < n; k++) px[k] |= 0xFF000000u;
        return true;
    }
    bool hasText() override { return true; }
    bool blank() { auto& L = pdf(); std::lock_guard<std::recursive_mutex> g(L.m); Pg* p = page(0, false); return !p || L.FPDFPage_CountObjects(p->p) <= 0; }
    int charCount(int i) override { auto& L = pdf(); std::lock_guard<std::recursive_mutex> g(L.m); Pg* p = page(i, true); return p && p->t ? std::max(0, L.FPDFText_CountChars(p->t)) : 0; }
    int charAt(int i, double x, double y, int reach) override {
        auto& L = pdf(); std::lock_guard<std::recursive_mutex> g(L.m); Pg* p = page(i, true); if (!p || !p->t) return -1;
        double X = x / K, Y = (pages[i].h - y) / K;
        int c = L.FPDFText_GetCharIndexAtPos(p->t, X, Y, reach ? 12 : 3, reach ? 12 : 4); if (c >= 0 || reach < 2) return c;
        int n = L.FPDFText_CountChars(p->t); double best = 1e18; int bi = -1;
        for (int k = 0; k < n; k++) { double l, r, b, t; if (!L.FPDFText_GetCharBox(p->t, k, &l, &r, &b, &t) || r <= l) continue; double dy = Y > t ? Y - t : Y < b ? b - Y : 0, dx = X < l ? l - X : X > r ? X - r : 0; double d = dy * dy * 16 + dx * dx; if (d < best) { best = d; bi = k + (X > (l + r) / 2 ? 1 : 0); } }
        return bi;
    }
    void rangeRects(int i, int a, int b, std::vector<RectF>& out) override {
        auto& L = pdf(); std::lock_guard<std::recursive_mutex> g(L.m); Pg* p = page(i, true); if (!p || !p->t || b <= a) return;
        int n = L.FPDFText_CountRects(p->t, a, b - a);
        for (int k = 0; k < n; k++) { double l, t, r, bt; if (L.FPDFText_GetRect(p->t, k, &l, &t, &r, &bt)) out.push_back({float(l * K), float(pages[i].h - t * K), float((r - l) * K), float((t - bt) * K)}); }
    }
    wstring rangeText(int i, int a, int b) override {
        auto& L = pdf(); std::lock_guard<std::recursive_mutex> g(L.m); Pg* p = page(i, true); if (!p || !p->t || b <= a) return L"";
        std::vector<unsigned short> t(b - a + 1); int n = L.FPDFText_GetText(p->t, a, b - a, t.data()); wstring s; for (int k = 0; k < n && t[k]; k++) s += (wchar_t)t[k]; return s;
    }
    void wordAt(int i, int c, int& a, int& b) override {
        auto& L = pdf(); std::lock_guard<std::recursive_mutex> g(L.m); Pg* p = page(i, true); a = b = c; if (!p || !p->t) return;
        int n = L.FPDFText_CountChars(p->t); auto w = [&](int k) { wchar_t u = (wchar_t)L.FPDFText_GetUnicode(p->t, k); return IsCharAlphaNumericW(u) || u == L'\'' || u == 0x2019; };
        if (c < 0 || c >= n || !w(c)) { b = c + 1; return; }
        while (a > 0 && w(a - 1)) a--; while (b < n && w(b)) b++;
    }
    bool linkAt(int i, double x, double y, wstring& uri, int& dest) override {
        auto& L = pdf(); std::lock_guard<std::recursive_mutex> g(L.m); Pg* p = page(i, false); if (!p) return false;
        FPDF_LINK l = L.FPDFLink_GetLinkAtPoint(p->p, x / K, (pages[i].h - y) / K); if (!l) return false;
        dest = -1; uri.clear();
        FPDF_DEST d = L.FPDFLink_GetDest(doc, l);
        if (!d) if (FPDF_ACTION a = L.FPDFLink_GetAction(l)) {
            unsigned long ty = L.FPDFAction_GetType(a);
            if (ty == PDFACTION_GOTO) d = L.FPDFAction_GetDest(doc, a);
            else if (ty == PDFACTION_URI) { char b[2048] = {}; L.FPDFAction_GetURIPath(doc, a, b, sizeof b - 1); uri = widen(b); }
        }
        if (d) dest = L.FPDFDest_GetDestPageIndex(doc, d);
        return dest >= 0 || !uri.empty();
    }
    int find(int i, const wstring& what, int from, int& len) override {
        auto& L = pdf(); std::lock_guard<std::recursive_mutex> g(L.m); Pg* p = page(i, true); if (!p || !p->t) return -1;
        FPDF_SCHHANDLE s = L.FPDFText_FindStart(p->t, (FPDF_WIDESTRING)what.c_str(), 0, from); if (!s) return -1;
        int r = -1; if (L.FPDFText_FindNext(s)) { r = L.FPDFText_GetSchResultIndex(s); len = L.FPDFText_GetSchCount(s); }
        L.FPDFText_FindClose(s); return r;
    }
};

// ================================================================= SVG / CorelDRAW
struct VecDll {
    HMODULE h = nullptr;
    OkSvg* (*svg_open)(const char*, size_t, const char*) = nullptr; void (*svg_size)(OkSvg*, float*, float*) = nullptr;
    int (*svg_render)(OkSvg*, double, int, int, int, int, uint8_t*, int) = nullptr; void (*svg_close)(OkSvg*) = nullptr;
    OkCdr* (*cdr_open)(const uint8_t*, size_t) = nullptr; void (*cdr_free)(OkCdr*) = nullptr;
};
VecDll* vecDll() {
    static VecDll v; static std::once_flag f;
    std::call_once(f, [] {
        v.h = LoadLibraryExW((exeDir() + L"\\optron-vector.dll").c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (!v.h) { olog("optron-vector.dll: error %lu", GetLastError()); return; }
        (FARPROC&)v.svg_open = GetProcAddress(v.h, "ok_svg_open"); (FARPROC&)v.svg_size = GetProcAddress(v.h, "ok_svg_size"); (FARPROC&)v.svg_render = GetProcAddress(v.h, "ok_svg_render"); (FARPROC&)v.svg_close = GetProcAddress(v.h, "ok_svg_close");
        (FARPROC&)v.cdr_open = GetProcAddress(v.h, "ok_cdr_open"); (FARPROC&)v.cdr_free = GetProcAddress(v.h, "ok_cdr_free");
    });
    return v.h && v.svg_open && v.cdr_open ? &v : nullptr;
}
class SvgSource : public VecSource {
  public:
    std::vector<OkSvg*> t;
    ~SvgSource() override { for (auto s : t) vecDll()->svg_close(s); }
    bool add(const char* d, size_t n, const string& dir, double unit) {
        OkSvg* s = vecDll()->svg_open(d, n, dir.c_str()); if (!s) return false;
        float w = 0, h = 0; vecDll()->svg_size(s, &w, &h); if (w <= 0 || h <= 0) { vecDll()->svg_close(s); return false; }
        t.push_back(s); pages.push_back({w * unit, h * unit}); k = unit; return true;
    }
    double k = 1;
    bool render(int i, double s, int ox, int oy, int w, int h, uint32_t* px) override {
        if (!vecDll()->svg_render(t[i], s * k, ox, oy, w, h, (uint8_t*)px, w * 4)) return false;
        if (paper) parallelRows(h, [&](int a, int b) { for (size_t j = (size_t)a * w; j < (size_t)b * w; j++) { uint32_t v = px[j], A = 255 - (v >> 24); px[j] = v + A * 0x01010101u; } }, 256);
        return true;
    }
};
// ================================================================= Windows metafiles
class MetaSource : public VecSource {
  public:
    HENHMETAFILE m = nullptr; HMETAFILE wm = nullptr; RECT box = {};
    ~MetaSource() override { if (m) DeleteEnhMetaFile(m); if (wm) DeleteMetaFile(wm); }
    static void mend(Bytes& d) {                           // a damaged record length would send GDI into an endless loop: cut the file there
        auto u32 = [&](size_t p) { uint32_t v; memcpy(&v, &d[p], 4); return v; }; auto put = [&](std::initializer_list<uint16_t> v) { for (uint16_t x : v) { d.push_back((uint8_t)x); d.push_back((uint8_t)(x >> 8)); } };
        if (u32(0) == 1) {
            size_t o = 0; uint32_t n = 0; bool end = false; while (!end && o + 8 <= d.size()) { uint32_t t = u32(o), z = u32(o + 4); if (z < 8 || (z & 3) || z > d.size() - o) break; o += z; n++; end = t == EMR_EOF; }
            d.resize(o); if (!end && o > 88) { put({14, 0, 20, 0, 0, 0, 16, 0, 20, 0}); n++; } if (d.size() > 88) { uint32_t z = (uint32_t)d.size(); memcpy(&d[48], &z, 4); memcpy(&d[52], &n, 4); }
        } else {
            size_t o = (u32(0) == 0x9AC6CDD7 ? 22 : 0) + 18; bool end = false; while (!end && o + 6 <= d.size()) { uint32_t z = u32(o); if (z < 3 || z > (d.size() - o) / 2) break; end = z == 3 && !d[o + 4] && !d[o + 5]; o += (size_t)z * 2; }
            if (!end && o <= d.size()) { d.resize(o); put({3, 0, 0}); }
        }
    }
    bool load(const Bytes& src) {
        double w = 0, H = 0; if (src.size() < 48) return false; Bytes d = src; mend(d);
        if (d.size() > 44 && *(uint32_t*)d.data() == 1 && !memcmp(&d[40], " EMF", 4)) {
            m = SetEnhMetaFileBits((UINT)d.size(), d.data()); ENHMETAHEADER h; if (!m || !GetEnhMetaFileHeader(m, sizeof h, &h)) return false;
            w = (h.rclFrame.right - h.rclFrame.left) / 2540.0 * 96; H = (h.rclFrame.bottom - h.rclFrame.top) / 2540.0 * 96;
            if (w < 1 || H < 1) { w = h.rclBounds.right - h.rclBounds.left + 1; H = h.rclBounds.bottom - h.rclBounds.top + 1; }
        } else if (d.size() > 40) {
            bool pl = *(uint32_t*)d.data() == 0x9AC6CDD7; size_t o = pl ? 22 : 0;
            if (pl) { const int16_t* b = (const int16_t*)&d[6]; int inch = *(const uint16_t*)&d[14]; if (!inch) inch = 1440; box = {b[0], b[1], b[2], b[3]}; w = abs(b[2] - b[0]) * 96.0 / inch; H = abs(b[3] - b[1]) * 96.0 / inch; }
            else for (size_t p = 18; p + 6 <= d.size();) {                      // no header: take the window extents from the records
                uint32_t n = *(const uint32_t*)&d[p]; uint16_t f = *(const uint16_t*)&d[p + 4]; if (n < 3) break; const int16_t* a = (const int16_t*)&d[p + 6];
                if (p + 10 <= d.size()) { if (f == 0x020B) { box.right += a[1] - box.left; box.bottom += a[0] - box.top; box.left = a[1]; box.top = a[0]; } if (f == 0x020C) { box.right = box.left + a[1]; box.bottom = box.top + a[0]; w = abs(a[1]); H = abs(a[0]); break; } }
                p += (size_t)n * 2;
            }
            wm = SetMetaFileBitsEx((UINT)(d.size() - o), &d[o]); if (!wm) return false;
            if (w > 0 && H > 0) { double k = std::max(w, H); if (k > 2400) { w *= 1000 / k; H *= 1000 / k; } }
        }
        if (w < 1 || H < 1) return false;
        pages.push_back({w, H}); return true;
    }
    bool render(int, double s, int ox, int oy, int w, int h, uint32_t* px) override {          // GDI has no antialiasing: draw larger and average
        int k = (int64_t)w * h * 9 <= 36000000 ? 3 : (int64_t)w * h * 4 <= 48000000 ? 2 : 1; if (k == 1) return raw(s, ox, oy, w, h, px);
        std::vector<uint32_t> t; try { t.resize((size_t)w * k * h * k); } catch (...) { return raw(s, ox, oy, w, h, px); }
        if (!raw(s * k, ox * k, oy * k, w * k, h * k, t.data())) return false;
        downscale((const uint8_t*)t.data(), w * k, h * k, (uint8_t*)px, w, h); return true;
    }
    bool raw(double s, int ox, int oy, int w, int h, uint32_t* px) {
        BITMAPINFO bi = {}; bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB}; void* bits = nullptr;
        HDC dc = CreateCompatibleDC(nullptr); HBITMAP b = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0); if (!b) { DeleteDC(dc); return false; }
        HGDIOBJ old = SelectObject(dc, b); memset(bits, 255, (size_t)w * h * 4); int W = (int)lround(pages[0].w * s), H = (int)lround(pages[0].h * s);
        SetStretchBltMode(dc, HALFTONE);
        if (m) { RECT r = {-ox, -oy, W - ox, H - oy}; PlayEnhMetaFile(dc, m, &r); }
        else { SetMapMode(dc, MM_ANISOTROPIC); SetWindowOrgEx(dc, box.left, box.top, nullptr); SetWindowExtEx(dc, box.right - box.left, box.bottom - box.top, nullptr); SetViewportOrgEx(dc, -ox, -oy, nullptr); SetViewportExtEx(dc, W, H, nullptr); PlayMetaFile(dc, wm); }
        GdiFlush(); memcpy(px, bits, (size_t)w * h * 4); for (size_t i = 0; i < (size_t)w * h; i++) px[i] |= 0xFF000000u;
        SelectObject(dc, old); DeleteObject(b); DeleteDC(dc); return true;
    }
};
}   // namespace

// ================================================================= PostScript
int psChild(const wchar_t* in, const wchar_t* out) {
    HMODULE h = LoadLibraryExW((exeDir() + L"\\gsdll64.dll").c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!h) return 3;
    auto mk = (int (*)(void**, void*))GetProcAddress(h, "gsapi_new_instance"); auto enc = (int (*)(void*, int))GetProcAddress(h, "gsapi_set_arg_encoding");
    auto run = (int (*)(void*, int, char**))GetProcAddress(h, "gsapi_init_with_args"); auto ex = (int (*)(void*))GetProcAddress(h, "gsapi_exit");
    void* g = nullptr; if (!mk || !run || mk(&g, nullptr) < 0) return 4;
    if (enc) enc(g, 1);
    SetCurrentDirectoryW(dirOf(out).c_str()); string o = "-sOutputFile=" + narrow(nameOf(out)), i = narrow(nameOf(in));     // both are temporary files with plain names: Ghostscript trips over some characters in paths
    const char* a[] = {"gs", "-q", "-dSAFER", "-dBATCH", "-dNOPAUSE", "-dNOPROMPT", "-sDEVICE=pdfwrite", "-dEPSCrop", "-dCompatibilityLevel=1.7", "-dAutoRotatePages=/None", "-dAutoFilterColorImages=false", "-dAutoFilterGrayImages=false",
                       "-dColorImageFilter=/FlateEncode", "-dGrayImageFilter=/FlateEncode", "-dDownsampleColorImages=false", "-dDownsampleGrayImages=false", "-dDownsampleMonoImages=false", o.c_str(), "-f", i.c_str()};
    int r = run(g, (int)(sizeof a / sizeof *a), (char**)a); ex(g);
    return r == 0 || r == -101 ? 0 : 5;
}
static bool psToPdf(const wstring& in, Bytes& out, const std::function<bool()>& cancelled, bool& clean) {
    wstring pdfp = tempFile(L"pdf"), cmd = L"\"" + exePath() + L"\" --ps2pdf \"" + in + L"\" \"" + pdfp + L"\"";
    STARTUPINFOW si = {sizeof si}; si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE; PROCESS_INFORMATION pi = {};
    HANDLE job = CreateJobObjectW(nullptr, nullptr); JOBOBJECT_EXTENDED_LIMIT_INFORMATION li = {}; li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE; SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof li);
    bool ok = CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, nullptr, &si, &pi) != 0;
    if (ok) {
        AssignProcessToJobObject(job, pi.hProcess); ResumeThread(pi.hThread);
        double t = nowSec(); DWORD w;
        while ((w = WaitForSingleObject(pi.hProcess, 50)) == WAIT_TIMEOUT) if ((cancelled && cancelled()) || nowSec() - t > 90) { TerminateProcess(pi.hProcess, 9); break; }
        DWORD c = 1; GetExitCodeProcess(pi.hProcess, &c); clean = c == 0; olog("ghostscript exit %lu, %.0f ms", c, (nowSec() - t) * 1e3);
        CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
        ok = readFile(pdfp, out) && out.size() > 200;
    }
    CloseHandle(job); DeleteFileW(pdfp.c_str());
    return ok;
}

// ================================================================= opening
static size_t findIn(const uint8_t* d, size_t n, const char* s) { size_t k = strlen(s); for (size_t i = 0; i + k <= n; i++) if (d[i] == (uint8_t)s[0] && !memcmp(d + i, s, k)) return i; return (size_t)-1; }
VecKind vecKind(const wstring& path, const uint8_t* h, size_t n) {
    wstring e = extOf(path);
    if (n < 4) return VK_NONE;
    if (findIn(h, std::min<size_t>(n, 1024), "%PDF-") != (size_t)-1) return VK_PDF;
    if (!memcmp(h, "%!PS", 4) || !memcmp(h, "\xC5\xD0\xD3\xC6", 4) || !memcmp(h, "\x04%!P", 4)) return VK_PS;
    if (n > 44 && *(uint32_t*)h == 1 && !memcmp(h + 40, " EMF", 4)) return VK_META;
    if (*(uint32_t*)h == 0x9AC6CDD7 || e == L"wmf") return VK_META;
    if (n > 12 && !memcmp(h, "RIFF", 4) && (!memcmp(h + 8, "CDR", 3) || !memcmp(h + 8, "cdr", 3) || !memcmp(h + 8, "CMX", 3))) return VK_CDR;
    if (e == L"cdr" || e == L"cdt" || e == L"cmx" || e == L"ccx" || e == L"cdrx" || e == L"pat") return VK_CDR;
    if (e == L"svg" || e == L"svgz") return VK_SVG;
    if (findIn(h, std::min<size_t>(n, 2048), "<svg") != (size_t)-1 && (h[0] == '<' || h[0] == 0xEF)) return VK_SVG;
    if (e == L"eps" || e == L"ps" || e == L"epsf" || e == L"epsi") return VK_PS;
    return VK_NONE;
}
VecResult openVector(const wstring& path, const string& pw, const std::function<bool()>& cancelled) {
    VecResult r; double t0 = nowSec();
    auto d = std::make_shared<Bytes>();
    if (!readFile(path, *d) || d->size() < 4) return r;
    VecKind k = vecKind(path, d->data(), d->size()); wstring e = extOf(path);
    if (k == VK_PS) {
        const Bytes& b = *d; Bytes pdfb; const uint8_t* q = b.data(); size_t qn = b.size();
        if (!memcmp(b.data(), "\xC5\xD0\xD3\xC6", 4) && b.size() > 32) {               // DOS EPS: PostScript plus a preview picture
            uint32_t o = *(uint32_t*)&b[4], l = *(uint32_t*)&b[8], to = *(uint32_t*)&b[20], tl = *(uint32_t*)&b[24];
            if (tl && (size_t)to + tl <= b.size()) { r.preview = std::make_shared<Bytes>(b.begin() + to, b.begin() + to + tl); r.previewExt = "tif"; }
            if (l && (size_t)o + l <= b.size()) { q += o; qn = l; }
        }
        wstring tmp = tempFile(L"ps"); bool clean = false, ok = writeFile(tmp, q, qn) && psToPdf(tmp, pdfb, cancelled, clean); DeleteFileW(tmp.c_str());
        if (!ok) { r.err = fileExists(exeDir() + L"\\gsdll64.dll") ? VE_FAIL : VE_ENGINE; return r; }
        auto s = std::make_shared<PdfSource>(); r.err = s->load(std::make_shared<Bytes>(std::move(pdfb)), "");
        if (r.err == VE_NONE && !clean && s->blank()) { r.err = VE_FAIL; return r; }          // the program stopped before drawing anything: better show the embedded preview
        if (r.err == VE_NONE) { s->format = e == L"ai" ? L"Illustrator (PostScript)" : e == L"ps" ? L"PostScript" : L"EPS"; InfoList in; for (auto& x : s->info) if (x.first == T(W_pages) || x.first == T(W_paper)) in.push_back(x); s->info = in; r.src = s; }
    } else if (k == VK_PDF) {
        auto s = std::make_shared<PdfSource>(); r.err = s->load(d, pw);
        if (r.err == VE_NONE) { if (e == L"ai") s->format = L"Adobe Illustrator"; r.src = s; }
    } else if (k == VK_SVG) {
        if (!vecDll()) { r.err = VE_ENGINE; return r; }
        auto s = std::make_shared<SvgSource>();
        if (s->add((const char*)d->data(), d->size(), narrow(dirOf(path)), 1)) { s->paper = false; s->format = e == L"svgz" ? L"SVGZ" : L"SVG"; s->info.push_back({T(W_dims), ltr(fmt(L"%g × %g", round(s->pages[0].w * 10) / 10, round(s->pages[0].h * 10) / 10))}); r.src = s; r.err = VE_NONE; }
    } else if (k == VK_CDR) {
        VecDll* v = vecDll(); if (!v) { r.err = VE_ENGINE; return r; }
        OkCdr* c = v->cdr_open(d->data(), d->size());
        if (c) {
            auto s = std::make_shared<SvgSource>();
            for (int i = 0; i < c->pages; i++) s->add(c->svg[i], c->svgLen[i], "", 96.0 / 72);
            if (!s->t.empty()) {
                static const wchar_t* vn[] = {L"", L"", L"", L"3", L"4", L"5", L"6", L"7", L"8", L"9", L"10", L"11", L"12", L"X3", L"X4", L"X5", L"X6", L"X7", L"X8", L"2017", L"2018", L"2019", L"2020", L"2021", L"2022", L"2023", L"2024", L"2025", L"2026"};
                s->format = L"CorelDRAW"; if (c->version > 2 && c->version < 29) s->format += wstring(L" ") + vn[c->version];
                double mm = 25.4 / 96; if (c->pages > 1) s->info.push_back({T(W_pages), fmt(L"%d", c->pages)}); s->info.push_back({T(W_paper), fmt(T(W_paper_mm), s->pages[0].w * mm, s->pages[0].h * mm)});
                r.src = s; r.err = VE_NONE;
            }
            if (c->preview) { r.preview = std::make_shared<Bytes>(c->preview, c->preview + c->previewLen); r.previewExt = "png"; }
            v->cdr_free(c);
        }
    } else if (k == VK_META) {
        auto s = std::make_shared<MetaSource>();
        if (s->load(*d)) { s->format = e == L"wmf" ? L"WMF" : L"EMF"; r.src = s; r.err = VE_NONE; }
    }
    if (r.src && r.src->info.empty()) r.src->info.push_back({T(W_dims), ltr(fmt(L"%.0f × %.0f", r.src->pages[0].w, r.src->pages[0].h))});
    if (r.src) r.src->info.insert(r.src->info.begin() + 1, {T(W_kind), r.src->format});
    olog("vector %ls: kind %d err %d pages %d, %.0f ms", nameOf(path).c_str(), k, r.err, r.src ? (int)r.src->pages.size() : 0, (nowSec() - t0) * 1e3);
    return r;
}
