#pragma once
#include "common.h"
#include <d3d11_1.h>
#include <dxgi1_3.h>

struct GTex {
    uint32_t serial = 0;                            // every texture has its own number, so equal numbers mean equal contents
    ComPtr<ID3D11Texture2D> tex;
    ComPtr<ID3D11ShaderResourceView> srv;
    int w = 0, h = 0;
    explicit operator bool() const { return srv != nullptr; }
    void reset() { tex.Reset(); srv.Reset(); w = h = 0; }
};
struct RTex : GTex {
    ComPtr<ID3D11RenderTargetView> rtv;
    void reset() { GTex::reset(); rtv.Reset(); }
};
struct Cut {                                         // corners cut off a box, in pixels
    float tl = 0, tr = 0, br = 0, bl = 0;
    bool any() const { return tl + tr + br + bl > 0; }
    Cut operator-(float d) const { return {std::max(0.f, tl - d), std::max(0.f, tr - d), std::max(0.f, br - d), std::max(0.f, bl - d)}; }
    static Cut all(float c) { return {c, c, c, c}; }
};
struct Pt { float x, y; };
constexpr float SLANT = .4204f, CUTH = 1.164f;       // lean of the fins (22,8 degrees), height of a cut to its width
struct Fins {                                        // a scale of slanted fins; step 0 makes it a plain rail
    float step = 7, thick = 2, low = 1, bright = 60, opacity = 1; int every = 0;      // low: height of a common fin, every: which one is taller
    Color off, lit = {.910f, .949f, 1, 1};
};
struct ImgOpt {
    bool alpha = false, draft = false, crisp = false;
    float opacity = 1, radius = 0;
    float checkPx = 8, checkA = 1, checkB = .93f;   // chequerboard shown behind transparent pictures
    float ox = 0, oy = 0;                           // chequerboard origin
};

class Gfx {
  public:
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    int vw = 0, vh = 0;
    bool lost = false, warp = false;

    bool create(HWND h);
    void destroy();
    void resize(int w, int h);
    // DIRECT: straight to the window.  GLASS: the content goes to a texture first, so that panes can blur it; with reuse the texture still
    // holds the content of the last frame and nothing has to be drawn.  KEEP: the whole frame stays in a texture and may be redrawn in parts.
    enum Mode { DIRECT, GLASS, KEEP };
    void beginFrame(Mode m, bool reuse = false);
    bool kept(Mode m) const { return scene_ && held_ == m && scene_.w == vw && scene_.h == vh; }
    void limit(const RectF* r);                     // everything outside is left as it is until limit(nullptr)
    void endContent();                              // switch to the back buffer; prepares nothing until glass() is used
    RTex window();                                  // the back buffer itself, for the player
    const RTex* scene();                            // the texture of GLASS frames, for the player to fill; then beginFrame(GLASS, true)
    void trim();                                    // give back the memory that only animations and panes need
    // Everything since beginFrame is only written down. Here it is drawn, unless it is exactly what the window shows already.
    // parts: the only places of a kept frame that have changed. False when there was nothing to do.
    bool present(const std::vector<RectF>* parts = nullptr);
    void force() { last_ = 0; }                     // the next frame is drawn in any case

    void clear(Color c);
    void rect(RectF r, Color c, float radius = 0);  // a radius is only for dots: everything else has straight edges
    void dot(float x, float y, float d, Color c) { rect({x - d / 2, y - d / 2, d, d}, c, d / 2); }
    void box(RectF r, Cut k, Color c, float slant = 0);
    void grad(RectF r, Cut k, Color a, Color b, float dx, float dy, float split = 0, float from = 0, float to = 1);      // two colours along (dx, dy); split: a hard edge between them instead
    void frame(RectF r, Cut k, float bw, Color line, Color fill = {0, 0, 0, 0}, float slant = 0, float dx = 0, float dy = 0, float far_ = 1);
    void halo(RectF r, float radius, float sigma, Color c);          // soft light around a box
    void spot(float cx, float cy, float rx, float ry, Color c);      // soft light in a place
    void horizon(RectF r, Color mid, Color side);
    void fins(RectF r, float v, const Fins& f);
    void quad(Pt a, Pt b, Pt c, Pt d, Color from, Color to, Pt p0 = {0, 0}, Pt p1 = {0, 0});      // clockwise; the colour changes from p0 to p1
    void mask(const GTex& t, RectF r, Color c, float fadeRight = 0, bool turned = false);      // turned: goes into the mirror as well
    void texture(const GTex& t, RectF dst, float opacity = 1, Cut k = {}, bool alpha = false, RectF uv = {0, 0, 1, 1});
    void glass(RectF r, Cut k, Color tint, Color edge, float opacity);
    void image(const GTex& t, RectF dst, int rot, const ImgOpt& o);   // rot: quarter turns clockwise; dst already rotated
    void clip(const RectF* r);
    // For languages written from right to left: while this is set, everything is drawn as in a mirror, only letters, pictures and most
    // signs keep facing the reader. Places are given as if nothing had happened.
    bool flip = false;

    // picture part (u0..v1 in 0..1 of the page) helpers use texture()
    GTex makeTexture(int w, int h, DXGI_FORMAT f, const void* px, int stride);
    GTex makeMipped(int w, int h, const void* bgra, int stride);      // full mip chain built on the calling thread
    RTex makeTarget(int w, int h, DXGI_FORMAT f = DXGI_FORMAT_B8G8R8A8_UNORM);
    bool grab(std::vector<uint32_t>& px, int& w, int& h);             // read the back buffer (tests)
    float edgeW = 1;                                // width of the line around a pane
    int maxTex = 16384;
    int draws = 0, skipped = 0;                     // draw calls and frames that were not needed, for the diagnostic log

  private:
    struct alignas(16) CB { float dst[4], uv0[4], uv1[4], shp[4], col[4], col2[4], prm[4], view[4], ext[4], ext2[4], cut[4], dir[4]; };
    CB cb_{};
    ComPtr<IDXGISwapChain1> sc_; bool flip_ = false;  // the window keeps the frame before the last one
    ComPtr<ID3D11RenderTargetView> bb_;
    ComPtr<ID3D11VertexShader> vs_;
    ComPtr<ID3D11PixelShader> psShape_, psLight_, psFins_, psQuad_, psMask_, psTex_, psGlass_, psDown_, psUp_, psImage_;
    ComPtr<ID3D11Buffer> buf_;
    ComPtr<ID3D11BlendState> premul_, opaque_;
    ComPtr<ID3D11SamplerState> lin_, pt_;
    ComPtr<ID3D11RasterizerState> rs_, rsClip_;
    RTex scene_;
    std::vector<RTex> down_, up_;
    bool haveScene_ = false, lim_ = false; std::vector<RectF> blurred_;      // places of the scene that are blurred already
    Mode mode_ = DIRECT, held_ = DIRECT;            // of this frame, and what the scene texture holds
    RectF limR_, clipR_; bool clipped_ = false;
    std::vector<RectF> before_; bool wholeBefore_ = true;      // what the last frame has changed
    int tw_ = 0, th_ = 0; std::atomic<uint32_t> serial_{0};

    enum Op : uint8_t { DRAW, CLEAR, COPY, BLUR };  // COPY: the scene becomes the ground of the window;  BLUR: a pane follows, blur what lies under it
    struct Cmd { CB cb; ID3D11PixelShader* ps; ComPtr<ID3D11ShaderResourceView> tex; uint32_t serial; Op op; bool blend, clip; D3D11_RECT sc; };
    std::vector<Cmd> q_; bool rec_ = false, reuse_ = false; uint64_t last_ = 0; uint32_t sceneId_ = 0;

    void bindCommon();
    void put(RectF r, RectF shape, Cut k = {}, float slant = 0);
    void draw(ID3D11PixelShader* ps, const GTex* t, bool blend = true);
    RectF seen(RectF r) const { if (flip) r.x = vw - r.r(); return r; }      // where a place comes out in the window
    void note(Op op, ID3D11PixelShader* ps, const GTex* t, bool blend);
    void issue(const CB& cb, ID3D11PixelShader* ps, ID3D11ShaderResourceView* t, bool blend);
    void play();
    void target(ID3D11RenderTargetView* v, int w, int h);
    void setTarget(const RTex& t);
    void setBackBuffer();
    void view(int w, int h);
    void blurTargets();
    void buildBlur(RectF r);
    void copyScene();
};
