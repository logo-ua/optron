#include "app.h"
#include <shlobj.h>
#include "resource.h"
#include "version.h"
struct PlateAbout { int which; BOOL rtl; const wchar_t *title, *tagline, *version, *licenses, *licenses_file; HWND owner; };      // as in dash/about.cpp
extern "C" void plate_about(const PlateAbout* about, float scale);
using namespace pal;

float App::anim(uint32_t id, float to, float sp) {
    auto it = an.find(id); if (it == an.end()) { an[id] = to; return to; }
    float& v = it->second; if (v == to) return v;
    v += (to - v) * (1 - expf(-dt * sp)); if (fabsf(v - to) < 0.004f) v = to; else live = true;
    return v;
}
bool App::over(RectF r) { return inside && layer >= topLayer && r.has(mx, my); }
bool App::click(uint32_t id, RectF r, bool* hov, bool* down) {
    bool o = over(r) && (!active || active == id); if (o) hot = id;
    if (evDown && o) active = id;
    bool c = evUp && active == id && o;
    if (hov) *hov = o; if (down) *down = active == id && o;
    return c;
}

// ================================================================= light
// The light comes on once, when a window opens: labels one after another, the scales run their full length and return.
static bool calm() { static const bool c = [] { BOOL b = TRUE; SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &b, 0); return !b; }(); return c; }
float App::wake(int i) { float t = float(nowSec() - ign) - i * .11f; if (t >= .9f || calm()) return 1; live = true; return ease(t / .9f); }
float App::sweep() { float t = float(nowSec() - ign) / 1.1f; if (t >= 1 || t < 0 || calm()) return 0; live = true; return t < .5f ? ease(t * 2) : 1 - ease(t * 2 - 1); }

// ================================================================= surfaces
void App::plate(RectF r, Cut k, float a, bool block) {
    if (a <= .003f) return; panes++;
    g.edgeW = S; g.glass(r, k, well.with(.92f), rgb(0x8CB2F0, .30f), a);
    float c = k.tl, d = c * CUTH, m = std::min(r.w * .66f, r.h * 1.9f); Color f = mix(cob, white, .3f);      // one facet catches the light
    g.quad({r.x, r.y + d}, {r.x + c, r.y}, {r.x + m, r.y}, {r.x, std::max(r.y + d, r.b() - k.bl * CUTH - r.h * .12f)}, f.with(.13f * a), f.with(.025f * a), {r.x, r.y}, {r.x + m * .6f, r.y + r.h * .5f});
    if (block && a > .3f) solid(r);
}
void App::facets(RectF r, float c, float a, bool right) {      // glass of a gauge: dense at the outer edge, its facets meet in one point
    float d = c * CUTH, sx = right ? -1.f : 1.f, x0 = right ? r.r() : r.x; Cut k = right ? Cut{0, c, c, 0} : Cut{c, 0, 0, c}; Color f = mix(cob, white, .3f);
    g.grad(r, k, well.with(a), well.with(.55f * a), sx, 0, 0, .46f, 1); g.grad(r, k, cob.with(.25f * a), cob.with(0), sx, 0, 0, 0, .62f);
    Pt o = {x0 + sx * r.w * .66f, r.cy()}, a0 = {x0, r.y + d}, a1 = {x0 + sx * c, r.y}, a2 = {x0 + sx * r.w, r.y}, b0 = {x0, r.b() - d}, b1 = {x0 + sx * c, r.b()}, p0 = {x0, 0}, p1 = {x0 + sx * r.w * .56f, 0};
    auto facet = [&](Pt p, Pt q, float v) { Color u = f.with(v * a), w = f.with(0); if (right) g.quad(q, p, o, o, u, w, p0, p1); else g.quad(p, q, o, o, u, w, p0, p1); };
    facet(a0, a1, .19f); facet(a1, a2, .08f); facet(b1, b0, .05f);
    float n = D(8), q = std::max(0.f, c - D(5)); g.frame(r.grow(-n), right ? Cut{0, q, q, 0} : Cut{q, 0, 0, q}, std::max(1.f, 1.2f * S), rgb(0x8CB2F0, .36f * a), {0, 0, 0, 0}, 0, sx, 0, .12f);
}
void App::backdrop(float yh) {                             // empty glass: dark, only a breath of light above the horizon
    g.clear(glass); g.grad({0, 0, W(), yh}, {}, cob.with(0), cob.with(.055f), 0, 1, 0, .3f, 1);
    float m = W() * .5f; Color f = cob.with(.045f), z = cob.with(0); Pt p0 = {0, 0}, p1 = {W() * .34f, 0}, q0 = {W(), 0}, q1 = {W() * .66f, 0};
    g.quad({0, 0}, {W() * .16f, 0}, {m * .72f, yh}, {0, yh}, f, z, p0, p1); g.quad({W() * .84f, 0}, {W(), 0}, {W(), yh}, {W() - m * .72f, yh}, f, z, q0, q1);
}
void App::drawHorizon(float y, float a, bool pane) {
    float hh = H() - y, lw = std::max(1.f, 1.5f * S), n = D(97); RectF low = {0, y, W(), hh}, up = {0, 0, W(), y};
    if (pane) g.glass({0, y, W(), hh + 2}, {}, glass.with(.84f), {0, 0, 0, 0}, a);
    g.grad({0, y, W(), std::min(hh, n)}, {}, cob.with(.13f * a), cob.with(.13f * a * std::max(0.f, 1 - hh / n)), 0, 1);
    g.clip(&low); g.spot(W() / 2, y, W() * .5f, n, cob.with(.34f * a)); g.clip(&up); g.spot(W() / 2, y, W() * .4f, D(46), cob.with(.15f * a)); g.clip(nullptr);
    g.horizon({0, y - lw / 2, W(), lw}, mix(sky, white, .3f).with(a), sky.with(.42f * a));
}
// The sign of the program: a shutter of three blades whose opening is the triangle "play".
void App::drawMark(float cx, float cy, float R, float a) {
    auto at = [&](float r, float deg) { float t = deg * .01745329f; return Pt{cx + r * cosf(t), cy + r * sinf(t)}; }; float r = R * .46f;
    static const uint32_t shade[3][3] = {{0x0C2284, 0x122FAA, 0x1A40D2}, {0x1740D1, 0x2558FF, 0x5A8CFF}, {0x2A5CFF, 0x1B47E0, 0x1333B4}};
    g.spot(cx, cy, R * 2.6f, R * 2.3f, cob.with(.40f * a));
    { Pt h[6]; for (int k = 0; k < 6; k++) h[k] = at(R - .5f, 60.f * k); g.quad(h[0], h[1], h[2], h[3], rgb(0x1539C4, a), rgb(0x1539C4, a)); g.quad(h[3], h[4], h[5], h[0], rgb(0x1539C4, a), rgb(0x1539C4, a)); }      // no gaps between the facets
    for (int i = 0; i < 3; i++) {
        Pt t0 = at(r, 120.f * i), t1 = at(r, 120.f * i + 120), tp = at(r, 120.f * i - 120), h[4]; for (int k = 0; k < 4; k++) h[k] = at(R, 120.f * i + 60.f * k);
        auto hit = [&](Pt p, Pt q, Pt u, Pt v) { float ax = q.x - p.x, ay = q.y - p.y, bx = v.x - u.x, by = v.y - u.y, t = ((u.x - p.x) * by - (u.y - p.y) * bx) / (ax * by - ay * bx); return Pt{p.x + ax * t, p.y + ay * t}; };
        Pt p0 = hit(tp, t0, h[0], h[1]), p1 = hit(t0, t1, h[2], h[3]); const uint32_t* c = shade[i];      // each blade runs from one lengthened side of the triangle to the next
        g.quad(t0, p0, h[1], h[1], rgb(c[0], a), rgb(c[0], a)); g.quad(t0, h[1], h[2], h[2], rgb(c[1], a), rgb(c[1], a)); g.quad(t0, h[2], p1, p1, rgb(c[2], a), rgb(c[2], a));
    }
    Pt a0 = at(r, 0), a1 = at(r, 120), a2 = at(r, 240); g.spot(cx, cy, r * 1.8f, r * 1.8f, sky.with(.5f * a)); g.quad(a0, a1, a2, a2, white.with(a), rgb(0x9FD3FF, a), {a1.x, cy}, a0);
}
bool App::covers(RectF q) {                                // does the picture or the page lie under this place
    auto hit = [&](RectF r) { return q.r() > r.x && q.x < r.r() && q.b() > r.y && q.y < r.b(); };
    if (canvasMode()) { for (size_t i = 0; i < lay.size(); i++) if (hit(pageRect((int)i, cur))) return true; return false; }
    return kind == K_VIDEO && vidOk && hit(vidRect());
}

// ================================================================= controls
void App::tipFor(uint32_t id, RectF r, const wstring& s) { if (s.empty()) return; if (tipId != id) { tipId = id; hotSince = nowSec(); } tipText = s; tipRect = there(r); }
bool App::iconBtn(uint32_t id, RectF r, Ico ic, const wstring& tip, float a, bool on, float px, bool dis) {
    bool ho = false, dn = false, c = false; if (!dis) c = click(id, r, &ho, &dn);
    float v = anim(id, dn ? .55f : ho ? 1.f : 0, 22), o = anim(id + 5000, on ? 1.f : 0, 18);
    if (v > .01f) g.box(r.grow(-D(2)), {D(8), 0, D(8), 0}, facet.with(a * v));
    tx.drawIcon(ic, r.cx(), r.cy(), D(px), (dis ? dim.with(.5f) : mix(ice, sky, o)).with(a));
    lit(r, a * o);
    if (ho) tipFor(id, r, tip);
    return c;
}
void App::lit(RectF r, float a) { if (a <= .01f) return; float w = std::min(D(24), r.w * .6f), lw = std::max(1.f, 2 * S); g.spot(r.cx(), r.b() - D(4), w * .6f, D(6), cob.with(.8f * a)); g.horizon({r.cx() - w / 2, r.b() - D(4) - lw / 2, w, lw}, ice.with(a), sky.with(.6f * a)); }
bool App::tab(uint32_t id, RectF r, const wstring& s, float a, bool on, bool dis) {
    bool ho = false, dn = false, c = !dis && click(id, r, &ho, &dn); float v = anim(id, dn ? .55f : ho ? 1.f : 0, 22), o = anim(id + 5000, on ? 1.f : 0, 18); if (v > .01f) g.box(r.grow(-D(2)), {D(8), 0, D(8), 0}, facet.with(a * v));
    tx.draw(s, r.cx(), r.cy(), D(15), (dis ? dim : mix(mist, ice, std::max(v, o))).with(a), W_REG, .5f, TF_TNUM); lit(r, a * o); return c;
}
RectF App::console(float w, float hh, float a) {
    float c = D(20), lw = std::max(1.f, 1.5f * S); RectF p = {roundf(W() / 2 - w / 2 - c), H() - hh, roundf(w + 2 * c), hh + D(4)}, r = {p.x + c, p.y, w, hh}; plate(p, {c, c, 0, 0}, a);
    RectF low = {p.x, p.y, p.w, hh}; g.clip(&low); g.spot(W() / 2, p.y, w * .5f, D(54), cob.with(.36f * a)); g.clip(nullptr); g.horizon({r.x, p.y, w, lw}, mix(sky, white, .3f).with(a), sky.with(.4f * a)); return r;
}
bool App::button(uint32_t id, RectF r, const wstring& s, float a, int look) {
    bool ho = false, dn = false, c = look != 3 && click(id, r, &ho, &dn); float v = anim(id, dn ? .5f : ho ? 1.f : 0, 20); Cut k = look == 1 ? Cut{D(11), 0, D(11), 0} : Cut{D(9), 0, D(9), 0};
    if (look == 3) g.frame(r, k, std::max(1.f, 1.5f * S), rgb(0x8CB2F0, .2f * a));
    else if (look == 1) { if (v > .01f) g.halo(r, D(4), D(13), cob.with(.6f * v * a)); if (dn) g.box(r, k, cobDeep.with(a)); else g.grad(r, k, cob.with(a), cobDeep.with(a), .7547f, .6561f, .62f); }
    else g.frame(r, k, std::max(1.f, 1.5f * S), (look == 2 ? red : mix(dim, sky, v)).with(a), facet.with(a * v));
    tx.draw(s, r.cx(), r.cy(), D(15), (look == 3 ? dim : look == 2 ? red : ice).with(a), W_MED, .5f);
    return c;
}
bool App::playBtn(RectF r, float a, bool can) {            // the main button of the player: two facets of cobalt, alight while the music plays
    bool ho = false, dn = false, go1 = !md.loaded || md.paused || md.eof, c = can && click(ID_PLAY, r, &ho, &dn); float v = anim(ID_PLAY, dn ? .5f : ho ? 1.f : 0, 20), l = anim(ID_A_IN, go1 ? 0.f : 1.f, 10); Cut k = {D(13), 0, D(13), 0};
    if (can) { g.halo(r, D(8), D(15), cob.with((.40f * l + .35f * v) * a)); if (dn) g.box(r, k, cobDeep.with(a)); else g.grad(r, k, cob.with(a), cobDeep.with(a), .7547f, .6561f, .62f); } else g.frame(r, k, std::max(1.f, 1.5f * S), rgb(0x8CB2F0, .2f * a));
    tx.drawIcon(go1 ? I_PLAY : I_PAUSE, r.cx() + (go1 ? D(1) : 0), r.cy(), D(26), (can ? white : dim).with(a)); if (ho) tipFor(ID_PLAY, r, go1 ? K(W_play, T(W_key_space)) : K(W_pause, T(W_key_space)));
    return c;
}
bool App::toggle(uint32_t id, float x, float cy, bool on, float a) {
    RectF r = {x + D(5), cy - D(11), D(42), D(22)}; bool ho, dn, c = click(id, {x, cy - D(16), D(52), D(32)}, &ho, &dn); float v = anim(id, on ? 1.f : 0, 14), kw = D(14), kh = D(13), m = (r.h - kh) / 2;
    g.halo(r, D(4), D(13), cob.with(.5f * v * a)); g.frame(r, {}, std::max(1.f, 1.5f * S), mix(ho ? mist : dim, cob, v).with(a), mix(well, cob, v).with(a), SLANT);
    g.box({lerpf(r.x + m, r.r() - m - kw, v), r.y + m, kw, kh}, {}, mix(mist, ice, v).with(a), SLANT);
    return c;
}
float App::slider(uint32_t id, RectF r, float v, float a, bool& held, bool& rel) {      // slanted fins, lit as far as the value
    bool o = over(r.grow(D(4))) && (!active || active == id); if (o) hot = id; if (evDown && o) active = id;
    held = active == id; rel = held && evUp; if (held) v = clampv((mx - r.x) / std::max(1.f, r.w), 0.f, 1.f);
    float k = anim(id, held ? 1.f : o ? .7f : 0, 18), hh = D(16); Fins f; f.step = 7 * S; f.thick = 2 * S; f.bright = std::min(60 * S, r.w * .5f); f.off = mist.with(.30f + .12f * k); f.opacity = a;
    g.fins({r.x, r.cy() - hh / 2, r.w, hh}, v, f);
    return v;
}
void App::drawTimeline(float x, float w, float y, float a) {      // the horizon is the time line: fins stand on it and the part already played is lit
    double dur = md.dur, pos = scrub && scrubT >= 0 ? scrubT : md.pos; bool on = md.loaded && dur > 0, held = false, o = false; float v = 0, up = D(6), hh = D(23);
    if (on) {
        RectF z = {x - D(6), y - D(32), w + D(12), D(43)}; o = over(z) && (!active || active == ID_SCRUB); if (o) hot = ID_SCRUB; if (evDown && o) active = ID_SCRUB; held = active == ID_SCRUB; solid(z); v = clampv(float(pos / dur), 0.f, 1.f);
        if (held) { v = clampv((mx - x) / w, 0.f, 1.f); double t = v * dur; if (evUp) { md.seekTo(t, true); scrub = false; scrubT = -1; } else { if (!scrub || fabs(t - scrubT) > .001) { scrubT = t; md.seekTo(t, false); } scrub = true; } }
    } else scrub = false;
    float k = anim(ID_SCRUB, held ? 1.f : o ? .7f : 0, 18), q = lerpf(v, 1, sweep()), lw = std::max(2.f, 2.5f * S);
    Fins f; f.step = 7 * S; f.thick = std::max(1.6f, 2 * S); f.low = 15 / 23.f; f.every = 15; f.bright = D(110); f.off = mist.with(.26f + .12f * k); f.opacity = on ? a : a * .5f; RectF r = {x, y - up - hh, w, hh}; g.fins(r, q, f);
    if (!on) return;
    for (double m : md.chapters) if (m / dur > .004 && m / dur < .996) { float px = x + w * float(m / dur); g.box({px + hh * SLANT / 2, y - up - hh, std::max(1.6f, 2 * S), hh}, {}, (m <= pos ? ice : mist).with(a), SLANT); }
    f.step = 0; f.bright = D(160); f.off = {0, 0, 0, 0}; f.opacity = a; g.fins({x, y - lw / 2, w * std::max(q, .0001f), lw}, 1, f);      // the line itself, up to the mark
    if (!md.paused && !md.eof && !scrub && kind == K_AUDIO) {      // what has to be redrawn next: the mark when it has moved by a pixel, the digits when they change
        double now = nowSec(), s = std::max(.05, md.speed), sec = (floor(md.pos) + 1 - md.pos) / s + .01; float ty = y + D(6), tw = D(112), th = D(24), mark = x + w * v;
        tickAt(TK_MARK, now + clampv(dur / std::max(1.f, w) / s, .05, 1.0), RectF{mark - D(190), y - D(50), D(260), D(82)}.snap()); tickAt(TK_PAST, now + clampv(sec, .02, 1.0), {0, ty, tw, th}); tickAt(TK_LEFT, now + clampv(sec, .02, 1.0), {W() - tw, ty, tw, th});
    }
    float dx = x + w * q; g.spot(dx, y - D(4), D(46), D(34), ice.with((.13f + .08f * k) * a)); g.dot(dx, y, D(20) + D(4) * k, sky.with(.38f * a)); g.dot(dx, y, D(10) + D(2) * k, white.with(a));
    if (o || held) {
        float p = clampv((mx - x) / w, 0.f, 1.f), px = x + w * p; if (!held) g.box({px + hh * SLANT / 2, y - up - hh, std::max(1.6f, 2 * S), hh}, {}, sky.with(a), SLANT);
        wstring t = timeText(p * dur, dur >= 3600); float tw = tx.width(t, D(14), W_MED, TF_TNUM) + D(22); RectF b = RectF{clampv(px - tw / 2, D(4), W() - tw - D(4)), y - D(68), tw, D(28)}.snap(); plate(b, {D(8), 0, D(8), 0}, a, false); tx.draw(t, b.cx(), b.cy(), D(14), ice.with(a), W_MED, .5f, TF_TNUM);
    }
}
float App::drawVolume(float x, float cy, float w, float a, bool number) {
    float b = D(38); Ico vi = md.mute || md.vol < 1 ? I_VOL0 : md.vol < 50 ? I_VOL1 : I_VOL2; if (iconBtn(ID_VOL, {x, cy - b / 2, b, b}, vi, md.mute ? K(W_unmute, L"M") : K(W_mute, L"M"), a)) md.setMute(!md.mute);
    if (w <= 0) return b;
    bool held, rel; RectF s = {x + b + D(4), cy - D(13), w, D(26)}; float v = slider(ID_VOLS, s, md.mute ? 0 : (float)std::min(1.0, md.vol / 100), a, held, rel); if (held) md.setVol(roundf(v * 100)); if (rel) regSet(L"Volume", (int)lround(std::min(100.0, md.vol)));
    if (number) tx.draw(percent((int)lround(md.mute ? 0 : md.vol)), s.r() + D(15), cy, D(14), (md.vol > 100 ? amber : mist).with(a), W_REG, 0, TF_TNUM);
    return b + D(4) + w + D(15) + (number ? D(44) : 0);
}
void App::toast(const wstring& s, Ico i) { toastText = s; toastIco = i; toastT = nowSec(); invalidate(); }
void App::drawBusy(float cx, float cy, float a, int n) {   // something is going on: light runs along a row of fins
    double t = nowSec(); float st = D(7), hh = D(16), w = std::max(1.6f, 2 * S), x = cx - (n - 1) * st / 2;
    for (int i = 0; i < n; i++) { float p = (float)fmod(t * .9 - (double)i / (n + 5) + 8, 1.0), l = p < .5f ? powf(1 - p * 2, 1.6f) : 0; g.box({x + i * st - w / 2, cy - hh / 2, w, hh}, {}, mix(mist.with(.28f), mix(sky, ice, l), l).with(a), SLANT); }
    live = true;
}

// ================================================================= one frame
void App::frame() {
    if (inFrame || !shown || (!g.dev && !g.lost)) return;
    double t = nowSec(); if (tick && quiet && !dirty && !live && !g.lost) { drawTick(); return; }
    inFrame = true; dt = (float)clampv(t - last, 0.0, 0.05); last = t; live = dirty = tick = false; wakeT = tickT = 1e18; panes = 0; for (auto& k : ticks) k.due = 1e18;
    if (g.lost) {                                         // driver reset: rebuild everything and reopen the file; while a driver is being replaced there may be no device for a while
        olog("device lost"); if (md.alive()) md.destroy(); if (!path.empty()) again = path; closeDoc(); cache.clear(); cacheOrder.clear(); vid.reset(); eqFill.reset(); tx.reset(); kind = K_NONE; inFrame = false; seen = 0;
        if (!g.create(h)) { g.lost = true; SetTimer(h, T_DEVICE, 1000, nullptr); return; } tx.create(&g); invalidate(); if (!again.empty()) { wstring p = again; again.clear(); open(p, true); } return;
    }
    bool media = kind == K_VIDEO || kind == K_AUDIO, playing = kind == K_VIDEO && md.loaded && !md.paused && !md.eof;
    bool ov = false; for (auto& b : blocksPrev) if (inside && b.has(mx, my)) ov = true;
    double idleT = 2.4, left = mouseT + idleT - t; bool want = left > 0 || (ov && !slide) || active || menuOn || (kind == K_AUDIO) || (kind == K_NONE && !ql) || (ql && kind == K_NONE) || finding || failed || askPw || fr.on;
    if (left > 0) wakeAt(mouseT + idleT + .01);
    uiA = anim(ID_A_UI, want ? 1.f : 0.f, want ? 20.f : 9.f);
    if (kind == K_VIDEO && md.loaded && want != subUp) { subUp = want; md.subPos(want ? std::max(60, (int)lround(100 - 104.0 * S / std::max(1.f, H()) * 100)) : 100); }
    if (!want && inside && !curHidden && (full || playing || slide)) { curHidden = true; SetCursor(nullptr); }
    if (canvasMode()) stepView();
    // cursor over text and links
    LPCWSTR cu = IDC_ARROW; if (vec && inside && !ov && !menuOn && !confirmDel && vec->hasText()) { int p, ds; double a, b; wstring u; if (selecting) cu = IDC_IBEAM; else if (screenToPage(mx, my, p, a, b)) { if (vec->linkAt(p, a, b, u, ds)) cu = IDC_HAND; else if (vec->charAt(p, a, b, 1) >= 0) cu = IDC_IBEAM; } }
    if (fr.on && inside && !menuOn && !confirmDel && !helpOn && !fr.busy && (fr.grab || !ov)) cu = cropCursor();
    if (cu != cursor) { cursor = cu; if (inside && !curHidden) SetCursor(LoadCursorW(nullptr, cu)); }

    bool glassy = uiA > .002f || menuOn || infoOn || helpOn || confirmDel || askPw || finding || t - toastT < 2.2 || kind == K_NONE || an[ID_A_MENU] > 0 || an[ID_A_INFO] > 0 || an[ID_A_HELP] > 0 || an[ID_A_ASK] > 0;
    bool drawn = false; if (media && md.alive() && md.loaded && md.vw > 0) {   // let the player draw its picture first
        RectF r = kind == K_AUDIO ? RectF{0, 0, 0, 0} : vidRect(); int w = (int)r.w, hh = (int)r.h;
        if (kind == K_AUDIO) { double k = std::min(1.0, (double)D(460) / std::max(md.vw, md.vh)); w = std::max(1, (int)(md.vw * k)); hh = std::max(1, (int)(md.vh * k)); }
        // a film without anything over it goes straight to the window
        bool fills = kind == K_VIDEO && !failed && r.x <= 0 && r.y <= 0 && r.r() >= W() && r.b() >= H();
        if (fills && !glassy && !md.stalled) {
            RTex win = g.window(); if (win.tex && md.render(win)) { vidDirty = true; vidPend = false; vidOk = true; g.beginFrame(Gfx::DIRECT); seen = 0; quiet = false; shownFrame(t); return; }
        }
        if (fills && glassy) {                             // with the buttons over it, to the texture that the panes blur
            if (vid.tex) vid.reset();
            if (vidDirty || !g.kept(Gfx::GLASS)) { const RTex* sc = g.scene(); if (sc && md.render(*sc)) { vidDirty = vidPend = false; vidOk = drawn = true; vidSer++; } }
            else drawn = true;
        } else if (!vid.tex || vid.w != w || vid.h != hh) { vid = g.makeTarget(w, hh); vidDirty = true; vidOk = false; }
        if (vidDirty && !drawn && vid.tex) { if (md.render(vid)) vidOk = true; vidDirty = vidPend = false; vidSer++; }
    } else if (vidPend && md.alive()) { md.skip(); vidPend = false; }      // nothing to draw on yet: take the frame anyway, or the player waits for us
    // the player and the start screen are dark glass, there is nothing to blur; the player is kept, so that its clock redraws only its own places
    bool dark = kind == K_AUDIO || (kind == K_NONE && !card); uint64_t now = dark || !glassy ? 0 : stamp(); bool same = drawn || (now && now == seen && g.kept(Gfx::GLASS));
    g.beginFrame(kind == K_AUDIO ? Gfx::KEEP : glassy && !dark ? Gfx::GLASS : Gfx::DIRECT, same);
    if (!same) {
        if ((kind == K_VIDEO && !failed) || (full && pic)) g.clear({0, 0, 0, 1}); else g.clear(glass);
        if (pic) drawPicture(); else if (vec) drawVector(); else if (kind == K_VIDEO && !failed) drawMedia(); else if (kind == K_AUDIO) drawAudio(); else backdrop(H() - (kind == K_NONE && !card && !loading ? D(STRIP + 12) : 0));
        if (prevFade > 0 && !pic && loading && prevTex) g.image(prevTex, prevRect, prevRot, prevOpt);
    }
    seen = live ? 0 : now; if (vec) requestTiles();
    g.endContent();
    drawUi();
    quiet = kind == K_AUDIO && !live && !panes; shownFrame(t);
}
void App::shownFrame(double t) {                          // the end of every whole frame
    evDown = evUp = false; if (!lb) active = 0;
    std::vector<std::function<void()>> act; act.swap(later);
    if (kind == K_VIDEO && uiA > 0 && md.loaded && !md.paused && !md.eof) wakeAt(t + .1);
    if (eqSaveT > 0) { if (t >= eqSaveT) setEq(true); else wakeAt(eqSaveT); }
    if (slide) { if (kind != K_IMAGE) slide = false; else if (t >= slideT && !loading) { slideT = t + 4; act.push_back([this] { int n = (int)list.size(); if (n > 1) goTo((idx + 1) % n); }); } wakeAt(slideT); }
    arm(); bool drew = g.present(); count(t, true);
    inFrame = false;
    for (auto& f : act) f();
    if (!drew && live) MsgWaitForMultipleObjectsEx(0, nullptr, 8, QS_ALLINPUT, MWMO_INPUTAVAILABLE);      // something is on its way but not visible yet
}
void App::drawTick() {                                    // the clock of the player has moved: the mark on the time line, the digits and the sign of the current track, nothing else
    double t = nowSec(); tick = false; last = t;
    if (t - coverT > .5) { coverT = t; if (covered()) { unseen = true; tickT = t + 1; arm(); return; } if (unseen) { unseen = false; dirty = true; return; } }
    if (unseen) { tickT = t + .5; arm(); return; }
    inFrame = true; tickT = 1e18; std::vector<RectF> keep = blocks; g.beginFrame(Gfx::KEEP, true); std::vector<RectF> parts;
    for (int k = 0; k < TK_N; k++) if (ticks[k].due > t + .05) tickT = std::min(tickT, ticks[k].due); else { Tick was = ticks[k]; ticks[k].due = 1e18; tickOnly = k; g.limit(&was.r); drawAudio(); turn(rtl()); drawAudioUi(); turn(false); parts.push_back(was.r); }      // what is due soon comes along
    tickOnly = -1; g.limit(nullptr); blocks = keep; later.clear(); arm(); g.present(&parts); count(t, false); inFrame = false;
}
void App::count(double t, bool whole) {                   // for the diagnostic log
    static int n, k, d0, s0; static double t0 = t; (whole ? n : k)++; if (t - t0 < 5) return;
    olog("frames a second: %.1f whole, %.1f partial, %.1f not needed, %d draw calls each", (n - g.skipped + s0) / (t - t0), k / (t - t0), (g.skipped - s0) / (t - t0), (g.draws - d0) / std::max(1, n + k - g.skipped + s0)); n = k = 0; d0 = g.draws; s0 = g.skipped; t0 = t;
}
uint64_t App::stamp() {                                   // all that the content under the interface depends on: while it stays the same, the last picture of it is good enough
    if ((pic && pic->anim) || prevFade > 0 || prevTex || kind == K_NONE) return 0;
    uint64_t s = 1469598103934665603ull; auto put = [&](auto v) { const uint8_t* b = (const uint8_t*)&v; for (size_t i = 0; i < sizeof v; i++) s = (s ^ b[i]) * 1099511628211ull; };
    put((int)kind); put(g.vw); put(g.vh); put(S); put(failed); put(askPw); put(loading); put(full); put(rot); put(vidSer); put((int)vidOk);
    if (canvasMode()) { put(cur.x); put(cur.y); put(cur.z); put(moving); }
    if (pic) { put(pic->tex.serial); put(pic->tiles.size()); }
    if (vec) {
        put(lum); put(selA.page); put(selA.ch); put(selB.page); put(selB.ch); put(findPos.page); put(findPos.ch); put(findLen); put(lay.size());
        for (size_t i = 0; i < pst.size() && i < lay.size(); i++) { RectF r = pageRect((int)i, cur); if (r.y > H() || r.b() < 0) continue; if (!pst[i].base.t) return 0; put(i); put(pst[i].base.t.serial); put(pst[i].hi.t.serial); }
    }
    return s ? s : 1;
}
void App::drawMedia() { if (!vidOk) return; g.texture(vid, vidRect()); }

// ================================================================= interface
void App::drawUi() {
    blocks.clear(); turn(rtl()); hot = 0; layer = 0; topLayer = menuOn ? 3 : (confirmDel || askPw) ? 2 : helpOn ? 1 : 0; tipText.clear();
    double t = nowSec();
    if (kind == K_NONE && !card && !loading && !failed) drawStart();
    if (failed && !listOpen()) drawFail(W() / 2);
    if (card) {
        float cy = H() / 2 - D(44); if (cardTex) { float k = std::min(D(190) / cardTex.w, D(190) / cardTex.h), w = cardTex.w * k, hh = cardTex.h * k; g.texture(cardTex, RectF{W() / 2 - w / 2, cy - D(20) - hh / 2, w, hh}.snap(), 1, {}, true); cy += hh / 2 + D(14); }
        wstring s = cardType; int64_t z = fileSize(path); if (!(GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_DIRECTORY) && z >= 0) s += (s.empty() ? L"" : L"  ·  ") + ltr(sizeText(z)); s += (s.empty() ? L"" : L"  ·  ") + ltr(dateText(cardTime));
        tx.draw(nameOf(path), W() / 2, cy + D(8), D(19), ice, W_MED, .5f, TF_NAME, W() - D(80)); tx.draw(s, W() / 2, cy + D(37), D(14), mist, W_REG, .5f, 0, W() - D(60));
    }
    if (uiA > .002f && !askPw) {
        if (fr.on) { drawCrop(uiA); drawCropBar(uiA); } else if (canvasMode()) { drawSides(uiA); drawPicBar(uiA); } else if (kind == K_VIDEO && !failed) drawMediaBar(uiA); else if (kind == K_AUDIO && (!failed || listOpen())) drawAudioUi();
        drawTop(uiA);
    }
    if (loading && t - openT > .35 && !askPw) drawBusy((W() - paneW()) / 2, H() / 2, clampv(float(t - openT - .35) * 4, 0.f, 1.f)); else if (loading) wakeAt(openT + .36);
    if (kind == K_VIDEO && md.loaded && md.stalled) drawBusy(W() / 2, H() / 2, .95f);
    if (finding) drawFind();
    drawInfo(); drawToast(); drawHelp(); drawConfirm(); drawPassword(); drawCaption(uiA); drawMenu(); drawTip();
    turn(false); blocksPrev = blocks;
}
// Window buttons as in Windows 11: flat, flush with the corner, the close button turns red. The maximise button is also
// reported to the system (HTMAXBUTTON), so resting the pointer on it brings up the snap layouts.
int App::capAt(float x, float y) const { if (rtl()) x = W() - 1 - x; int i = (int)floorf((x - (W() - capW())) / D(CAPW)); return y < 0 || y >= D(CAPH) || x >= W() || i < 0 ? 0 : i + 4 - capN(); }      // 1 minimise, 2 maximise, 3 close
static void capGlyph(Gfx& g, Text& tx, int k, float cx, float cy, float S, Color c) {
    float t = std::max(1.f, floorf(S + .4f)), n = roundf(10 * S), x = roundf(cx - n / 2), y = roundf(cy - n / 2);
    if (k == 1) g.rect({x, roundf(cy - t / 2), n, t}, c);
    else if (k == 2) g.frame({x, y, n, n}, {}, t, c);
    else if (k == 4) { float d = roundf(2 * S), m = n - d; g.frame({x, y + d, m, m}, {}, t, c); g.rect({x + d, y, m, t}, c); g.rect({x + n - t, y + t, t, m - t}, c); g.rect({x + d, y + t, t, d - t}, c); g.rect({x + m, y + m - t, d - t, t}, c); }      // restore: one sheet in front of another
    else tx.drawIcon(I_WCLOSE, cx, cy, roundf(24 * S), c);
}
void App::drawCaption(float a) {
    if (a <= .003f) return;
    int n = capN(), keep = layer; layer = 9; float bw = D(CAPW), bh = D(CAPH), c = D(14); RectF p = {W() - n * bw, 0, n * bw, bh};
    static const bool w11 = [] { HKEY k; wchar_t b[16] = {}; DWORD z = sizeof b; if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", 0, KEY_READ, &k)) return false; RegGetValueW(k, nullptr, L"CurrentBuildNumber", RRF_RT_REG_SZ, nullptr, b, &z); RegCloseKey(k); return _wtoi(b) >= 22000; }();
    float gl = anim(ID_A_CAP, covers(p) ? 1.f : 0, 14) * a; plate({p.x - c, -D(4), p.w + c + D(4), bh + D(4)}, {0, 0, 0, c}, gl, false);      // a pane only where the picture lies under the buttons
    if (a > .3f) solid(p);
    bool big = full || IsZoomed(h), on = ql || GetForegroundWindow() == h;
    for (int i = 0; i < n; i++) {
        int k = i + 4 - n; uint32_t id = k == 1 ? ID_MIN : k == 2 ? ID_MAX : ID_CLOSE; RectF r = {p.x + i * bw, 0, bw, bh}; bool ho, dn, cl = click(id, r, &ho, &dn); float v = anim(id, dn ? .6f : ho ? 1.f : 0, 30);
        if (v > .01f) g.rect(r, (k == 3 ? rgb(0xD93A2E) : mix(facet, cob, .22f)).with(v * a));
        capGlyph(g, tx, k == 2 && big ? 4 : k, r.cx(), r.cy(), S, mix(on || ho ? ice : dim, white, v).with(a));
        wstring tip = k == 1 ? T(W_minimize_word) : k == 3 ? K(W_close_word, L"Esc") : ql ? full ? T(W_restore_word) : K(W_to_full, L"F") : full ? K(W_from_full, L"F") : w11 ? L"" : big ? T(W_restore_word) : T(W_maximize_word);
        if (ho) tipFor(id, r, tip);
        if (!cl) continue;
        if (k == 3) later.push_back([this] { if (ql) hideQl(); else PostMessageW(h, WM_CLOSE, 0, 0); });
        else if (k == 1) later.push_back([this] { ShowWindow(h, SW_MINIMIZE); });
        else later.push_back([this] { if (ql || full) toggleFull(); else ShowWindow(h, IsZoomed(h) ? SW_RESTORE : SW_MAXIMIZE); });
    }
    layer = keep;
}
void App::drawTop(float a) {                               // left: menu and information, a mirror of the window buttons; the name hangs between them
    float hh = D(CAPH), c = D(14), b = D(40), y = (hh - b) / 2, lx = D(6), gl; bool doc = !path.empty() && !failed; float tw = ql ? tx.width(T(W_open_word), D(15), W_MED) + D(30) : 0, w = ql ? D(8) + tw + D(4) : D(6) + b * (doc ? 2 : 1) + D(2);
    if (fr.on) w = 0; else { RectF r = {-D(4), -D(4), D(4) + w + c, hh + D(4)}; gl = anim(ID_A_TOPL, covers({0, 0, w, hh}) ? 1.f : 0, 14) * a; plate(r, {0, 0, c, 0}, gl, false); if (a > .3f) solid({0, 0, w, hh}); }
    if (fr.on) {} else if (ql) { if (button(ID_DETACH, {D(8), D(8), tw, D(32)}, T(W_open_word), a)) later.push_back([this] { detach(); }); }
    else {
        if (iconBtn(ID_MORE, {lx, y, b, b}, I_MORE, T(W_menu_word), a)) { float ex = lx, ey = hh + D(4); later.push_back([=, this] { if (menuOn) menuOn = false; else openMenu(ex, ey); }); }
        if (doc && iconBtn(ID_INFO, {lx + b, y, b, b}, I_INFO, K(W_info, L"I"), a, infoOn)) infoOn = !infoOn;
    }
    lx = w + c + D(8); float rx = W() - capW() - c - D(8), room = rx - lx; if (path.empty() || room < D(70) || (kind == K_AUDIO && !ql)) return;      // the player shows the title itself
    wstring n = nameOf(path), sub; if (idx >= 0 && list.size() > 1 && !ql) sub = fmt(L"%d / %d", idx + 1, (int)list.size()); if (fr.on) { n = fmt(L"%d × %d", (int)fr.w, (int)fr.h); sub = cropNote(); }
    float fs = D(15), sw = sub.empty() ? 0 : tx.width(sub, fs, W_REG, TF_TNUM) + D(12), pad = D(24), nw = tx.width(n, fs, W_MED, fr.on ? TF_TNUM : TF_NAME), t = std::min(nw, room - 2 * pad - sw);
    if (t < D(56) && sw > 0 && nw > t) { sw = 0; t = std::min(nw, room - 2 * pad); } if (t < D(30)) return;      // a narrow window keeps the name and drops the counter
    w = roundf(t + sw + 2 * pad); RectF q = {clampv(roundf(W() / 2 - w / 2), lx, std::max(lx, rx - w)), -D(4), w, D(44)}; gl = anim(ID_A_TITLE, covers({q.x, 0, q.w, D(40)}) ? 1.f : 0, 14) * a; plate(q, {0, 0, c, c}, gl, false);
    float cy = lerpf(hh / 2, D(20), gl > 0 ? an[ID_A_TITLE] : 0); tx.draw(n, q.x + pad, cy, fs, ice.with(a), W_MED, 0, fr.on ? TF_TNUM : TF_NAME, ceilf(t) + 1); if (sw > 0) tx.draw(sub, q.r() - pad, cy, fs, mist.with(a), W_REG, 1, TF_TNUM);
}
void App::drawSides(float a) {
    if (list.size() < 2 || idx < 0 || ql || W() < D(420)) return;
    float w = D(46), hh = D(84), c = D(14);
    for (int s = 0; s < 2; s++) {
        bool can = s ? idx + 1 < (int)list.size() : idx > 0; RectF z = {s ? W() * .72f : 0, H() * .16f, W() * .28f, H() * .68f};
        float v = anim(s ? ID_A_SIDER : ID_A_SIDEL, can && over(z) ? 1.f : 0, 14) * a; if (v < .01f) continue;
        RectF r = {s ? W() - w : 0, roundf(H() / 2 - hh / 2), w, hh}, p = {s ? r.x : -D(4), r.y, w + D(4), hh}; bool ho, dn, cl = click(s ? ID_NEXT : ID_PREV, r, &ho, &dn); float k = anim(s ? ID_NEXT : ID_PREV, dn ? .5f : ho ? 1.f : 0, 22); Cut q = s ? Cut{c, 0, 0, c} : Cut{0, c, c, 0};
        plate(p, q, v); if (k > .01f) g.box(p, q, facet.with(k * v)); tx.drawIcon(s ? I_NEXT : I_PREV, r.cx(), r.cy(), D(24), ice.with(v)); if (cl) later.push_back([=, this] { go(s ? 1 : -1); });
    }
}
void App::drawPicBar(float a) {                            // a console standing on the lower edge
    float b = D(40), hh = D(54), pz = D(66), dv = D(15), w = D(12) + b * 2 + pz; bool mp = multi(), tp = pic && pic->pages > 1; float pw2 = 0; wstring ps; int np = mp ? (int)vec->pages.size() : tp ? pic->pages : 0, cp = mp ? pageAtCenter() : page;
    if (np) { ps = fmt(L"%d / %d", cp + 1, np); pw2 = b * 2 + tx.width(fmt(L"%d / %d", np, np), D(15), W_REG, TF_TNUM) + D(8) + dv; w += pw2; }
    bool rt = W() > D(420), tr = !ql && W() > D(480), cr = canCrop() && W() > D(530); if (rt) w += dv + b; if (cr) w += b; if (tr) w += b; w += dv + b;
    RectF r = console(w, hh, a);
    float x = r.x + D(6), y = r.y + (hh - b) / 2 + D(1), cy = y + b / 2; auto line_ = [&] { float n = D(18); g.box({roundf(x + dv / 2), cy - n / 2, std::max(1.f, 1.5f * S), n}, {}, mist.with(.32f * a), SLANT); x += dv; };
    if (np) {
        if (iconBtn(ID_PPREV, {x, y, b, b}, I_PREV, T(W_prev_page), a, false, 20, cp <= 0)) later.push_back([=, this] { if (mp) toPage(cp - 1); else setPage(cp - 1); }); x += b;
        float tw = pw2 - 2 * b - dv; tx.draw(ps, x + tw / 2, cy, D(15), ice.with(a), W_REG, .5f, TF_TNUM); x += tw;
        if (iconBtn(ID_PNEXT, {x, y, b, b}, I_NEXT, T(W_next_page), a, false, 20, cp + 1 >= np)) later.push_back([=, this] { if (mp) toPage(cp + 1); else setPage(cp + 1); }); x += b; line_();
    }
    if (iconBtn(ID_ZOUT, {x, y, b, b}, I_MINUS, K(W_zoom_out, L"−"), a)) zoomAt(0.8, W() / 2, H() / 2); x += b;
    bool ho, dn; RectF pr = {x, y, pz, b}; if (click(ID_ZPCT, pr, &ho, &dn)) { double u = unit(); if (fabs(tgt.z / u - 1) < .005) doFit(); else setZoom(1); }
    float v = anim(ID_ZPCT, dn ? .55f : ho ? 1.f : 0); if (v > .01f) g.box(pr.grow(-D(2)), {D(8), 0, D(8), 0}, facet.with(a * v)); if (ho) tipFor(ID_ZPCT, pr, fabs(tgt.z / unit() - 1) < .005 ? K(W_fit, L"0") : K(W_actual, L"1"));
    double pc = tgt.z / unit() * 100; wstring zs = pc < 10 ? decimal(fmt(gLang == LA_EN || gLang == LA_HE ? L"%.1f%%" : L"%.1f\u00A0%%", pc)) : percent((int)lround(pc)); tx.draw(zs, pr.cx(), cy, D(15), ice.with(a), W_REG, .5f, TF_TNUM); x += pz;
    if (iconBtn(ID_ZIN, {x, y, b, b}, I_PLUS, K(W_zoom_in, L"+"), a)) zoomAt(1.25, W() / 2, H() / 2); x += b;
    if (rt) { line_(); if (iconBtn(ID_ROT, {x, y, b, b}, I_ROTR, K(W_rotate, L"R"), a)) later.push_back([this] { rotate(1); }); x += b; }
    if (cr) { if (iconBtn(ID_CROP, {x, y, b, b}, I_CROP, K(W_crop, L"C"), a)) later.push_back([this] { startCrop(); }); x += b; }
    if (tr) { if (iconBtn(ID_TRASH, {x, y, b, b}, I_TRASH, K(W_to_bin, L"Del"), a)) confirmDel = true; x += b; }
    line_(); if (iconBtn(ID_FULL, {x, y, b, b}, full ? I_UNFULL : I_FULL, full ? K(W_from_full, L"F") : K(W_to_full, L"F"), a)) later.push_back([this] { toggleFull(); });
}
void App::drawMediaBar(float a) {                          // film: the time line is the horizon, the controls are in the strip under it
    if (!md.loaded) return;
    float hh = D(66), y = H() - hh, pad = D(20), b = D(40), cy = y + hh / 2 + D(3), pw = D(56), ph = D(42); g.grad({0, y - D(54), W(), D(54)}, {}, glass.with(0), glass.with(.78f * a), 0, 1); drawHorizon(y, a, true); solid({0, y, W(), hh});
    double dur = md.dur, pos = scrub && scrubT >= 0 ? scrubT : md.pos; bool hrs = dur >= 3600, subs = false; int na = 0; for (auto& t : md.tracks) if (t.type == 's') subs = true; else if (t.type == 'a') na++;
    bool trk = subs || na > 1, fins = na > 0, total = dur > 0, skip = list.size() > 1 && idx >= 0 && !ql; float t1 = tx.width(hrs ? L"0:00:00" : L"00:00", D(16), W_MED, TF_TNUM), t2 = tx.width(L"/ " + timeText(dur, hrs), D(16), W_REG, TF_TNUM) + D(6), fw = D(92);
    auto side = [&] { return std::max(t1 + (total ? t2 : 0), b + (trk ? b : 0) + (na ? D(38) : 0) + (fins ? fw + D(20) : 0)); }; auto need = [&] { return 2 * side() + pw + (skip ? 2 * (b + D(4)) : 0) + D(28) + 2 * pad; };
    if (need() > W()) fins = false; if (need() > W()) total = false; if (need() > W()) skip = false; if (need() > W()) { pad = D(10); trk = trk && W() > D(330); } bool mid = need() <= W();      // what does not fit gives way to what matters more
    float x = pad, px = mid ? roundf(W() / 2 - pw / 2) : pad; if (!mid) x = px + pw + D(12);
    wstring ts = timeText(pos, hrs), tl = total ? L"/ " + timeText(dur, hrs) : L""; float w1 = tx.width(ts, D(16), W_MED, TF_TNUM), w2 = total ? D(6) + tx.width(tl, D(16), W_REG, TF_TNUM) : 0, tx0 = rtl() ? W() - x - w1 - w2 : x; if (rtl()) px = W() - px - pw;
    turn(false); if (playBtn({px, cy - ph / 2, pw, ph}, a, true)) md.playPause();
    if (skip) {
        if (iconBtn(ID_SKB, {px - b - D(4), cy - b / 2, b, b}, I_SKIPB, K(W_prev_file, L"PgUp"), a, false, 22, idx <= 0)) later.push_back([this] { go(-1); });
        if (iconBtn(ID_SKF, {px + pw + D(4), cy - b / 2, b, b}, I_SKIPF, K(W_next_file, L"PgDn"), a, false, 22, idx + 1 >= (int)list.size())) later.push_back([this] { go(1); });
    }
    tx.draw(ts, tx0, cy, D(16), ice.with(a), W_MED, 0, TF_TNUM); if (total) tx.draw(tl, tx0 + w1 + D(6), cy, D(16), mist.with(a), W_REG, 0, TF_TNUM);
    turn(rtl()); float xr = W() - pad + D(8); if (iconBtn(ID_FULL, {xr - b, cy - b / 2, b, b}, full ? I_UNFULL : I_FULL, full ? K(W_from_full, L"F") : K(W_to_full, L"F"), a)) later.push_back([this] { toggleFull(); }); xr -= b;
    if (trk) { if (iconBtn(ID_SUBS, {xr - b, cy - b / 2, b, b}, subs ? I_SUBS : I_TRACK, subs ? K(W_subs_sound, L"S") : K(W_audio_track, L"A"), a, md.sel('s') != nullptr)) { float ex = xr, ey = y - D(34); later.push_back([=, this] { openMenu(-ex, -ey, subs ? 2 : 1); }); } xr -= b; }
    if (na) { float w = D(38) + (fins ? fw + D(20) : 0); drawVolume(xr - w, cy, fins ? fw : 0, a, false); }
    turn(false); drawTimeline(D(20), W() - D(40), y, a); turn(rtl());
}
void App::drawStart() {
    float yh = H() - D(STRIP + 12), cx = W() / 2; bool en = agentEnabled(); drawHorizon(yh, 1, false);
    float free = yh - D(CAPH), big = D(276), k = free > big ? 1 : std::max(.55f, free / big), y = D(CAPH) + std::max(0.f, (free - big) * .46f), R = D(48) * k; auto at = [&](float v) { return y + D(v) * k; };
    turn(false); drawMark(cx, at(50), R, wake(0)); turn(rtl()); tx.drawName(cx, at(134), D(30) * k, ice.with(wake(1)), sky.with(wake(1)));
    float s = D(17), w = tx.width(T(W_drop_here), s, W_REG), room = W() - D(48); if (w > room) s *= room / w; tx.draw(T(W_drop_here), cx, at(181), s, ice.with(wake(2)), W_REG, .5f);
    if (button(ID_OPEN, {cx - D(84), at(214), D(168), D(42)}, T(W_open_file), wake(3), 1)) later.push_back([this] { wstring p = openDialog(h, L""); if (!p.empty()) open(p); });
    // the strip: two settings, one on each side
    float a = wake(4), cy = yh + D(STRIP + 12) / 2 + D(2), half = std::min(W() / 2, D(480)), x = cx - half + D(28), bw = D(130); bool two = W() >= D(860); wstring s1 = T(W_space_view), s2 = T(W_open_files);
    if (!two) { x = D(24); cy = yh + D(30); }
    if (toggle(ID_QLT, x, cy, en, a)) later.push_back([=, this] { setAgentEnabled(!en); invalidate(); }); float lim = (two ? cx - D(20) : W() - D(20)) - x - D(66);
    tx.draw(s1, x + D(66), cy - (two ? D(11) : 0), D(16), ice.with(a), W_REG, 0, 0, lim); if (two) tx.draw(T(W_space_hint), x + D(66), cy + D(12), D(14), mist.with(a), W_REG, 0, 0, lim);
    float xr = two ? cx + half - D(28) : W() - D(20); if (!two) cy = yh + D(74); if (button(ID_DEF, {xr - bw, cy - D(20), bw, D(40)}, T(W_set_up), a)) later.push_back([this] { registerApp(); openDefaultsPage(h); });
    float xl = two ? cx + D(20) : D(24); lim = xr - bw - D(16) - xl; tx.draw(s2, two ? xr - bw - D(18) : xl, cy - (two ? D(11) : 0), D(16), ice.with(a), W_REG, two ? 1.f : 0.f, 0, lim); if (two) tx.draw(T(W_types_hint), xr - bw - D(18), cy + D(12), D(14), mist.with(a), W_REG, 1, 0, lim);
}
void App::drawFail(float cx) {
    float cy = H() / 2 - (listOpen() ? D(80) : 0); tx.drawIcon(I_DOC, cx, cy - D(48), D(56), dim); tx.draw(T(W_cannot_open), cx, cy + D(6), D(21), ice, W_MED, .5f); tx.draw(failText, cx, cy + D(36), D(15), mist, W_REG, .5f, 0, cx * 2 - D(60));
    if (!path.empty() && !ql && fileExists(path)) if (button(ID_WITH, {cx - D(118), cy + D(64), D(236), D(40)}, T(W_open_other), 1)) later.push_back([this] { OPENASINFO o = {path.c_str(), nullptr, (OPEN_AS_INFO_FLAGS)(OAIF_EXEC)}; SHOpenWithDialog(h, &o); });
}
wstring App::fileFacts() { return sizeText(fileSize(path)); }
void App::drawInfo() {
    float a = anim(ID_A_INFO, infoOn && !path.empty() && !failed ? 1.f : 0, 18); if (a <= .003f) return;
    InfoList in; int64_t z = fileSize(path); if (z >= 0) in.push_back({T(W_size_word), sizeText(z)}); InfoList m = pic ? pic->info : vec ? vec->info : (kind == K_VIDEO || kind == K_AUDIO) ? md.info() : InfoList(); in.insert(in.end(), m.begin(), m.end());
    WIN32_FILE_ATTRIBUTE_DATA fa; if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa)) in.push_back({T(W_changed), dateText(fa.ftLastWriteTime)}); in.push_back({T(W_folder), dirOf(path)});
    float w = std::min(D(360), W() - D(24)), pad = D(20), lh = D(26), lw = D(116); const TextTex& nt = tx.get(nameOf(path), D(16), W_MED, TF_WRAP | TF_NAME, w - 2 * pad); float nh = nt.h, hh = pad * 2 + nh + D(10) + in.size() * lh;
    RectF r = {0, D(CAPH + 12), w, std::min(hh, H() - D(CAPH + 24))}; plate({-D(4), r.y, w + D(4), r.h}, {0, D(20), D(20), 0}, a); g.clip(&r);
    float y = r.y + pad; g.mask(nt.t, {roundf(r.x + pad) - nt.pad, roundf(y) - nt.pad, (float)nt.t.w, (float)nt.t.h}, ice.with(a)); y += nh + D(10);
    for (auto& i : in) { tx.draw(i.first, r.x + pad, y + lh / 2, D(14), mist.with(a)); tx.draw(i.second, r.x + pad + lw, y + lh / 2, D(14), ice.with(a), W_REG, 0, i.second.find(L'\\') != wstring::npos ? TF_NAME : 0, w - 2 * pad - lw); y += lh; }
    g.clip(nullptr);
}
void App::drawToast() {
    double e = nowSec() - toastT; if (e > 1.7) return; if (e < 1.4) wakeAt(toastT + 1.41); float a = e < .12 ? float(e / .12) : e > 1.4 ? float((1.7 - e) / .3) : 1; if (a < 1) live = true;
    float fs = D(15), iw = toastIco < I_COUNT ? D(28) : 0, w = std::min(tx.width(toastText, fs, W_REG, TF_TNUM) + D(40) + iw, W() - D(16)); RectF r = {roundf(std::max(D(8), (W() - paneW()) / 2 - w / 2)), D(finding ? 116 : 60), w, D(40)}; plate(r, {D(9), 0, D(9), 0}, a, false);
    if (iw > 0) tx.drawIcon(toastIco, r.x + D(29), r.cy(), D(20), sky.with(a)); tx.draw(toastText, r.x + D(20) + iw, r.cy(), fs, ice.with(a), W_REG, 0, TF_TNUM, w - iw - D(30));
}
void App::drawTip() {
    double t = nowSec(); if (tipText.empty() || active) { if (tipText.empty()) tipId = 0; return; } if (t - hotSince < .55) { wakeAt(hotSince + .56); return; }
    float a = clampv(float(t - hotSince - .55) * 8, 0.f, 1.f), fs = D(14); if (a < 1) live = true; size_t cut = tipText.find(L"  "); wstring s = tipText.substr(0, cut), key = cut == wstring::npos ? L"" : tipText.substr(cut + 2);      // the key is written quieter
    float w1 = tx.width(s, fs), w = w1 + (key.empty() ? 0 : tx.width(key, fs) + D(12)) + D(26), hh = D(30); RectF at = there(tipRect); bool up = at.y > H() / 2; RectF r = {clampv(roundf(at.cx() - w / 2), D(6), std::max(D(6), W() - w - D(6))), up ? at.y - hh - D(14) : at.b() + D(12), w, hh}; if (r.w > W() - D(12)) return;
    plate(r, {D(8), 0, D(8), 0}, a, false); tx.draw(s, r.x + D(13), r.cy(), fs, ice.with(a)); if (!key.empty()) tx.draw(key, r.x + D(25) + w1, r.cy(), fs, dim.with(a));
}
static float keysDraw(Text& tx, const wstring& s, float xr, float cy, float px, Color c, bool dry) {      // names of keys, arrows are drawn as icons; aligned to the right
    static const wstring ar = L"←→↑↓"; float w = 0; std::vector<std::pair<wstring, int>> v; for (wchar_t q : s) { size_t k = ar.find(q); if (k != wstring::npos) v.push_back({L"", (int)k}); else { if (v.empty() || v.back().second >= 0) v.push_back({L"", -1}); v.back().first += q; } }
    for (auto& p : v) w += p.second >= 0 ? px * 1.12f : tx.width(p.first, px, W_MED); if (dry) return w;
    float x = xr - w; for (auto& p : v) if (p.second >= 0) { tx.drawIcon((Ico)(I_ARROWL + p.second), x + px * .56f, cy, px * 1.12f, c); x += px * 1.12f; } else { tx.draw(p.first, x, cy, px, c, W_MED); x += tx.width(p.first, px, W_MED); }
    return w;
}
void App::drawHelp() {
    float a = anim(ID_A_HELP, helpOn ? 1.f : 0, 18); if (a <= .003f) return; layer = 1;
    const wchar_t* t[][2] = {{rtl() ? L"→←, PgUp, PgDn" : L"←→, PgUp, PgDn", T(W_h_files)}, {T(W_h_wheel), T(W_h_wheel_t)}, {L"0, 1, 2", T(W_h_zoom)}, {T(W_h_hold), T(W_h_hold_t)}, {L"R, L", T(W_h_rotate)}, {L"C", T(W_h_crop)}, {T(W_h_full), T(W_h_full_t)}, {T(W_key_space), T(W_h_space_t)}, {T(W_h_seek), T(W_h_seek_t)}, {L"↑↓, M", T(W_h_volume)}, {L"S, A", T(W_h_subs)},
        {L"E, T", T(W_h_eq)}, {L"[ ]", T(W_h_speed)}, {L", .", T(W_h_step)}, {L"Ctrl+F", T(W_h_find)}, {L"Ctrl+C", T(W_h_copy)}, {L"I", T(W_h_info)}, {L"F5", T(W_h_slides)}, {L"Del", T(W_h_bin)}, {L"Esc", T(W_h_close)}};
    // as wide as its words, which are of different length in every language; two columns when there is room for them
    int n = (int)(sizeof t / sizeof *t), cols, rows; float fs = D(15), kw[2], dw[2], w, side = D(30), gap = D(40);
    for (cols = 2; cols; cols--) { rows = (n + cols - 1) / cols; kw[0] = kw[1] = dw[0] = dw[1] = 0; for (int i = 0; i < n; i++) { int c = i / rows; kw[c] = std::max(kw[c], keysDraw(tx, t[i][0], 0, 0, fs, ice, true)); dw[c] = std::max(dw[c], tx.width(t[i][1], fs)); } w = 2 * side + gap * (cols - 1); for (int c = 0; c < cols; c++) w += kw[c] + D(20) + dw[c]; if (w <= W() - D(16)) break; }
    if (!cols) { cols = 1; w = W() - D(16); } w = ceilf(w); float lh = D(28), top = D(70), hh = rows * lh + top + D(24), k = 1;
    if (hh > H() - D(16)) { top = D(52); lh = (H() - D(16) - top - D(14)) / rows; hh = rows * lh + top + D(14); k = std::min(1.f, lh * .8f / fs); fs *= k; } RectF r = {roundf(W() / 2 - w / 2), roundf(H() / 2 - hh / 2), w, hh};
    g.rect({0, 0, W(), H()}, glass.with(.55f * a)); plate(r, {D(28), 0, D(28), 0}, a); tx.draw(T(W_keys), r.cx(), r.y + top * .5f, D(21), ice.with(a), W_MED, .5f);
    for (int i = 0; i < n; i++) { int c = i / rows; float x = r.x + side + (c ? kw[0] + D(20) + dw[0] + gap : 0), y = r.y + top + (i % rows) * lh + lh / 2; if (rtl() && !hebrew(t[i][0])) { turn(false); keysDraw(tx, t[i][0], W() - x - kw[c] + keysDraw(tx, t[i][0], 0, y, fs, ice, true), y, fs, ice.with(a), false); turn(true); } else keysDraw(tx, t[i][0], x + kw[c], y, fs, ice.with(a), false); tx.draw(t[i][1], x + kw[c] + D(20), y, fs, mist.with(a), W_REG, 0, 0, r.r() - D(12) - x - kw[c] - D(20)); }
    if (evUp && helpOn) helpOn = false;
}
void App::drawConfirm() {
    float a = anim(ID_A_ASK, confirmDel ? 1.f : 0, 20); if (a <= .003f) return; layer = 2; float w = std::min(D(400), W() - D(16)), pad = D(24); RectF r = {roundf(W() / 2 - w / 2), roundf(H() / 2 - D(88)), w, D(176)};
    g.rect({0, 0, W(), H()}, glass.with(.55f * a)); plate(r, {D(20), 0, D(20), 0}, a); tx.draw(T(W_bin_ask), r.x + pad, r.y + D(40), D(21), ice.with(a), W_MED); tx.draw(nameOf(path), r.x + pad, r.y + D(74), D(15), mist.with(a), W_REG, 0, TF_NAME, w - 2 * pad);
    float bw = (w - 2 * pad - D(12)) / 2, y = r.b() - D(24) - D(42); if (button(ID_CANCEL, {r.x + pad, y, bw, D(42)}, T(W_cancel_word), a)) confirmDel = false; if (button(ID_OK, {r.r() - pad - bw, y, bw, D(42)}, T(W_move), a, 1)) { confirmDel = false; later.push_back([this] { doTrash(); }); }
    layer = 0;
}
void App::drawPassword() {
    if (!askPw) return; layer = 2; float w = std::min(D(400), W() - D(16)), pad = D(24), lw = std::max(1.f, 1.5f * S); RectF r = {roundf(W() / 2 - w / 2), roundf(H() / 2 - D(124)), w, D(248)}; plate(r, {D(20), 0, D(20), 0}, 1);
    tx.drawIcon(I_LOCK, r.x + pad + D(11), r.y + D(39), D(24), sky); tx.draw(T(W_protected), r.x + pad + D(36), r.y + D(40), D(21), ice, W_MED); tx.draw(T(W_password), r.x + pad, r.y + D(80), D(15), mist);
    RectF f = {r.x + pad, r.y + D(94), w - 2 * pad, D(42)}; Color e = pwBad ? red : sky; g.rect(f, facet.with(.55f)); g.spot(f.cx(), f.b(), f.w * .5f, D(10), e.with(.45f)); g.rect({f.x, f.b() - lw, f.w, lw}, e);      // a flat edge means a place for text
    float x = f.x + D(14); float d = D(7); int n = (int)std::min<size_t>(pw.size(), 28); for (int i = 0; i < n; i++) g.dot(x + d / 2 + i * D(11), f.cy(), d, ice); x += n * D(11);
    if (fmod(nowSec(), 1.06) < .53) g.rect({x + D(1), f.cy() - D(9), lw, D(18)}, sky); wakeAt(nowSec() + .27); if (pwBad) tx.draw(T(W_password_bad), r.x + pad, f.b() + D(16), D(14), red);
    float bw = (w - 2 * pad - D(12)) / 2, y = r.b() - D(24) - D(42); if (button(ID_CANCEL, {r.x + pad, y, bw, D(42)}, T(W_close_word), 1)) later.push_back([this] { if (ql) hideQl(); else PostMessageW(h, WM_CLOSE, 0, 0); }); if (button(ID_PWOK, {r.r() - pad - bw, y, bw, D(42)}, T(W_open_word), 1, 1)) later.push_back([this] { key(VK_RETURN, false, false, false); }); layer = 0;
}
void App::drawFind() {
    float w = std::min(D(360), W() - D(16)), b = D(36), lw = std::max(1.f, 1.5f * S); RectF r = {roundf(W() / 2 - w / 2), D(56), w, D(48)}; plate(r, {D(14), 0, D(14), 0}, 1); float x = r.x + D(18), room = w - 3 * b - D(60); g.spot(r.x + D(8) + room / 2, r.b() - D(7), room * .55f, D(8), sky.with(.35f)); g.rect({r.x + D(14), r.b() - D(8), room + D(10), lw}, sky);
    if (findText.empty()) tx.draw(T(W_find_ph), x, r.cy() - D(2), D(15), dim); else { tx.draw(findText, x, r.cy() - D(2), D(15), ice, W_REG, 0, TF_NAME, room); int way = strong(findText); if (way == 0 || (way < 0) == rtl()) x += std::min(tx.width(findText, D(15), W_REG, TF_NAME), room); }
    if (fmod(nowSec(), 1.06) < .53) g.rect({x + D(1), r.cy() - D(11), lw, D(18)}, sky); wakeAt(nowSec() + .27);
    float y = r.cy() - b / 2, xr = r.r() - D(12); if (iconBtn(ID_FX, {xr - b, y, b, b}, I_CLOSE, L"", 1, false, 18)) endFind(); if (findBusy && nowSec() - findT > .3) drawBusy(xr - 3 * b - D(22), r.cy(), .9f, 4); else if (findBusy) wakeAt(findT + .31);
    if (iconBtn(ID_FN, {xr - 2 * b, y, b, b}, I_NEXT, L"", 1, false, 18)) findNext(1); if (iconBtn(ID_FP, {xr - 3 * b, y, b, b}, I_PREV, L"", 1, false, 18)) findNext(-1);
}

// ================================================================= menu
enum { M_OPEN = 1, M_REVEAL, M_COPY, M_INFO, M_ROTR, M_ROTL, M_FIT, M_100, M_TRASH, M_FRAME, M_LOOP, M_SETTINGS, M_AUDIO, M_SUBS, M_SPEED, M_BACK, M_QL, M_DEFAULT, M_WHEEL, M_HELP, M_FIND, M_ADDSUB, M_WITH, M_ONE, M_PRINT, M_SLIDE, M_LIST, M_EQ, M_SHUF, M_REPALL, M_REPONE, M_CROP, M_LANG, M_ABOUT, M_TONGUE = 60, M_SPD = 100, M_AID = 200, M_SID = 400 };
void App::buildMenu(int pg) {
    menu.clear(); auto add = [&](const wstring& s, int id, const wchar_t* k = L"", bool ck = false, bool sub = false) { MenuItem m; m.label = s; m.id = id; m.key = k; m.check = ck; m.sub = sub; menu.push_back(m); }; auto sep = [&] { MenuItem m; m.sep = true; if (!menu.empty() && !menu.back().sep) menu.push_back(m); };
    bool media = kind == K_VIDEO || kind == K_AUDIO, has = !path.empty(), url = path.find(L"://") != wstring::npos;
    auto trk = [&](char t) { for (auto& x : md.tracks) if (x.type == t) { wstring s = !x.title.empty() ? x.title : L""; static const std::map<wstring, Word> ln = {{L"uk", W_l_uk}, {L"ukr", W_l_uk}, {L"en", W_l_en}, {L"eng", W_l_en}, {L"pl", W_l_pl}, {L"pol", W_l_pl}, {L"de", W_l_de}, {L"ger", W_l_de}, {L"deu", W_l_de}, {L"fr", W_l_fr}, {L"fre", W_l_fr}, {L"fra", W_l_fr}, {L"es", W_l_es}, {L"spa", W_l_es}, {L"it", W_l_it}, {L"ita", W_l_it}, {L"ja", W_l_ja}, {L"jpn", W_l_ja}, {L"ru", W_l_ru}, {L"rus", W_l_ru}, {L"ro", W_l_ro}, {L"rum", W_l_ro}, {L"ron", W_l_ro}, {L"he", W_l_he}, {L"iw", W_l_he}, {L"heb", W_l_he}}; auto i = ln.find(x.lang); wstring l = i != ln.end() ? wstring(T(i->second)) : x.lang == L"und" ? L"" : x.lang; if (!l.empty()) s = s.empty() ? l : l + L" – " + s; if (s.empty()) s = fmt(T(W_track_n), x.id); add(s, (t == 'a' ? M_AID : M_SID) + x.id, L"", x.selected); } };
    if (pg == 0) {
        add(T(W_m_open), M_OPEN, L"Ctrl+O"); if (has && !url) { add(T(W_m_reveal), M_REVEAL); }
        if (has) { sep(); if (canvasMode()) { add(T(W_fit), M_FIT, L"0", fit); add(T(W_actual), M_100, L"1"); add(T(W_m_right), M_ROTR, L"R"); add(T(W_m_left), M_ROTL, L"L"); if (canCrop()) add(T(W_m_crop), M_CROP, L"C"); if (vec && vec->hasText()) add(T(W_m_find), M_FIND, L"Ctrl+F"); if (kind == K_IMAGE && list.size() > 1) add(T(W_m_slides), M_SLIDE, L"F5"); }
            if (media) { add(T(W_audio_track), M_AUDIO, L"", false, true); if (kind == K_VIDEO) add(T(W_m_subs), M_SUBS, L"", false, true); add(T(W_m_speed), M_SPEED, L"", false, true); if (kind == K_VIDEO) { add(T(W_m_loop), M_LOOP, L"L", loop); add(T(W_m_frame), M_FRAME, L"Ctrl+S"); }
                else if (!ql) { sep(); if (list.size() > 1) { add(T(W_playlist), M_LIST, L"T", plOn); add(T(W_shuffle), M_SHUF, L"", shuffle); add(T(W_loop_all), M_REPALL, L"", rep == 1); } add(T(W_loop_one), M_REPONE, L"", rep == 2); add(T(W_eq), M_EQ, L"E", eqView); } }
            sep(); add(T(W_m_copy), M_COPY, L"Ctrl+C"); if (canvasMode() && !(pic && pic->anim)) add(T(W_m_print), M_PRINT, L"Ctrl+P"); if (!url) add(T(W_to_bin), M_TRASH, L"Del"); }
        sep(); add(T(W_options), M_SETTINGS, L"", false, true); add(T(W_keys), M_HELP, L"F1"); add(T(W_about), M_ABOUT);
    } else {
        add(pg == 1 ? T(W_audio_track) : pg == 2 ? T(W_m_subs) : pg == 3 ? T(W_m_speed) : pg == 5 ? T(W_language) : T(W_options), M_BACK); sep();
        if (pg == 1) trk('a');
        else if (pg == 2) { add(T(W_off), M_SID, L"", !md.sel('s')); trk('s'); int na = 0; for (auto& t : md.tracks) if (t.type == 'a') na++; if (na > 1) { sep(); add(T(W_audio_track), M_AUDIO, L"", false, true); } sep(); add(T(W_add_file), M_ADDSUB); }
        else if (pg == 3) { for (int s : {50, 75, 100, 125, 150, 200, 300}) { wstring l = decimal(fmt(L"%g×", s / 100.0)); add(l, M_SPD + s / 25, L"", fabs(md.speed * 100 - s) < 1); } }
        else if (pg == 5) for (int i = 0; i < LA_COUNT; i++) add(langName(i), M_TONGUE + i, L"", i == gLang);
        else { add(T(W_language), M_LANG, L"", false, true); sep(); add(T(W_o_space), M_QL, L"", agentEnabled()); add(T(W_o_default), M_DEFAULT); sep(); add(T(W_o_wheel), M_WHEEL, L"", wheelMode == 1); add(T(W_o_new), M_ONE, L"", !regGet(L"OneWindow", 1)); }
    }
    if (!menu.empty() && menu.back().sep) menu.pop_back();
}
// another language: everything is drawn anew, a picture is read again, because the facts about it are kept in words
void App::speak(int l) {
    if (l == gLang) return; turn(false); saveLang(l); tx.reset(); eqFill.reset(); an.clear(); cache.clear(); cacheOrder.clear(); seen = 0; toastT = -10; if (canvasMode() && !fr.on) reload(); invalidate();
    if (isRegistered()) misc_.post([] { nameKinds(); startMenuLink(); });
}
void App::about() {                                        // the same card as in the other programs of the family, drawn by dash/about.cpp
    static bool letters = false; auto res = [](int id, DWORD& n) { HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA); n = SizeofResource(nullptr, r); return LockResource(LoadResource(nullptr, r)); };
    if (!letters) { letters = true; for (int id : {IDR_PLATE_TEXT, IDR_PLATE_TITLE}) { DWORD n = 0, k = 0; void* p = res(id, n); AddFontMemResourceEx(p, n, nullptr, &k); } }
    wstring v = T(W_version), file = exeDir() + L"\\LICENSES.txt"; size_t at = v.find(L"{v}"); if (at != wstring::npos) v.replace(at, 3, VERSION_TEXT);
    PlateAbout c = {4, rtl(), T(W_about), T(W_tagline), v.c_str(), T(W_licenses), file.c_str(), h}; plate_about(&c, S);
}
void App::openMenu(float x, float y, int pg) { menuX = x; menuY = y; menuRoot = pg; an[ID_A_MENU] = 0; menuOn = true; goMenu(pg); }
void App::goMenu(int pg) { menuPage = pg; buildMenu(pg); menuSel = -1; invalidate(); }
void App::runMenu(int id) {
    auto pageTo = [&](int p) { goMenu(p); };
    if (id == M_SETTINGS) return pageTo(4); if (id == M_AUDIO) return pageTo(1); if (id == M_SUBS) return pageTo(2); if (id == M_SPEED) return pageTo(3); if (id == M_LANG) return pageTo(5); if (id == M_BACK) { if (menuPage != menuRoot) pageTo(menuPage == 5 ? 4 : menuRoot); return; }
    if (id == M_QL) { setAgentEnabled(!agentEnabled()); buildMenu(4); invalidate(); return; }
    if (id == M_ONE) { regSet(L"OneWindow", !regGet(L"OneWindow", 1)); buildMenu(4); invalidate(); return; }
    if (id == M_WHEEL) { wheelMode = !wheelMode; regSet(L"Wheel", wheelMode); buildMenu(4); invalidate(); return; }
    if (id >= M_TONGUE && id < M_TONGUE + (int)LA_COUNT) { menuOn = false; speak(id - M_TONGUE); return; }
    menuOn = false; invalidate();
    switch (id) {
        case M_OPEN: { wstring p = openDialog(h, dirOf(path)); if (!p.empty()) open(p); break; } case M_REVEAL: revealFile(path); break; case M_COPY: doCopy(); break; case M_INFO: infoOn = !infoOn; break;
        case M_ROTR: rotate(1); break; case M_ROTL: rotate(-1); break; case M_CROP: startCrop(); break; case M_FIT: doFit(); break; case M_100: setZoom(1); break; case M_TRASH: confirmDel = true; break; case M_FRAME: doSaveFrame(); break;
        case M_LOOP: toggleLoop(); break; case M_LIST: toggleList(); break; case M_EQ: toggleEqView(); break; case M_SHUF: toggleShuffle(); break; case M_REPALL: setRepeat(rep == 1 ? 0 : 1); break; case M_REPONE: setRepeat(rep == 2 ? 0 : 2); break; case M_DEFAULT: registerApp(); openDefaultsPage(h); break; case M_HELP: helpOn = true; break; case M_ABOUT: about(); break; case M_PRINT: doPrint(); break; case M_SLIDE: toggleSlide(); break; case M_FIND: finding = true; break;
        case M_ADDSUB: { wstring p = openDialog(h, dirOf(path)); if (!p.empty()) md.addSub(p); break; }
        default: if (id >= M_SID) md.setTrack('s', id - M_SID); else if (id >= M_AID) md.setTrack('a', id - M_AID); else if (id >= M_SPD) md.setSpeed((id - M_SPD) * .25);
    }
}
void App::drawMenu() {
    float a = anim(ID_A_MENU, menuOn ? 1.f : 0, menuOn ? 24.f : 18.f); if (a <= .003f || menu.empty()) return; layer = 3;
    float fs = D(14.5f), ih = D(32), sh = D(13), pad = D(8), w = D(190), hh = pad * 2; bool ck = false; for (auto& m : menu) if (m.check) ck = true; float in = ck ? D(26) : 0;
    for (auto& m : menu) { hh += m.sep ? sh : ih; if (!m.sep) w = std::max(w, tx.width(m.label, fs) + (m.key.empty() ? 0 : tx.width(m.key, D(14)) + D(28)) + D(36) + in + (m.sub ? D(26) : 0)); }
    w = std::min(roundf(w), W() - D(12)); float mh = std::min(hh, H() - D(12)), k = hh > mh ? mh / hh : 1; ih *= k; sh *= k; if (k < 1) fs = std::min(fs, ih * .72f);
    float x = menuX < 0 ? -menuX - w : menuX, y = menuY < 0 ? -menuY - mh : menuY; if (x + w > W() - D(6)) x = W() - D(6) - w; if (y + mh > H() - D(6)) y = menuY < 0 ? y : std::max(D(6), H() - D(6) - mh); x = std::max(x, D(6)); y = std::max(y, D(6));
    RectF r = {roundf(x), roundf(y), w, mh}; plate(r, {D(14), 0, D(14), 0}, a); float cy = r.y + pad * k; bool pg = menuPage != 0;
    for (size_t i = 0; i < menu.size(); i++) {
        auto& m = menu[i]; if (m.sep) { g.rect({r.x + D(16), roundf(cy + sh / 2), r.w - D(32), std::max(1.f, roundf(S))}, line.with(a)); cy += sh; continue; }
        RectF q = {r.x + D(1), cy, r.w - D(2), ih}; bool ho, dn; bool c = menuOn && click(ID_MENU + (uint32_t)i, q, &ho, &dn); if (menuOn && ho && (mx != menuMx || my != menuMy)) menuSel = (int)i; bool sel = menuSel == (int)i && menuOn, head = pg && i == 0; float lx = r.x + D(16);
        if (head && menuPage == menuRoot) { tx.draw(m.label, lx + in, q.cy(), D(14), mist.with(a)); cy += ih; continue; }
        if (sel) { g.grad(q, {}, mix(facet, cob, .22f).with(a), facet.with(a), 1, 0); g.rect({q.x, q.y, std::max(2.f, 2.5f * S), q.h}, sky.with(a)); }
        if (head) { tx.drawIcon(I_PREV, lx + D(6), q.cy(), D(16), sky.with(a)); lx += D(22); } else if (ck) { if (m.check) tx.drawIcon(I_CHECK, lx + D(7), q.cy(), D(18), sky.with(a)); lx += in; }
        tx.draw(m.label, lx, q.cy(), fs, ice.with(a), head ? W_MED : W_REG, 0, m.id >= M_TONGUE ? TF_NAME : 0, q.r() - D(12) - lx - (m.sub ? D(18) : 0)); if (!m.key.empty()) tx.draw(m.key, r.r() - D(17), q.cy(), D(14), (sel ? mist : dim).with(a), W_REG, 1); if (m.sub) tx.drawIcon(I_NEXT, r.r() - D(20), q.cy(), D(16), (sel ? ice : dim).with(a));
        if (c) { int id = m.id; later.push_back([=, this] { runMenu(id); }); } cy += ih;
    }
    if (menuOn && evDown && !r.has(mx, my)) { menuOn = false; active = 0; }
    menuMx = mx; menuMy = my; layer = 0;
}
