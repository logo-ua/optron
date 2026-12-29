#include "crop.h"
#include "files.h"
#include "pixels.h"
#include <map>
#include <shlobj.h>
#include <turbojpeg.h>
#include <zlib.h>

// ================================================================= orientation
int turned(int o, int q) { static const int cw[9] = {6, 6, 7, 8, 5, 2, 3, 4, 1}; if (o < 1 || o > 8) o = 1; for (q &= 3; q > 0; q--) o = cw[o]; return o; }
RectI storedRect(int o, int w, int h, RectI s) {
    int x0, y0, x1, y1; orientFrom(o, w, h, s.x, s.y, x0, y0); orientFrom(o, w, h, s.x + s.w - 1, s.y + s.h - 1, x1, y1);
    return {std::min(x0, x1), std::min(y0, y1), abs(x1 - x0) + 1, abs(y1 - y0) + 1};
}
RectI shownRect(int o, int w, int h, RectI s) { static const int back[9] = {1, 1, 2, 3, 4, 5, 8, 7, 6}; return storedRect(back[o < 1 || o > 8 ? 1 : o], o >= 5 ? h : w, o >= 5 ? w : h, s); }

namespace {
void par(int n, const std::function<void(int, int)>& f) { parallelRows(n, f); }
uint32_t be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
void add32(Bytes& o, uint32_t v) { o.push_back(v >> 24); o.push_back(v >> 16 & 255); o.push_back(v >> 8 & 255); o.push_back(v & 255); }
void add(Bytes& o, const void* p, size_t n) { o.insert(o.end(), (const uint8_t*)p, (const uint8_t*)p + n); }

// ================================================================= metadata
// A block in the TIFF format: EXIF, or a TIFF file itself
struct Block {
    Bytes& b; bool le;
    bool ok() const { return b.size() >= 14 && ((b[0] == 'I' && b[1] == 'I') || (b[0] == 'M' && b[1] == 'M')); }
    uint32_t g16(size_t o) const { if (o + 2 > b.size()) return 0; return le ? b[o] | b[o + 1] << 8 : b[o] << 8 | b[o + 1]; }
    uint32_t g32(size_t o) const { if (o + 4 > b.size()) return 0; return le ? b[o] | b[o + 1] << 8 | b[o + 2] << 16 | (uint32_t)b[o + 3] << 24 : be32(&b[o]); }
    void p16(size_t o, uint32_t v) { if (o + 2 > b.size()) return; b[o + !le] = v & 255; b[o + le] = v >> 8 & 255; }
    void p32(size_t o, uint32_t v) { if (o + 4 > b.size()) return; for (int i = 0; i < 4; i++) b[o + (le ? i : 3 - i)] = v >> (8 * i) & 255; }
    size_t find(size_t dir, uint32_t tag) const { if (!dir) return 0; uint32_t n = g16(dir); for (uint32_t i = 0; i < n; i++) { size_t e = dir + 2 + i * 12; if (e + 12 > b.size()) break; if (g16(e) == tag) return e; } return 0; }
    void number(size_t e, uint32_t v) { if (!e || g32(e + 4) != 1) return; if (g16(e + 2) == 3 && v > 65535) p16(e + 2, 4); if (g16(e + 2) == 3) { p32(e + 8, 0); p16(e + 8, v); } else if (g16(e + 2) == 4) p32(e + 8, v); }
};
Block blockOf(Bytes& b) { return {b, !b.empty() && b[0] == 'I'}; }

// EXIF of the whole picture becomes EXIF of its part: the size, the orientation and no thumbnail, which would still show what has been cut off
bool fixExif(Bytes& t, int w, int h, int orient) {
    Block k = blockOf(t); if (!k.ok()) return false;
    size_t d0 = k.g32(4), n = k.g16(d0), nx = d0 + 2 + n * 12; if (!d0 || nx + 4 > t.size()) return false;
    size_t ex = 0; if (size_t e = k.find(d0, 0x8769)) ex = k.g32(e + 8);
    k.number(k.find(ex, 0xA002), w); k.number(k.find(ex, 0xA003), h); k.number(k.find(d0, 0x100), w); k.number(k.find(d0, 0x101), h);
    if (size_t d1 = k.g32(nx)) {
        size_t gps = 0; if (size_t e = k.find(d0, 0x8825)) gps = k.g32(e + 8);
        for (auto p : {std::make_pair(0x201u, 0x202u), std::make_pair(0x111u, 0x117u)}) {
            size_t a = k.find(d1, p.first), b = k.find(d1, p.second); if (!a || !b || k.g32(a + 4) != 1 || k.g32(b + 4) != 1) continue;
            size_t at = k.g32(a + 8), len = k.g16(b + 2) == 3 ? k.g16(b + 8) : k.g32(b + 8), end = at + len; if (at < 8 || !len || at >= t.size()) continue; end = std::min(end, t.size());
            bool safe = true; for (size_t q : {d0, ex, gps}) if (q && q >= at && q < end) safe = false; if (!safe) continue;
            std::fill(t.begin() + at, t.begin() + end, 0); if (end + 4 >= t.size() && at > nx + 4 && at > d1) t.resize(at);
        }
        k.p32(nx, 0);
    }
    if (size_t e = k.find(d0, 0x112)) k.number(e, orient);
    else if (orient != 1) {                              // a directory with one entry more goes to the end, so nothing that is already there has to move
        if (t.size() & 1) t.push_back(0); size_t at = t.size(), i = 0; Bytes v(12); { Block q{v, k.le}; q.p16(0, 0x112); q.p16(2, 3); q.p32(4, 1); q.p16(8, orient); }
        Bytes dir(t.begin() + d0 + 2, t.begin() + nx); while (i < n && k.g16(d0 + 2 + i * 12) < 0x112) i++; dir.insert(dir.begin() + i * 12, v.begin(), v.end());
        t.resize(at + 2); k.p16(at, (uint32_t)n + 1); add(t, dir.data(), dir.size()); t.resize(t.size() + 4); k.p32(4, (uint32_t)at);
    }
    return true;
}
void fixXmp(Bytes& b, int w, int h, int orient) {        // the same things once more, as text
    string x((const char*)b.data(), b.size()); bool ch = false;
    auto put = [&](const char* key, int v) {
        for (size_t p = 0; (p = x.find(key, p)) != string::npos;) {
            p += strlen(key); size_t q = p; while (q < x.size() && (x[q] == ' ' || x[q] == '=' || x[q] == '"' || x[q] == '\'' || x[q] == '>')) q++;
            size_t e = q; while (e < x.size() && x[e] >= '0' && x[e] <= '9') e++; if (q == p || e == q) continue; x.replace(q, e - q, std::to_string(v)); ch = true;
        }
    };
    put("tiff:Orientation", orient); put("tiff:ImageWidth", w); put("tiff:ImageLength", h); put("exif:PixelXDimension", w); put("exif:PixelYDimension", h);
    size_t a = x.find("<xmp:Thumbnails"), z = x.find("</xmp:Thumbnails>"); if (a != string::npos && z != string::npos && z > a) { x.erase(a, z + 17 - a); ch = true; }
    if (ch) b.assign(x.begin(), x.end());
}
void dropThumbs(Bytes& b, size_t from) {                 // image resources of Photoshop, some of them are thumbnails
    Bytes o(b.begin(), b.begin() + std::min(from, b.size())); size_t i = from; bool ch = false;
    while (i + 12 <= b.size() && !memcmp(&b[i], "8BIM", 4)) {
        int id = b[i + 4] << 8 | b[i + 5]; size_t nm = b[i + 6] + 1u; nm += nm & 1; size_t s = i + 6 + nm; if (s + 4 > b.size()) break; size_t len = be32(&b[s]), e = s + 4 + len; e += len & 1; if (len > b.size() || s + 4 + len > b.size()) break; e = std::min(e, b.size());
        if (id == 0x409 || id == 0x40C) ch = true; else o.insert(o.end(), b.begin() + i, b.begin() + e); i = e;
    }
    if (ch) { o.insert(o.end(), b.begin() + i, b.end()); b.swap(o); }
}

// ================================================================= JPEG
bool jpegSegments(const uint8_t* d, size_t n, int w, int h, int orient, bool cut, Bytes& out) {      // copies the file and corrects its metadata on the way
    static const char XMP[] = "http://ns.adobe.com/xap/1.0/", PS[] = "Photoshop 3.0"; out.clear(); out.reserve(n + 256); add(out, d, 2); size_t i = 2, place = 2; bool exif = false;
    while (i + 4 <= n && d[i] == 0xFF) {
        int m = d[i + 1]; if (m == 0xFF) { i++; continue; } if (m == 0xDA || m == 0xD9) break;
        size_t l = d[i + 2] << 8 | d[i + 3]; if (l < 2 || i + 2 + l > n) return false;
        Bytes s(d + i + 4, d + i + 2 + l); auto is = [&](const char* t, size_t k) { return s.size() > k && !memcmp(s.data(), t, k); }; bool keep = true; i += 2 + l;
        if (m == 0xE1 && is("Exif\0\0", 6)) {
            Bytes t(s.begin() + 6, s.end());
            if (cut ? fixExif(t, w, h, orient) : [&] { Block k = blockOf(t); size_t e = k.ok() ? k.find(k.g32(4), 0x112) : 0; if (e) k.number(e, orient); return e || fixExif(t, w, h, orient); }()) { if (t.size() + 8 > 65535) return false; s.resize(6); add(s, t.data(), t.size()); exif = true; }
        } else if (m == 0xE1 && is(XMP, sizeof XMP)) { Bytes t(s.begin() + sizeof XMP, s.end()); fixXmp(t, w, h, orient); if (t.size() + sizeof XMP + 2 <= 65535) { s.resize(sizeof XMP); add(s, t.data(), t.size()); } }
        else if (cut && ((m == 0xE2 && is("MPF\0", 4)) || (m == 0xE0 && is("JFXX\0", 5)))) keep = false;      // other pictures behind this one: they are not in the new file
        else if (cut && m == 0xED && is(PS, sizeof PS)) dropThumbs(s, sizeof PS);
        if (!keep) continue;
        out.push_back(0xFF); out.push_back((uint8_t)m); size_t k = s.size() + 2; out.push_back(k >> 8); out.push_back(k & 255); add(out, s.data(), s.size());
        if (m == 0xE0 && place == 2) place = out.size();
    }
    if (!exif && orient != 1) {
        static const uint8_t e[] = {0xFF, 0xE1, 0, 34, 'E', 'x', 'i', 'f', 0, 0, 'M', 'M', 0, 42, 0, 0, 0, 8, 0, 1, 1, 0x12, 0, 3, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0};
        Bytes q(e, e + sizeof e); q[29] = (uint8_t)orient; out.insert(out.begin() + place, q.begin(), q.end());
    }
    add(out, d + i, n - i); return true;
}
bool cutJpeg(const uint8_t* d, size_t n, const CropJob& j, Bytes& out) {
    tjhandle t = tj3Init(TJINIT_TRANSFORM); if (!t) return false;
    unsigned char* o = nullptr; size_t on = 0; bool ok = false; tj3Set(t, TJPARAM_SAVEMARKERS, 2);
    if (tj3DecompressHeader(t, d, n) == 0 || tj3GetErrorCode(t) == TJERR_WARNING) {
        int w = tj3Get(t, TJPARAM_JPEGWIDTH), h = tj3Get(t, TJPARAM_JPEGHEIGHT);
        if (!j.r.x && !j.r.y && j.r.w == w && j.r.h == h) ok = jpegSegments(d, n, w, h, j.orient, false, out);      // only turned: not a single block has to be written again
        else {
            tjtransform x = {}; x.r = {j.r.x, j.r.y, j.r.w, j.r.h}; x.op = TJXOP_NONE; x.options = TJXOPT_CROP | (tj3Get(t, TJPARAM_PROGRESSIVE) == 1 ? TJXOPT_PROGRESSIVE : TJXOPT_OPTIMIZE);
            int e = tj3Transform(t, d, n, 1, &o, &on, &x); ok = o && on > 100 && (e == 0 || tj3GetErrorCode(t) == TJERR_WARNING); if (!ok) olog("jpeg: %s", tj3GetErrorStr(t));
            ok = ok && jpegSegments(o, on, j.r.w, j.r.h, j.orient, true, out);
            if (ok) { Raw q; ok = decodeJpeg(out.data(), out.size(), q) && q.w == j.r.w && q.h == j.r.h; if (!ok) olog("jpeg: the result is not what was asked for"); }      // looked at before anything happens to the original
        }
    }
    tj3Free(o); tj3Destroy(t); return ok;
}

// ================================================================= PNG
void chunk(Bytes& o, const char* t, const uint8_t* d, size_t n) { add32(o, (uint32_t)n); size_t a = o.size(); add(o, t, 4); if (n) add(o, d, n); add32(o, crc32(crc32(0, nullptr, 0), &o[a], (uInt)(n + 4))); }
int paeth(int a, int b, int c) { int p = a + b - c, x = abs(p - a), y = abs(p - b), z = abs(p - c); return x <= y && x <= z ? a : y <= z ? b : c; }
bool pack(const Bytes& raw, bool filtered, Bytes& out) {      // one zlib stream, its pieces are compressed side by side
    const size_t P = 1 << 20; int k = (int)std::max<size_t>(1, (raw.size() + P - 1) / P); std::vector<Bytes> o(k); std::vector<uLong> ad(k); std::atomic<bool> bad{false};
    parallelRows(k, [&](int a, int b) {
        for (int i = a; i < b; i++) {
            size_t at = i * P, n = std::min(P, raw.size() - at); z_stream z = {}; if (deflateInit2(&z, 6, Z_DEFLATED, -15, 9, filtered ? Z_FILTERED : Z_DEFAULT_STRATEGY) != Z_OK) { bad = true; return; }
            if (i) deflateSetDictionary(&z, &raw[at - 32768], 32768);
            o[i].resize(deflateBound(&z, (uLong)n) + 64); z.next_in = (Bytef*)&raw[at]; z.avail_in = (uInt)n; z.next_out = o[i].data(); z.avail_out = (uInt)o[i].size();
            int e = deflate(&z, i == k - 1 ? Z_FINISH : Z_SYNC_FLUSH); if (e != (i == k - 1 ? Z_STREAM_END : Z_OK) || z.avail_in) bad = true; o[i].resize(z.total_out); deflateEnd(&z); ad[i] = adler32(adler32(0, nullptr, 0), &raw[at], (uInt)n);
        }
    }, 1);
    if (bad) return false;
    out = {0x78, 0x9C}; uLong s = ad[0]; for (int i = 0; i < k; i++) { add(out, o[i].data(), o[i].size()); if (i) s = adler32_combine(s, ad[i], (z_off_t)std::min(P, raw.size() - i * P)); } add32(out, (uint32_t)s); return true;
}
bool packRows(const Bytes& px, size_t line, int h, int bpp, bool flat, Bytes& out) {      // flat: palettes and scans are packed as they are, photos after the filter that fits each row best
    Bytes raw((line + 1) * h); if (raw.empty()) return false;
    if (!flat) parallelRows(h, [&](int a, int b) {
        Bytes t[5], zero(line); for (auto& q : t) q.resize(line);
        for (int y = a; y < b; y++) {
            const uint8_t *s = &px[line * y], *u = y ? s - line : zero.data(); uint64_t best = ~0ull; int f = 0;
            for (size_t i = 0; i < line; i++) { int A = i >= (size_t)bpp ? s[i - bpp] : 0, B = u[i], C = i >= (size_t)bpp ? u[i - bpp] : 0, v = s[i]; t[0][i] = v; t[1][i] = uint8_t(v - A); t[2][i] = uint8_t(v - B); t[3][i] = uint8_t(v - (A + B) / 2); t[4][i] = uint8_t(v - paeth(A, B, C)); }
            for (int k = 0; k < 5; k++) { uint64_t sum = 0; for (size_t i = 0; i < line; i++) sum += t[k][i] < 128 ? t[k][i] : 256 - t[k][i]; if (sum < best) { best = sum; f = k; } }
            raw[(line + 1) * y] = (uint8_t)f; memcpy(&raw[(line + 1) * y + 1], t[f].data(), line);
        }
    }); else for (int y = 0; y < h; y++) memcpy(&raw[(line + 1) * y + 1], &px[line * y], line);
    if (!pack(raw, !flat, out)) return false;
    if (!flat && raw.size() < (6 << 20)) { Bytes o; if (packRows(px, line, h, bpp, true, o) && o.size() < out.size()) out.swap(o); }      // drawings and screenshots are often smaller without filters
    return true;
}
void idat(Bytes& o, const Bytes& z) { for (size_t i = 0; i < z.size(); i += 1 << 20) chunk(o, "IDAT", &z[i], std::min<size_t>(1 << 20, z.size() - i)); }
void ihdr(Bytes& o, int w, int h, int depth, int type) { static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10}; add(o, sig, 8); Bytes b; add32(b, w); add32(b, h); b.push_back((uint8_t)depth); b.push_back((uint8_t)type); b.insert(b.end(), 3, 0); chunk(o, "IHDR", b.data(), b.size()); }

struct Rows {                                            // pixel data of a PNG file, unpacked row by row
    std::vector<std::pair<const uint8_t*, size_t>> in; size_t at = 0; z_stream z = {}; bool ok;
    Rows() { ok = inflateInit(&z) == Z_OK; } ~Rows() { inflateEnd(&z); }
    bool read(uint8_t* d, size_t n) {
        while (n && ok) {
            if (!z.avail_in) { if (at >= in.size()) return false; z.next_in = (Bytef*)in[at].first; z.avail_in = (uInt)in[at].second; at++; continue; }
            uInt k = (uInt)std::min<size_t>(n, 1 << 30); z.next_out = d; z.avail_out = k; int e = inflate(&z, Z_NO_FLUSH); size_t got = k - z.avail_out; d += got; n -= got; if (e != Z_OK && (n || e != Z_STREAM_END) && !(e == Z_BUF_ERROR && !z.avail_in)) return false;
        }
        return !n;
    }
    bool row(Bytes& cur, Bytes& up, size_t line, int bpp) {      // cur: 1 + line bytes, up: the row above
        cur.swap(up); if (!read(cur.data(), line + 1)) return false; uint8_t *s = &cur[1], *u = &up[1];
        switch (cur[0]) {
            case 0: break; case 1: for (size_t i = bpp; i < line; i++) s[i] += s[i - bpp]; break; case 2: for (size_t i = 0; i < line; i++) s[i] += u[i]; break;
            case 3: for (size_t i = 0; i < line; i++) s[i] += uint8_t(((i >= (size_t)bpp ? s[i - bpp] : 0) + u[i]) >> 1); break;
            case 4: for (size_t i = 0; i < line; i++) s[i] += (uint8_t)(i >= (size_t)bpp ? paeth(s[i - bpp], u[i], u[i - bpp]) : u[i]); break; default: return false;
        }
        return true;
    }
};
bool cutPng(const uint8_t* d, size_t n, const CropJob& j, Bytes& out) {
    if (n < 33 || memcmp(d + 12, "IHDR", 4)) return false;
    int w = (int)be32(d + 16), h = (int)be32(d + 20), depth = d[24], type = d[25], lace = d[28]; static const int chn[7] = {1, 0, 3, 1, 2, 0, 4}; if (type > 6 || !chn[type] || w < 1 || h < 1 || d[26] || d[27] || lace > 1) return false;
    int bits = depth * chn[type], bpp = std::max(1, bits / 8); size_t line = ((size_t)w * bits + 7) / 8; RectI r = j.r; if (r.x + r.w > w || r.y + r.h > h) return false;
    int ow = j.orient >= 5 ? r.h : r.w, oh = j.orient >= 5 ? r.w : r.h; Rows in; Bytes head, tail; ihdr(head, ow, oh, depth, type); bool data = false;
    for (size_t i = 8; i + 12 <= n;) {
        size_t l = be32(d + i); if (l > n || i + 12 + l > n) { if (data) break; return false; } const uint8_t *t = d + i + 4, *q = t + 4; i += 12 + l; auto is = [&](const char* s) { return !memcmp(t, s, 4); }; Bytes& o = data ? tail : head;
        if (is("IDAT")) { data = true; in.in.push_back({q, l}); continue; } if (is("IEND")) break; if (is("IHDR") || is("tIME") || is("oFFs") || is("acTL") || is("fcTL") || is("fdAT")) continue;
        static const char* known[] = {"PLTE", "gAMA", "cHRM", "sRGB", "iCCP", "cICP", "mDCV", "cLLI", "sBIT", "bKGD", "hIST", "tRNS", "sPLT"}; bool keep = t[3] & 32; for (auto s : known) if (is(s)) keep = true; if (!keep) continue;      // what the format itself calls unsafe to copy stays behind
        if (is("pHYs") && l == 9 && j.orient >= 5) { Bytes b(q, q + l); std::swap_ranges(b.begin(), b.begin() + 4, b.begin() + 4); chunk(o, "pHYs", b.data(), l); }
        else if (is("eXIf")) { Bytes b(q, q + l); if (fixExif(b, ow, oh, 1)) chunk(o, "eXIf", b.data(), b.size()); }
        else if (is("iTXt") && l > 22 && !memcmp(q, "XML:com.adobe.xmp", 18) && !q[18]) { Bytes b(q, q + l); fixXmp(b, ow, oh, 1); chunk(o, "iTXt", b.data(), b.size()); }
        else { char nm[5] = {(char)t[0], (char)t[1], (char)t[2], (char)t[3], 0}; chunk(o, nm, q, l); }
    }
    if (!data || !in.ok) return false;
    size_t ol = ((size_t)ow * bits + 7) / 8; Bytes src, dst(ol * oh); int y0 = lace ? 0 : r.y;
    if (!lace) {
        src.resize(line * r.h); Bytes a(line + 1), b(line + 1);
        for (int y = 0; y < r.y + r.h; y++) { if (!in.row(a, b, line, bpp)) return false; if (y >= r.y) memcpy(&src[line * (y - r.y)], &a[1], line); }
    } else {
        src.resize(line * h); static const int X0[7] = {0, 4, 0, 2, 0, 1, 0}, Y0[7] = {0, 0, 4, 0, 2, 0, 1}, DX[7] = {8, 8, 4, 4, 2, 2, 1}, DY[7] = {8, 8, 8, 4, 4, 2, 2};
        for (int p = 0; p < 7; p++) {
            int pw = (w - X0[p] + DX[p] - 1) / DX[p], ph = (h - Y0[p] + DY[p] - 1) / DY[p]; if (w <= X0[p] || h <= Y0[p]) continue; size_t pl = ((size_t)pw * bits + 7) / 8; Bytes a(pl + 1), b(pl + 1);
            for (int y = 0; y < ph; y++) { if (!in.row(a, b, pl, bpp)) return false; for (int x = 0; x < pw; x++) copyBits(&src[line * (Y0[p] + y * DY[p])], (size_t)(X0[p] + x * DX[p]) * bits, &a[1], (size_t)x * bits, bits); }
        }
    }
    cutTurn(src.data(), line, bits, r.x, r.y - y0, r.w, r.h, j.orient, dst.data(), ol, par); Bytes().swap(src);
    Bytes z; if (!packRows(dst, ol, oh, bpp, type == 3 || depth < 8, z)) return false;
    out.swap(head); idat(out, z); add(out, tail.data(), tail.size()); chunk(out, "IEND", nullptr, 0); return true;
}
// decoded pixels of a format that cannot be cut itself
bool savePng(const uint8_t* px, size_t stride, int fmt, int w, int h, const CropJob& j, int bits, int prim, int trc, const Bytes& icc, Bytes exif, Bytes& out) {
    RectI r = j.r; if (r.x + r.w > w || r.y + r.h > h) return false; int ow = j.orient >= 5 ? r.h : r.w, oh = j.orient >= 5 ? r.w : r.h, sb = fmt == OK_RGBA16 ? 8 : fmt == OK_GRAY8 ? 1 : 4; if (fmt == OK_CMYK8 || fmt == OK_LAB8 || fmt == OK_JPEG) return false;
    Bytes t((size_t)ow * sb * oh); cutTurn(px, stride, sb * 8, r.x, r.y, r.w, r.h, j.orient, t.data(), (size_t)ow * sb, par);
    std::atomic<bool> clear{false}; if (fmt == OK_BGRA8 || fmt == OK_BGRA8P) parallelRows(oh, [&](int a, int b) { for (size_t i = (size_t)a * ow; i < (size_t)b * ow; i++) if (t[i * 4 + 3] != 255) { clear = true; return; } }); else if (fmt == OK_RGBA16) parallelRows(oh, [&](int a, int b) { const uint16_t* q = (const uint16_t*)t.data(); for (size_t i = (size_t)a * ow; i < (size_t)b * ow; i++) if (q[i * 4 + 3] != 65535) { clear = true; return; } });
    int ch = fmt == OK_GRAY8 ? 1 : clear ? 4 : 3, bpp = ch * (fmt == OK_RGBA16 ? 2 : 1); size_t line = (size_t)ow * bpp; Bytes o;
    if (fmt == OK_GRAY8) o.swap(t); else {
        o.resize(line * oh);
        parallelRows(oh, [&](int a, int b) { for (int y = a; y < b; y++) {
            uint8_t* q = &o[line * y];
            if (fmt == OK_RGBA16) { const uint16_t* s = (const uint16_t*)&t[(size_t)ow * 8 * y]; for (int x = 0; x < ow; x++, s += 4) for (int c = 0; c < ch; c++) { *q++ = s[c] >> 8; *q++ = s[c] & 255; } }
            else { const uint8_t* s = &t[(size_t)ow * 4 * y]; bool pm = fmt == OK_BGRA8P; for (int x = 0; x < ow; x++, s += 4) { int A = s[3]; for (int c = 0; c < 3; c++) { int v = s[2 - c]; *q++ = pm && A && A < 255 ? (uint8_t)std::min(255, (v * 255 + A / 2) / A) : (uint8_t)v; } if (ch == 4) *q++ = (uint8_t)A; } }
        } });
    }
    Bytes().swap(t); ihdr(out, ow, oh, fmt == OK_RGBA16 ? 16 : 8, ch == 1 ? 0 : ch == 4 ? 6 : 2);
    bool wide = prim == 9 || prim == 11 || prim == 12, pq = trc == 16 || trc == 18; if (icc.empty() && (wide || pq)) { uint8_t c[4] = {(uint8_t)(wide ? prim : 1), (uint8_t)(pq ? trc : 13), 0, 1}; chunk(out, "cICP", c, 4); }
    if (fmt == OK_RGBA16 && bits < 16) { uint8_t c[4] = {(uint8_t)bits, (uint8_t)bits, (uint8_t)bits, (uint8_t)bits}; chunk(out, "sBIT", c, ch); }
    Bytes prof = icc; if (prof.empty() && wide && !pq) prof = profileFor(prim);
    if (!prof.empty()) { uLongf k = compressBound((uLong)prof.size()); Bytes b; add(b, "ICC Profile\0\0", 13); b.resize(13 + k); if (compress2(&b[13], &k, prof.data(), (uLong)prof.size(), 9) == Z_OK) { b.resize(13 + k); chunk(out, "iCCP", b.data(), b.size()); } } else if (!wide && !pq) { uint8_t c = 0; chunk(out, "sRGB", &c, 1); }
    if (exif.size() > 6 && !memcmp(exif.data(), "Exif\0\0", 6)) exif.erase(exif.begin(), exif.begin() + 6); if (!exif.empty() && fixExif(exif, ow, oh, 1)) chunk(out, "eXIf", exif.data(), exif.size());
    Bytes z; if (!packRows(o, line, oh, bpp, false, z)) return false; idat(out, z); chunk(out, "IEND", nullptr, 0); return true;
}

// ================================================================= BMP
bool cutBmp(const Bytes& d, const CropJob& j, Bytes& out) {
    size_t n = d.size(); Bytes f = d; Block k{f, true}; uint32_t off = k.g32(10), hs = k.g32(14); bool core = hs == 12; if (!bmpCuts(d.data(), n)) return false;
    int w = core ? (int)k.g16(18) : (int)k.g32(18), h0 = core ? (int)k.g16(20) : (int)k.g32(22), h = abs(h0), bits = (int)k.g16(core ? 24 : 28); RectI r = j.r; if (r.x + r.w > w || r.y + r.h > h) return false;
    size_t st = ((size_t)w * bits + 31) / 32 * 4; int ow = j.orient >= 5 ? r.h : r.w, oh = j.orient >= 5 ? r.w : r.h; size_t os = ((size_t)ow * bits + 31) / 32 * 4, size = os * oh; if (off + st * h > n) return false;
    Bytes src(st * r.h), dst(size); for (int y = 0; y < r.h; y++) memcpy(&src[st * y], &d[off + st * (h0 < 0 ? r.y + y : h - 1 - r.y - y)], st);
    cutTurn(src.data(), st, bits, r.x, 0, r.w, r.h, j.orient, dst.data(), os, par);
    f.resize(off); if (core) { k.p16(18, ow); k.p16(20, oh); } else { k.p32(18, ow); k.p32(22, h0 < 0 ? (uint32_t)-oh : oh); k.p32(34, (uint32_t)size); if (j.orient >= 5) { uint32_t a = k.g32(38); k.p32(38, k.g32(42)); k.p32(42, a); } }
    f.resize(off + size); for (int y = 0; y < oh; y++) memcpy(&f[off + os * (h0 < 0 ? y : oh - 1 - y)], &dst[os * y], os);
    if (hs >= 124) { uint32_t at = k.g32(14 + 112), len = k.g32(14 + 116); if (len && 14ull + at + len <= n && 14ull + at >= off + st * h) { k.p32(14 + 112, (uint32_t)f.size() - 14); add(f, &d[14 + at], len); } }      // colour profile behind the pixels
    k.p32(2, (uint32_t)f.size()); out.swap(f); return true;
}

// ================================================================= TIFF
// Everything the old directory says beyond the samples themselves: profile, resolution, author, camera, place
struct Old { const uint8_t* p; size_t n; bool le, big;
    uint64_t num(size_t o, int k) const { if (o + k > n) return 0; uint64_t v = 0; for (int i = 0; i < k; i++) v = v << 8 | p[o + (le ? k - 1 - i : i)]; return v; } };
uint32_t carry(const Old& s, uint64_t at, Bytes& o, int w, int h, bool side, int depth, std::map<int, Bytes>* top);
void carryDir(const Old& s, uint64_t at, Bytes& o, int w, int h, bool side, int depth, std::map<int, Bytes>& m) {
    static const int SZ[19] = {0, 1, 1, 2, 4, 8, 1, 1, 2, 4, 8, 4, 8, 4, 0, 0, 8, 8, 8}, skip[] = {254, 255, 256, 257, 258, 259, 262, 263, 264, 265, 266, 273, 274, 277, 278, 279, 284, 288, 289, 292, 293, 317, 320, 322, 323, 324, 325, 330, 338, 339, 347, 512, 513, 514, 515, 517, 518, 519, 520, 521, 529, 530, 531, 532, 33550, 33922, 34264, 34735, 34736, 34737, 37724};
    uint64_t cnt = s.num(at, s.big ? 8 : 2); size_t es = s.big ? 20 : 12; if (cnt > 4096) return;
    for (uint64_t i = 0; i < cnt; i++) {
        size_t e = (size_t)at + (s.big ? 8 : 2) + (size_t)i * es; if (e + es > s.n) break; int tag = (int)s.num(e, 2), ty = (int)s.num(e + 2, 2); int t2 = !depth && side && (tag == 282 || tag == 283) ? 565 - tag : tag; uint64_t c = s.num(e + 4, s.big ? 8 : 4); size_t val = e + (s.big ? 12 : 8), room = s.big ? 8 : 4;
        if (ty < 1 || ty > 18 || !SZ[ty] || c > s.n || m.count(t2)) continue; if (!depth && std::find(std::begin(skip), std::end(skip), tag) != std::end(skip)) continue;
        size_t len = SZ[ty] * (size_t)c, from = len <= room ? val : (size_t)s.num(val, s.big ? 8 : 4); if (from + len > s.n) continue; Bytes en(12); Block k{en, s.le};
        if (tag == 34665 || tag == 34853 || tag == 40965) { if (depth > 2) continue; uint32_t to = carry(s, s.num(val, ty >= 16 ? 8 : 4), o, w, h, side, depth + 1, nullptr); if (!to) continue; k.p16(0, tag); k.p16(2, 4); k.p32(4, 1); k.p32(8, to); m[tag] = en; continue; }
        if (ty >= 16) continue;                           // 64-bit numbers have no place in an ordinary file
        Bytes v(s.p + from, s.p + from + len);
        if (!depth && tag == 700) fixXmp(v, w, h, 1); else if (!depth && tag == 34377) dropThumbs(v, 0);
        k.p16(0, t2); k.p16(2, ty); k.p32(4, (uint32_t)(v.size() / SZ[ty])); if (depth && (tag == 0xA002 || tag == 0xA003)) { k.p16(2, 4); k.p32(4, 1); k.p32(8, tag == 0xA002 ? w : h); m[t2] = en; continue; }
        if (v.size() <= 4) memcpy(&en[8], v.data(), v.size()); else { if (o.size() & 1) o.push_back(0); k.p32(8, (uint32_t)o.size()); add(o, v.data(), v.size()); } m[t2] = en;
    }
}
uint32_t putDir(Bytes& o, bool le, const std::map<int, Bytes>& m) { if (m.empty()) return 0; if (o.size() & 1) o.push_back(0); size_t at = o.size(); o.resize(at + 2); Block{o, le}.p16(at, (uint32_t)m.size()); for (auto& e : m) add(o, e.second.data(), 12); o.resize(o.size() + 4); return (uint32_t)at; }
uint32_t carry(const Old& s, uint64_t at, Bytes& o, int w, int h, bool side, int depth, std::map<int, Bytes>* top) { std::map<int, Bytes> m; if (top) m = *top; carryDir(s, at, o, w, h, side, depth, m); return putDir(o, s.le, m); }
bool cutTiff(const Bytes& d, const CropJob& j, Bytes& out) {
    MediaDll* m = mediaDll(); if (!m || !m->tiff_crop) return false; uint8_t* p = nullptr; size_t n = 0; uint64_t dir = 0; RectI r = j.r;
    if (!m->tiff_crop(d.data(), d.size(), j.page, r.x, r.y, r.w, r.h, j.orient, &p, &n, &dir) || !p) return false; out.assign(p, p + n); m->free(p);
    Old s{d.data(), d.size(), d[0] == 'I', d[2] == 43 || d[3] == 43}; Block k{out, s.le}; if (!k.ok() || n > 0xF0000000u) return false; size_t d0 = k.g32(4); std::map<int, Bytes> top; uint32_t c = k.g16(d0);
    for (uint32_t i = 0; i < c; i++) { size_t e = d0 + 2 + i * 12; if (e + 12 > out.size()) return false; top[(int)k.g16(e)] = Bytes(out.begin() + e, out.begin() + e + 12); }
    uint32_t at = carry(s, dir, out, j.orient >= 5 ? r.h : r.w, j.orient >= 5 ? r.w : r.h, j.orient >= 5, 0, &top); if (!at) return false; k.p32(4, at); return true;
}

// ================================================================= files on disk
bool writeNew(const wstring& p, const Bytes& b, const FILETIME* born) {
    HANDLE f = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr); if (f == INVALID_HANDLE_VALUE) return false;
    bool ok = true; for (size_t i = 0; i < b.size() && ok;) { DWORD w = 0, k = (DWORD)std::min<size_t>(b.size() - i, 64 << 20); ok = WriteFile(f, &b[i], k, &w, nullptr) && w == k; i += k; }
    if (ok && born) SetFileTime(f, born, nullptr, nullptr); ok = ok && FlushFileBuffers(f); CloseHandle(f); if (!ok) DeleteFileW(p.c_str()); return ok;
}
wstring stemOf(const wstring& p) { wstring n = nameOf(p); size_t d = n.find_last_of(L'.'); if (d != wstring::npos && d) n.resize(d); return n; }
wstring freeName(const wstring& path, const wchar_t* what, const wstring& ext) {      // "IMG_1 (кадр).jpg", "IMG_1 (кадр 2).jpg"
    wstring s = stemOf(path), w = wstring(L" (") + what; size_t k = s.rfind(w); if (k != wstring::npos && k && s.back() == L')') s.resize(k);      // a part of a part is not named twice
    for (int i = 1; i < 10000; i++) { wstring p = dirOf(path) + L"\\" + s + w + (i > 1 ? fmt(L" %d", i) : L"") + L")." + ext; if (GetFileAttributesW(p.c_str()) == INVALID_FILE_ATTRIBUTES) return p; }
    return L"";
}
}   // namespace

bool cropBytes(const Bytes& d, const CropJob& j, Bytes& out, wstring& ext) {
    ext = extOf(j.path); const uint8_t* p = d.data(); size_t n = d.size(); if (n < 8 || j.r.w < 1 || j.r.h < 1 || j.r.x < 0 || j.r.y < 0) return false;
    if (j.as == CROP_SAME) {
        if (p[0] == 0xFF && p[1] == 0xD8) return cutJpeg(p, n, j, out); if (!memcmp(p, "\x89PNG", 4)) return cutPng(p, n, j, out); if (p[0] == 'B' && p[1] == 'M') return cutBmp(d, j, out); return cutTiff(d, j, out);
    }
    MediaDll* m = mediaDll(); string e = narrow(ext);
    if (j.as == CROP_JPEG) { ext = L"jpg"; OkImg* o = m ? m->image_load(p, n, e.c_str(), j.page) : nullptr; bool ok = o && o->fmt == OK_JPEG && cutJpeg(o->px, o->pxLen, j, out); if (o) m->image_free(o); return ok; }
    if (j.as != CROP_PNG) return false;
    ext = L"png";
    if (j.deep) { OkImg* o = m && m->image_deep ? m->image_deep(p, n, e.c_str(), j.page) : nullptr; if (!o) return false; Bytes ic, ex; if (o->icc) ic.assign(o->icc, o->icc + o->iccLen); if (o->exif) ex.assign(o->exif, o->exif + o->exifLen); bool ok = savePng(o->px, o->stride, o->fmt, o->w, o->h, j, o->bits, o->prim, o->trc, ic, ex, out); m->image_free(o); return ok; }
    Raw r; if (!decodeFile(d, e, j.page, r)) return false; return savePng(r.px.data(), r.stride, r.fmt, r.w, r.h, j, r.bits, r.prim, r.trc, r.icc, r.exif, out);
}
CropDone cropFile(HWND owner, const CropJob& j) {
    CropDone r; Bytes d, o; wstring ext; double t = nowSec(); if (!readFile(j.path, d) || d.empty()) { r.error = T(W_read_failed); return r; }
    bool ok = false; try { ok = cropBytes(d, j, o, ext); } catch (...) {} if (!ok) { r.error = T(W_crop_failed); return r; }
    double t1 = nowSec(); Bytes().swap(d); WIN32_FILE_ATTRIBUTE_DATA fa = {}; GetFileAttributesExW(j.path.c_str(), GetFileExInfoStandard, &fa);
    if (!j.replace) { wstring p; for (int i = 0; i < 20 && r.path.empty(); i++) { p = freeName(j.path, T(W_frame_word), ext); if (p.empty()) break; if (writeNew(p, o, nullptr)) r.path = p; else if (GetLastError() != ERROR_FILE_EXISTS && !fileExists(p)) break; } }
    else {                                               // first the new file, whole and on the disk, only then the old one leaves
        wstring tmp = dirOf(j.path) + fmt(L"\\~optron-%u.tmp", GetTickCount()); if (writeNew(tmp, o, &fa.ftCreationTime)) {
            bool gone = recycleFile(owner, j.path) || GetFileAttributesW(j.path.c_str()) == INVALID_FILE_ATTRIBUTES; if (!gone) { wstring b = freeName(j.path, T(W_original_word), extOf(j.path)); gone = r.kept = !b.empty() && MoveFileW(j.path.c_str(), b.c_str()); }
            for (int i = 0; gone && i < 20 && r.path.empty(); i++) { if (MoveFileW(tmp.c_str(), j.path.c_str())) r.path = j.path; else Sleep(50); }
            if (r.path.empty()) { if (gone) { wstring p = freeName(j.path, T(W_frame_word), ext); if (!p.empty() && MoveFileW(tmp.c_str(), p.c_str())) r.path = p; } else DeleteFileW(tmp.c_str()); }
        }
    }
    if (r.path.empty()) r.error = T(W_write_failed); else SHChangeNotify(j.replace ? SHCNE_UPDATEITEM : SHCNE_CREATE, SHCNF_PATHW, r.path.c_str(), nullptr);
    olog("crop: %.0f ms, saved in %.0f ms, %zu bytes", (t1 - t) * 1e3, (nowSec() - t1) * 1e3, o.size()); return r;
}
