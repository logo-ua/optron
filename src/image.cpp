#include "image.h"
#include <lcms2.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <turbojpeg.h>
#include <wincodec.h>

MediaDll* mediaDll() {
    static MediaDll m; static std::once_flag f;
    std::call_once(f, [] {
        m.h = LoadLibraryExW((exeDir() + L"\\optron-media.dll").c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (!m.h) { olog("optron-media.dll: error %lu", GetLastError()); return; }
        (FARPROC&)m.image_load = GetProcAddress(m.h, "ok_image_load"); (FARPROC&)m.image_free = GetProcAddress(m.h, "ok_image_free");
        (FARPROC&)m.anim_open = GetProcAddress(m.h, "ok_anim_open"); (FARPROC&)m.anim_next = GetProcAddress(m.h, "ok_anim_next"); (FARPROC&)m.anim_close = GetProcAddress(m.h, "ok_anim_close");
        (FARPROC&)m.version = GetProcAddress(m.h, "ok_media_version"); (FARPROC&)m.tags = GetProcAddress(m.h, "ok_tags");
        (FARPROC&)m.image_deep = GetProcAddress(m.h, "ok_image_deep"); (FARPROC&)m.tiff_crop = GetProcAddress(m.h, "ok_tiff_crop"); (FARPROC&)m.free = GetProcAddress(m.h, "ok_free");
    });
    return m.h && m.image_load ? &m : nullptr;
}

// ---------------------------------------------------------------- EXIF
namespace {
struct Tiff {
    const uint8_t* p; size_t n; bool le;
    uint32_t u16(size_t o) const { if (o + 2 > n) return 0; return le ? p[o] | p[o + 1] << 8 : p[o] << 8 | p[o + 1]; }
    uint32_t u32(size_t o) const { if (o + 4 > n) return 0; return le ? p[o] | p[o + 1] << 8 | p[o + 2] << 16 | (uint32_t)p[o + 3] << 24 : (uint32_t)p[o] << 24 | p[o + 1] << 16 | p[o + 2] << 8 | p[o + 3]; }
    double rat(size_t o) const { double b = u32(o + 4); return b ? u32(o) / b : 0; }
    template <class F> void dir(size_t o, F f) const { int c = u16(o); if (c > 600) return; for (int i = 0; i < c; i++) { size_t e = o + 2 + i * 12; if (e + 12 > n) break; int ty = u16(e + 2); uint32_t k = u32(e + 4); static const int sz[] = {0, 1, 1, 2, 4, 8, 1, 1, 2, 4, 8, 4, 8}; size_t by = (ty > 0 && ty < 13 ? sz[ty] : 1) * (size_t)k; size_t v = by <= 4 ? e + 8 : u32(e + 8); f((int)u16(e), ty, k, v); } }
    string str(size_t o, uint32_t k) const { string s; for (uint32_t i = 0; i < k && o + i < n && p[o + i]; i++) s += (char)p[o + i]; while (!s.empty() && s.back() == ' ') s.pop_back(); return s; }
};
wstring comma(double v, int d) { wstring s = fmt(L"%.*f", d, v); if (d) { while (s.back() == L'0') s.pop_back(); if (s.back() == L'.') s.pop_back(); } return decimal(s); }
}   // namespace
bool parseExif(const uint8_t* t, size_t n, ExifInfo& e) {
    if (n > 6 && !memcmp(t, "Exif\0\0", 6)) { t += 6; n -= 6; }
    if (n < 12 || !((t[0] == 'I' && t[1] == 'I') || (t[0] == 'M' && t[1] == 'M'))) return false;
    Tiff f{t, n, t[0] == 'I'};
    string make, model; double exp = 0, fn = 0, fl = 0; int iso = 0, f35 = 0; string date; size_t sub = 0, gps = 0;
    f.dir(f.u32(4), [&](int id, int ty, uint32_t k, size_t v) {
        if (id == 0x112) { int o = f.u16(v); if (o >= 1 && o <= 8) e.orient = o; }
        else if (id == 0x10F) make = f.str(v, k); else if (id == 0x110) model = f.str(v, k); else if (id == 0x132 && date.empty()) date = f.str(v, k);
        else if (id == 0x8769) sub = f.u32(v); else if (id == 0x8825) gps = f.u32(v);
    });
    if (sub) f.dir(sub, [&](int id, int ty, uint32_t k, size_t v) {
        if (id == 0x9003) date = f.str(v, k); else if (id == 0x829A) exp = f.rat(v); else if (id == 0x829D) fn = f.rat(v);
        else if (id == 0x8827) iso = ty == 4 ? f.u32(v) : f.u16(v); else if (id == 0x920A) fl = f.rat(v); else if (id == 0xA405) f35 = f.u16(v); else if (id == 0xA434) e.lens = widen(f.str(v, k));
    });
    if (gps) {
        double la = 0, lo = 0; string ns, ew;
        f.dir(gps, [&](int id, int, uint32_t k, size_t v) { if (id == 1) ns = f.str(v, 2); else if (id == 3) ew = f.str(v, 2); else if (id == 2 && k == 3) la = f.rat(v) + f.rat(v + 8) / 60 + f.rat(v + 16) / 3600; else if (id == 4 && k == 3) lo = f.rat(v) + f.rat(v + 8) / 60 + f.rat(v + 16) / 3600; });
        if (la || lo) e.gps = fmt(L"%.5f, %.5f", ns == "S" ? -la : la, ew == "W" ? -lo : lo);
    }
    if (!model.empty()) { size_t sp = make.find(' '); string mk = sp == string::npos ? make : make.substr(0, sp); e.camera = widen(model.find(mk) == string::npos && !mk.empty() ? mk + " " + model : model); }
    wstring x;
    auto add = [&](const wstring& s) { if (!x.empty()) x += L"  ·  "; x += s; };
    if (exp > 0) add(exp >= 0.3 ? comma(exp, 1) + T(W_sec) : fmt(T(W_sec_1n), (int)lround(1 / exp)));
    if (fn > 0) add(L"f/" + comma(fn, 1));
    if (iso > 0) add(fmt(L"ISO %d", iso));
    if (f35 > 0) add(fmt(T(W_mm_d), f35)); else if (fl > 0) add(comma(fl, 1) + T(W_mm));
    e.expo = x;
    if (date.size() >= 16) e.date = dateText(atoi(date.substr(0, 4).c_str()), atoi(date.substr(5, 2).c_str()), atoi(date.substr(8, 2).c_str()), atoi(date.substr(11, 2).c_str()), atoi(date.substr(14, 2).c_str()));
    return true;
}

// ---------------------------------------------------------------- JPEG
bool decodeJpeg(const uint8_t* d, size_t n, Raw& r) {
    tjhandle h = tj3Init(TJINIT_DECOMPRESS);
    if (!h) return false;
    bool ok = false;
    tj3Set(h, TJPARAM_SAVEMARKERS, 2);
    if (tj3DecompressHeader(h, d, n) == 0 || tj3GetErrorCode(h) == TJERR_WARNING) {
        int w = tj3Get(h, TJPARAM_JPEGWIDTH), hh = tj3Get(h, TJPARAM_JPEGHEIGHT), cs = tj3Get(h, TJPARAM_COLORSPACE), pr = tj3Get(h, TJPARAM_PRECISION);
        bool cmyk = cs == TJCS_CMYK || cs == TJCS_YCCK;
        if (w > 0 && hh > 0 && int64_t(w) * hh < int64_t(1) << 30 && pr == 8) {
            r.w = w; r.h = hh; r.stride = w * 4; r.bits = 8; r.fmt = cmyk ? OK_CMYK8 : OK_BGRX8;
            r.px.resize((size_t)r.stride * hh);
            tj3Set(h, TJPARAM_FASTUPSAMPLE, 0);
            int e = tj3Decompress8(h, d, n, r.px.data(), r.stride, cmyk ? TJPF_CMYK : TJPF_BGRX);
            ok = e == 0 || tj3GetErrorCode(h) == TJERR_WARNING;
            if (ok && cmyk) parallelRows(hh, [&](int a, int b) { for (size_t i = (size_t)a * r.stride; i < (size_t)b * r.stride; i++) r.px[i] = 255 - r.px[i]; });   // Adobe files store inverted ink
            unsigned char* ic = nullptr; size_t il = 0;
            if (ok && tj3GetICCProfile(h, &ic, &il) == 0 && ic) { r.icc.assign(ic, ic + il); }
            tj3Free(ic);
            bool prog = tj3Get(h, TJPARAM_PROGRESSIVE) == 1;
            r.format = cmyk ? L"JPEG · CMYK" : prog ? T(W_progressive) : L"JPEG";
        }
    }
    bool cuts = tj3Get(h, TJPARAM_SUBSAMP) != TJSAMP_UNKNOWN && tj3Get(h, TJPARAM_LOSSLESS) != 1; tj3Destroy(h);
    if (ok) for (size_t i = 2; i + 4 < n && d[i] == 0xFF;) {              // EXIF block and the size of the blocks the picture consists of
        int m = d[i + 1]; if (m == 0xDA || m == 0xD9) break;
        if (m == 0xFF) { i++; continue; }
        size_t l = d[i + 2] << 8 | d[i + 3];
        if (m == 0xE1 && r.exif.empty() && l > 14 && i + 2 + l <= n && !memcmp(d + i + 4, "Exif\0\0", 6)) r.exif.assign(d + i + 10, d + i + 2 + l);
        if (m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC && l > 8 && i + 2 + l <= n) {
            int c = d[i + 9], mh = 1, mv = 1; if (c > 1) for (int k = 0; k < c && i + 12 + k * 3 < n; k++) { mh = std::max(mh, d[i + 11 + k * 3] >> 4); mv = std::max(mv, d[i + 11 + k * 3] & 15); }
            r.gridW = 8 * mh; r.gridH = 8 * mv; r.crop = cuts ? CROP_SAME : r.fmt == OK_CMYK8 ? CROP_NO : CROP_PNG;
        }
        i += 2 + l;
    }
    return ok;
}

// ---------------------------------------------------------------- Windows codecs
static ComPtr<IWICImagingFactory> wic() {
    ComPtr<IWICImagingFactory> f;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(f.GetAddressOf()));
    if (hr == CO_E_NOTINITIALIZED) { CoInitializeEx(nullptr, COINIT_MULTITHREADED); CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(f.GetAddressOf())); }
    return f;
}
bool decodeWic(const uint8_t* d, size_t n, int page, Raw& r) {
    auto f = wic(); if (!f) return false;
    ComPtr<IStream> s; s.Attach(SHCreateMemStream(d, (UINT)n));
    ComPtr<IWICBitmapDecoder> dec;
    if (!s || FAILED(f->CreateDecoderFromStream(s.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &dec))) return false;
    GUID cf = {}; dec->GetContainerFormat(&cf);
    UINT cnt = 0; dec->GetFrameCount(&cnt); if (!cnt) return false;
    UINT fi = std::min<UINT>(page, cnt - 1);
    ComPtr<IWICBitmapFrameDecode> fr;
    bool ico = cf == GUID_ContainerFormatIco;
    if (ico) { UINT best = 0; for (UINT i = 0; i < cnt; i++) { ComPtr<IWICBitmapFrameDecode> q; UINT w = 0, h = 0; if (SUCCEEDED(dec->GetFrame(i, &q)) && SUCCEEDED(q->GetSize(&w, &h)) && w >= best) { best = w; fi = i; } } }
    if (FAILED(dec->GetFrame(fi, &fr))) return false;
    UINT w, h; fr->GetSize(&w, &h);
    if (!w || !h || (uint64_t)w * h > (uint64_t(1) << 30)) return false;
    WICPixelFormatGUID pf; fr->GetPixelFormat(&pf);
    bool cmyk = pf == GUID_WICPixelFormat32bppCMYK || pf == GUID_WICPixelFormat64bppCMYK;
    ComPtr<IWICFormatConverter> c; f->CreateFormatConverter(&c);
    if (FAILED(c->Initialize(fr.Get(), cmyk ? GUID_WICPixelFormat32bppCMYK : GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return false;
    r.w = w; r.h = h; r.stride = w * 4; r.px.resize((size_t)r.stride * h); r.fmt = cmyk ? OK_CMYK8 : OK_BGRA8;
    if (FAILED(c->CopyPixels(nullptr, r.stride, (UINT)r.px.size(), r.px.data()))) return false;
    r.pages = ico || cf == GUID_ContainerFormatGif ? 1 : (int)cnt; r.page = fi;
    ComPtr<IWICComponentInfo> ci; ComPtr<IWICPixelFormatInfo> pi;
    if (SUCCEEDED(f->CreateComponentInfo(pf, &ci)) && SUCCEEDED(ci.As(&pi))) { UINT bpp = 0, ch = 0; pi->GetBitsPerPixel(&bpp); pi->GetChannelCount(&ch); r.bits = ch ? bpp / ch : 8; if (pf == GUID_WICPixelFormat32bppBGR) r.bits = 8; }
    // colour profile
    ComPtr<IWICColorContext> cc; f->CreateColorContext(&cc); IWICColorContext* arr[1] = {cc.Get()}; UINT got = 0;
    if (cc && SUCCEEDED(fr->GetColorContexts(1, arr, &got)) && got) { WICColorContextType ty; cc->GetType(&ty); if (ty == WICColorContextProfile) { UINT k = 0; cc->GetProfileBytes(0, nullptr, &k); r.icc.resize(k); cc->GetProfileBytes(k, r.icc.data(), &k); } }
    r.format = cf == GUID_ContainerFormatPng ? L"PNG" : cf == GUID_ContainerFormatBmp ? L"BMP" : cf == GUID_ContainerFormatGif ? L"GIF" : ico ? L"ICO" : cf == GUID_ContainerFormatTiff ? L"TIFF" : cf == GUID_ContainerFormatJpeg ? L"JPEG" : cf == GUID_ContainerFormatWmp ? L"JPEG XR" : L"";
    return true;
}

// ---------------------------------------------------------------- colour management
static cmsHPROFILE defaultCmyk() {                     // press profile for untagged CMYK
    wchar_t sys[MAX_PATH]; GetSystemDirectoryW(sys, MAX_PATH);
    for (auto n : {L"CoatedFOGRA39.icc", L"ISOcoated_v2_eci.icc", L"CoatedFOGRA27.icc", L"USWebCoatedSWOP.icc", L"RSWOP.icm"}) {
        Bytes b; if (readFile(wstring(sys) + L"\\spool\\drivers\\color\\" + n, b)) if (cmsHPROFILE p = cmsOpenProfileFromMem(b.data(), (cmsUInt32Number)b.size())) return p;
    }
    return nullptr;
}
static wstring profileName(cmsHPROFILE p) { wchar_t b[128] = {}; cmsGetProfileInfo(p, cmsInfoDescription, "en", "US", b, 127); return b; }
static cmsHPROFILE cicpProfile(int prim) {
    cmsCIExyY d65 = {0.3127, 0.3290, 1}; cmsCIExyYTRIPLE t;
    if (prim == 12 || prim == 11) t = {{0.680, 0.320, 1}, {0.265, 0.690, 1}, {0.150, 0.060, 1}};
    else if (prim == 9) t = {{0.708, 0.292, 1}, {0.170, 0.797, 1}, {0.131, 0.046, 1}};
    else return nullptr;
    cmsFloat64Number p[5] = {2.4, 1 / 1.055, 0.055 / 1.055, 1 / 12.92, 0.04045};
    cmsToneCurve* g = cmsBuildParametricToneCurve(nullptr, 4, p); cmsToneCurve* c[3] = {g, g, g};
    cmsHPROFILE h = cmsCreateRGBProfile(&d65, &t, c); cmsFreeToneCurve(g);
    return h;
}
Bytes profileFor(int prim) { Bytes b; if (cmsHPROFILE p = cicpProfile(prim)) { cmsUInt32Number n = 0; if (cmsSaveProfileToMem(p, nullptr, &n) && n) { b.resize(n); if (!cmsSaveProfileToMem(p, b.data(), &n)) b.clear(); } cmsCloseProfile(p); } return b; }
static bool sameAsSrgb(cmsHPROFILE p) {
    wstring n = lower(profileName(p));
    return n.find(L"srgb") != wstring::npos && n.find(L"linear") == wstring::npos && n.find(L"scrgb") == wstring::npos;
}
bool toDisplay(Raw& r, Bytes& out, int& W, int& H, bool& alpha, wstring& prof) {
    int w = r.w, h = r.h;
    if (w <= 0 || h <= 0) return false;
    cmsHPROFILE in = r.icc.empty() ? nullptr : cmsOpenProfileFromMem(r.icc.data(), (cmsUInt32Number)r.icc.size());
    cmsUInt32Number fin = TYPE_BGRA_8; bool xf = false; int intent = INTENT_RELATIVE_COLORIMETRIC;
    cmsColorSpaceSignature cs = in ? cmsGetColorSpace(in) : cmsSigRgbData;
    if (in) prof = profileName(in);
    bool rgb = r.fmt == OK_BGRA8 || r.fmt == OK_BGRX8 || r.fmt == OK_BGRA8P;
    if (rgb) {
        if (in && cs != cmsSigRgbData) { cmsCloseProfile(in); in = nullptr; prof.clear(); }
        if (!in && r.prim) { in = cicpProfile(r.prim); if (in) prof = r.prim == 9 ? L"Rec. 2020" : L"Display P3"; }
        xf = in && !sameAsSrgb(in);
    } else if (r.fmt == OK_CMYK8) {
        fin = TYPE_CMYK_8;
        if (in && cs != cmsSigCmykData) { cmsCloseProfile(in); in = nullptr; prof.clear(); }
        if (!in) in = defaultCmyk();
        if (prof.empty()) prof = T(W_no_profile);
        xf = in != nullptr;
    } else if (r.fmt == OK_LAB8) {
        if (in) cmsCloseProfile(in);
        in = cmsCreateLab4Profile(nullptr); fin = COLORSPACE_SH(PT_Lab) | EXTRA_SH(1) | CHANNELS_SH(3) | BYTES_SH(1); xf = true; prof = L"Lab";
    } else {                                           // gray
        fin = TYPE_GRAY_8;
        if (in && cs != cmsSigGrayData) { cmsCloseProfile(in); in = nullptr; }
        xf = in != nullptr;
    }
    // straight BGRA in 'b'
    Bytes b; const uint8_t* s = r.px.data(); int ss = r.stride; bool inPlace = rgb;
    if (inPlace) b = std::move(r.px); else b.resize((size_t)w * h * 4);
    int bs = inPlace ? ss : w * 4;
    if (r.fmt == OK_BGRA8P && xf) parallelRows(h, [&](int a, int e) { for (int y = a; y < e; y++) { uint8_t* q = &b[(size_t)bs * y]; for (int x = 0; x < w; x++, q += 4) if (q[3] && q[3] < 255) for (int c = 0; c < 3; c++) q[c] = (uint8_t)std::min(255, q[c] * 255 / q[3]); } });
    cmsHTRANSFORM t = nullptr;
    if (xf) {
        cmsHPROFILE sr = cmsCreate_sRGBProfile();
        t = cmsCreateTransform(in, fin, sr, TYPE_BGRA_8, intent, cmsFLAGS_NOCACHE | cmsFLAGS_BLACKPOINTCOMPENSATION | (rgb ? cmsFLAGS_COPY_ALPHA : 0));
        cmsCloseProfile(sr);
    }
    if (in) cmsCloseProfile(in);
    if (t) {
        parallelRows(h, [&](int a, int e) {
            for (int y = a; y < e; y++) {
                uint8_t* q = &b[(size_t)bs * y];
                cmsDoTransform(t, inPlace ? (const void*)q : (const void*)(s + (size_t)ss * y), q, w);
                if (!rgb) for (int x = 0; x < w; x++) q[x * 4 + 3] = 255;
            }
        });
        cmsDeleteTransform(t);
    } else if (!rgb) parallelRows(h, [&](int a, int e) {
        for (int y = a; y < e; y++) {
            const uint8_t* p = s + (size_t)ss * y; uint8_t* q = &b[(size_t)bs * y];
            if (r.fmt == OK_GRAY8) for (int x = 0; x < w; x++, q += 4) { q[0] = q[1] = q[2] = p[x]; q[3] = 255; }
            else for (int x = 0; x < w; x++, p += 4, q += 4) { int k = 255 - p[3]; q[2] = uint8_t((255 - p[0]) * k / 255); q[1] = uint8_t((255 - p[1]) * k / 255); q[0] = uint8_t((255 - p[2]) * k / 255); q[3] = 255; }
        }
    });
    // real transparency? premultiply
    alpha = false;
    if (r.fmt == OK_BGRA8 || r.fmt == OK_BGRA8P) {
        std::atomic<bool> any{false}, vis{false}; bool pm = r.fmt == OK_BGRA8 || xf;
        parallelRows(h, [&](int a, int e) {
            bool f = false, v = false;
            for (int y = a; y < e; y++) {
                uint8_t* q = &b[(size_t)bs * y];
                for (int x = 0; x < w; x++, q += 4) { int A = q[3]; if (A) v = true; if (A != 255) { f = true; if (pm) { q[0] = uint8_t((q[0] * A + 127) / 255); q[1] = uint8_t((q[1] * A + 127) / 255); q[2] = uint8_t((q[2] * A + 127) / 255); } } }
            }
            if (f) any = true;
            if (v) vis = true;
        });
        alpha = any;
        if (alpha && !vis) return false;               // completely invisible: treat as a broken alpha channel (handled by the caller)
    }
    // orientation
    int o = r.orient;
    if (o <= 1 || o > 8) {
        if (bs == w * 4) out = std::move(b); else { out.resize((size_t)w * h * 4); for (int y = 0; y < h; y++) memcpy(&out[(size_t)w * 4 * y], &b[(size_t)bs * y], w * 4); }
        W = w; H = h; return true;
    }
    bool sw = o >= 5; W = sw ? h : w; H = sw ? w : h;
    out.resize((size_t)W * H * 4);
    const uint32_t* S = (const uint32_t*)b.data(); uint32_t* D = (uint32_t*)out.data(); int sp = bs / 4;
    parallelRows(H, [&](int a, int e) {
        for (int y = a; y < e; y++) for (int x = 0; x < W; x++) {
            int sx, sy;
            switch (o) { case 2: sx = w - 1 - x; sy = y; break; case 3: sx = w - 1 - x; sy = h - 1 - y; break; case 4: sx = x; sy = h - 1 - y; break;
                         case 5: sx = y; sy = x; break; case 6: sx = y; sy = h - 1 - x; break; case 7: sx = w - 1 - y; sy = h - 1 - x; break; default: sx = w - 1 - y; sy = x; }
            D[(size_t)y * W + x] = S[(size_t)sy * sp + sx];
        }
    });
    return true;
}
void downscale(const uint8_t* s, int sw, int sh, uint8_t* d, int dw, int dh) {        // area average, BGRA
    parallelRows(dh, [&](int a, int b) {
        std::vector<uint32_t> acc((size_t)dw * 4);
        for (int y = a; y < b; y++) {
            int y0 = int(int64_t(y) * sh / dh), y1 = std::max(y0 + 1, int(int64_t(y + 1) * sh / dh));
            uint8_t* q = d + (size_t)dw * 4 * y;
            for (int x = 0; x < dw; x++) {
                int x0 = int(int64_t(x) * sw / dw), x1 = std::max(x0 + 1, int(int64_t(x + 1) * sw / dw));
                uint32_t v[4] = {}; for (int j = y0; j < y1; j++) { const uint8_t* p = s + ((size_t)sw * j + x0) * 4; for (int i = x0; i < x1; i++, p += 4) { v[0] += p[0]; v[1] += p[1]; v[2] += p[2]; v[3] += p[3]; } }
                uint32_t k = (x1 - x0) * (y1 - y0); for (int c = 0; c < 4; c++) q[x * 4 + c] = uint8_t((v[c] + k / 2) / k);
            }
        }
    }, 32);
}

// ---------------------------------------------------------------- animation
std::shared_ptr<Anim> Anim::open(std::shared_ptr<Bytes> data) {
    MediaDll* m = mediaDll(); if (!m) return nullptr;
    OkAnim* a = m->anim_open(data->data(), data->size()); if (!a) return nullptr;
    auto r = std::make_shared<Anim>(); r->data_ = data; r->a_ = a;
    r->ev_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    r->th_ = CreateThread(nullptr, 0, [](void* p) -> DWORD { ((Anim*)p)->run(); return 0; }, r.get(), 0, nullptr);
    return r;
}
Anim::~Anim() {
    quit_ = true; if (ev_) SetEvent(ev_);
    if (th_) { WaitForSingleObject(th_, INFINITE); CloseHandle(th_); }
    if (ev_) CloseHandle(ev_);
    if (a_) mediaDll()->anim_close(a_);
}
static bool convertEngine(OkImg* o, Raw& r) {
    r.w = o->w; r.h = o->h; r.stride = o->stride; r.fmt = o->fmt; r.orient = o->orient; r.page = o->page; r.pages = std::max(1, o->pages); r.bits = o->bits; r.prim = o->prim; r.trc = o->trc;
    r.px.assign(o->px, o->px + o->pxLen); if (o->icc) r.icc.assign(o->icc, o->icc + o->iccLen); if (o->exif) r.exif.assign(o->exif, o->exif + o->exifLen);
    r.format = widen(o->format); r.camera = widen(o->camera); r.deep = o->exact == 2;
    r.crop = o->exact == 3 ? CROP_SAME : o->exact == 2 || (o->exact == 1 && o->fmt != OK_CMYK8 && o->fmt != OK_LAB8) ? CROP_PNG : CROP_NO;
    return true;
}
void Anim::run() {
    MediaDll* m = mediaDll(); int fails = 0;
    while (!quit_) {
        size_t n; { std::lock_guard<std::mutex> g(m_); n = q_.size(); }
        if (n >= 3) { WaitForSingleObject(ev_, INFINITE); continue; }
        OkImg* o = m->anim_next(a_);
        if (!o) { if (++fails > 3) break; continue; }
        fails = 0; frames++;
        Raw r; convertEngine(o, r); Frame f; f.delay = o->delayMs; m->image_free(o); wstring pn;
        if (!toDisplay(r, f.px, f.w, f.h, f.alpha, pn)) { f.w = r.w; f.h = r.h; f.px.assign((size_t)r.w * r.h * 4, 0); f.alpha = true; }
        std::lock_guard<std::mutex> g(m_); q_.push_back(std::move(f));
    }
}
bool Anim::next(Frame& f) {
    std::lock_guard<std::mutex> g(m_);
    if (q_.empty()) return false;
    f = std::move(q_.front()); q_.erase(q_.begin()); SetEvent(ev_);
    return true;
}

// ---------------------------------------------------------------- loader
static uint32_t be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static bool isAnimated(const Bytes& d) {
    size_t n = d.size(); const uint8_t* p = d.data();
    if (n > 20 && !memcmp(p, "GIF8", 4)) {             // more than one image block?
        size_t i = 13 + (p[10] & 0x80 ? 3u << ((p[10] & 7) + 1) : 0); int im = 0;
        while (i < n) {
            if (p[i] == 0x3B) break;
            if (p[i] == 0x21) i += 2; else if (p[i] == 0x2C) { if (++im > 1) return true; if (i + 10 > n) break; i += 10 + (p[i + 9] & 0x80 ? 3u << ((p[i + 9] & 7) + 1) : 0) + 1; } else break;
            while (i < n && p[i]) i += p[i] + 1;
            i++;
        }
        return false;
    }
    if (n > 40 && !memcmp(p, "\x89PNG", 4)) { for (size_t i = 8; i + 12 < n;) { uint32_t l = be32(p + i); if (!memcmp(p + i + 4, "acTL", 4)) return be32(p + i + 8) > 1; if (!memcmp(p + i + 4, "IDAT", 4)) break; i += 12 + (size_t)l; } return false; }
    if (n > 30 && !memcmp(p, "RIFF", 4) && !memcmp(p + 8, "WEBPVP8X", 8)) return p[20] & 2;
    if (n > 16 && !memcmp(p + 4, "ftyp", 4) && !memcmp(p + 8, "avis", 4)) return true;
    return false;
}
static bool icnsBest(const Bytes& d, Bytes& out) {
    size_t best = 0, bo = 0;
    for (size_t i = 8; i + 8 < d.size();) { uint32_t l = be32(&d[i + 4]); if (l < 8 || i + l > d.size()) break; const uint8_t* q = &d[i + 8]; bool pic = l > 20 && (!memcmp(q, "\x89PNG", 4) || !memcmp(q + 4, "jP  ", 4) || !memcmp(q, "\xFF\x4F\xFF\x51", 4)); if (pic && l > best) { best = l; bo = i + 8; } i += l; }
    if (!best) return false;
    out.assign(d.begin() + bo, d.begin() + bo + best - 8); return true;
}
static PicPtr finish(Raw& r, Gfx* g, const LoadOpt& op, int64_t fsz) {
    auto p = std::make_shared<Picture>();
    ExifInfo ex; if (!r.exif.empty()) parseExif(r.exif.data(), r.exif.size(), ex);
    auto px = std::make_shared<Bytes>(); wstring prof; Bytes save; if (r.fmt == OK_BGRA8 && r.px.size() < (64 << 20)) save = r.px;
    int sfmt = r.fmt, ow = r.w, oh = r.h, os = r.stride, oo = r.orient;
    if (!toDisplay(r, *px, p->w, p->h, p->alpha, prof)) {                // fully transparent: show the colours anyway
        if (sfmt != OK_BGRA8 || save.empty()) return nullptr;
        r.px = std::move(save); r.fmt = OK_BGRX8; r.w = ow; r.h = oh; r.stride = os; r.orient = oo;
        for (size_t i = 3; i < r.px.size(); i += 4) r.px[i] = 255;
        if (!toDisplay(r, *px, p->w, p->h, p->alpha, prof)) return nullptr;
    }
    if (op.cancelled && op.cancelled()) return nullptr;
    if (p->alpha) {                                                      // pick a backdrop the artwork is visible on
        double s = 0, k = 0; size_t n = px->size() / 4, st = std::max<size_t>(1, n / 40000);
        for (size_t i = 0; i < n; i += st) { const uint8_t* q = &(*px)[i * 4]; s += .114 * q[0] + .587 * q[1] + .299 * q[2]; k += q[3]; }
        p->light = k > 0 && s / k > .80;
    }
    const int lim = std::min(g ? g->maxTex : 16384, 12288);
    if (g) {
        if (p->w <= lim && p->h <= lim) p->tex = g->makeMipped(p->w, p->h, px->data(), p->w * 4);
        else {
            float k = std::min(8192.f / p->w, 8192.f / p->h); int tw = std::max(1, (int)(p->w * k)), th = std::max(1, (int)(p->h * k));
            Bytes sm((size_t)tw * th * 4); downscale(px->data(), p->w, p->h, sm.data(), tw, th);
            p->tex = g->makeMipped(tw, th, sm.data(), tw * 4); p->texScale = (float)tw / p->w; p->px = px;
        }
        if (!p->tex) { olog("texture upload failed %dx%d", p->w, p->h); if (!op.keepPixels) return nullptr; }
    }
    p->bytes = (size_t)p->w * p->h * 4 * 4 / 3;
    if (op.keepPixels) p->keep = px;
    p->page = r.page; p->pages = r.pages; p->format = r.format; p->crop = r.crop; p->deep = r.deep; if (r.crop != CROP_PNG) { p->gridW = r.gridW; p->gridH = r.gridH; } p->orient = oo < 1 || oo > 8 ? 1 : oo;
    auto& I = p->info;
    double mp = (double)p->w * p->h / 1e6;
    I.push_back({T(W_dims), ltr(fmt(L"%d × %d", p->w, p->h)) + (mp >= .1 ? L"  ·  " + comma(mp, 1) + T(W_mpx) : L"")});
    I.push_back({T(W_format), r.format + fmt(T(W_bits), r.bits)});
    if (!prof.empty()) I.push_back({T(W_colour), prof});
    if (!r.note.empty() && r.format.substr(0, 2) == L"PS") I.push_back({T(W_layers), r.note});
    if (r.pages > 1) I.push_back({T(W_pages), fmt(L"%d", r.pages)});
    wstring cam = !ex.camera.empty() ? ex.camera : r.camera;
    if (!cam.empty()) I.push_back({T(W_camera), cam});
    if (!ex.lens.empty()) I.push_back({T(W_lens), ex.lens});
    if (!ex.expo.empty()) I.push_back({T(W_exposure), ex.expo});
    if (!ex.date.empty()) I.push_back({T(W_taken), ex.date});
    return p;
}
bool bmpCuts(const uint8_t* d, size_t n) {
    auto u = [&](size_t o, int k) { uint32_t v = 0; for (int i = 0; i < k; i++) v |= (uint32_t)d[o + i] << (8 * i); return v; }; if (n < 58 || d[0] != 'B' || d[1] != 'M') return false;
    uint32_t hs = u(14, 4), bits = u(hs == 12 ? 24 : 28, 2), pack = hs == 12 ? 0 : u(30, 4); return (hs == 12 || hs >= 40) && u(10, 4) >= 14 + hs && u(10, 4) < n && (bits == 1 || bits == 4 || bits == 8 || bits == 16 || bits == 24 || bits == 32) && (pack == 0 || pack == 3 || pack == 6);
}
static bool decodeAny(std::shared_ptr<Bytes>& data, const string& ext, const LoadOpt& op, Raw& r) {
    Bytes& d = *data; size_t n = d.size(); const uint8_t* p = d.data();
    if (n < 4) return false;
    if (p[0] == 0xFF && p[1] == 0xD8) { if (decodeJpeg(p, n, r)) { ExifInfo e; if (!r.exif.empty()) parseExif(r.exif.data(), r.exif.size(), e); r.orient = e.orient; return true; } }
    if (!memcmp(p, "8BPS", 4) && decodePsd(d, r)) { r.crop = r.bits <= 8 && r.fmt != OK_CMYK8 && r.fmt != OK_LAB8 ? CROP_PNG : CROP_NO; return true; }
    if (!memcmp(p, "icns", 4)) { auto b = std::make_shared<Bytes>(); if (icnsBest(d, *b) && decodeAny(b, "", op, r)) { r.format = L"ICNS"; r.crop = CROP_NO; return true; } }
    bool png = n > 8 && !memcmp(p, "\x89PNG", 4), bmp = p[0] == 'B' && p[1] == 'M', gif = !memcmp(p, "GIF8", 4), ico = !memcmp(p, "\0\0\1\0", 4) || !memcmp(p, "\0\0\2\0", 4);
    if (png || bmp || gif || (ico && ext != "tga")) if (decodeWic(p, n, op.page, r)) {
        if (png) for (size_t i = 8; i + 12 < n;) { uint32_t l = be32(p + i); if (!memcmp(p + i + 4, "eXIf", 4) && i + 8 + l <= n) { r.exif.assign(p + i + 8, p + i + 8 + l); ExifInfo e; if (parseExif(r.exif.data(), r.exif.size(), e)) r.orient = e.orient; break; } if (!memcmp(p + i + 4, "IDAT", 4)) break; i += 12 + (size_t)l; }
        r.crop = png || (bmp && bmpCuts(p, n)) ? CROP_SAME : CROP_PNG; return true;
    }
    if (MediaDll* m = mediaDll()) {
        if (OkImg* o = m->image_load(p, n, ext.c_str(), op.page)) {
            if (o->fmt == OK_JPEG) {
                Bytes j(o->px, o->px + o->pxLen); int ori = o->orient; wstring cam = widen(o->camera); int bits = o->bits; m->image_free(o);
                if (decodeJpeg(j.data(), j.size(), r)) { r.orient = ori; r.camera = cam; r.format = L"RAW"; r.bits = bits; r.crop = r.crop == CROP_SAME ? CROP_JPEG : CROP_NO; return true; }
            } else { convertEngine(o, r); m->image_free(o); return true; }
        }
    }
    if (!decodeWic(p, n, op.page, r)) return false;
    r.crop = r.bits <= 8 && r.fmt != OK_CMYK8 ? CROP_PNG : CROP_NO; return true;
}
bool decodeFile(const Bytes& d, const string& ext, int page, Raw& r) { auto b = std::make_shared<Bytes>(d); LoadOpt o; o.page = page; return decodeAny(b, ext, o, r); }
PicPtr pictureFromMemory(const uint8_t* d, size_t n, const char* ext, Gfx* g, const LoadOpt& op) {
    auto b = std::make_shared<Bytes>(d, d + n); Raw r;
    return decodeAny(b, ext, op, r) ? finish(r, g, op, (int64_t)n) : nullptr;
}
PicPtr loadPicture(const wstring& path, Gfx* g, const LoadOpt& op) {
    double t0 = nowSec();
    auto data = std::make_shared<Bytes>();
    if (!readFile(path, *data) || data->empty()) return nullptr;
    double t1 = nowSec();
    if (op.cancelled && op.cancelled()) return nullptr;
    string ext = narrow(extOf(path));
    if (isAnimated(*data) && !op.keepPixels) if (auto a = Anim::open(data)) {
        Frame f; for (int i = 0; i < 400 && !a->next(f); i++) Sleep(5);
        if (f.w) {
            auto p = std::make_shared<Picture>(); p->w = f.w; p->h = f.h; p->alpha = f.alpha; p->anim = a; p->format = L"";
            wstring e = extOf(path); CharUpperBuffW(&e[0], (DWORD)e.size()); p->format = e;
            p->info.push_back({T(W_dims), ltr(fmt(L"%d × %d", p->w, p->h))}); p->info.push_back({T(W_format), e + T(W_animation)});
            p->tex = g->makeTexture(f.w, f.h, DXGI_FORMAT_B8G8R8A8_UNORM, f.px.data(), f.w * 4); p->first = std::move(f); p->first.px.clear();
            return p;
        }
    }
    Raw r;
    if (!decodeAny(data, ext, op, r)) return nullptr;
    double t2 = nowSec();
    int64_t sz = (int64_t)data->size(); data.reset();
    auto p = finish(r, g, op, sz);
    olog("picture %ls: read %.0f ms, decode %.0f ms, colour+upload %.0f ms, %dx%d", nameOf(path).c_str(), (t1 - t0) * 1e3, (t2 - t1) * 1e3, (nowSec() - t2) * 1e3, r.w, r.h);
    return p;
}

// ---------------------------------------------------------------- Explorer's own thumbnail or icon, for files the program cannot draw
bool shellThumb(const wstring& path, int size, Bytes& px, int& w, int& h, bool iconOk) {
    ComPtr<IShellItemImageFactory> f;
    if (FAILED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(f.GetAddressOf())))) return false;
    HBITMAP b = nullptr; SIZE s = {size, size};
    if (FAILED(f->GetImage(s, SIIGBF_BIGGERSIZEOK | (iconOk ? 0 : SIIGBF_THUMBNAILONLY), &b)) || !b) return false;
    BITMAP bm; GetObjectW(b, sizeof bm, &bm); w = bm.bmWidth; h = abs(bm.bmHeight); px.resize((size_t)w * h * 4);
    BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    HDC dc = GetDC(nullptr); GetDIBits(dc, b, 0, h, px.data(), &bi, DIB_RGB_COLORS); ReleaseDC(nullptr, dc); DeleteObject(b);
    bool any = false; for (size_t i = 3; i < px.size(); i += 4) if (px[i]) { any = true; break; }
    if (!any) for (size_t i = 3; i < px.size(); i += 4) px[i] = 255;
    return true;
}
