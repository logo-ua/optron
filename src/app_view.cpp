#include "app.h"

// ================================================================= layout and zoom
void App::layout() {
    lay.clear(); cw = ch = 0;
    if (pic) { double w = rot & 1 ? pic->h : pic->w, hh = rot & 1 ? pic->w : pic->h; lay.push_back({0, 0, w, hh}); cw = w; ch = hh; return; }
    if (!vec) return;
    double y = 0, gap = 14;
    for (auto& p : vec->pages) cw = std::max(cw, rot & 1 ? p.h : p.w);
    for (auto& p : vec->pages) { double w = rot & 1 ? p.h : p.w, hh = rot & 1 ? p.w : p.h; lay.push_back({(cw - w) / 2, y, w, hh}); y += hh + gap; }
    ch = y - gap;
}
View App::fitView() {
    if (fr.on) { RectF q = cropArea(); View v; v.z = std::min({1.0, q.w / cw, q.h / ch}); v.x = q.x + (q.w - cw * v.z) / 2; v.y = q.y + (q.h - ch * v.z) / 2; return v; }
    bool sheet = vec && vec->paper; View v; double m = sheet ? D(multi() ? 18 : 26) : vec ? std::min(W(), H()) * 0.10 : 0, top = sheet && !multi() ? D(BAR) : m;      // a page stays clear of the window buttons
    double aw = std::max(16.0, W() - 2 * m), ah = std::max(16.0, H() - top - m);
    if (multi()) { v.z = std::min(aw / cw, 1.35 * S); v.x = (W() - cw * v.z) / 2; v.y = D(58); return v; }
    v.z = std::min(aw / cw, ah / ch);
    if (pic && v.z > 1) v.z = 1;
    v.x = (W() - cw * v.z) / 2; v.y = top + (ah - ch * v.z) / 2;
    return v;
}
bool App::canPan() { if (fr.on) { RectF q = cropArea(); return cw * tgt.z > q.w + 1 || ch * tgt.z > q.h + 1; } return canvasMode() && (cw * tgt.z > W() + 1 || ch * tgt.z > H() + 1); }
void App::clampView(View& v) {
    if (fr.on) { RectF q = cropArea(); double w = cw * v.z, hh = ch * v.z; v.x = w <= q.w + .5 ? q.x + (q.w - w) / 2 : clampv(v.x, q.r() - w, (double)q.x); v.y = hh <= q.h + .5 ? q.y + (q.h - hh) / 2 : clampv(v.y, q.b() - hh, (double)q.y); return; }
    double pad = vec && vec->paper ? D(18) : 0, w = cw * v.z, hh = ch * v.z;
    if (w + 2 * pad <= W() + .5) v.x = (W() - w) / 2; else v.x = clampv(v.x, W() - w - pad, pad);
    double top = multi() ? D(58) : pad > 0 ? D(BAR) : 0, bot = multi() ? D(80) : pad;
    if (!multi() && hh + top + bot <= H() + .5) v.y = clampv((H() - hh) / 2 + (top - bot) / 2, top, H() - hh - bot); else if (hh + top + bot <= H()) v.y = top; else v.y = clampv(v.y, H() - hh - bot, top);
}
void App::doFit() { if (!canvasMode()) return; fit = true; tgt = fitView(); zoomT = nowSec(); invalidate(); }
void App::zoomAt(double f, double sx, double sy, bool smooth) {
    if (!canvasMode()) return;
    double lo = std::min(fitView().z, 1.0 * unit()) * 0.25, hi = pic ? 32 : 40 * S;
    if (pic && std::max(pic->w, pic->h) < 400) hi = 64; if (fr.on) lo = fitView().z;
    double z = clampv(tgt.z * f, lo, hi);
    // settle exactly on 100 % when passing close to it
    double u = unit(); if ((tgt.z < u && z > u * 0.94 && z < u * 1.06) || (tgt.z > u && z < u * 1.06 && z > u * 0.94)) z = u;
    double k = z / tgt.z; tgt.x = sx - (sx - tgt.x) * k; tgt.y = sy - (sy - tgt.y) * k; tgt.z = z; fit = false;
    clampView(tgt); if (!smooth) cur = tgt;
    zoomT = nowSec(); invalidate();
}
void App::setZoom(double z) { if (!canvasMode()) return; double sx = inside && !blocks.empty() && !over({0, 0, 0, 0}) ? W() / 2 : W() / 2, sy = multi() ? H() / 3 : H() / 2; zoomAt(z * unit() / tgt.z, sx, sy); }
void App::scrollBy(double dx, double dy, bool smooth) { if (!canvasMode()) return; fit = fit && !canPan(); tgt.x += dx; tgt.y += dy; clampView(tgt); if (!smooth) cur = tgt; invalidate(); }
void App::rotate(int d) {
    if (!canvasMode()) return;
    rot = (rot + d + 4) & 3; layout(); selClear(); prevFade = 0;
    for (auto& p : pst) { p.base = PageTex(); p.hi = PageTex(); }
    gen++; for (auto& p : pst) p.busy = false;           // in-flight tiles belong to the old orientation
    tgt = fitView(); cur = tgt; cur.z *= 0.96; cur.x = (W() - cw * cur.z) / 2; if (!multi()) cur.y = tgt.y + ch * (tgt.z - cur.z) / 2; fit = true; invalidate();
}
void App::stepView() {                                   // moves 'cur' towards 'tgt' keeping the zoom anchor still
    double k = 1 - exp(-dt * 18.0);
    double dz = fabs(log(tgt.z / cur.z)), dx = fabs(tgt.x - cur.x), dy = fabs(tgt.y - cur.y);
    if (dz < 0.0006 && dx < 0.35 && dy < 0.35) { moving = cur.z != tgt.z || cur.x != tgt.x || cur.y != tgt.y; cur = tgt; if (moving) live = true; moving = false; return; }
    moving = true; live = true;
    if (dz < 1e-4) { cur.z = tgt.z; cur.x += (tgt.x - cur.x) * k; cur.y += (tgt.y - cur.y) * k; return; }
    double z = cur.z * exp(log(tgt.z / cur.z) * k), ax = (tgt.x * cur.z - cur.x * tgt.z) / (cur.z - tgt.z), ay = (tgt.y * cur.z - cur.y * tgt.z) / (cur.z - tgt.z), r = z / cur.z;
    cur.x = ax + (cur.x - ax) * r; cur.y = ay + (cur.y - ay) * r; cur.z = z;
}
RectF App::pageRect(int i, const View& v) {
    const RectD& r = lay[i]; double x = r.x * v.z + v.x, y = r.y * v.z + v.y, w = r.w * v.z, hh = r.h * v.z;
    if (!moving) { x = round(x); y = round(y); w = std::max(1.0, round(w)); hh = std::max(1.0, round(hh)); }
    return {(float)x, (float)y, (float)w, (float)hh};
}

// ================================================================= pictures
void App::drawPicture() {
    if (pic->anim) {                                     // advance the animation
        double t = nowSec();
        if (animDue == 0) animDue = t + std::max(20, pic->first.delay) / 1000.0;
        if (t >= animDue) { Frame f; if (pic->anim->next(f)) { pic->tex = g.makeTexture(f.w, f.h, DXGI_FORMAT_B8G8R8A8_UNORM, f.px.data(), f.w * 4); pic->alpha = f.alpha; animDue = std::max(animDue + f.delay / 1000.0, t - 0.1); } else animDue = t + 0.005; }
        wakeAt(animDue);
    }
    RectF r = pageRect(0, cur); ImgOpt o; o.alpha = pic->alpha; o.draft = moving; o.crisp = cur.z >= 3; o.opacity = 1; o.checkPx = D(9); o.ox = r.x; o.oy = r.y;
    if (pic->light) { o.checkA = .17f; o.checkB = .21f; } else { o.checkA = 1; o.checkB = .945f; }
    if (prevFade > 0 && prevTex) { g.image(prevTex, prevRect, prevRot, prevOpt); prevFade = std::max(0.f, prevFade - dt * (slide ? 1.5f : 9.f)); live = true; o.opacity = 1 - prevFade; if (prevFade <= 0) prevTex.reset(); }
    g.image(pic->tex, r, rot, o);
    if (pic->texScale < 1 && cur.z > pic->texScale * 1.02 && pic->px) {          // huge picture: full resolution tiles over the overview
        const int T = 1024, ap = 2; int bud = 6; double z = cur.z;
        int pw = pic->w, ph = pic->h;
        for (int ty = 0; ty * T < ph; ty++) for (int tx0 = 0; tx0 * T < pw; tx0++) {
            int x0 = tx0 * T, y0 = ty * T, w = std::min(T, pw - x0), hh = std::min(T, ph - y0);
            double u, v, uw, vh;                          // rotated position inside the page
            switch (rot) { case 1: u = ph - y0 - hh; v = x0; uw = hh; vh = w; break; case 2: u = pw - x0 - w; v = ph - y0 - hh; uw = w; vh = hh; break; case 3: u = y0; v = pw - x0 - w; uw = hh; vh = w; break; default: u = x0; v = y0; uw = w; vh = hh; }
            RectF q = {float(r.x + u * z), float(r.y + v * z), float(uw * z), float(vh * z)};
            if (q.x > W() || q.y > H() || q.r() < 0 || q.b() < 0) continue;
            uint32_t k = ty << 16 | tx0; auto it = pic->tiles.find(k);
            if (it == pic->tiles.end()) {
                if (bud-- <= 0) { live = true; continue; }
                if (pic->tiles.size() > 60) pic->tiles.clear();
                int bw = w + 2 * ap, bh = hh + 2 * ap; std::vector<uint32_t> b((size_t)bw * bh); const uint32_t* s = (const uint32_t*)pic->px->data();
                for (int y = 0; y < bh; y++) { int sy = clampv(y0 + y - ap, 0, ph - 1); for (int x = 0; x < bw; x++) b[(size_t)y * bw + x] = s[(size_t)sy * pw + clampv(x0 + x - ap, 0, pw - 1)]; }
                it = pic->tiles.emplace(k, g.makeMipped(bw, bh, b.data(), bw * 4)).first;
            }
            RectF c = {floorf(q.x + .5f), floorf(q.y + .5f), 0, 0}; c.w = floorf(q.r() + .5f) - c.x; c.h = floorf(q.b() + .5f) - c.y;
            g.clip(&c); ImgOpt t = o; t.opacity = 1; t.draft = moving; RectF e = {float(q.x - ap * z), float(q.y - ap * z), float(q.w + 2 * ap * z), float(q.h + 2 * ap * z)}; g.image(it->second, e, rot, t); g.clip(nullptr);
        }
    }
}

// ================================================================= PDF, SVG, CDR...
int App::pageAtCenter() { if (lay.empty()) return 0; double y = (H() * 0.42 - tgt.y) / tgt.z; int b = 0; for (size_t i = 0; i < lay.size(); i++) if (lay[i].y <= y) b = (int)i; return b; }
void App::toPage(int p, bool smooth) {
    if (!vec) return;
    p = clampv(p, 0, (int)lay.size() - 1); fit = false; tgt.y = -lay[p].y * tgt.z + D(58); clampView(tgt);
    if (fabs(tgt.y - cur.y) > H() * 2.5) cur.y = tgt.y + (tgt.y > cur.y ? -1 : 1) * H() * 0.6;      // long jumps glide only the last bit
    if (!smooth) cur = tgt;
    invalidate();
}
void App::requestTiles() {
    if (!vec || nowSec() - zoomT < 0.05) { if (vec) live = true; return; }
    double z = tgt.z; int jobs = 0;
    for (auto& p : pst) jobs += p.busy;
    auto post = [&](int i, bool hi, double sc, int x, int y, int w, int hh, bool whole) {
        pst[i].busy = true; int G = gen, R = rot; VecPtr v = vec; HWND wnd = h; Gfx* gg = &g; bool first = lum < 0;
        raster_.post([=] {
            TileMsg* m = new TileMsg{G, i, hi, PageTex(), -1};
            const SizeD& ps = v->pages[i]; int fw = (int)lround(ps.w * sc), fh = (int)lround(ps.h * sc);
            // region in unrotated page space
            int sx = x, sy = y, sw = w, sh = hh;
            if (R == 1) { sx = y; sy = fh - x - w; sw = hh; sh = w; } else if (R == 2) { sx = fw - x - w; sy = fh - y - hh; } else if (R == 3) { sx = fw - y - hh; sy = x; sw = hh; sh = w; }
            std::vector<uint32_t> px, rp; try { px.resize((size_t)sw * sh); } catch (...) { px.clear(); }
            if (!px.empty() && v->render(i, sc, sx, sy, sw, sh, px.data())) {
                if (first && !v->paper) { double s = 0, k = 0; for (size_t n = 0; n < px.size(); n += 7) { uint32_t c = px[n]; s += .114 * (c & 255) + .587 * (c >> 8 & 255) + .299 * (c >> 16 & 255); k += c >> 24; } m->lum = k > 0 ? (int)(s / k * 255) : 0; }
                uint32_t* q = px.data();
                if (R) { rp.resize(px.size()); for (int b = 0; b < hh; b++) for (int a = 0; a < w; a++) { int X = R == 1 ? b : R == 2 ? w - 1 - a : sw - 1 - b, Y = R == 1 ? sh - 1 - a : R == 2 ? hh - 1 - b : a; rp[(size_t)b * w + a] = px[(size_t)Y * sw + X]; } q = rp.data(); }
                m->t.t = gg->makeTexture(w, hh, DXGI_FORMAT_B8G8R8A8_UNORM, q, w * 4);
            }
            m->t.scale = sc; m->t.x = x; m->t.y = y; m->t.w = w; m->t.h = hh; m->t.whole = whole;
            PostMessageW(wnd, WM_TILE, 0, (LPARAM)m);
        });
    };
    int c = pageAtCenter();
    for (int step = 0; step < 2 * (int)pst.size() + 1 && step < 60; step++) {      // nearest pages first
        int i = c + (step & 1 ? (step + 1) / 2 : -step / 2); if (i < 0 || i >= (int)pst.size()) continue;
        double x = lay[i].x * z + tgt.x, y = lay[i].y * z + tgt.y, w = lay[i].w * z, hh = lay[i].h * z; double ext = multi() ? H() * 0.8 : 0;
        PageState& p = pst[i];
        if (y > H() + ext || y + hh < -ext) { if (y > H() * 5 || y + hh < -H() * 5) if (!p.busy) { p.base = PageTex(); p.hi = PageTex(); } continue; }
        if (p.busy || jobs >= 2) continue;
        bool small = w <= 4096 && hh <= 4096 && w * hh <= std::max(9e6, 2.2 * W() * H());
        if (small) { if (!p.base.t || fabs(p.base.scale / z - 1) > 1e-6 || !p.base.whole) { post(i, false, z, 0, 0, std::max(1, (int)lround(w)), std::max(1, (int)lround(hh)), true); jobs++; } else p.hi = PageTex(); continue; }
        if (!p.base.t) { double s = z * std::min(1.0, sqrt(2.5e6 / (w * hh))); post(i, false, s, 0, 0, std::max(1, (int)lround(lay[i].w * s)), std::max(1, (int)lround(lay[i].h * s)), true); jobs++; continue; }
        if (y > H() || y + hh < 0) continue;
        double vx0 = std::max(0.0, -x), vy0 = std::max(0.0, -y), vx1 = std::min(w, W() - x), vy1 = std::min(hh, H() - y); if (vx1 <= vx0 || vy1 <= vy0) continue;
        bool okHi = p.hi.t && fabs(p.hi.scale / z - 1) < 1e-6 && p.hi.x <= vx0 + 1 && p.hi.y <= vy0 + 1 && p.hi.x + p.hi.w >= vx1 - 1 && p.hi.y + p.hi.h >= vy1 - 1;
        if (!okHi) { double mxx = W() * .25, myy = H() * .25; int X0 = (int)std::max(0.0, vx0 - mxx), Y0 = (int)std::max(0.0, vy0 - myy), X1 = (int)std::min(ceil(w), vx1 + mxx), Y1 = (int)std::min(ceil(hh), vy1 + myy); post(i, true, z, X0, Y0, X1 - X0, Y1 - Y0, false); jobs++; }
    }
}
void App::drawVector() {
    bool paper = vec->paper; ImgOpt o; o.alpha = true; o.draft = true; o.checkPx = D(9); if (lum > 205) { o.checkA = .17f; o.checkB = .21f; } else { o.checkA = 1; o.checkB = .945f; }
    for (size_t i = 0; i < lay.size(); i++) {
        RectF r = pageRect((int)i, cur); if (r.y > H() || r.b() < 0) continue;
        PageState& p = pst[i];
        if (paper) { g.halo(r, D(3), D(26), pal::cob.with(.30f)); g.rect(r, {1, 1, 1, 1}); }      // a white page lights up the glass around it
        if (p.base.t) { if (paper) g.texture(p.base.t, r); else { o.ox = r.x; o.oy = r.y; g.image(p.base.t, r, 0, o); } }
        if (p.hi.t) {
            float k = float(cur.z / p.hi.scale); RectF q = {r.x + p.hi.x * k, r.y + p.hi.y * k, p.hi.w * k, p.hi.h * k}; if (!moving) q = q.snap();
            if (paper) g.texture(p.hi.t, q); else { o.ox = r.x; o.oy = r.y; g.image(p.hi.t, q, 0, o); }
        }
        if (paper && !p.base.t && p.busy && nowSec() - openT > .5) drawBusy(r.cx(), clampv(r.cy(), std::max(r.y, 0.f) + D(30), std::min(r.b(), H()) - D(30)), 1);
        drawSelection((int)i);
    }
}

// ================================================================= text selection and search
bool App::screenToPage(float x, float y, int& p, double& px, double& py) {
    if (!vec) return false;
    double X = (x - cur.x) / cur.z, Y = (y - cur.y) / cur.z;
    for (size_t i = 0; i < lay.size(); i++) {
        const RectD& r = lay[i]; if (Y < r.y - 7 || Y > r.y + r.h + 7) continue;
        double u = X - r.x, v = Y - r.y; const SizeD& s = vec->pages[i]; p = (int)i;
        switch (rot) { case 1: px = v; py = s.h - u; break; case 2: px = s.w - u; py = s.h - v; break; case 3: px = s.w - v; py = u; break; default: px = u; py = v; }
        return true;
    }
    return false;
}
App::Pos App::posAt(float x, float y, int reach) { Pos r; int p; double a, b; if (vec && vec->hasText() && screenToPage(x, y, p, a, b)) { r.ch = vec->charAt(p, a, b, reach); if (r.ch >= 0) r.page = p; } return r; }
static bool before(int p1, int c1, int p2, int c2) { return p1 < p2 || (p1 == p2 && c1 < c2); }
void App::drawSelection(int i) {
    if (!vec->hasText()) return;
    auto draw = [&](int a, int b, Color c) {
        std::vector<RectF> rs; vec->rangeRects(i, a, b, rs); RectF pr = pageRect(i, cur); double sw = vec->pages[i].w, sh = vec->pages[i].h, z = cur.z;
        for (auto& r : rs) {
            double x = r.x, y = r.y, w = r.w, hh = r.h, u = x, v = y, uw = w, vh = hh;
            if (rot == 1) { u = sh - y - hh; v = x; uw = hh; vh = w; } else if (rot == 2) { u = sw - x - w; v = sh - y - hh; } else if (rot == 3) { u = y; v = sw - x - w; uw = hh; vh = w; }
            g.rect({float(pr.x + u * z) - 1, float(pr.y + v * z) - 1, float(uw * z) + 2, float(vh * z) + 2}, c);
        }
    };
    if (selA.page >= 0 && selB.page >= 0) {
        Pos a = selA, b = selB; if (before(b.page, b.ch, a.page, a.ch)) std::swap(a, b);
        if (i >= a.page && i <= b.page) { int s = i == a.page ? a.ch : 0, e = i == b.page ? b.ch : vec->charCount(i); if (e > s) draw(s, e, pal::cob.with(.30f)); }
    }
    if (findPos.page == i && findLen > 0) draw(findPos.ch, findPos.ch + findLen, {1, .78f, 0, .45f});
}
wstring App::selText() {
    if (!vec || selA.page < 0 || selB.page < 0) return L"";
    Pos a = selA, b = selB; if (before(b.page, b.ch, a.page, a.ch)) std::swap(a, b);
    wstring r; for (int i = a.page; i <= b.page; i++) { if (!r.empty()) r += L"\r\n"; r += vec->rangeText(i, i == a.page ? a.ch : 0, i == b.page ? b.ch : vec->charCount(i)); }
    return r;
}
void App::findNext(int d) {                                // pages are searched on a worker, so typing in a thick book never stalls
    int id = ++findId; findBusy = false; if (!vec || !vec->hasText() || findText.empty()) return;
    int n = (int)vec->pages.size(), p = findPos.page >= 0 ? findPos.page : pageAtCenter(), ch0 = findPos.page >= 0 ? findPos.ch : -1; VecPtr v = vec; wstring what = findText;
    findBusy = true; findT = nowSec(); find_.clear(); HWND wnd = h;
    find_.post([=, this] {
        Found* r = new Found{id}; auto dead = [&] { return findId != id; };
        if (d >= 0) {
            for (int k = 0; k <= n && !dead(); k++) { int q = (p + k) % n, l = 0, c = v->find(q, what, k ? 0 : ch0 + 1, l); if (c >= 0) { r->page = q; r->ch = c; r->len = l; break; } }
        } else for (int k = 0; k <= n && !dead(); k++) {   // last match before the current one
            int q = ((p - k) % n + n) % n, l = 0, c = 0; while (!dead() && (c = v->find(q, what, c, l)) >= 0 && (k || c < ch0)) { r->page = q; r->ch = c; r->len = l; c++; }
            if (r->page >= 0) break;
        }
        if (dead() || !PostMessageW(wnd, WM_FOUND, 0, (LPARAM)r)) delete r;
    });
}
void App::found(Found* r) {
    if (r->id != findId || !vec) return; findBusy = false; findPos = Pos(); findLen = 0;
    if (r->page < 0) { toast(T(W_nothing_found)); return; }
    findPos.page = r->page; findPos.ch = r->ch; findLen = r->len; toastT = -10;
    std::vector<RectF> rs; vec->rangeRects(findPos.page, findPos.ch, findPos.ch + findLen, rs);
    if (!rs.empty()) { double y = (lay[findPos.page].y + rs[0].y) * tgt.z + tgt.y; if (y < D(110) || y > H() - D(120)) { fit = false; tgt.y -= y - H() * .38; clampView(tgt); if (fabs(tgt.y - cur.y) > H() * 2.5) cur.y = tgt.y; } }
    invalidate();
}
