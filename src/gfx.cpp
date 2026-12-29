#include "gfx.h"
#include "shaders.h"

static void c4(float* d, Color c) { d[0] = c.r; d[1] = c.g; d[2] = c.b; d[3] = c.a; }
static void r4(float* d, RectF r) { d[0] = r.x; d[1] = r.y; d[2] = r.x + r.w; d[3] = r.y + r.h; }

bool Gfx::create(HWND h) {
    destroy();
    static const D3D_FEATURE_LEVEL fl[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
    HRESULT hr = E_FAIL;
    warp = false;
    for (int t = 0; t < 4 && FAILED(hr); t++) {
        UINT f = D3D11_CREATE_DEVICE_BGRA_SUPPORT | (t % 2 ? 0 : D3D11_CREATE_DEVICE_VIDEO_SUPPORT);
        warp = t >= 2;
        hr = D3D11CreateDevice(nullptr, warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE, nullptr, f, fl, 4, D3D11_SDK_VERSION, &dev, nullptr, &ctx);
        if (hr == E_INVALIDARG) hr = D3D11CreateDevice(nullptr, warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE, nullptr, f, fl + 1, 3, D3D11_SDK_VERSION, &dev, nullptr, &ctx);
    }
    if (FAILED(hr)) { olog("D3D11CreateDevice failed %08lx", hr); return false; }
    maxTex = dev->GetFeatureLevel() >= D3D_FEATURE_LEVEL_11_0 ? 16384 : 8192;

    ComPtr<IDXGIDevice1> dd; ComPtr<IDXGIAdapter> ad; ComPtr<IDXGIFactory2> fac;
    dev.As(&dd); dd->GetAdapter(&ad); ad->GetParent(__uuidof(IDXGIFactory2), (void**)fac.GetAddressOf());
    dd->SetMaximumFrameLatency(1);
    RECT rc; GetClientRect(h, &rc);
    vw = std::max(1L, rc.right); vh = std::max(1L, rc.bottom);
    DXGI_SWAP_CHAIN_DESC1 sd = {};
    sd.Width = vw; sd.Height = vh;
    sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount = 2;
    sd.Scaling = DXGI_SCALING_NONE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    sd.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    hr = fac->CreateSwapChainForHwnd(dev.Get(), h, &sd, nullptr, nullptr, &sc_); flip_ = SUCCEEDED(hr);
    if (FAILED(hr)) { sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD; sd.Scaling = DXGI_SCALING_STRETCH; hr = fac->CreateSwapChainForHwnd(dev.Get(), h, &sd, nullptr, nullptr, &sc_); }
    if (FAILED(hr)) { olog("CreateSwapChain failed %08lx", hr); return false; }
    fac->MakeWindowAssociation(h, DXGI_MWA_NO_WINDOW_CHANGES | DXGI_MWA_NO_ALT_ENTER);

    dev->CreateVertexShader(g_vs, sizeof g_vs, nullptr, &vs_);
    dev->CreatePixelShader(g_ps_shape, sizeof g_ps_shape, nullptr, &psShape_);
    dev->CreatePixelShader(g_ps_light, sizeof g_ps_light, nullptr, &psLight_);
    dev->CreatePixelShader(g_ps_fins, sizeof g_ps_fins, nullptr, &psFins_);
    dev->CreatePixelShader(g_ps_quad, sizeof g_ps_quad, nullptr, &psQuad_);
    dev->CreatePixelShader(g_ps_mask, sizeof g_ps_mask, nullptr, &psMask_);
    dev->CreatePixelShader(g_ps_tex, sizeof g_ps_tex, nullptr, &psTex_);
    dev->CreatePixelShader(g_ps_glass, sizeof g_ps_glass, nullptr, &psGlass_);
    dev->CreatePixelShader(g_ps_down, sizeof g_ps_down, nullptr, &psDown_);
    dev->CreatePixelShader(g_ps_up, sizeof g_ps_up, nullptr, &psUp_);
    dev->CreatePixelShader(g_ps_image, sizeof g_ps_image, nullptr, &psImage_);
    if (!vs_ || !psShape_ || !psLight_ || !psFins_ || !psQuad_ || !psMask_ || !psTex_ || !psGlass_ || !psDown_ || !psUp_ || !psImage_) { olog("shader creation failed"); return false; }

    D3D11_BUFFER_DESC bd = {sizeof(CB), D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0};
    dev->CreateBuffer(&bd, nullptr, &buf_);
    D3D11_BLEND_DESC b = {};
    b.RenderTarget[0].RenderTargetWriteMask = 15;
    dev->CreateBlendState(&b, &opaque_);
    b.RenderTarget[0].BlendEnable = TRUE;
    b.RenderTarget[0].SrcBlend = b.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    b.RenderTarget[0].DestBlend = b.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    b.RenderTarget[0].BlendOp = b.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    dev->CreateBlendState(&b, &premul_);
    D3D11_SAMPLER_DESC s = {};
    s.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    s.MaxLOD = D3D11_FLOAT32_MAX; s.MaxAnisotropy = 1; s.ComparisonFunc = D3D11_COMPARISON_NEVER;
    dev->CreateSamplerState(&s, &lin_);
    s.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    dev->CreateSamplerState(&s, &pt_);
    D3D11_RASTERIZER_DESC r = {};
    r.FillMode = D3D11_FILL_SOLID; r.CullMode = D3D11_CULL_NONE; r.DepthClipEnable = TRUE;
    dev->CreateRasterizerState(&r, &rs_);
    r.ScissorEnable = TRUE;
    dev->CreateRasterizerState(&r, &rsClip_);
    lost = false;
    return true;
}
void Gfx::destroy() {
    if (ctx) { ctx->ClearState(); ctx->Flush(); }
    q_.clear(); before_.clear(); trim(); bb_.Reset(); sc_.Reset();
    vs_.Reset(); psShape_.Reset(); psLight_.Reset(); psFins_.Reset(); psQuad_.Reset(); psMask_.Reset(); psTex_.Reset(); psGlass_.Reset(); psDown_.Reset(); psUp_.Reset(); psImage_.Reset();
    buf_.Reset(); premul_.Reset(); opaque_.Reset(); lin_.Reset(); pt_.Reset(); rs_.Reset(); rsClip_.Reset();
    ctx.Reset(); dev.Reset();
}
void Gfx::resize(int w, int h) {
    w = std::max(1, w); h = std::max(1, h);
    if (!sc_ || (w == vw && h == vh && bb_)) { vw = w; vh = h; return; }
    ctx->OMSetRenderTargets(0, nullptr, nullptr);
    ID3D11ShaderResourceView* n = nullptr; ctx->PSSetShaderResources(0, 1, &n);
    bb_.Reset();
    vw = w; vh = h;
    HRESULT hr = sc_->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, 0);
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) lost = true;
    if (scene_ && (scene_.w != w || scene_.h != h)) trim(); wholeBefore_ = true; last_ = 0;
}
void Gfx::setBackBuffer() {
    if (!bb_) {
        ComPtr<ID3D11Texture2D> t;
        if (FAILED(sc_->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)t.GetAddressOf()))) return;
        dev->CreateRenderTargetView(t.Get(), nullptr, &bb_);
    }
    target(bb_.Get(), vw, vh);
}
void Gfx::setTarget(const RTex& t) { target(t.rtv.Get(), t.w, t.h); }
void Gfx::view(int w, int h) { tw_ = w; th_ = h; cb_.view[0] = 2.f / w; cb_.view[1] = -2.f / h; cb_.view[2] = (float)w; cb_.view[3] = (float)h; }
void Gfx::target(ID3D11RenderTargetView* v, int w, int h) {
    ID3D11ShaderResourceView* n = nullptr; ctx->PSSetShaderResources(0, 1, &n);
    ctx->OMSetRenderTargets(1, &v, nullptr);
    D3D11_VIEWPORT vp = {0, 0, (float)w, (float)h, 0, 1};
    ctx->RSSetViewports(1, &vp);
    view(w, h);
}
void Gfx::bindCommon() {
    ctx->ClearState();
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ctx->VSSetShader(vs_.Get(), nullptr, 0);
    ID3D11Buffer* b = buf_.Get();
    ctx->VSSetConstantBuffers(0, 1, &b); ctx->PSSetConstantBuffers(0, 1, &b);
    ID3D11SamplerState* s[2] = {lin_.Get(), pt_.Get()};
    ctx->PSSetSamplers(0, 2, s);
    ctx->RSSetState(rs_.Get());
}
void Gfx::beginFrame(Mode m, bool reuse) {
    if (!sc_) return;
    q_.clear(); rec_ = true; lim_ = clipped_ = flip = false; view(vw, vh);
    if (m != DIRECT && !scene_) { scene_ = makeTarget(vw, vh); reuse = false; if (!scene_) m = DIRECT; }
    mode_ = m; reuse_ = reuse; haveScene_ = m == GLASS;      // without content of its own a pane is simply dark: there is nothing to see through it
    if (m != DIRECT) held_ = m;
}
void Gfx::trim() { scene_.reset(); down_.clear(); up_.clear(); blurred_.clear(); held_ = DIRECT; wholeBefore_ = true; last_ = 0; }
const RTex* Gfx::scene() { if (!scene_) scene_ = makeTarget(vw, vh); if (!scene_) return nullptr; held_ = GLASS; blurred_.clear(); sceneId_++; return &scene_; }
RTex Gfx::window() {
    RTex r; last_ = 0; if (sc_ && SUCCEEDED(sc_->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)r.tex.GetAddressOf()))) { r.w = vw; r.h = vh; } return r;
}
void Gfx::endContent() { if (haveScene_) note(COPY, nullptr, nullptr, false); }
void Gfx::copyScene() {
    bindCommon();
    setBackBuffer();
    ComPtr<ID3D11Resource> dst; bb_->GetResource(&dst);
    ctx->OMSetRenderTargets(0, nullptr, nullptr);
    ctx->CopyResource(dst.Get(), scene_.tex.Get());
    setBackBuffer();
}
void Gfx::play() {
    bindCommon(); ID3D11RenderTargetView* rt = nullptr; if (!(mode_ == GLASS && reuse_)) { if (mode_ == DIRECT) { setBackBuffer(); rt = bb_.Get(); } else { blurred_.clear(); setTarget(scene_); rt = scene_.rtv.Get(); } }
    bool clip = false; D3D11_RECT sc = {};
    for (auto& c : q_) switch (c.op) {
        case CLEAR: if (rt) ctx->ClearRenderTargetView(rt, c.cb.col); break;
        case COPY: copyScene(); rt = bb_.Get(); clip = false; break;
        case BLUR: buildBlur({c.cb.dst[0], c.cb.dst[1], c.cb.dst[2] - c.cb.dst[0], c.cb.dst[3] - c.cb.dst[1]}); bindCommon(); setBackBuffer(); clip = false; break;
        case DRAW:
            if (c.clip && (!clip || memcmp(&sc, &c.sc, sizeof sc))) { ctx->RSSetScissorRects(1, &c.sc); sc = c.sc; }
            if (c.clip != clip) { ctx->RSSetState(c.clip ? rsClip_.Get() : rs_.Get()); clip = c.clip; }
            issue(c.cb, c.ps, c.tex.Get(), c.blend);
    }
}
bool Gfx::present(const std::vector<RectF>* parts) {
    if (!sc_) return false;
    rec_ = false; uint64_t h = 0xCBF29CE484222325ull; auto mix = [&](const void* p, size_t n) { const uint8_t* b = (const uint8_t*)p; for (; n >= 8; n -= 8, b += 8) { uint64_t v; memcpy(&v, b, 8); h = (h ^ v) * 0x9E3779B97F4A7C15ull; h ^= h >> 29; } };
    uint64_t head[2] = {uint64_t(mode_) << 32 | (reuse_ ? sceneId_ : 0), uint64_t(vw) << 32 | (uint32_t)vh}; mix(head, sizeof head);
    for (auto& c : q_) { uint64_t k[4] = {(uint64_t)(uintptr_t)c.ps, uint64_t(c.serial) << 32 | c.op << 2 | c.blend << 1 | c.clip, 0, 0}; if (c.clip) memcpy(k + 2, &c.sc, 16); mix(k, sizeof k); mix(&c.cb, sizeof c.cb); }
    if (!h) h = 1; if (!parts && h == last_) { q_.clear(); skipped++; return false; }
    play(); q_.clear(); last_ = parts ? 0 : h;
    HRESULT hr; bool part = mode_ == KEEP && parts && flip_ && !wholeBefore_;
    if (part) {                                          // two buffers take turns, so this one lacks the changes of the last frame as well
        std::vector<RECT> now; ComPtr<ID3D11Texture2D> bb; bindCommon(); ctx->OMSetRenderTargets(0, nullptr, nullptr); sc_->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)bb.GetAddressOf());
        auto copy = [&](const RectF& r, bool add) {
            RECT q = {clampv((LONG)floorf(r.x), 0L, (LONG)vw), clampv((LONG)floorf(r.y), 0L, (LONG)vh), clampv((LONG)ceilf(r.r()), 0L, (LONG)vw), clampv((LONG)ceilf(r.b()), 0L, (LONG)vh)}; if (q.right <= q.left || q.bottom <= q.top || !bb) return;
            D3D11_BOX b = {(UINT)q.left, (UINT)q.top, 0, (UINT)q.right, (UINT)q.bottom, 1}; ctx->CopySubresourceRegion(bb.Get(), 0, b.left, b.top, 0, scene_.tex.Get(), 0, &b); if (add) now.push_back(q);
        };
        for (auto& r : before_) copy(r, false); for (auto& r : *parts) copy(r, true);
        DXGI_PRESENT_PARAMETERS p = {(UINT)now.size(), now.data(), nullptr, nullptr}; hr = sc_->Present1(1, 0, &p);
    } else { if (mode_ == KEEP) copyScene(); hr = sc_->Present(1, 0); }
    wholeBefore_ = !(mode_ == KEEP && parts); before_.clear(); if (!wholeBefore_) before_ = *parts;
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) lost = true;
    else if (hr == DXGI_STATUS_OCCLUDED) { Sleep(8); last_ = 0; }
    return true;
}
void Gfx::clip(const RectF* r) {
    clipped_ = r || lim_; if (!clipped_) return;
    RectF c = r ? seen(*r) : limR_; if (r && lim_) { float x = std::max(c.x, limR_.x), y = std::max(c.y, limR_.y); c = {x, y, std::max(0.f, std::min(c.r(), limR_.r()) - x), std::max(0.f, std::min(c.b(), limR_.b()) - y)}; }
    float x = floorf(c.x), y = floorf(c.y); clipR_ = {x, y, ceilf(c.r()) - x, ceilf(c.b()) - y};
}
void Gfx::limit(const RectF* r) { lim_ = r != nullptr; if (r) limR_ = *r; clip(nullptr); }
void Gfx::put(RectF r, RectF shape, Cut k, float slant) {      // every primitive starts from the same state
    r4(cb_.dst, r); r4(cb_.shp, shape);
    cb_.uv0[0] = cb_.uv0[1] = cb_.uv0[3] = 0; cb_.uv0[2] = 1;
    cb_.uv1[0] = 0; cb_.uv1[1] = 1;
    cb_.cut[0] = k.tl; cb_.cut[1] = k.tr; cb_.cut[2] = k.br; cb_.cut[3] = k.bl;
    cb_.dir[0] = slant; cb_.dir[1] = 0; cb_.dir[2] = 1; cb_.dir[3] = 0;
    cb_.prm[0] = cb_.prm[1] = cb_.prm[2] = 0; cb_.prm[3] = 1;
    cb_.ext[0] = cb_.ext[1] = 0; cb_.ext[2] = 1; cb_.ext[3] = 2;
}
void Gfx::note(Op op, ID3D11PixelShader* ps, const GTex* t, bool blend) {
    q_.emplace_back(); Cmd& c = q_.back(); c.cb = cb_; c.ps = ps; c.serial = t ? t->serial : 0; if (t) c.tex = t->srv; c.op = op; c.blend = blend; c.clip = clipped_;
    c.sc = {(LONG)clipR_.x, (LONG)clipR_.y, (LONG)clipR_.r(), (LONG)clipR_.b()};
}
void Gfx::draw(ID3D11PixelShader* ps, const GTex* t, bool blend) {
    if (clipped_) { RectF q = seen({cb_.dst[0], cb_.dst[1], cb_.dst[2] - cb_.dst[0], cb_.dst[3] - cb_.dst[1]}); if (q.x >= clipR_.r() || q.r() <= clipR_.x || q.y >= clipR_.b() || q.b() <= clipR_.y) return; }      // nothing of it can be seen
    CB was; if (flip) {                                  // the shaders know nothing of it: all places move to the left of the window, and the width is counted from there to the right
        was = cb_; float w = (float)vw; for (int i : {0, 2}) { cb_.dst[i] -= w; cb_.shp[i] -= w; } if (ps == psQuad_.Get()) for (int i : {0, 2}) { cb_.ext[i] -= w; cb_.ext2[i] -= w; }
        if (ps == psGlass_.Get()) cb_.ext2[0] = -cb_.ext2[0]; cb_.view[0] = -cb_.view[0];
    }
    if (rec_) note(DRAW, ps, t, blend); else issue(cb_, ps, t ? t->srv.Get() : nullptr, blend);
    if (flip) cb_ = was;
}
void Gfx::issue(const CB& cb, ID3D11PixelShader* ps, ID3D11ShaderResourceView* t, bool blend) {
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(buf_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    memcpy(m.pData, &cb, sizeof cb);
    ctx->Unmap(buf_.Get(), 0);
    ctx->PSSetShader(ps, nullptr, 0);
    if (t) ctx->PSSetShaderResources(0, 1, &t);
    ctx->OMSetBlendState(blend ? premul_.Get() : opaque_.Get(), nullptr, 0xffffffff);
    ctx->Draw(4, 0); draws++;
}
void Gfx::clear(Color c) {
    if (lim_) { rect(limR_.grow(1), {c.r, c.g, c.b, 1}); return; }      // clearing knows no limits
    c4(cb_.col, c); note(CLEAR, nullptr, nullptr, false);
}
void Gfx::rect(RectF r, Color c, float radius) {
    if (c.a <= .001f) return;
    put(r.grow(1), r); c4(cb_.col, c); c4(cb_.col2, c); cb_.prm[0] = radius;
    draw(psShape_.Get(), nullptr);
}
static RectF leaned(RectF r, float slant) { float d = r.h * fabsf(slant) / 2 + 1; return {r.x - d, r.y - 1, r.w + 2 * d, r.h + 2}; }
void Gfx::box(RectF r, Cut k, Color c, float slant) {
    if (c.a <= .001f) return;
    put(leaned(r, slant), r, k, slant); c4(cb_.col, c); c4(cb_.col2, c);
    draw(psShape_.Get(), nullptr);
}
void Gfx::grad(RectF r, Cut k, Color a, Color b, float dx, float dy, float split, float from, float to) {
    float l = sqrtf(dx * dx + dy * dy); if (l <= 0) return;
    put(r.grow(1), r, k); c4(cb_.col, a); c4(cb_.col2, b);
    cb_.dir[1] = dx / l; cb_.dir[2] = dy / l; cb_.dir[3] = split; cb_.ext[0] = 1; cb_.ext[1] = from; cb_.ext[2] = 1 / std::max(.001f, to - from);
    draw(psShape_.Get(), nullptr);
}
void Gfx::frame(RectF r, Cut k, float bw, Color line, Color fill, float slant, float dx, float dy, float far_) {
    float l = sqrtf(dx * dx + dy * dy);
    put(leaned(r, slant), r, k, slant); c4(cb_.col, fill); c4(cb_.col2, line); cb_.prm[2] = bw; cb_.ext[0] = far_;
    if (l > 0) { cb_.dir[1] = dx / l; cb_.dir[2] = dy / l; }
    draw(psShape_.Get(), nullptr);
}
void Gfx::halo(RectF r, float radius, float sigma, Color c) {
    if (c.a <= .001f) return;
    put(r.grow(sigma * 1.2f), r); c4(cb_.col, c); c4(cb_.col2, c); cb_.prm[0] = std::max(radius, 1.f); cb_.prm[1] = sigma;
    draw(psShape_.Get(), nullptr);
}
void Gfx::spot(float cx, float cy, float rx, float ry, Color c) {
    if (c.a <= .001f) return; RectF r = {cx - rx, cy - ry, 2 * rx, 2 * ry};
    put(r, r); c4(cb_.col, c); c4(cb_.col2, c);
    draw(psLight_.Get(), nullptr);
}
void Gfx::horizon(RectF r, Color mid, Color side) {
    put({r.x, r.y - 1, r.w, r.h + 2}, r); c4(cb_.col, mid); c4(cb_.col2, side); cb_.ext[0] = 1;
    draw(psLight_.Get(), nullptr);
}
void Gfx::fins(RectF r, float v, const Fins& f) {
    float s = f.step > 0 ? r.w / std::max(1.f, roundf(r.w / f.step)) : 0;      // a whole number of fins
    put({r.x - 1, r.y - 1, r.w + (f.step > 0 ? r.h * SLANT : 0) + 2, r.h + 2}, r, {}, f.step > 0 ? SLANT : 0); c4(cb_.col, f.off); c4(cb_.col2, f.lit);
    cb_.ext[0] = s; cb_.ext[1] = f.thick; cb_.ext[2] = v; cb_.ext[3] = f.bright; cb_.ext2[0] = f.low; cb_.ext2[1] = (float)f.every; cb_.prm[3] = f.opacity;
    draw(psFins_.Get(), nullptr);
}
void Gfx::quad(Pt a, Pt b, Pt c, Pt d, Color from, Color to, Pt p0, Pt p1) {
    float x0 = std::min({a.x, b.x, c.x, d.x}), y0 = std::min({a.y, b.y, c.y, d.y}), x1 = std::max({a.x, b.x, c.x, d.x}), y1 = std::max({a.y, b.y, c.y, d.y});
    put(RectF{x0, y0, x1 - x0, y1 - y0}.grow(1), {p0.x, p0.y, p1.x - p0.x, p1.y - p0.y}); c4(cb_.col, from); c4(cb_.col2, to);
    cb_.ext[0] = a.x; cb_.ext[1] = a.y; cb_.ext[2] = b.x; cb_.ext[3] = b.y; cb_.ext2[0] = c.x; cb_.ext2[1] = c.y; cb_.ext2[2] = d.x; cb_.ext2[3] = d.y;
    draw(psQuad_.Get(), nullptr);
}
void Gfx::mask(const GTex& t, RectF r, Color c, float fade, bool turned) {
    if (!t) return;
    put(r, r); c4(cb_.col, c); cb_.ext[0] = fade; if (flip && !turned) { cb_.uv0[0] = 1; cb_.uv0[2] = -1; }
    draw(psMask_.Get(), &t);
}
void Gfx::texture(const GTex& t, RectF dst, float op, Cut k, bool alpha, RectF uv) {
    if (!t) return;
    put(dst, dst, k);
    cb_.uv0[0] = flip ? uv.r() : uv.x; cb_.uv0[1] = uv.y; cb_.uv0[2] = flip ? -uv.w : uv.w; cb_.uv0[3] = 0; cb_.uv1[0] = 0; cb_.uv1[1] = uv.h;
    cb_.prm[3] = op; cb_.ext[2] = alpha ? 1.f : 0.f;
    draw(psTex_.Get(), &t);
}
void Gfx::image(const GTex& t, RectF d, int rot, const ImgOpt& o) {
    if (!t) return;
    put(d, d);
    RectF q = o.radius > 0 ? d.grow(1) : d;
    // map the (possibly rotated) destination back to texture coordinates
    float ax[4][6] = {{0, 0, 1, 0, 0, 1}, {0, 1, 0, -1, 1, 0}, {1, 1, -1, 0, 0, -1}, {1, 0, 0, 1, -1, 0}};
    float* m = ax[rot & 3];
    float x0 = (q.x - d.x) / d.w, y0 = (q.y - d.y) / d.h, sx = q.w / d.w, sy = q.h / d.h;
    cb_.uv0[0] = m[0] + m[2] * x0 + m[4] * y0; cb_.uv0[1] = m[1] + m[3] * x0 + m[5] * y0;
    cb_.uv0[2] = m[2] * sx; cb_.uv0[3] = m[3] * sx; cb_.uv1[0] = m[4] * sy; cb_.uv1[1] = m[5] * sy;
    if (o.radius > 0) r4(cb_.dst, q);
    float scale = ((rot & 1) ? d.h : d.w) / t.w;
    cb_.ext[0] = (float)t.w; cb_.ext[1] = (float)t.h; cb_.ext[2] = scale;
    cb_.ext[3] = float((o.alpha ? 1 : 0) | (o.draft ? 2 : 0) | (o.crisp ? 4 : 0));
    cb_.ext2[0] = o.checkPx; cb_.ext2[1] = o.checkA; cb_.ext2[2] = o.checkB; cb_.ext2[3] = 0;
    cb_.shp[0] = o.ox; cb_.shp[1] = o.oy;
    cb_.prm[0] = o.radius; cb_.prm[3] = o.opacity;
    draw(psImage_.Get(), &t);
}

// ---------------------------------------------------------------- glass
void Gfx::blurTargets() {
    if (!down_.empty()) return;
    int w = vw, h = vh; for (int i = 0; i < 4; i++) { w = std::max(1, w / 2); h = std::max(1, h / 2); down_.push_back(makeTarget(w, h)); if (i < 3) up_.push_back(makeTarget(w, h)); }
}
void Gfx::buildBlur(RectF r) {                            // only what a pane covers, with a margin for the light that comes from beside it
    for (auto& q : blurred_) if (r.x >= q.x && r.y >= q.y && r.r() <= q.r() && r.b() <= q.b()) return;
    blurred_.push_back(r); r = r.grow(40); const GTex* s = &scene_; bindCommon(); ctx->RSSetState(rsClip_.Get());
    auto pass = [&](RTex& t, ID3D11PixelShader* ps) {
        if (!t || !*s) return; setTarget(t); float kx = (float)t.w / vw, ky = (float)t.h / vh;
        D3D11_RECT q = {(LONG)floorf(r.x * kx) - 1, (LONG)floorf(r.y * ky) - 1, (LONG)ceilf(r.r() * kx) + 1, (LONG)ceilf(r.b() * ky) + 1}; ctx->RSSetScissorRects(1, &q);
        put({0, 0, (float)t.w, (float)t.h}, {0, 0, 1, 1}); cb_.ext[0] = 1.f / s->w; cb_.ext[1] = 1.f / s->h; issue(cb_, ps, s->srv.Get(), false); s = &t;
    };
    for (auto& t : down_) pass(t, psDown_.Get()); for (int i = 2; i >= 0; i--) pass(up_[i], psUp_.Get());
}
void Gfx::glass(RectF r, Cut k, Color tint, Color edge, float op) {
    if (op <= 0.002f) return;
    if (haveScene_) { blurTargets(); if (up_.empty() || !up_[0]) haveScene_ = false; }
    if (!haveScene_) { frame(r, k, std::max(1.f, roundf(edgeW)), edge.with(op), {tint.r, tint.g, tint.b, op}); return; }
    RectF q = seen(r); r4(cb_.dst, {floorf(std::max(0.f, q.x)), floorf(std::max(0.f, q.y)), 0, 0}); cb_.dst[2] = ceilf(std::min(q.r(), (float)vw)); cb_.dst[3] = ceilf(std::min(q.b(), (float)vh)); note(BLUR, nullptr, nullptr, false);
    put(r.grow(1), r, k); c4(cb_.col, tint); c4(cb_.col2, edge);
    cb_.prm[2] = std::max(1.f, roundf(edgeW)); cb_.prm[3] = op; cb_.ext2[0] = 1.f / tw_; cb_.ext2[1] = 1.f / th_;
    draw(psGlass_.Get(), &up_[0]);
}

// ---------------------------------------------------------------- resources
GTex Gfx::makeTexture(int w, int h, DXGI_FORMAT f, const void* px, int stride) {
    GTex t;
    if (!dev || w <= 0 || h <= 0 || w > maxTex || h > maxTex) return t;
    D3D11_TEXTURE2D_DESC d = {(UINT)w, (UINT)h, 1, 1, f, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE, 0, 0};
    D3D11_SUBRESOURCE_DATA s = {px, (UINT)stride, 0};
    if (FAILED(dev->CreateTexture2D(&d, px ? &s : nullptr, &t.tex))) return t;
    dev->CreateShaderResourceView(t.tex.Get(), nullptr, &t.srv);
    t.w = w; t.h = h; t.serial = ++serial_;
    return t;
}
RTex Gfx::makeTarget(int w, int h, DXGI_FORMAT f) {
    RTex t;
    D3D11_TEXTURE2D_DESC d = {(UINT)w, (UINT)h, 1, 1, f, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, 0, 0};
    if (FAILED(dev->CreateTexture2D(&d, nullptr, &t.tex))) return t;
    dev->CreateShaderResourceView(t.tex.Get(), nullptr, &t.srv);
    dev->CreateRenderTargetView(t.tex.Get(), nullptr, &t.rtv);
    t.w = w; t.h = h; t.serial = ++serial_;
    return t;
}
GTex Gfx::makeMipped(int w, int h, const void* bgra, int stride) {
    GTex t;
    if (!dev || w <= 0 || h <= 0 || w > maxTex || h > maxTex) return t;
    std::vector<Bytes> lv;
    std::vector<D3D11_SUBRESOURCE_DATA> sd;
    sd.push_back({bgra, (UINT)stride, 0});
    const uint8_t* src = (const uint8_t*)bgra; int sw = w, sh = h, ss = stride;
    while (sw > 1 || sh > 1) {
        int dw = std::max(1, sw / 2), dh = std::max(1, sh / 2), ds = dw * 4;
        lv.emplace_back((size_t)ds * dh);
        uint8_t* out = lv.back().data();
        parallelRows(dh, [&](int a, int b) {
            for (int y = a; y < b; y++) {
                const uint8_t* p0 = src + (size_t)ss * std::min(y * 2, sh - 1);
                const uint8_t* p1 = src + (size_t)ss * std::min(y * 2 + 1, sh - 1);
                uint8_t* o = out + (size_t)ds * y;
                if (sw >= 2) for (int x = 0; x < dw; x++, p0 += 8, p1 += 8, o += 4)
                    for (int c = 0; c < 4; c++) o[c] = uint8_t((p0[c] + p0[c + 4] + p1[c] + p1[c + 4] + 2) >> 2);
                else for (int c = 0; c < 4; c++) o[c] = uint8_t((p0[c] + p1[c] + 1) >> 1);
            }
        }, 256);
        sd.push_back({out, (UINT)ds, 0});
        src = out; sw = dw; sh = dh; ss = ds;
    }
    D3D11_TEXTURE2D_DESC d = {(UINT)w, (UINT)h, (UINT)sd.size(), 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0};
    if (FAILED(dev->CreateTexture2D(&d, sd.data(), &t.tex))) return t;
    dev->CreateShaderResourceView(t.tex.Get(), nullptr, &t.srv);
    t.w = w; t.h = h; t.serial = ++serial_;
    return t;
}
bool Gfx::grab(std::vector<uint32_t>& px, int& w, int& h) {
    ComPtr<ID3D11Texture2D> t, s;
    if (FAILED(sc_->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)t.GetAddressOf()))) return false;
    D3D11_TEXTURE2D_DESC d; t->GetDesc(&d);
    d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0;
    if (FAILED(dev->CreateTexture2D(&d, nullptr, &s))) return false;
    ctx->CopyResource(s.Get(), t.Get());
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(s.Get(), 0, D3D11_MAP_READ, 0, &m))) return false;
    w = d.Width; h = d.Height; px.resize((size_t)w * h);
    for (int y = 0; y < h; y++) memcpy(&px[(size_t)y * w], (char*)m.pData + (size_t)m.RowPitch * y, (size_t)w * 4);
    ctx->Unmap(s.Get(), 0);
    return true;
}
