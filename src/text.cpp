#include "text.h"
#include <d2d1_1.h>
#include <dwrite_3.h>
#include <wincodec.h>
#include <map>
#include <unordered_map>
#include "resource.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "dash/plate.h"
#pragma GCC diagnostic pop

// Icons: outlines on a 24 grid with one line width and round ends, like the lamps of the dashboard
static constexpr float LW = 1.65f, DOTW = 2.2f;
struct IcoPart { float width; const char* d; };
static const std::vector<IcoPart>& icoParts(Ico id) {
    static const char *spk = "M4.4 9.7H7.5L12 5.8V18.2L7.5 14.3H4.4Z", *loop = "M16.6 4.2L19.4 7L16.6 9.8M19 7H8.4L4.6 10.6V11.8M7.4 19.8L4.6 17L7.4 14.2M5 17H15.6L19.4 13.4V12.2";
    static const std::vector<IcoPart> t[I_COUNT] = {
        /*PLAY*/ {{LW, "M7.6 4.9L18.8 12L7.6 19.1Z"}},
        /*PAUSE*/ {{LW, "M6.6 5.2H10V18.8H6.6ZM14 5.2H17.4V18.8H14Z"}},
        /*PREV*/ {{LW, "M14.8 5.4L8.2 12L14.8 18.6"}},
        /*NEXT*/ {{LW, "M9.2 5.4L15.8 12L9.2 18.6"}},
        /*SKIPB*/ {{LW, "M18.4 6L9.4 12L18.4 18ZM5.6 6V18"}},
        /*SKIPF*/ {{LW, "M5.6 6L14.6 12L5.6 18ZM18.4 6V18"}},
        /*VOL0*/ {{LW, spk}, {LW, "M15.6 9.8L20 14.2M20 9.8L15.6 14.2"}},
        /*VOL1*/ {{LW, spk}, {LW, "M15.2 9.2A4 4 0 0 1 15.2 14.8"}},
        /*VOL2*/ {{LW, spk}, {LW, "M15.2 9.2A4 4 0 0 1 15.2 14.8M17.9 6.6A7.6 7.6 0 0 1 17.9 17.4"}},
        /*PLUS*/ {{LW, "M12 5.6V18.4M5.6 12H18.4"}},
        /*MINUS*/ {{LW, "M5.6 12H18.4"}},
        /*ROTR*/ {{LW, "M19.4 12A7.4 7.4 0 1 1 17.2 6.75L19.4 8.95M19.4 4.7V8.95H15.15"}},
        /*ROTL*/ {{LW, "M4.6 12A7.4 7.4 0 1 0 6.8 6.75L4.6 8.95M4.6 4.7V8.95H8.85"}},
        /*FULL*/ {{LW, "M14 5H19V10M18.7 5.3L13.6 10.4M10 19H5V14M5.3 18.7L10.4 13.6"}},
        /*UNFULL*/ {{LW, "M19.2 4.8L14.2 9.8M13.9 5.2V10.1H18.8M4.8 19.2L9.8 14.2M10.1 18.8V13.9H5.2"}},
        /*TRASH*/ {{LW, "M5 7H19M9.4 6.8V4.4H14.6V6.8M6.7 7L7.6 19.6H16.4L17.3 7M10.3 10.6V16M13.7 10.6V16"}},
        /*INFO*/ {{LW, "M12 4A8 8 0 1 1 12 20A8 8 0 1 1 12 4ZM12 11.4V16"}, {DOTW, "M12 8.2H12.01"}},
        /*MORE*/ {{LW, "M4.8 7.2H19.2M4.8 12H19.2M4.8 16.8H13"}},
        /*CLOSE*/ {{LW, "M7 7L17 17M17 7L7 17"}},
        /*SUBS*/ {{LW, "M3.8 5.8H20.2V15.4L17.4 18.2H3.8ZM7.2 11.6H9.2M12 11.6H16.8M7.2 14.8H12.4M15.2 14.8H16.2"}},
        /*TRACK*/ {{LW, "M5 10.4V13.6M8.5 7.4V16.6M12 5V19M15.5 8.4V15.6M19 10.6V13.4"}},
        /*SPEED*/ {{LW, "M5.4 17A8 8 0 1 1 18.6 17M12 13L15.4 9.2"}, {DOTW, "M12 13H12.01"}},
        /*CHECK*/ {{LW, "M5.6 12.6L10 17L18.4 7.4"}},
        /*NOTE*/ {{LW, "M9.2 17.4V6.6L18.4 4.6V15.4M6.9 15.1A2.3 2.3 0 1 1 6.9 19.7A2.3 2.3 0 1 1 6.9 15.1ZM16.1 13.1A2.3 2.3 0 1 1 16.1 17.7A2.3 2.3 0 1 1 16.1 13.1Z"}},
        /*FOLDER*/ {{LW, "M3.6 5.8H9.2L11.4 8.2H20.4V15.4L17.6 18.4H3.6Z"}},
        /*OPEN*/ {{LW, "M13.6 5H19V10.4M18.7 5.3L11.8 12.2M10 6.6H5V19H14.6L17.4 16V14"}},
        /*EYE*/ {{LW, "M2.8 12C5.2 7.6 8.4 5.4 12 5.4C15.6 5.4 18.8 7.6 21.2 12C18.8 16.4 15.6 18.6 12 18.6C8.4 18.6 5.2 16.4 2.8 12ZM12 8.9A3.1 3.1 0 1 1 12 15.1A3.1 3.1 0 1 1 12 8.9Z"}},
        /*LOCK*/ {{LW, "M7.4 10.8V8.6A4.6 4.6 0 0 1 16.6 8.6V10.8M5.2 10.8H18.8V17L16.2 19.8H5.2ZM12 14V16.4"}},
        /*DOC*/ {{LW, "M5.6 3.8H13.4L18.4 9V20.2H5.6ZM13.2 4V9.2H18.2"}},
        /*FIT*/ {{LW, "M5 9V5H9M15 5H19V9M19 15V19H15M9 19H5V15"}},
        /*COPY*/ {{LW, "M8.6 8.6H19.4V16.6L16.6 19.4H8.6ZM15.4 8.4V4.6H4.6V15.4H8.4"}},
        /*CAMERA*/ {{LW, "M3.6 7.6H8.2L9.6 5.4H14.4L15.8 7.6H20.4V15.8L17.6 18.6H3.6ZM12 9.8A3 3 0 1 1 12 15.8A3 3 0 1 1 12 9.8Z"}},
        /*LOOP*/ {{LW, loop}},
        /*KEYB*/ {{LW, "M3.6 6.6H20.4V14.6L17.6 17.4H3.6ZM8.6 14.2H15"}, {1.9f, "M7.2 10.2H7.21M10.4 10.2H10.41M13.6 10.2H13.61M16.8 10.2H16.81"}},
        /*WCLOSE*/ {{.95f, "M7 7L17 17M17 7L7 17"}},
        /*LIST*/ {{LW, "M9.2 7H19.4M9.2 12H19.4M9.2 17H19.4"}, {DOTW, "M5.2 7H5.21M5.2 12H5.21M5.2 17H5.21"}},
        /*EQ*/ {{LW, "M6.4 4.6V8.4M6.4 12.8V19.4M12 4.6V12.2M12 16.6V19.4M17.6 4.6V6.4M17.6 10.8V19.4M4 8.4H8.8V12.8H4ZM9.6 12.2H14.4V16.6H9.6ZM15.2 6.4H20V10.8H15.2Z"}},
        /*SHUF*/ {{LW, "M16.8 4.8L19.4 7.4L16.8 10M19 7.4H15L9 16.6H4.6M4.6 7.4H9L10.6 9.8M13.4 14.2L15 16.6H19M16.8 14L19.4 16.6L16.8 19.2"}},
        /*LOOP1*/ {{LW, loop}, {LW, "M10.8 10.6L12.4 9.6V14.4"}},
        /*ARROWL*/ {{LW, "M19 12H5.4M10.4 6.8L5.2 12L10.4 17.2"}}, /*ARROWR*/ {{LW, "M5 12H18.6M13.6 6.8L18.8 12L13.6 17.2"}}, /*ARROWU*/ {{LW, "M12 19V5.4M6.8 10.4L12 5.2L17.2 10.4"}}, /*ARROWD*/ {{LW, "M12 5V18.6M6.8 13.6L12 18.8L17.2 13.6"}},
        /*COVER*/ {{.62f, "M8.6 17.6V6.8L18.6 4.4V15.2M6.2 15.2A2.4 2.4 0 1 1 6.2 20A2.4 2.4 0 1 1 6.2 15.2ZM16.2 12.8A2.4 2.4 0 1 1 16.2 17.6A2.4 2.4 0 1 1 16.2 12.8ZM8.6 9.8L18.6 7.4"}},
        /*CROP*/ {{LW, "M7 3.4V14.4L9.6 17H20.6M3.4 7H14.4L17 9.6V20.6"}},
        /*SWAP*/ {{LW, "M3.6 10.4H13.6V19.4H3.6ZM9.6 10V4.6H20.4V19.4H14"}},
    };
    return t[id];
}

struct Text::Impl {
    ComPtr<ID2D1Factory> d2d;
    ComPtr<IDWriteFactory> dw;
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IDWriteFontCollection> col;
    ComPtr<IDWriteInMemoryFontFileLoader> ldr;
    wstring family = L"Segoe UI";
    std::unordered_map<wstring, TextTex> cache;
    std::map<std::pair<int, int>, GTex> icons;
    unsigned tick = 0;
    ComPtr<IWICBitmap> bmp; ComPtr<ID2D1RenderTarget> rt; UINT bw = 0, bh = 0;

    bool surface(UINT w, UINT h) {
        if (rt && w <= bw && h <= bh) return true;
        bw = std::max(bw, (w + 127) & ~127u); bh = std::max(bh, (h + 31) & ~31u);
        rt.Reset(); bmp.Reset();
        if (FAILED(wic->CreateBitmap(bw, bh, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bmp))) return false;
        D2D1_RENDER_TARGET_PROPERTIES p = {D2D1_RENDER_TARGET_TYPE_SOFTWARE, {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96, D2D1_RENDER_TARGET_USAGE_NONE, D2D1_FEATURE_LEVEL_DEFAULT};
        HRESULT hr = d2d->CreateWicBitmapRenderTarget(bmp.Get(), &p, &rt);
        if (FAILED(hr)) { p.type = D2D1_RENDER_TARGET_TYPE_DEFAULT; hr = d2d->CreateWicBitmapRenderTarget(bmp.Get(), &p, &rt); }
        if (FAILED(hr)) { olog("CreateWicBitmapRenderTarget %08lx", hr); return false; }
        rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        return true;
    }
    bool pixels(UINT w, UINT h, std::vector<uint32_t>& out) {
        out.resize((size_t)w * h);
        WICRect r = {0, 0, (INT)w, (INT)h};
        return SUCCEEDED(bmp->CopyPixels(&r, w * 4, w * h * 4, (BYTE*)out.data()));
    }
};

// icons are rasterised here from their distance to the outline: round caps and joins, same result everywhere
struct P2 { float x, y; };
typedef std::vector<std::vector<P2>> Lines;
static float num(const char*& s) { while (*s == ' ' || *s == ',') s++; char* e; float v = strtof(s, &e); s = e; return v; }
static void arcTo(std::vector<P2>& o, P2 p0, float rx, float ry, bool large, bool sweep, P2 p1) {        // SVG end point arc, no rotation
    double dx = (p0.x - p1.x) / 2, dy = (p0.y - p1.y) / 2, l = dx * dx / (rx * rx) + dy * dy / (ry * ry); if (l > 1) { rx *= (float)sqrt(l); ry *= (float)sqrt(l); }
    double n = rx * rx * ry * ry - rx * rx * dy * dy - ry * ry * dx * dx, d = rx * rx * dy * dy + ry * ry * dx * dx, k = d > 0 ? sqrt(std::max(0.0, n / d)) * (large == sweep ? -1 : 1) : 0;
    double cxp = k * rx * dy / ry, cyp = -k * ry * dx / rx, cx = cxp + (p0.x + p1.x) / 2, cy = cyp + (p0.y + p1.y) / 2, a0 = atan2((dy - cyp) / ry, (dx - cxp) / rx), a1 = atan2((-dy - cyp) / ry, (-dx - cxp) / rx), da = a1 - a0;
    if (sweep && da < 0) da += 6.283185307179586; if (!sweep && da > 0) da -= 6.283185307179586;
    int m = std::max(4, (int)ceil(fabs(da) * 9)); for (int i = 1; i <= m; i++) { double a = a0 + da * i / m; o.push_back({float(cx + rx * cos(a)), float(cy + ry * sin(a))}); }
}
static Lines flatten(const char* s) {
    Lines r; P2 c = {0, 0}, st = c; char cmd = 0;
    while (*s) {
        while (*s == ' ' || *s == ',') s++;
        if (!*s) break;
        if (isalpha((unsigned char)*s)) cmd = *s++;
        switch (cmd) {
        case 'M': c.x = num(s); c.y = num(s); st = c; r.push_back({c}); cmd = 'L'; break;
        case 'L': c.x = num(s); c.y = num(s); r.back().push_back(c); break;
        case 'H': c.x = num(s); r.back().push_back(c); break;
        case 'V': c.y = num(s); r.back().push_back(c); break;
        case 'C': { P2 a, b, e; a.x = num(s); a.y = num(s); b.x = num(s); b.y = num(s); e.x = num(s); e.y = num(s); for (int i = 1; i <= 16; i++) { float t = i / 16.f, u = 1 - t; r.back().push_back({u * u * u * c.x + 3 * u * u * t * a.x + 3 * u * t * t * b.x + t * t * t * e.x, u * u * u * c.y + 3 * u * u * t * a.y + 3 * u * t * t * b.y + t * t * t * e.y}); } c = e; break; }
        case 'A': { float rx = num(s), ry = num(s); num(s); bool lg = num(s) > .5f, sw = num(s) > .5f; P2 e; e.x = num(s); e.y = num(s); arcTo(r.back(), c, rx, ry, lg, sw, e); c = e; break; }
        case 'Z': r.back().push_back(st); c = st; break;
        default: s++;
        }
    }
    return r;
}
static void rasterIcon(Ico id, int n, uint8_t* out) {
    float k = n / 24.f; std::vector<float> a((size_t)n * n, 0.f);
    for (auto& p : icoParts(id)) {
        Lines ls = flatten(p.d); float hw = std::max(.55f, p.width * k / 2);
        for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
            float px = x + .5f, py = y + .5f, best = 1e9f;
            for (auto& l : ls) for (size_t i = 0; i + 1 < l.size(); i++) {
                float ax = l[i].x * k, ay = l[i].y * k, bx = l[i + 1].x * k, by = l[i + 1].y * k, ex = bx - ax, ey = by - ay, q = ex * ex + ey * ey, t = q > 0 ? clampv(((px - ax) * ex + (py - ay) * ey) / q, 0.f, 1.f) : 0, dx = px - ax - ex * t, dy = py - ay - ey * t;
                best = std::min(best, dx * dx + dy * dy);
            }
            float v = clampv(hw - sqrtf(best) + .5f, 0.f, 1.f); float& o = a[(size_t)y * n + x]; o = std::max(o, v);
        }
    }
    for (size_t i = 0; i < a.size(); i++) out[i] = uint8_t(a[i] * 255 + .5f);
}

bool Text::create(Gfx* g) {
    g_ = g;
    p_ = std::make_shared<Impl>();
    D2D1_FACTORY_OPTIONS o = {};
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory), &o, (void**)p_->d2d.GetAddressOf()))) return false;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)p_->dw.GetAddressOf()))) return false;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(p_->wic.GetAddressOf())))) return false;
    // interface font from resources, kept in memory
    ComPtr<IDWriteFactory5> f5;
    if (SUCCEEDED(p_->dw.As(&f5)) && SUCCEEDED(f5->CreateInMemoryFontFileLoader(&p_->ldr)) && SUCCEEDED(f5->RegisterFontFileLoader(p_->ldr.Get()))) {
        ComPtr<IDWriteFontSetBuilder1> b;
        int n = 0;
        if (SUCCEEDED(f5->CreateFontSetBuilder(&b))) for (int id : {IDR_FONT_L, IDR_FONT_R, IDR_FONT_M}) {
            HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
            HGLOBAL h = r ? LoadResource(nullptr, r) : nullptr;
            ComPtr<IDWriteFontFile> ff;
            if (h && SUCCEEDED(p_->ldr->CreateInMemoryFontFileReference(f5.Get(), LockResource(h), SizeofResource(nullptr, r), nullptr, &ff)) && SUCCEEDED(b->AddFontFile(ff.Get()))) n++;
        }
        ComPtr<IDWriteFontSet> set; ComPtr<IDWriteFontCollection1> c1;
        if (n && SUCCEEDED(b->CreateFontSet(&set)) && SUCCEEDED(f5->CreateFontCollectionFromFontSet(set.Get(), &c1)) && c1->GetFontFamilyCount()) { p_->col = c1; p_->family = L"Exo 2"; }
    }
    olog("ui font: %ls", p_->family.c_str());
    return true;
}
void Text::reset() { if (p_) { p_->cache.clear(); p_->icons.clear(); } }

const TextTex& Text::get(const wstring& s, float px, int weight, int flags, float maxW) {
    static TextTex none;
    if (s.empty()) return none;
    px = roundf(px * 4) / 4;
    wstring key = fmt(L"%d|%d|%d|%d|", (int)(px * 4), weight, flags, (int)maxW) + s;
    auto it = p_->cache.find(key);
    if (it != p_->cache.end()) { it->second.stamp = p_->tick; return it->second; }
    if (p_->cache.size() > 400) trim();

    ComPtr<IDWriteTextFormat> tf; ComPtr<IDWriteTextLayout> tl;
    bool mono = flags & TF_MONO;
    p_->dw->CreateTextFormat(mono ? L"Consolas" : p_->family.c_str(), mono ? nullptr : p_->col.Get(), (DWRITE_FONT_WEIGHT)weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, px, langTag(), &tf);
    if (!tf) return none;
    tf->SetWordWrapping(flags & TF_WRAP ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    if (flags & TF_WRAP) tf->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, px * 1.42f, px * 1.08f);
    if (flags & TF_CENTER) tf->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    bool back = flags & TF_NAME ? strong(s) < 0 : rtl() && hebrew(s); if (back) tf->SetReadingDirection(DWRITE_READING_DIRECTION_RIGHT_TO_LEFT);
    if ((flags & TF_WRAP) && back != rtl()) tf->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);      // several lines start where the lines of the interface start
    float mw = maxW > 0 ? maxW : 8000;
    p_->dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), tf.Get(), mw, 8000, &tl);
    if (!tl) return none;
    if (!(flags & TF_WRAP) && maxW > 0) {
        DWRITE_TRIMMING tr = {DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        ComPtr<IDWriteInlineObject> el; p_->dw->CreateEllipsisTrimmingSign(tf.Get(), &el);
        tl->SetTrimming(&tr, el.Get());
    }
    if (flags & TF_TNUM) {
        ComPtr<IDWriteTypography> ty; p_->dw->CreateTypography(&ty);
        DWRITE_FONT_FEATURE ff = {DWRITE_FONT_FEATURE_TAG_TABULAR_FIGURES, 1}; ty->AddFontFeature(ff);
        tl->SetTypography(ty.Get(), {0, (UINT32)s.size()});
    }
    DWRITE_TEXT_METRICS m; tl->GetMetrics(&m);
    DWRITE_LINE_METRICS lm[1]; UINT32 lc = 0; tl->GetLineMetrics(lm, 1, &lc);
    TextTex r;
    r.w = (flags & TF_CENTER) && maxW > 0 ? maxW : std::min(m.widthIncludingTrailingWhitespace, mw);
    r.h = m.height; r.baseline = lc ? lm[0].baseline : px;
    UINT w = (UINT)ceilf(r.w) + r.pad * 2, h = (UINT)ceilf(r.h) + r.pad * 2;
    w = std::min(w, 8192u); h = std::min(h, 8192u);
    if (!p_->surface(w, h)) return none;
    auto& rt = p_->rt;
    rt->BeginDraw();
    rt->SetTransform(D2D1::Matrix3x2F::Identity());
    D2D1_COLOR_F z = {0, 0, 0, 0}; rt->Clear(&z);
    ComPtr<ID2D1SolidColorBrush> br; D2D1_COLOR_F wh = {1, 1, 1, 1}; rt->CreateSolidColorBrush(wh, &br);
    float x0 = flags & TF_CENTER ? 0 : m.left; if (back && !(flags & TF_CENTER)) x0 = std::min(m.left, m.left + m.width - m.widthIncludingTrailingWhitespace);      // a line from right to left ends at the far side of its box
    rt->DrawTextLayout({r.pad - x0, (float)r.pad}, tl.Get(), br.Get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
    rt->EndDraw();
    std::vector<uint32_t> b; p_->pixels(w, h, b);
    Bytes a((size_t)w * h);
    for (size_t i = 0; i < a.size(); i++) a[i] = uint8_t(b[i] >> 24);
    r.t = g_->makeTexture(w, h, DXGI_FORMAT_R8_UNORM, a.data(), w);
    r.stamp = p_->tick;
    return p_->cache[key] = r;
}
void Text::trim() {
    p_->tick++;
    for (auto i = p_->cache.begin(); i != p_->cache.end();) if (p_->tick - i->second.stamp > 1) i = p_->cache.erase(i); else ++i;
}
const GTex& Text::icon(Ico id, float px) {
    int n = std::max(4, (int)roundf(px));
    auto& t = p_->icons[{(int)id, n}];
    if (!t) { Bytes a((size_t)n * n); rasterIcon(id, n, a.data()); t = g_->makeTexture(n, n, DXGI_FORMAT_R8_UNORM, a.data(), n); }
    return t;
}
void Text::draw(const wstring& s, float x, float cy, float px, Color c, int weight, float align, int flags, float maxW) {
    const TextTex& t = get(s, px, weight, flags, maxW);
    if (!t.t) return;
    float X = roundf(x - t.w * align), Y = roundf(cy + px * .345f - t.baseline);      // .345: half the height of a capital
    g_->mask(t.t, {X - t.pad, Y - t.pad, (float)t.t.w, (float)t.t.h}, c);
}
void Text::drawIcon(Ico id, float cx, float cy, float px, Color c) {
    const GTex& t = icon(id, px);
    static const Ico way[] = {I_PREV, I_NEXT, I_MORE, I_OPEN, I_DOC, I_LIST, I_VOL0, I_VOL1, I_VOL2};      // signs that show a direction in the text
    if (t) g_->mask(t, {roundf(cx - t.w / 2.f), roundf(cy - t.h / 2.f), (float)t.w, (float)t.h}, c, 0, std::find(std::begin(way), std::end(way), id) != std::end(way));
}
void Text::drawName(float cx, float cy, float h, Color plain, Color lit) {
    const Wordmark& m = kMarks[4]; float k = h / 20; int w = (int)ceilf(m.width * k) + 2, hh = (int)ceilf(h) + 2; float x = roundf(cx - w / 2.f), y = roundf(cy - hh / 2.f);
    const short* part[] = {m.plain, m.lit, m.tail}; const Color col[] = {plain, lit, rgb(0xFFFFFF, plain.a)};
    for (int i = 0; i < 3; i++) if (part[i]) {
        GTex& t = p_->icons[{1000 + i, (int)roundf(h * 8)}];
        if (!t) { plate::Outline o; o.shape(part[i], 1, 1, k); plate::Mask c(0, 0, w, hh); plate::cover(o, c); Bytes b((size_t)w * hh); for (size_t j = 0; j < b.size(); j++) b[j] = uint8_t(c.p[j] * 255 + .5f); t = g_->makeTexture(w, hh, DXGI_FORMAT_R8_UNORM, b.data(), w); }
        if (t) g_->mask(t, {x, y, (float)t.w, (float)t.h}, col[i]);
    }
}
