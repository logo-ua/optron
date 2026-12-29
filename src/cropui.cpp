// Framing a photo: the frame lies on the picture itself and always shows exactly what will be in the file
#include "app.h"
#include "crop.h"
#include "pixels.h"
#include <numeric>
using namespace pal;

static const int kRatio[6][2] = {{0, 0}, {-1, -1}, {1, 1}, {4, 3}, {3, 2}, {16, 9}};      // free, as the picture, fixed ones
enum { AT_L = 1, AT_R = 2, AT_T = 4, AT_B = 8, AT_IN = 16, AT_NEW = 32 };                  // what the mouse holds

bool App::canCrop() const { return pic && kind == K_IMAGE && !pic->anim && pic->crop != CROP_NO && !ql && !loading && !failed && pic->w >= 16 && pic->h >= 16; }
bool App::cropWhole() const { return fr.w >= cw - .5 && fr.h >= ch - .5; }
void App::startCrop() {
    if (fr.on || kind != K_IMAGE || ql || loading) return; if (!canCrop()) { toast(pic && pic->anim ? T(W_no_anim) : T(W_no_lossless), I_CROP); return; }
    if (slide) toggleSlide(); infoOn = menuOn = helpOn = false; fr.on = true; fr.busy = false; fr.grab = 0; fr.tall = ch > cw; fr.x = fr.y = 0; fr.w = cw; fr.h = ch; int r = fr.ratio; fr.ratio = 0; cropSettle(false); if (r) cropRatio(r); fit = true; tgt = fitView(); poke();
}
void App::endCrop() { if (!fr.on) return; fr.on = fr.busy = false; fr.grab = 0; if (GetCapture() == h) ReleaseCapture(); if (canvasMode()) doFit(); poke(); }
bool App::cropSides(int& a, int& b) const {              // proportions of the frame, false when it is free
    if (!fr.ratio) return false; a = kRatio[fr.ratio][0]; b = kRatio[fr.ratio][1]; if (a < 0) { a = (int)std::max(cw, ch); b = (int)std::min(cw, ch); } if (fr.tall) std::swap(a, b); int g0 = std::gcd(a, b); a /= g0; b /= g0; return true;
}
void App::cropSize(double& w, double& hh, double mw, double mh) const {      // the nearest size with the chosen proportions, exact to the pixel when they are simple
    int a, b; if (!cropSides(a, b)) return; double r = (double)a / b; w = std::max(1.0, std::min({w, mw, mh * r}));
    if (a <= 64 && b <= 64) { double k = std::max(1.0, floor(w / a + .5)); while (k > 1 && (k * a > mw + .01 || k * b > mh + .01)) k--; w = k * a; hh = k * b; } else { w = round(w); hh = std::min(floor(mh + .01), std::max(1.0, round(w / r))); }
}
// Whole pixels; two sides of a frame in a JPEG file stand on the grid of its blocks. keep: the size stays, only the place gives way
void App::cropSettle(bool keep) {
    int o = turned(pic->orient, rot), sw = pic->orient >= 5 ? pic->h : pic->w, sh = pic->orient >= 5 ? pic->w : pic->h, gx = pic->gridW, gy = pic->gridH, mn = 16;
    auto at = [&](double x, double y, double& u, double& v) { switch (o) { case 2: u = sw - x; v = y; break; case 3: u = sw - x; v = sh - y; break; case 4: u = x; v = sh - y; break; case 5: u = y; v = x; break; case 6: u = y; v = sh - x; break; case 7: u = sw - y; v = sh - x; break; case 8: u = sw - y; v = x; break; default: u = x; v = y; } };
    double u0, v0, u1, v1; at(fr.x, fr.y, u0, v0); at(fr.x + fr.w, fr.y + fr.h, u1, v1); if (u0 > u1) std::swap(u0, u1); if (v0 > v1) std::swap(v0, v1);
    auto axis = [&](double p, double q, int size, int grid, int& from, int& len) {
        int least = std::min(mn, size);
        if (keep) { len = clampv((int)lround(q - p), 1, size); from = std::max(0, (int)lround(p / grid) * grid); if (from + len > size) from = (size - len) / grid * grid; }
        else { int to = clampv((int)lround(q), least, size); from = clampv((int)lround(p / grid) * grid, 0, (to - least) / grid * grid); len = to - from; }
    };
    RectI s; axis(u0, u1, sw, gx, s.x, s.w); axis(v0, v1, sh, gy, s.y, s.h); RectI d = shownRect(o, sw, sh, s); fr.sx = s.x; fr.sy = s.y; fr.sw = s.w; fr.sh = s.h; fr.x = d.x; fr.y = d.y; fr.w = d.w; fr.h = d.h; invalidate();
}
void App::cropRatio(int r) {
    bool wide = fr.w >= cw - 1 || fr.h >= ch - 1; double area = fr.w * fr.h, cx = fr.x + fr.w / 2, cy = fr.y + fr.h / 2; fr.ratio = r; int a, b; if (!cropSides(a, b)) { invalidate(); return; }
    double w = wide ? cw : sqrt(area * a / b), hh = 0; cropSize(w, hh, cw, ch); fr.w = w; fr.h = hh; fr.x = clampv(cx - w / 2, 0.0, cw - w); fr.y = clampv(cy - hh / 2, 0.0, ch - hh); cropSettle(true);
}
void App::cropSwap() { if (fr.ratio) { fr.tall = !fr.tall; cropRatio(fr.ratio); return; } double cx = fr.x + fr.w / 2, cy = fr.y + fr.h / 2, k = std::min({1.0, cw / fr.h, ch / fr.w}), w = round(fr.h * k), hh = round(fr.w * k); fr.w = w; fr.h = hh; fr.x = clampv(cx - w / 2, 0.0, cw - w); fr.y = clampv(cy - hh / 2, 0.0, ch - hh); cropSettle(true); }
void App::cropTurn(int d) {                               // the frame turns with the picture; what it holds stays the same
    double H0 = ch, W0 = cw, x = fr.x, y = fr.y, w = fr.w, hh = fr.h; rotate(d); if (d > 0) { fr.x = H0 - y - hh; fr.y = x; } else { fr.x = y; fr.y = W0 - x - w; } fr.w = hh; fr.h = w; fr.tall = !fr.tall; cropSettle(true);
}

// ================================================================= mouse and keys
RectF App::cropBox() { RectF p = pageRect(0, cur); double kx = p.w / cw, ky = p.h / ch; float x = roundf(float(p.x + fr.x * kx)), y = roundf(float(p.y + fr.y * ky)); return {x, y, std::max(2.f, roundf(float(p.x + (fr.x + fr.w) * kx)) - x), std::max(2.f, roundf(float(p.y + (fr.y + fr.h) * ky)) - y)}; }
int App::cropAt(float x, float y) {
    RectF f = cropBox(); float out = D(16), ix = std::min(D(12), f.w * .25f), iy = std::min(D(12), f.h * .25f); if (!f.grow(out).has(x, y)) return AT_NEW;
    int p = (x < f.x + ix ? AT_L : x >= f.r() - ix ? AT_R : 0) | (y < f.y + iy ? AT_T : y >= f.b() - iy ? AT_B : 0);
    float c = D(26); if (p == AT_L || p == AT_R) p |= y < f.y + std::min(c, f.h * .25f) ? AT_T : y > f.b() - std::min(c, f.h * .25f) ? AT_B : 0; else if (p == AT_T || p == AT_B) p |= x < f.x + std::min(c, f.w * .25f) ? AT_L : x > f.r() - std::min(c, f.w * .25f) ? AT_R : 0;      // corners are easier to catch
    return p ? p : cropWhole() ? AT_NEW : AT_IN;
}
LPCWSTR App::cropCursor() { switch (fr.grab ? fr.grab : cropAt(mx, my)) { case AT_L: case AT_R: return IDC_SIZEWE; case AT_T: case AT_B: return IDC_SIZENS; case AT_L | AT_T: case AT_R | AT_B: return IDC_SIZENWSE; case AT_R | AT_T: case AT_L | AT_B: return IDC_SIZENESW; case AT_IN: return IDC_SIZEALL; } return IDC_CROSS; }
void App::cropGrab(float x, float y) {
    if (fr.busy) return; double px = (x - cur.x) / cur.z, py = (y - cur.y) / cur.z; fr.grab = cropAt(x, y); fr.moved = false; fr.px = x; fr.py = y; fr.was = {fr.x, fr.y, fr.w, fr.h};
    if (fr.grab == AT_NEW) { fr.was = {clampv(px, 0.0, cw), clampv(py, 0.0, ch), 0, 0}; fr.gx = fr.gy = 0; return; }
    fr.gx = px - (fr.grab & AT_R ? fr.x + fr.w : fr.x); fr.gy = py - (fr.grab & AT_B ? fr.y + fr.h : fr.y);
}
void App::cropDrag() {
    double px = (mx - cur.x) / cur.z - fr.gx, py = (my - cur.y) / cur.z - fr.gy, W0 = cw, H0 = ch, mn = std::min({16.0, W0, H0}); const RectD& s = fr.was; int k = fr.grab, a, b; bool fixed = cropSides(a, b);
    if (k == AT_IN) { fr.x = clampv(px, 0.0, W0 - s.w); fr.y = clampv(py, 0.0, H0 - s.h); fr.w = s.w; fr.h = s.h; cropSettle(true); return; }
    if (k == AT_NEW) k = (px < s.x ? AT_L : AT_R) | (py < s.y ? AT_T : AT_B);
    double x0 = s.x, y0 = s.y, x1 = s.x + s.w, y1 = s.y + s.h; if (k & AT_L) x0 = clampv(px, 0.0, std::max(0.0, x1 - mn)); if (k & AT_R) x1 = clampv(px, std::min(W0, x0 + mn), W0); if (k & AT_T) y0 = clampv(py, 0.0, std::max(0.0, y1 - mn)); if (k & AT_B) y1 = clampv(py, std::min(H0, y0 + mn), H0);
    if (!fixed) { fr.x = x0; fr.y = y0; fr.w = x1 - x0; fr.h = y1 - y0; cropSettle(false); return; }
    double r = (double)a / b, w = x1 - x0, hh = y1 - y0, mw = k & AT_L ? x1 : k & AT_R ? W0 - x0 : W0, mh = k & AT_T ? y1 : k & AT_B ? H0 - y0 : H0; bool side = !(k & (AT_T | AT_B)), up = !(k & (AT_L | AT_R)); w = side ? w : up ? hh * r : std::max(w, hh * r); cropSize(w, hh, mw, mh);
    fr.w = w; fr.h = hh; fr.x = k & AT_L ? x1 - w : k & AT_R ? x0 : clampv(s.x + s.w / 2 - w / 2, 0.0, W0 - w); fr.y = k & AT_T ? y1 - hh : k & AT_B ? y0 : clampv(s.y + s.h / 2 - hh / 2, 0.0, H0 - hh); cropSettle(true);
}
void App::cropStep() {                                    // a handle at the edge of the window pulls the picture along
    if (!fr.grab || !fr.moved || !canPan()) return; float m = D(30), dx = mx < m ? m - mx : mx > W() - m ? W() - m - mx : 0, dy = my < m ? m - my : my > H() - m ? H() - m - my : 0; if (!dx && !dy) return;
    View v = tgt; v.x += clampv(dx, -m, m) * dt * 14; v.y += clampv(dy, -m, m) * dt * 14; clampView(v); if (v.x == tgt.x && v.y == tgt.y) return; fit = false; tgt = cur = v; cropDrag(); live = true;
}
void App::cropKey(WPARAM k, bool ctrl, bool shift) {
    if (k == VK_ESCAPE) { if (!fr.busy) endCrop(); return; } if (fr.busy) return;
    int dx = k == VK_LEFT ? -1 : k == VK_RIGHT ? 1 : 0, dy = k == VK_UP ? -1 : k == VK_DOWN ? 1 : 0;
    if (dx || dy) {                                       // by one pixel, or by the smallest step the file allows
        for (int step : {1, 8, 16, 32}) {
            double q = step * (ctrl ? 10 : 1), x = fr.x, y = fr.y, w = fr.w, hh = fr.h; int a, b;
            if (!shift) { fr.x = clampv(x + dx * q, 0.0, cw - w); fr.y = clampv(y + dy * q, 0.0, ch - hh); cropSettle(true); }
            else if (cropSides(a, b)) { double n = w + (dx + dy) * q * a, m = 0; cropSize(n, m, cw - x, ch - y); fr.w = n; fr.h = m; cropSettle(true); }
            else { fr.w = clampv(w + dx * q, 16.0, cw - x); fr.h = clampv(hh + dy * q, 16.0, ch - y); cropSettle(false); }
            if (fr.x != x || fr.y != y || fr.w != w || fr.h != hh) return;
        }
        return;
    }
    switch (k) {
        case VK_RETURN: saveCrop(true); return; case 'X': cropSwap(); return; case 'R': cropTurn(shift ? -1 : 1); return; case 'L': cropTurn(-1); return; case 'F': case VK_F11: toggleFull(); return; case VK_F1: case VK_OEM_2: helpOn = true; return;
        case VK_OEM_PLUS: case VK_ADD: zoomAt(1.25, W() / 2, H() / 2); return; case VK_OEM_MINUS: case VK_SUBTRACT: zoomAt(.8, W() / 2, H() / 2); return; case '0': case VK_NUMPAD0: doFit(); return; case '1': case VK_NUMPAD1: setZoom(1); return;
    }
}
void App::saveCrop(bool replace) {
    if (!fr.on || fr.busy) return; if (cropWhole() && !rot) { endCrop(); return; }
    CropJob j; j.path = path; j.as = pic->crop; j.deep = pic->deep; j.replace = replace && pic->crop == CROP_SAME && pic->pages <= 1; j.page = page; j.orient = turned(pic->orient, rot); j.r = {fr.sx, fr.sy, fr.sw, fr.sh}; fr.busy = true; fr.grab = 0; fr.t = nowSec();
    int G = gen; HWND w = h; saving++; misc_.post([=, this] { CropDone* d = new CropDone(cropFile(w, j)); d->replaced = j.replace; saving--; if (!PostMessageW(w, WM_CROP, G, (LPARAM)d)) delete d; }); invalidate();
}
void App::cropSaved(int G, CropDone* d) {
    if (G != gen || !fr.on) return; fr.busy = false; if (d->path.empty()) { toast(d->error, I_CROP); return; }
    wstring p = d->path; cache.erase(path); cache.erase(p); int i = idx; fr.on = false;
    if (p != path) { size_t k = 0; while (k < list.size() && _wcsicmp(list[k].c_str(), p.c_str())) k++; if (k == list.size()) { k = i >= 0 ? i + 1 : 0; list.insert(list.begin() + k, p); } idx = (int)k; }
    open(p, true); toast(d->kept ? wstring(T(W_saved_beside)) : d->replaced ? wstring(T(W_saved_binned)) : T(W_saved_as) + apart(nameOf(p)), I_CHECK);
}

// ================================================================= picture of it
RectF App::cropArea() { float x = D(36), y = D(72); return {x, y, std::max(16.f, W() - 2 * x), std::max(16.f, H() - y - D(cropRows() > 1 ? 112 : 62) - D(26))}; }
void App::drawCrop(float a) {
    turn(false); cropStep(); RectF f = cropBox(); float k = anim(ID_A_FRAME, fr.grab && fr.moved ? 1.f : 0, 14), lw = std::max(1.f, roundf(1.25f * S)); Color shade = glass.with(lerpf(.68f, .52f, k) * a);
    g.rect({0, 0, W(), f.y}, shade); g.rect({0, f.b(), W(), H() - f.b()}, shade); g.rect({0, f.y, f.x, f.h}, shade); g.rect({f.r(), f.y, W() - f.r(), f.h}, shade);
    float t = lerpf(.16f, .5f, k) * a; if (f.w > D(90) && f.h > D(90)) for (int i = 1; i < 3; i++) { float x = roundf(f.x + f.w * i / 3), y = roundf(f.y + f.h * i / 3); g.rect({x, f.y, lw, f.h}, ice.with(t)); g.rect({f.x, y, f.w, lw}, ice.with(t)); }      // thirds
    auto bar = [&](RectF r, Color c) { g.rect(r, c); }; Color line_ = ice.with(.9f * a); bar({f.x, f.y, f.w, lw}, line_); bar({f.x, f.b() - lw, f.w, lw}, line_); bar({f.x, f.y, lw, f.h}, line_); bar({f.r() - lw, f.y, lw, f.h}, line_);
    int hot_ = fr.busy ? 0 : fr.grab ? fr.grab : inside && !menuOn && !helpOn && !overUi() ? cropAt(mx, my) : 0; if (hot_ >= AT_IN) hot_ = 0; float n = std::min({D(24), f.w * .3f, f.h * .3f}), th = roundf(D(3.5f)), o = th - lw;
    for (int c = 0; c < 4; c++) {                        // corners stand outside the frame, so they hide nothing
        bool r = c & 1, b = c & 2; int id = (r ? AT_R : AT_L) | (b ? AT_B : AT_T); float v = anim(ID_A_FRAME + 1 + c, hot_ == id ? 1.f : 0, 20), x = r ? f.r() + o : f.x - o, y = b ? f.b() + o : f.y - o; Color q = mix(ice, sky, v).with(a);
        float m = n + D(5) * v; g.rect({r ? x - m : x, b ? y - th : y, m, th}, q); g.rect({r ? x - th : x, b ? y - m : y, th, m}, q);      // what the mouse can take turns blue and grows a little
    }
    if (f.w > D(200)) for (int s = 0; s < 2; s++) { float v = anim(ID_A_FRAME + 5 + s, hot_ == (s ? AT_B : AT_T) ? 1.f : 0, 20), y = s ? f.b() + o - th : f.y - o; float m = n + D(10) * v; g.rect({roundf(f.cx() - m / 2), y, roundf(m), th}, mix(ice, sky, v).with(a)); }
    if (f.h > D(200)) for (int s = 0; s < 2; s++) { float v = anim(ID_A_FRAME + 7 + s, hot_ == (s ? AT_R : AT_L) ? 1.f : 0, 20), x = s ? f.r() + o - th : f.x - o; float m = n + D(10) * v; g.rect({x, roundf(f.cy() - m / 2), th, roundf(m)}, mix(ice, sky, v).with(a)); }
    turn(rtl());
}
wstring App::cropNote() { size_t e = pic->format.find(L' '); wstring f = pic->format.substr(0, e); return pic->crop == CROP_PNG ? wstring(T(W_copy_png)) : pic->crop == CROP_JPEG ? T(W_raw_jpeg) : f + T(W_lossless); }
static wstring tabName(int i, bool tall) { const wchar_t* t[2][6] = {{T(W_free_form), T(W_original), L"1:1", L"4:3", L"3:2", L"16:9"}, {T(W_free_form), T(W_original), L"1:1", L"3:4", L"2:3", L"9:16"}}; return t[tall][i]; }
int App::cropRows() {                                     // how the console fits into the window; widths of its parts are kept for drawing
    float fs = D(15); bool copy = pic->crop != CROP_SAME || pic->pages > 1; fr.name = pic->crop == CROP_PNG ? T(W_save_png) : pic->crop == CROP_JPEG ? T(W_save_jpeg) : copy ? T(W_save_copy) : T(W_save_word); auto bw = [&](const wstring& s) { return ceilf(tx.width(s, fs, W_MED)) + D(32); };
    fr.bw[0] = bw(T(W_cancel_word)); fr.bw[1] = copy ? 0 : bw(T(W_save_copy)); fr.bw[2] = bw(fr.name); fr.skip = false; fr.tabs = 0; for (int i = 0; i < 6; i++) fr.tabs += ceilf(tx.width(tabName(i, fr.tall), fs, W_REG, TF_TNUM)) + D(20);
    fr.tools = fr.tabs + D(15) + D(80); fr.ends = fr.bw[0] + fr.bw[1] + fr.bw[2] + D(copy ? 10 : 20); if (fr.tools + fr.ends + D(20 + 64) <= W()) return 1;
    if (fr.tools + D(52) > W() && fr.ratio != 1) { fr.skip = true; fr.tools -= ceilf(tx.width(T(W_original), fs, W_REG, TF_TNUM)) + D(20); } return 2;
}
void App::drawCropBar(float a) {
    int rows = cropRows(); float b = D(40), hh = D(rows > 1 ? 112 : 62), w = rows > 1 ? std::max(fr.tools, fr.ends) + D(24) : fr.tools + D(20) + fr.ends + D(24), dv = D(15); w = std::min(w, W() - D(12)); RectF r = console(w, hh, a);
    float cy = r.y + D(rows > 1 ? 30 : 32), x = rows > 1 ? roundf(r.cx() - fr.tools / 2) : r.x + D(8);
    for (int i = 0; i < 6; i++) { if (i == 1 && fr.skip) continue; wstring s = tabName(i, fr.tall); float tw = ceilf(tx.width(s, D(15), W_REG, TF_TNUM)) + D(20); if (tab(ID_CROPR + i, {x, cy - b / 2, tw, b}, s, a, fr.ratio == i, fr.busy)) later.push_back([=, this] { if (fr.on) cropRatio(i); }); x += tw; }
    float n = D(18); g.box({roundf(x + dv / 2), cy - n / 2, std::max(1.f, 1.5f * S), n}, {}, mist.with(.32f * a), SLANT); x += dv;
    if (iconBtn(ID_CROPX, {x, cy - b / 2, b, b}, I_SWAP, K(W_swap_frame, L"X"), a, false, 20, fr.busy)) later.push_back([this] { if (fr.on) cropSwap(); }); x += b;
    if (iconBtn(ID_ROT, {x, cy - b / 2, b, b}, I_ROTR, K(W_rotate, L"R"), a, false, 20, fr.busy)) later.push_back([this] { if (fr.on) cropTurn(1); });
    float bh = D(38), y = rows > 1 ? r.y + D(60) : cy - bh / 2, xr = rows > 1 ? roundf(r.cx() + fr.ends / 2) : r.r() - D(12); bool none = cropWhole() && !rot;
    if (fr.busy) { drawBusy(xr - fr.ends / 2, y + bh / 2, a, 13); return; }
    RectF q = {xr - fr.bw[2], y, fr.bw[2], bh}; if (button(ID_CROPS, q, fr.name, a, none ? 3 : 1)) later.push_back([this] { saveCrop(true); }); if (hot == ID_CROPS) tipFor(ID_CROPS, q, fr.bw[1] > 0 ? K(W_replace_file, L"Enter") : K(W_new_beside, L"Enter")); xr -= fr.bw[2] + D(10);
    if (fr.bw[1] > 0) { q = {xr - fr.bw[1], y, fr.bw[1], bh}; if (button(ID_CROPC, q, T(W_save_copy), a, none ? 3 : 0)) later.push_back([this] { saveCrop(false); }); if (hot == ID_CROPC) tipFor(ID_CROPC, q, T(W_new_beside)); xr -= fr.bw[1] + D(10); }
    if (button(ID_CANCEL, {xr - fr.bw[0], y, fr.bw[0], bh}, T(W_cancel_word), a)) later.push_back([this] { endCrop(); });
}
