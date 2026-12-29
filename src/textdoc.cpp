// plain text as pages, for Quick Look; lives behind the same interface as PDF
#include "vec.h"
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
namespace {
const float PW = 794, PH = 1040, MX = 46, MY = 44, FS = 13.5f;
class TextSource : public VecSource {
  public:
    wstring t; std::vector<std::pair<int, int>> rng; ComPtr<IDWriteFactory> dw; ComPtr<ID2D1Factory> d2; ComPtr<IDWriteTextFormat> tf;
    ComPtr<IDWriteTextLayout> mk(const wchar_t* s, int n) { ComPtr<IDWriteTextLayout> l; dw->CreateTextLayout(s, n, tf.Get(), PW - 2 * MX, 1e6f, &l); return l; }
    bool load(const Bytes& d) {
        size_t n = std::min<size_t>(d.size(), 600000); const char* p = (const char*)d.data();
        if (n >= 2 && d[0] == 0xFF && d[1] == 0xFE) t.assign((const wchar_t*)(p + 2), (n - 2) / 2);
        else { if (n >= 3 && d[0] == 0xEF && d[1] == 0xBB && d[2] == 0xBF) { p += 3; n -= 3; } while (n > 0 && d.size() > n && ((uint8_t)p[n] & 0xC0) == 0x80) n--; int k = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, p, (int)n, nullptr, 0); UINT cp = k > 0 ? CP_UTF8 : CP_ACP; if (cp == CP_ACP) { int hi = 0; for (size_t i = 0; i < n; i++) if ((uint8_t)p[i] >= 0xC0) hi++; if (hi && GetACP() != 1251) cp = 1251; } k = MultiByteToWideChar(cp, 0, p, (int)n, nullptr, 0); t.resize(k); if (k) MultiByteToWideChar(cp, 0, p, (int)n, &t[0], k); }
        for (auto& c : t) if (!c) c = L' ';
        if (t.empty()) t = L" ";
        if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)dw.GetAddressOf()))) return false;
        D2D1_FACTORY_OPTIONS o = {}; if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED, __uuidof(ID2D1Factory), &o, (void**)d2.GetAddressOf()))) return false;
        dw->CreateTextFormat(L"Consolas", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, FS, L"uk-UA", &tf); if (!tf) return false;
        tf->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, FS * 1.45f, FS * 1.12f); tf->SetIncrementalTabStop(FS * 2.2f);
        auto l = mk(t.c_str(), (int)t.size()); if (!l) return false; UINT32 c = 0; l->GetLineMetrics(nullptr, 0, &c); std::vector<DWRITE_LINE_METRICS> lm(c); if (c) l->GetLineMetrics(lm.data(), c, &c);
        int per = (int)((PH - 2 * MY) / (FS * 1.45f)), at = 0, start = 0; for (UINT32 i = 0; i < c; i++) { at += lm[i].length; if ((int)(i + 1) % per == 0 || i + 1 == c) { rng.push_back({start, at - start}); start = at; } if (rng.size() >= 400) break; }
        if (rng.empty()) rng.push_back({0, (int)t.size()});
        for (size_t i = 0; i < rng.size(); i++) pages.push_back({PW, rng.size() == 1 ? std::max(260.f, std::min(PH, c * FS * 1.45f + 2 * MY)) : PH});
        format = T(W_text_word); int nl = 1; for (wchar_t ch : t) if (ch == L'\n') nl++; info.push_back({T(W_lines_word), fmt(L"%d", nl)}); return true;
    }
    bool render(int i, double s, int ox, int oy, int w, int h, uint32_t* px) override {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        ComPtr<IWICImagingFactory> wf; ComPtr<IWICBitmap> b; ComPtr<ID2D1RenderTarget> rt; if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(wf.GetAddressOf())))) return false;
        if (FAILED(wf->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &b))) return false;
        D2D1_RENDER_TARGET_PROPERTIES p = {D2D1_RENDER_TARGET_TYPE_SOFTWARE, {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96, D2D1_RENDER_TARGET_USAGE_NONE, D2D1_FEATURE_LEVEL_DEFAULT};
        if (FAILED(d2->CreateWicBitmapRenderTarget(b.Get(), &p, &rt))) { p.type = D2D1_RENDER_TARGET_TYPE_DEFAULT; if (FAILED(d2->CreateWicBitmapRenderTarget(b.Get(), &p, &rt))) return false; }
        auto l = mk(t.c_str() + rng[i].first, rng[i].second); if (!l) return false;
        rt->BeginDraw(); D2D1_COLOR_F wh = {1, 1, 1, 1}, ink = {.11f, .11f, .12f, 1}; rt->Clear(&wh); ComPtr<ID2D1SolidColorBrush> br; rt->CreateSolidColorBrush(ink, &br); rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        D2D1_MATRIX_3X2_F m = {}; m._11 = m._22 = (float)s; m._31 = (float)-ox; m._32 = (float)-oy; rt->SetTransform(&m); rt->DrawTextLayout({MX, MY}, l.Get(), br.Get()); rt->EndDraw();
        WICRect r = {0, 0, w, h}; return SUCCEEDED(b->CopyPixels(&r, w * 4, w * h * 4, (BYTE*)px));
    }
};
}   // namespace
VecPtr openText(const Bytes& d) { auto s = std::make_shared<TextSource>(); return s->load(d) ? s : nullptr; }
