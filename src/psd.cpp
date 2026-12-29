// Photoshop PSD/PSB: merged picture in every colour mode, or a simple layer composite when the merged picture is missing
#include "image.h"
#include <zlib.h>

namespace {
struct Rd {
    const uint8_t* p; size_t n, i = 0; bool bad = false;
    bool has(size_t k) { if (k > n || i > n - k) { bad = true; return false; } return true; }
    uint32_t u8() { return has(1) ? p[i++] : 0; }
    uint32_t u16() { if (!has(2)) return 0; uint32_t v = p[i] << 8 | p[i + 1]; i += 2; return v; }
    uint32_t u32() { if (!has(4)) return 0; uint32_t v = (uint32_t)p[i] << 24 | p[i + 1] << 16 | p[i + 2] << 8 | p[i + 3]; i += 4; return v; }
    uint64_t u64() { uint64_t a = u32(); return a << 32 | u32(); }
    void skip(uint64_t k) { if (k > n - i) { i = n; bad = true; } else i += (size_t)k; }
};
void unrle(const uint8_t* s, size_t sn, uint8_t* d, size_t dn) {
    size_t i = 0, o = 0;
    while (i < sn && o < dn) {
        int c = (int8_t)s[i++];
        if (c >= 0) { size_t k = std::min<size_t>(c + 1, std::min(sn - i, dn - o)); memcpy(d + o, s + i, k); i += k; o += k; }
        else if (c != -128) { if (i >= sn) break; size_t k = std::min<size_t>(1 - c, dn - o); memset(d + o, s[i++], k); o += k; }
    }
    if (o < dn) memset(d + o, 0, dn - o);
}
inline float bef(const uint8_t* s) { uint32_t v = (uint32_t)s[0] << 24 | s[1] << 16 | s[2] << 8 | s[3]; float f; memcpy(&f, &v, 4); return f; }
uint8_t lin8(float f) { f = f <= 0 ? 0 : f >= 1 ? 1 : f; f = f <= 0.0031308f ? f * 12.92f : 1.055f * powf(f, 1 / 2.4f) - 0.055f; return uint8_t(f * 255 + .5f); }
// one row of big-endian samples to 8 bit
void row8(const uint8_t* s, uint8_t* d, int w, int depth, bool linear) {
    if (depth == 8) memcpy(d, s, w);
    else if (depth == 16) for (int x = 0; x < w; x++) d[x] = s[x * 2];
    else if (depth == 32) for (int x = 0; x < w; x++) { float f = bef(s + x * 4); d[x] = linear ? lin8(f) : uint8_t(clampv(f, 0.f, 1.f) * 255 + .5f); }
    else for (int x = 0; x < w; x++) d[x] = (s[x >> 3] >> (7 - (x & 7))) & 1 ? 0 : 255;
}
bool inflateAll(const uint8_t* s, size_t sn, Bytes& out) {
    z_stream z = {}; if (inflateInit(&z) != Z_OK) return false;
    z.next_in = (Bytef*)s; z.avail_in = (uInt)std::min<size_t>(sn, 0xffffffffu); size_t o = 0; int r = Z_OK;
    while (o < out.size() && r == Z_OK) { z.next_out = &out[o]; z.avail_out = (uInt)std::min<size_t>(out.size() - o, 1u << 30); uInt b = z.avail_out; r = inflate(&z, Z_NO_FLUSH); o += b - z.avail_out; if (r == Z_BUF_ERROR) break; }
    inflateEnd(&z);
    return o > 0;
}
void unpredict(uint8_t* p, int w, int h, int depth) {
    if (depth == 8) for (int y = 0; y < h; y++, p += w) for (int x = 1; x < w; x++) p[x] += p[x - 1];
    else if (depth == 16) for (int y = 0; y < h; y++, p += w * 2) for (int x = 1; x < w; x++) { int v = (p[x * 2] << 8 | p[x * 2 + 1]) + (p[x * 2 - 2] << 8 | p[x * 2 - 1]); p[x * 2] = uint8_t(v >> 8); p[x * 2 + 1] = uint8_t(v); }
    else if (depth == 32) {
        std::vector<uint8_t> t(w * 4);
        for (int y = 0; y < h; y++, p += w * 4) { for (int x = 1; x < w * 4; x++) p[x] += p[x - 1]; for (int x = 0; x < w; x++) for (int k = 0; k < 4; k++) t[x * 4 + k] = p[x + k * w]; memcpy(p, t.data(), w * 4); }
    }
}
struct Layer { int t, l, b, r; std::vector<std::pair<int, uint64_t>> ch; char blend[5]; int opacity; bool visible; bool clip; std::vector<Bytes> data; int group = 0; };

int blendCh(int m, int s, int d) {
    switch (m) {
    case 1: return s * d / 255;                                             // multiply
    case 2: return 255 - (255 - s) * (255 - d) / 255;                        // screen
    case 3: return d < 128 ? 2 * s * d / 255 : 255 - 2 * (255 - s) * (255 - d) / 255;   // overlay
    case 4: return std::min(s, d);
    case 5: return std::max(s, d);
    case 6: return std::min(255, s + d);                                    // linear dodge
    case 7: return std::max(0, s + d - 255);                                // linear burn
    case 8: return s < 128 ? d - (255 - 2 * s) * d * (255 - d) / 65025 : d + (2 * s - 255) * ((d < 64 ? ((16 * d - 12 * 255) * d / 255 + 4 * 255) * d / 255 : (int)(sqrtf(d / 255.f) * 255)) - d) / 255;   // soft light
    case 9: return s < 128 ? 2 * s * d / 255 : 255 - 2 * (255 - s) * (255 - d) / 255;   // hard light
    case 10: return abs(s - d);
    case 11: return s == 255 ? 255 : std::min(255, d * 255 / (255 - s));     // colour dodge
    case 12: return s == 0 ? 0 : 255 - std::min(255, (255 - d) * 255 / s);   // colour burn
    }
    return s;
}
int blendId(const char* k) {
    static const char* t[] = {"norm", "mul ", "scrn", "over", "dark", "lite", "lddg", "lbrn", "sLit", "hLit", "diff", "div ", "idiv"};
    for (int i = 0; i < 13; i++) if (!memcmp(k, t[i], 4)) return i;
    return 0;
}
}   // namespace

bool decodePsd(const Bytes& d, Raw& o) {
    Rd r{d.data(), d.size()};
    if (d.size() < 30 || memcmp(d.data(), "8BPS", 4)) return false;
    r.i = 4; int ver = r.u16(); bool psb = ver == 2;
    r.skip(6);
    int nch = r.u16(), h = (int)r.u32(), w = (int)r.u32(), depth = r.u16(), mode = r.u16();
    if (w <= 0 || h <= 0 || w > 300000 || h > 300000 || !nch) return false;
    uint32_t cml = r.u32(); size_t cm = r.i; r.skip(cml);
    uint32_t rl = r.u32(); size_t re = std::min(r.i + rl, d.size());
    bool merged = true; int layersInfo = 0;
    while (r.i + 12 < re) {
        if (memcmp(r.p + r.i, "8BIM", 4) && memcmp(r.p + r.i, "MeSa", 4) && memcmp(r.p + r.i, "AgHg", 4) && memcmp(r.p + r.i, "PHUT", 4) && memcmp(r.p + r.i, "DCSR", 4)) break;
        r.i += 4; int id = r.u16(); int nl = r.u8(); r.skip(nl + ((nl + 1) & 1)); uint32_t sz = r.u32();
        if (r.i + sz > re) break;
        const uint8_t* q = r.p + r.i;
        if (id == 1039 && sz > 128) o.icc.assign(q, q + sz);
        else if (id == 1057 && sz >= 5) merged = q[4] != 0;
        else if (id == 1058 && sz > 8) o.exif.assign(q, q + sz);
        r.skip(sz + (sz & 1));
    }
    r.i = re;
    uint64_t ll = psb ? r.u64() : r.u32(); size_t ls = r.i, le = (size_t)std::min<uint64_t>(ls + ll, d.size());
    int nLayers = 0; bool firstAlpha = false;
    std::vector<Layer> layers; size_t chData = 0;
    // some files (16 and 32 bit) keep the layer block in an additional "Lr16" / "Lr32" section
    auto parseLayers = [&](size_t at, size_t end) {
        Rd q{r.p, end, at};
        int c = (int16_t)q.u16(); firstAlpha = c < 0; nLayers = abs(c);
        for (int i = 0; i < nLayers && !q.bad; i++) {
            Layer L; L.t = (int)q.u32(); L.l = (int)q.u32(); L.b = (int)q.u32(); L.r = (int)q.u32();
            int k = q.u16(); if (k > 64) return;
            for (int j = 0; j < k; j++) { int id = (int16_t)q.u16(); uint64_t len = psb ? q.u64() : q.u32(); L.ch.push_back({id, len}); }
            q.skip(4); if (!q.has(4)) return; memcpy(L.blend, q.p + q.i, 4); L.blend[4] = 0; q.skip(4);
            L.opacity = q.u8(); L.clip = q.u8() != 0; L.visible = !(q.u8() & 2); q.skip(1);
            uint32_t ex = q.u32(); size_t xe = q.i + ex; if (xe > end) return;
            uint32_t ms = q.u32(); q.skip(ms); uint32_t br = q.u32(); q.skip(br); uint32_t nl = q.u8(); q.skip(((nl + 4) & ~3u) - 1);
            while (q.i + 12 <= xe) {
                q.skip(4); char key[5] = {}; if (!q.has(4)) break; memcpy(key, q.p + q.i, 4); q.skip(4);
                static const char* big[] = {"LMsk", "Lr16", "Lr32", "Layr", "Mt16", "Mt32", "Mtrn", "Alph", "FMsk", "lnk2", "FEid", "FXid", "PxSD"};
                bool b8 = false; if (psb) for (auto x : big) if (!memcmp(key, x, 4)) b8 = true;
                uint64_t len = b8 ? q.u64() : q.u32(); if (q.i + len > xe) break;
                if (!memcmp(key, "lsct", 4) && len >= 4) { Rd z{q.p, xe, q.i}; L.group = z.u32(); }
                q.skip((len + 1) & ~uint64_t(1));
            }
            q.i = xe; layers.push_back(std::move(L));
        }
        chData = q.i;
    };
    if (ll) {
        uint64_t li = psb ? r.u64() : r.u32();
        if (li) parseLayers(r.i, le);
        else {
            Rd q{r.p, le, r.i}; uint32_t gm = q.u32(); q.skip(gm); bool mtr = false;
            while (q.i + 12 <= le) {
                if (memcmp(q.p + q.i, "8BIM", 4) && memcmp(q.p + q.i, "8B64", 4)) { q.i++; continue; }
                q.i += 4; char key[5] = {}; memcpy(key, q.p + q.i, 4); q.i += 4;
                bool lr = !memcmp(key, "Lr16", 4) || !memcmp(key, "Lr32", 4); if (!memcmp(key, "Mtrn", 4) || !memcmp(key, "Mt16", 4) || !memcmp(key, "Mt32", 4)) mtr = true;
                uint64_t len = psb && (lr || !memcmp(key, "Mt", 2) || !memcmp(key, "LMsk", 4) || !memcmp(key, "FMsk", 4) || !memcmp(key, "lnk2", 4)) ? q.u64() : q.u32();
                if (lr) { parseLayers(q.i, std::min<size_t>(le, q.i + (size_t)len)); break; }
                if (len > le - q.i) break;
                q.i += (size_t)((len + 3) & ~uint64_t(3));
            }
            firstAlpha = firstAlpha || mtr;
        }
    }
    layersInfo = nLayers;
    r.i = le;

    int nc = mode == 3 ? 3 : mode == 4 ? 4 : mode == 9 ? 3 : mode == 7 ? std::min(nch, 4) : 1;
    if (nch < nc) nc = nch;
    bool alpha = firstAlpha && nch > nc && mode != 4 && mode != 7 && depth >= 8;
    int use = nc + (alpha ? 1 : 0);
    static const wchar_t* mn[] = {L"Bitmap", L"Grayscale", L"Indexed", L"RGB", L"CMYK", L"", L"", L"Multichannel", L"Duotone", L"Lab"};
    o.format = (psb ? L"PSB" : L"PSD"); if (mode < 10 && mn[mode][0]) o.format += wstring(L" · ") + mn[mode];
    o.bits = depth; o.w = w; o.h = h;
    if (layersInfo) o.note = fmt(L"%d", layersInfo);
    size_t rb = ((size_t)w * depth + 7) / 8;
    std::vector<Bytes> pl(use);
    for (auto& p : pl) p.assign((size_t)w * h, 255);
    bool got = false;
    if (merged || layers.empty()) {
        int comp = r.u16(); size_t p0 = r.i;
        if (!r.bad) {
            if (comp == 0) {
                for (int c = 0; c < use; c++) for (int y = 0; y < h; y++) { size_t a = p0 + ((size_t)c * h + y) * rb; if (a + rb > d.size()) break; row8(&d[a], &pl[c][(size_t)y * w], w, depth, mode != 4 && c < nc); got = true; }
            } else if (comp == 1) {
                size_t cs = psb ? 4 : 2, tab = p0, dat = p0 + (size_t)nch * h * cs;
                std::vector<size_t> off((size_t)use * h + 1); size_t a = dat;
                if (dat <= d.size()) {
                    for (size_t i = 0; i < (size_t)use * h; i++) { off[i] = a; const uint8_t* q = &d[tab + i * cs]; a += psb ? ((size_t)q[0] << 24 | q[1] << 16 | q[2] << 8 | q[3]) : (size_t)(q[0] << 8 | q[1]); }
                    off[(size_t)use * h] = a;
                    for (int c = 0; c < use; c++) parallelRows(h, [&](int y0, int y1) {
                        Bytes t(rb);
                        for (int y = y0; y < y1; y++) { size_t k = (size_t)c * h + y; if (off[k] >= d.size()) break; unrle(&d[off[k]], std::min(off[k + 1], d.size()) - off[k], t.data(), rb); row8(t.data(), &pl[c][(size_t)y * w], w, depth, mode != 4 && c < nc); }
                    }, 128);
                    got = true;
                }
            } else if (comp == 2 || comp == 3) {
                Bytes t(rb * h * nch);
                if (inflateAll(&d[p0], d.size() - p0, t)) { got = true; for (int c = 0; c < use; c++) { if (comp == 3) unpredict(&t[rb * h * c], w, h, depth); for (int y = 0; y < h; y++) row8(&t[rb * ((size_t)h * c + y)], &pl[c][(size_t)y * w], w, depth, mode != 4 && c < nc); } }
            }
        }
    }
    if (!got && !layers.empty() && (mode == 3 || mode == 4 || mode == 1)) {          // no merged picture: composite the layers
        got = true; use = nc + 1; alpha = true; pl.resize(use);
        for (int c = 0; c < nc; c++) std::fill(pl[c].begin(), pl[c].end(), 0);
        pl[nc].assign((size_t)w * h, 0);
        size_t at = chData; std::vector<bool> hide;
        // group visibility: walk from the top layer down
        std::vector<char> vis(layers.size(), 1); { std::vector<char> st; for (int i = (int)layers.size() - 1; i >= 0; i--) { bool up = true; for (char s : st) up = up && s; if (layers[i].group == 1 || layers[i].group == 2) st.push_back(layers[i].visible); else if (layers[i].group == 3) { if (!st.empty()) st.pop_back(); } vis[i] = up && layers[i].visible && !layers[i].group; } }
        for (size_t li = 0; li < layers.size(); li++) {
            Layer& L = layers[li]; int lw = L.r - L.l, lh = L.b - L.t; size_t lrb = ((size_t)std::max(lw, 0) * depth + 7) / 8;
            std::vector<Bytes> cp(nc + 1);
            for (auto& c : L.ch) {
                size_t s = at; at += (size_t)c.second; if (at > d.size()) { at = d.size(); }
                int k = c.first == -1 ? nc : c.first; if (!vis[li] || c.first < -1 || k > nc || lw <= 0 || lh <= 0 || s + 2 > d.size() || c.second < 2 || (int64_t)lw * lh > (int64_t(1) << 31)) continue;
                int cm2 = d[s] << 8 | d[s + 1]; s += 2; size_t sn = (size_t)c.second - 2; if (s + sn > d.size()) sn = d.size() - s;
                Bytes& out = cp[k]; out.assign((size_t)lw * lh, 0);
                bool lin = mode != 4 && k < nc;
                if (cm2 == 0) { for (int y = 0; y < lh && (y + 1) * lrb <= sn; y++) row8(&d[s + y * lrb], &out[(size_t)y * lw], lw, depth, lin); }
                else if (cm2 == 1) { size_t cs = psb ? 4 : 2, q = s + (size_t)lh * cs; Bytes t(lrb); for (int y = 0; y < lh && s + (y + 1) * cs <= d.size(); y++) { const uint8_t* z = &d[s + y * cs]; size_t len = psb ? ((size_t)z[0] << 24 | z[1] << 16 | z[2] << 8 | z[3]) : (size_t)(z[0] << 8 | z[1]); if (q + len > d.size()) break; unrle(&d[q], len, t.data(), lrb); row8(t.data(), &out[(size_t)y * lw], lw, depth, lin); q += len; } }
                else { Bytes t(lrb * lh); if (inflateAll(&d[s], sn, t)) { if (cm2 == 3) unpredict(t.data(), lw, lh, depth); for (int y = 0; y < lh; y++) row8(&t[lrb * y], &out[(size_t)y * lw], lw, depth, lin); } }
            }
            if (!vis[li] || cp[0].empty()) continue;
            int bm = blendId(L.blend);
            parallelRows(h, [&](int y0, int y1) {
                for (int y = std::max(y0, L.t); y < std::min(y1, L.b); y++) for (int x = std::max(0, L.l); x < std::min(w, L.r); x++) {
                    size_t si = (size_t)(y - L.t) * lw + (x - L.l), di = (size_t)y * w + x;
                    int sa = (cp[nc].empty() ? 255 : cp[nc][si]) * L.opacity / 255; if (!sa) continue;
                    int da = pl[nc][di];
                    if (L.clip) sa = sa * da / 255;
                    int oa = sa + da * (255 - sa) / 255; if (!oa) continue;
                    for (int c = 0; c < nc; c++) {
                        int S = cp[c].empty() ? 0 : cp[c][si], D = pl[c][di];
                        int B = bm ? (S * (255 - da) + blendCh(bm, S, D) * da) / 255 : S;
                        pl[c][di] = uint8_t((B * sa * 255 + D * da * (255 - sa)) / (oa * 255));
                    }
                    pl[nc][di] = (uint8_t)oa;
                }
            }, 64);
        }
    } else if (alpha && depth == 32) {               // 32 bit colours are linear light: undo the white matte there
        parallelRows(h, [&](int a, int b) { for (size_t i = (size_t)a * w; i < (size_t)b * w; i++) { float A = pl[nc][i] / 255.f; for (int c = 0; c < nc; c++) { float v = pl[c][i] / 255.f; v = v <= .04045f ? v / 12.92f : powf((v + .055f) / 1.055f, 2.4f); pl[c][i] = A <= 0 ? 0 : lin8((v - (1 - A)) / A); } } }, 128);
    } else if (alpha) {                              // colours of the merged picture are blended with white
        for (int c = 0; c < nc; c++) parallelRows(h, [&](int a, int b) { for (size_t i = (size_t)a * w; i < (size_t)b * w; i++) { int A = pl[nc][i]; pl[c][i] = A == 0 ? 0 : A == 255 ? pl[c][i] : uint8_t(clampv((pl[c][i] - (255 - A)) * 255 / A, 0, 255)); } }, 256);
    }
    if (!got) return false;
    if (depth == 32) o.icc.clear();                  // already encoded as sRGB above; the profile describes linear data

    // interleave
    bool idx = mode == 2 && cml >= 768;
    if (mode == 4 || (mode == 7 && nc == 4)) {
        o.fmt = OK_CMYK8; o.stride = w * 4; o.px.resize((size_t)w * h * 4);
        parallelRows(h, [&](int a, int b) { for (size_t i = (size_t)a * w; i < (size_t)b * w; i++) for (int c = 0; c < 4; c++) o.px[i * 4 + c] = 255 - pl[c][i]; }, 256);
    } else if (nc >= 3) {
        bool lab = mode == 9; o.fmt = lab ? OK_LAB8 : alpha ? OK_BGRA8 : OK_BGRX8; o.stride = w * 4; o.px.resize((size_t)w * h * 4);
        int m0 = lab ? 0 : 2, m2 = lab ? 2 : 0;
        parallelRows(h, [&](int a, int b) { for (size_t i = (size_t)a * w; i < (size_t)b * w; i++) { uint8_t* q = &o.px[i * 4]; q[m0] = pl[0][i]; q[1] = pl[1][i]; q[m2] = pl[2][i]; q[3] = alpha ? pl[3][i] : 255; } }, 256);
        if (mode == 7) for (size_t i = 0; i < o.px.size(); i += 4) for (int c = 0; c < 3; c++) o.px[i + c] = o.px[i + c];
    } else if (idx) {
        o.fmt = OK_BGRX8; o.stride = w * 4; o.px.resize((size_t)w * h * 4); const uint8_t* t = &d[cm];
        for (size_t i = 0; i < (size_t)w * h; i++) { int v = pl[0][i]; uint8_t* q = &o.px[i * 4]; q[2] = t[v]; q[1] = t[v + 256]; q[0] = t[v + 512]; q[3] = 255; }
    } else if (alpha) {
        o.fmt = OK_BGRA8; o.stride = w * 4; o.px.resize((size_t)w * h * 4);
        for (size_t i = 0; i < (size_t)w * h; i++) { uint8_t* q = &o.px[i * 4]; q[0] = q[1] = q[2] = pl[0][i]; q[3] = pl[1][i]; }
        o.icc.clear();
    } else { o.fmt = OK_GRAY8; o.stride = w; o.px = std::move(pl[0]); if (mode == 8 || mode == 7) o.icc.clear(); }
    return true;
}
