// Picture decoders of optron-media.dll: HEIF/AVIF (libheif + FFmpeg/dav1d), TIFF (libtiff), camera RAW (LibRaw), everything else (FFmpeg)
#define _USE_MATH_DEFINES
#include "engine.h"
#include "../src/pixels.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <functional>
#include <string>
#include <thread>
#include <vector>
#include <libheif/heif.h>
#include <tiffio.h>
#include <libraw/libraw.h>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/display.h>
#include <libavutil/imgutils.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}
#define EXPORT extern "C" __declspec(dllexport)
typedef uint8_t u8; typedef uint16_t u16;

static void rows(int n, const std::function<void(int, int)>& f) {
    int t = std::clamp((int)std::thread::hardware_concurrency(), 1, 16);
    t = std::min(t, std::max(1, n / 64));
    if (t <= 1) { f(0, n); return; }
    std::vector<std::thread> v;
    for (int i = 1; i < t; i++) v.emplace_back([&, i] { f(int(int64_t(n) * i / t), int(int64_t(n) * (i + 1) / t)); });
    f(0, n / t > 0 ? int(int64_t(n) / t) : 0);
    for (auto& x : v) x.join();
}
static OkImg* mk(int w, int h, int fmt, int bpp) {
    if (w <= 0 || h <= 0 || int64_t(w) * h > int64_t(4) << 30) return nullptr;
    OkImg* o = (OkImg*)calloc(1, sizeof(OkImg));
    o->w = w; o->h = h; o->fmt = fmt; o->stride = w * bpp; o->orient = 1; o->pages = 1; o->bits = 8;
    o->pxLen = (size_t)o->stride * h;
    o->px = (u8*)malloc(o->pxLen ? o->pxLen : 1);
    if (!o->px) { free(o); return nullptr; }
    return o;
}
static void blob(uint8_t** d, int* n, const void* p, size_t len) {
    if (!p || !len || len > (32 << 20)) return;
    free(*d); *d = (u8*)malloc(len); memcpy(*d, p, len); *n = (int)len;
}
EXPORT void ok_image_free(OkImg* o) { if (o) { free(o->px); free(o->icc); free(o->exif); free(o); } }

// ---------------------------------------------------------------- HDR to SDR
static u8 g_srgb[4097];
static void srgbInit() {
    static bool d = [] { for (int i = 0; i <= 4096; i++) { double v = i / 4096.0; v = v <= 0.0031308 ? v * 12.92 : 1.055 * pow(v, 1 / 2.4) - 0.055; g_srgb[i] = (u8)lrint(v * 255); } return true; }();
    (void)d;
}
static inline u8 enc(float v) { return v <= 0 ? 0 : v >= 1 ? 255 : g_srgb[(int)(v * 4096 + 0.5f)]; }
static const float* primMatrix(int prim) {   // linear source primaries -> linear BT.709
    static const float p2020[9] = {1.6605f, -0.5876f, -0.0728f, -0.1246f, 1.1329f, -0.0083f, -0.0182f, -0.1006f, 1.1187f};
    static const float p3[9] = {1.2249f, -0.2247f, 0.f, -0.0420f, 1.0419f, 0.f, -0.0197f, -0.0786f, 1.0979f};
    return prim == 9 ? p2020 : prim == 12 || prim == 11 ? p3 : nullptr;
}
static float eotf(float v, int trc) {        // to linear light, 1.0 = SDR white
    if (trc == 16) {                         // PQ
        float p = powf(std::max(v, 0.f), 1 / 78.84375f), n = std::max(p - 0.8359375f, 0.f) / (18.8515625f - 18.6875f * p);
        return powf(n, 1 / 0.1593017578125f) * 10000.f / 203.f;
    }
    if (trc == 18) {                         // HLG, nominal 1000 nit display
        float a = 0.17883277f, b = 0.28466892f, c = 0.55991073f;
        float s = v <= 0.5f ? v * v / 3 : (expf((v - c) / a) + b) / 12;
        return powf(s, 1.2f) * 1000.f / 203.f;
    }
    if (trc == 8) return v;
    return v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f);
}
static inline void tone(float& r, float& g, float& b, float peak) {   // smooth shoulder on the brightest channel, keeps hue
    float m = std::max(r, std::max(g, b));
    const float k = 0.75f;
    if (m <= k || peak <= 1.001f) return;
    float x = (m - k) / (peak - k), s = k + (1 - k) * (1 - powf(1 - std::min(x, 1.f), std::max(1.f, (peak - k) / (1 - k))));
    s /= m; r *= s; g *= s; b *= s;
}
static OkImg* fromLinear(int w, int h, bool alpha, int prim, const std::function<void(int, float*)>& row) {
    srgbInit();
    OkImg* o = mk(w, h, alpha ? OK_BGRA8 : OK_BGRX8, 4);
    if (!o) return nullptr;
    // peak from a coarse sample so highlights roll off instead of clipping
    std::vector<float> ln((size_t)w * 4); std::vector<float> pk;
    for (int y = 0; y < h; y += std::max(1, h / 64)) { row(y, ln.data()); for (int x = 0; x < w; x += std::max(1, w / 256)) pk.push_back(std::max(ln[x * 4], std::max(ln[x * 4 + 1], ln[x * 4 + 2]))); }
    std::sort(pk.begin(), pk.end());
    float peak = pk.empty() ? 1 : std::clamp(pk[(size_t)(pk.size() * 0.998)], 1.f, 50.f);
    const float* m = primMatrix(prim);
    rows(h, [&](int a, int b) {
        std::vector<float> l((size_t)w * 4);
        for (int y = a; y < b; y++) {
            row(y, l.data());
            u8* d = o->px + (size_t)o->stride * y;
            for (int x = 0; x < w; x++, d += 4) {
                float r = l[x * 4], g = l[x * 4 + 1], c = l[x * 4 + 2];
                if (!(r == r)) r = 0;
                if (!(g == g)) g = 0;
                if (!(c == c)) c = 0;
                if (m) { float R = m[0] * r + m[1] * g + m[2] * c, G = m[3] * r + m[4] * g + m[5] * c, B = m[6] * r + m[7] * g + m[8] * c; r = R; g = G; c = B; }
                tone(r, g, c, peak);
                d[0] = enc(c); d[1] = enc(g); d[2] = enc(r); d[3] = alpha ? (u8)std::clamp(l[x * 4 + 3] * 255 + .5f, 0.f, 255.f) : 255;
            }
        }
    });
    return o;
}

// ---------------------------------------------------------------- HEIF / AVIF
static OkImg* loadHeif(const u8* d, size_t n, bool deep = false) {
    heif_context* c = heif_context_alloc();
    OkImg* o = nullptr;
    heif_image_handle* hd = nullptr; heif_image* im = nullptr;
    heif_context_set_max_decoding_threads(c, (int)std::clamp(std::thread::hardware_concurrency(), 1u, 16u));
    heif_error e = heif_context_read_from_memory_without_copy(c, d, n, nullptr);
    if (e.code == heif_error_Ok) e = heif_context_get_primary_image_handle(c, &hd);
    if (e.code == heif_error_Ok) {
        int bits = heif_image_handle_get_luma_bits_per_pixel(hd);
        bool alpha = heif_image_handle_has_alpha_channel(hd) != 0;
        int prim = 0, trc = 0;
        heif_color_profile_nclx* nx = nullptr;
        heif_color_profile_type pt = heif_image_handle_get_color_profile_type(hd);
        if (heif_image_handle_get_nclx_color_profile(hd, &nx).code == heif_error_Ok && nx) { prim = nx->color_primaries; trc = nx->transfer_characteristics; heif_nclx_color_profile_free(nx); }
        bool icc = pt == heif_color_profile_type_rICC || pt == heif_color_profile_type_prof;
        bool hdr = trc == 16 || trc == 18;
        heif_decoding_options* op = heif_decoding_options_alloc();
        op->convert_hdr_to_8bit = hdr || deep ? 0 : 1;
        e = heif_decode_image(hd, &im, heif_colorspace_RGB, hdr || deep ? heif_chroma_interleaved_RRGGBBAA_LE : heif_chroma_interleaved_RGBA, op);
        heif_decoding_options_free(op);
        if (e.code == heif_error_Ok) {
            int st = 0; const u8* s = heif_image_get_plane_readonly(im, heif_channel_interleaved, &st);
            int w = heif_image_get_width(im, heif_channel_interleaved), h = heif_image_get_height(im, heif_channel_interleaved);
            if (deep) {
                unsigned mx = (1u << heif_image_get_bits_per_pixel_range(im, heif_channel_interleaved)) - 1;
                if ((o = mk(w, h, OK_RGBA16, 8))) rows(h, [&](int a, int b) { for (int y = a; y < b; y++) { const u16* p = (const u16*)(s + (size_t)st * y); u16* q = (u16*)(o->px + (size_t)o->stride * y); for (int x = 0; x < w * 4; x++) q[x] = (x & 3) == 3 && !alpha ? 65535 : (u16)((p[x] * 65535u + mx / 2) / mx); } });
            } else if (hdr) {
                float mx = float((1 << heif_image_get_bits_per_pixel_range(im, heif_channel_interleaved)) - 1);
                std::vector<float> lut((size_t)mx + 1);
                for (size_t i = 0; i < lut.size(); i++) lut[i] = eotf(i / mx, trc);
                o = fromLinear(w, h, alpha, prim, [&](int y, float* l) {
                    const u16* p = (const u16*)(s + (size_t)st * y);
                    for (int x = 0; x < w * 4; x++) l[x] = (x & 3) == 3 ? p[x] / mx : lut[std::min<size_t>(p[x], lut.size() - 1)];
                });
                prim = trc = 0; icc = false;
            } else if ((o = mk(w, h, alpha ? OK_BGRA8 : OK_BGRX8, 4))) {
                rows(h, [&](int a, int b) { for (int y = a; y < b; y++) { const u8* p = s + (size_t)st * y; u8* q = o->px + (size_t)o->stride * y; for (int x = 0; x < w; x++, p += 4, q += 4) { q[0] = p[2]; q[1] = p[1]; q[2] = p[0]; q[3] = alpha ? p[3] : 255; } } });
            }
            if (o) {
                o->bits = bits; o->prim = prim; o->trc = trc; o->exact = bits > 8 || hdr ? 2 : 1;
                if (icc) { size_t k = heif_image_handle_get_raw_color_profile_size(hd); std::vector<u8> b(k); if (k && heif_image_handle_get_raw_color_profile(hd, b.data()).code == heif_error_Ok) blob(&o->icc, &o->iccLen, b.data(), k); }
                heif_item_id id;
                if (heif_image_handle_get_list_of_metadata_block_IDs(hd, "Exif", &id, 1) == 1) {
                    size_t k = heif_image_handle_get_metadata_size(hd, id); std::vector<u8> b(k);
                    if (k > 8 && heif_image_handle_get_metadata(hd, id, b.data()).code == heif_error_Ok) {
                        size_t off = 4 + ((size_t)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]);
                        if (off + 8 < k) blob(&o->exif, &o->exifLen, b.data() + off, k - off);
                    }
                }
                bool av1 = n > 12 && (!memcmp(d + 8, "avif", 4) || !memcmp(d + 8, "avis", 4));
                strcpy(o->format, av1 ? "AVIF" : "HEIC");
                if (hdr) strcat(o->format, " HDR");
            }
        }
    }
    if (im) heif_image_release(im);
    if (hd) heif_image_handle_release(hd);
    heif_context_free(c);
    return o;
}

// ---------------------------------------------------------------- TIFF
struct Mem { const u8* d; toff_t n, p; };
static tmsize_t tRead(thandle_t h, void* b, tmsize_t n) { Mem* m = (Mem*)h; if (m->p >= m->n) return 0; n = (tmsize_t)std::min<toff_t>(n, m->n - m->p); memcpy(b, m->d + m->p, n); m->p += n; return n; }
static tmsize_t tWrite(thandle_t, void*, tmsize_t) { return 0; }
static toff_t tSeek(thandle_t h, toff_t o, int w) { Mem* m = (Mem*)h; m->p = w == SEEK_SET ? o : w == SEEK_CUR ? m->p + o : m->n + o; return m->p; }
static int tClose(thandle_t) { return 0; }
static toff_t tSize(thandle_t h) { return ((Mem*)h)->n; }
static int tMap(thandle_t h, void** b, toff_t* n) { *b = (void*)((Mem*)h)->d; *n = ((Mem*)h)->n; return 1; }
static void tUnmap(thandle_t, void*, toff_t) {}

static const char* tiffComp(int c) {
    switch (c) { case 1: return ""; case 2: case 3: case 4: return " · CCITT"; case 5: return " · LZW"; case 6: case 7: return " · JPEG"; case 8: case 32946: return " · ZIP"; case 32773: return " · PackBits"; case 50000: return " · ZSTD"; }
    return "";
}
static TIFF* openTiff(Mem& m, int& page, int& pages) {      // at the wanted page; previews and masks are not pages
    TIFFSetWarningHandler(nullptr); TIFFSetErrorHandler(nullptr);
    TIFFOpenOptions* op = TIFFOpenOptionsAlloc();
    TIFF* t = TIFFClientOpenExt("mem", "rm", &m, tRead, tWrite, tSeek, tClose, tSize, tMap, tUnmap, op);
    TIFFOpenOptionsFree(op);
    if (!t) return nullptr;
    std::vector<int> dirs; int nd = 0;
    do {
        uint32_t sf = 0, w = 0, h = 0; u16 osf = 0;
        TIFFGetField(t, TIFFTAG_SUBFILETYPE, &sf); TIFFGetField(t, TIFFTAG_OSUBFILETYPE, &osf);
        TIFFGetField(t, TIFFTAG_IMAGEWIDTH, &w); TIFFGetField(t, TIFFTAG_IMAGELENGTH, &h);
        if (w && h && !(sf & (FILETYPE_REDUCEDIMAGE | FILETYPE_MASK)) && osf != OFILETYPE_REDUCEDIMAGE) dirs.push_back(nd);
        nd++;
    } while (nd < 4096 && TIFFReadDirectory(t));
    if (dirs.empty()) dirs.push_back(0);
    pages = (int)dirs.size(); page = std::clamp(page, 0, pages - 1);
    if (!TIFFSetDirectory(t, (tdir_t)dirs[page])) { TIFFClose(t); return nullptr; }
    return t;
}
static bool tiffCuts(TIFF* t) {                          // its samples can be written again as they are
    u16 comp = 1, ph = 1, pc = 1, bps = 1, spp = 1, sx = 2, sy = 2; TIFFGetField(t, TIFFTAG_COMPRESSION, &comp); TIFFGetField(t, TIFFTAG_PHOTOMETRIC, &ph); TIFFGetFieldDefaulted(t, TIFFTAG_PLANARCONFIG, &pc);
    TIFFGetFieldDefaulted(t, TIFFTAG_BITSPERSAMPLE, &bps); TIFFGetFieldDefaulted(t, TIFFTAG_SAMPLESPERPIXEL, &spp); TIFFGetFieldDefaulted(t, TIFFTAG_YCBCRSUBSAMPLING, &sx, &sy);
    if (comp == COMPRESSION_OJPEG || ph == PHOTOMETRIC_LOGL || ph == PHOTOMETRIC_LOGLUV || !TIFFIsCODECConfigured(comp) || bps < 1 || bps > 64 || spp < 1) return false;
    if (comp == COMPRESSION_JPEG && bps != 8) return false;
    return ph != PHOTOMETRIC_YCBCR || (comp == COMPRESSION_JPEG ? pc == PLANARCONFIG_CONTIG : sx == 1 && sy == 1);
}
static OkImg* loadTiff(const u8* d, size_t n, int page) {
    Mem m = {d, (toff_t)n, 0}; int pages = 1;
    TIFF* t = openTiff(m, page, pages);
    if (!t) return nullptr;
    int exact = tiffCuts(t) ? 3 : 0;
    OkImg* o = nullptr;

    uint32_t w = 0, h = 0; u16 bps = 1, spp = 1, ph = 0, pc = PLANARCONFIG_CONTIG, sfm = SAMPLEFORMAT_UINT, comp = 1, ori = 1, nex = 0, ink = 0, *ex = nullptr;
    TIFFGetField(t, TIFFTAG_IMAGEWIDTH, &w); TIFFGetField(t, TIFFTAG_IMAGELENGTH, &h);
    TIFFGetFieldDefaulted(t, TIFFTAG_BITSPERSAMPLE, &bps); TIFFGetFieldDefaulted(t, TIFFTAG_SAMPLESPERPIXEL, &spp);
    bool hasPh = TIFFGetField(t, TIFFTAG_PHOTOMETRIC, &ph);
    if (!hasPh) ph = spp >= 3 ? PHOTOMETRIC_RGB : PHOTOMETRIC_MINISBLACK;
    TIFFGetFieldDefaulted(t, TIFFTAG_PLANARCONFIG, &pc); TIFFGetFieldDefaulted(t, TIFFTAG_SAMPLEFORMAT, &sfm);
    TIFFGetField(t, TIFFTAG_COMPRESSION, &comp); TIFFGetFieldDefaulted(t, TIFFTAG_ORIENTATION, &ori);
    TIFFGetFieldDefaulted(t, TIFFTAG_EXTRASAMPLES, &nex, &ex); TIFFGetFieldDefaulted(t, TIFFTAG_INKSET, &ink);
    if (comp == COMPRESSION_JPEG && ph == PHOTOMETRIC_YCBCR && pc == PLANARCONFIG_CONTIG) { TIFFSetField(t, TIFFTAG_JPEGCOLORMODE, JPEGCOLORMODE_RGB); ph = PHOTOMETRIC_RGB; }

    int nc = ph == PHOTOMETRIC_SEPARATED ? 4 : (ph == PHOTOMETRIC_RGB || ph == PHOTOMETRIC_CIELAB || ph == PHOTOMETRIC_ICCLAB) ? 3 : 1;
    bool gray = ph == PHOTOMETRIC_MINISBLACK || ph == PHOTOMETRIC_MINISWHITE;
    bool direct = (bps == 8 || bps == 16 || (bps == 32 && (sfm == SAMPLEFORMAT_IEEEFP || sfm == SAMPLEFORMAT_UINT))) && spp >= nc && nc <= 4 &&
                  (gray || ph == PHOTOMETRIC_RGB || ph == PHOTOMETRIC_SEPARATED || ((ph == PHOTOMETRIC_CIELAB || ph == PHOTOMETRIC_ICCLAB) && bps <= 16));
    int alpha = -1; bool assoc = false;
    if (spp > nc && nex >= 1 && ex && (ex[0] == EXTRASAMPLE_ASSOCALPHA || ex[0] == EXTRASAMPLE_UNASSALPHA) && nc != 4) { alpha = nc; assoc = ex[0] == EXTRASAMPLE_ASSOCALPHA; }

    if (direct) {
        int fmt = nc == 4 ? OK_CMYK8 : (ph == PHOTOMETRIC_CIELAB || ph == PHOTOMETRIC_ICCLAB) ? OK_LAB8 : gray && alpha < 0 ? OK_GRAY8 : alpha >= 0 ? (assoc ? OK_BGRA8P : OK_BGRA8) : OK_BGRX8;
        int bpp = fmt == OK_GRAY8 ? 1 : 4;
        o = mk(w, h, fmt, bpp);
        if (o) {
            memset(o->px, fmt == OK_CMYK8 ? 0 : 255, o->pxLen);
            // where each sample lands in the output pixel
            int map[5] = {0, 1, 2, 3, 3}; int used = nc;
            if (fmt == OK_BGRX8 || fmt == OK_BGRA8 || fmt == OK_BGRA8P) { map[0] = 2; map[1] = 1; map[2] = 0; }
            if (alpha >= 0) { map[nc] = 3; used = nc + 1; }
            bool inv = ph == PHOTOMETRIC_MINISWHITE, lab = ph == PHOTOMETRIC_CIELAB;
            srgbInit();
            auto conv = [&](const u8* s, int step, int cnt, u8* q, int c) {   // cnt samples of channel c
                int off = map[c]; bool gc = gray && c == 0 && bpp == 4; bool ab = lab && (c == 1 || c == 2);
                for (int i = 0; i < cnt; i++, q += bpp) {
                    int v;
                    if (bps == 8) v = s[(size_t)i * step];
                    else if (bps == 16) { v = ((const u16*)s)[(size_t)i * step] >> 8; }
                    else if (sfm == SAMPLEFORMAT_IEEEFP) { float f = ((const float*)s)[(size_t)i * step]; v = c == alpha || nc == 4 ? (int)std::clamp(f * 255 + .5f, 0.f, 255.f) : enc(f); }
                    else v = ((const uint32_t*)s)[(size_t)i * step] >> 24;
                    if (ab) v ^= 128;                         // signed a*, b* to offset
                    if (inv && c == 0) v = 255 - v;
                    if (gc) q[0] = q[1] = q[2] = (u8)v; else q[off] = (u8)v;
                }
            };
            int by = bps / 8; bool sep = pc == PLANARCONFIG_SEPARATE; int planes = sep ? used : 1;
            bool any = false;
            if (TIFFIsTiled(t)) {
                uint32_t tw = 0, th = 0; TIFFGetField(t, TIFFTAG_TILEWIDTH, &tw); TIFFGetField(t, TIFFTAG_TILELENGTH, &th);
                std::vector<u8> b(TIFFTileSize(t));
                size_t tr = TIFFTileRowSize(t);
                for (int p = 0; p < planes && tw && th; p++) for (uint32_t y = 0; y < h; y += th) for (uint32_t x = 0; x < w; x += tw) {
                    if (TIFFReadTile(t, b.data(), x, y, 0, (u16)p) < 0) continue;
                    any = true;
                    uint32_t rw = std::min(tw, w - x), rh = std::min(th, h - y);
                    for (uint32_t r = 0; r < rh; r++) {
                        u8* q = o->px + (size_t)o->stride * (y + r) + (size_t)x * bpp;
                        if (sep) conv(b.data() + tr * r, 1, rw, q, p); else for (int c = 0; c < used; c++) conv(b.data() + tr * r + (size_t)c * by, spp, rw, q, c);
                    }
                }
            } else {
                uint32_t rps = h; TIFFGetFieldDefaulted(t, TIFFTAG_ROWSPERSTRIP, &rps); if (!rps || rps > h) rps = h;
                std::vector<u8> b(TIFFStripSize(t));
                size_t sl = TIFFScanlineSize(t);
                for (int p = 0; p < planes; p++) for (uint32_t y = 0; y < h; y += rps) {
                    tmsize_t got = TIFFReadEncodedStrip(t, TIFFComputeStrip(t, y, (u16)p), b.data(), (tmsize_t)b.size());
                    if (got <= 0) continue;
                    any = true;
                    uint32_t rh = std::min<uint32_t>(std::min(rps, h - y), sl ? (uint32_t)(got / sl) : 0);
                    rows((int)rh, [&](int a, int e) { for (int r = a; r < e; r++) {
                        u8* q = o->px + (size_t)o->stride * (y + r);
                        if (sep) conv(b.data() + sl * r, 1, w, q, p); else for (int c = 0; c < used; c++) conv(b.data() + sl * r + (size_t)c * by, spp, w, q, c);
                    } });
                }
            }
            if (!any) { ok_image_free(o); o = nullptr; }
        }
    }
    if (!o) {                                           // palettes, 1 bit scans, YCbCr, LogLuv...
        TIFFRGBAImage im; char err[1024];
        if (TIFFRGBAImageOK(t, err) && TIFFRGBAImageBegin(&im, t, 0, err)) {
            im.req_orientation = im.orientation;
            if ((o = mk(im.width, im.height, im.alpha ? OK_BGRA8P : OK_BGRX8, 4))) {
                if (TIFFRGBAImageGet(&im, (uint32_t*)o->px, im.width, im.height)) {
                    rows(o->h, [&](int a, int b) { for (int y = a; y < b; y++) { u8* q = o->px + (size_t)o->stride * y; for (int x = 0; x < o->w; x++, q += 4) std::swap(q[0], q[2]); } });
                } else { ok_image_free(o); o = nullptr; }
            }
            TIFFRGBAImageEnd(&im);
        }
    }
    if (o) {
        o->orient = ori >= 1 && ori <= 8 ? ori : 1;
        o->page = page; o->pages = pages; o->bits = bps; o->exact = exact ? exact : bps <= 8 ? 1 : 0;
        uint32_t il = 0; void* ip = nullptr;
        if (TIFFGetField(t, TIFFTAG_ICCPROFILE, &il, &ip)) blob(&o->icc, &o->iccLen, ip, il);
        snprintf(o->format, sizeof o->format, "TIFF%s", tiffComp(comp));
        char *mk1 = nullptr, *md = nullptr; TIFFGetField(t, TIFFTAG_MAKE, &mk1); TIFFGetField(t, TIFFTAG_MODEL, &md);
        if (md) snprintf(o->camera, sizeof o->camera, "%s", md);
    }
    TIFFClose(t);
    return o;
}

// A part of a page as a file of its own: samples, depth, palette and a lossless compression stay as they are. x, y, w, h are stored pixels, orient is applied to the result.
// Only what describes the samples is written here; the caller carries the other tags over from the directory at *ifd
struct Grow { std::vector<u8> b; toff_t p = 0; };
static tmsize_t gRead(thandle_t h, void* d, tmsize_t n) { Grow* g = (Grow*)h; if (g->p >= g->b.size()) return 0; n = (tmsize_t)std::min<toff_t>(n, g->b.size() - g->p); memcpy(d, g->b.data() + g->p, n); g->p += n; return n; }
static tmsize_t gWrite(thandle_t h, void* d, tmsize_t n) { Grow* g = (Grow*)h; if (n <= 0) return 0; if (g->p + n > g->b.size()) { try { if (g->p + n > g->b.capacity()) g->b.reserve((size_t)((g->p + n) * 3 / 2)); g->b.resize((size_t)(g->p + n)); } catch (...) { return 0; } } memcpy(g->b.data() + g->p, d, n); g->p += n; return n; }
static toff_t gSeek(thandle_t h, toff_t o, int w) { Grow* g = (Grow*)h; g->p = w == SEEK_SET ? o : w == SEEK_CUR ? g->p + o : g->b.size() + o; return g->p; }
static toff_t gSize(thandle_t h) { return ((Grow*)h)->b.size(); }
EXPORT int ok_tiff_crop(const u8* d, size_t n, int page, int x, int y, int w, int h, int orient, u8** out, size_t* outLen, uint64_t* ifd) {
    Mem m = {d, (toff_t)n, 0}; int pages = 1; TIFF* t = openTiff(m, page, pages); if (!t) return 0;
    uint32_t W = 0, H = 0; u16 bps = 1, spp = 1, ph = 1, pc = 1, comp = 1, pred = 1, sfm = 0, nex = 0, *ex = nullptr, *cr = nullptr, *cg = nullptr, *cb = nullptr;
    TIFFGetField(t, TIFFTAG_IMAGEWIDTH, &W); TIFFGetField(t, TIFFTAG_IMAGELENGTH, &H); TIFFGetFieldDefaulted(t, TIFFTAG_BITSPERSAMPLE, &bps); TIFFGetFieldDefaulted(t, TIFFTAG_SAMPLESPERPIXEL, &spp);
    if (!TIFFGetField(t, TIFFTAG_PHOTOMETRIC, &ph)) ph = spp >= 3 ? PHOTOMETRIC_RGB : PHOTOMETRIC_MINISBLACK;
    TIFFGetFieldDefaulted(t, TIFFTAG_PLANARCONFIG, &pc); TIFFGetField(t, TIFFTAG_COMPRESSION, &comp); *ifd = TIFFCurrentDirOffset(t);
    if (!tiffCuts(t) || x < 0 || y < 0 || w < 1 || h < 1 || (int64_t)x + w > W || (int64_t)y + h > H) { TIFFClose(t); return 0; }
    if (comp == COMPRESSION_JPEG && ph == PHOTOMETRIC_YCBCR) { TIFFSetField(t, TIFFTAG_JPEGCOLORMODE, JPEGCOLORMODE_RGB); ph = PHOTOMETRIC_RGB; }
    bool sf = TIFFGetField(t, TIFFTAG_SAMPLEFORMAT, &sfm), xs = TIFFGetField(t, TIFFTAG_EXTRASAMPLES, &nex, &ex), map = ph == PHOTOMETRIC_PALETTE && TIFFGetField(t, TIFFTAG_COLORMAP, &cr, &cg, &cb);
    u16 oc = comp == COMPRESSION_NONE || comp == COMPRESSION_LZW || comp == COMPRESSION_PACKBITS ? comp : bps == 1 && spp == 1 && (comp == 2 || comp == 3 || comp == 4 || comp == 32771) ? COMPRESSION_CCITTFAX4 : COMPRESSION_ADOBE_DEFLATE;
    if (oc == COMPRESSION_LZW || (oc == COMPRESSION_ADOBE_DEFLATE && comp != COMPRESSION_JPEG && comp != 34712)) TIFFGetField(t, TIFFTAG_PREDICTOR, &pred); else if (oc == COMPRESSION_ADOBE_DEFLATE && (bps == 8 || bps == 16)) pred = 2;
    int ow = orient >= 5 ? h : w, oh = orient >= 5 ? w : h, planes = pc == PLANARCONFIG_SEPARATE ? spp : 1, bits = pc == PLANARCONFIG_SEPARATE ? bps : bps * spp; size_t line = ((size_t)W * bits + 7) / 8, ol = ((size_t)ow * bits + 7) / 8; bool ok = true;
    Grow g; TIFFOpenOptions* op = TIFFOpenOptionsAlloc(); TIFF* o = TIFFClientOpenExt("mem", TIFFIsBigEndian(t) ? "wb" : "wl", &g, gRead, gWrite, gSeek, tClose, gSize, nullptr, nullptr, op); TIFFOpenOptionsFree(op);
    if (!o) { TIFFClose(t); return 0; }
    TIFFSetField(o, TIFFTAG_IMAGEWIDTH, ow); TIFFSetField(o, TIFFTAG_IMAGELENGTH, oh); TIFFSetField(o, TIFFTAG_BITSPERSAMPLE, bps); TIFFSetField(o, TIFFTAG_SAMPLESPERPIXEL, spp); TIFFSetField(o, TIFFTAG_PHOTOMETRIC, ph); TIFFSetField(o, TIFFTAG_PLANARCONFIG, pc); TIFFSetField(o, TIFFTAG_ORIENTATION, 1);
    TIFFSetField(o, TIFFTAG_COMPRESSION, oc); if (pred > 1) TIFFSetField(o, TIFFTAG_PREDICTOR, pred); if (sf) TIFFSetField(o, TIFFTAG_SAMPLEFORMAT, sfm); if (xs && nex) TIFFSetField(o, TIFFTAG_EXTRASAMPLES, nex, ex); if (map) TIFFSetField(o, TIFFTAG_COLORMAP, cr, cg, cb);
    uint32_t rps = (uint32_t)std::clamp<size_t>((size_t(256) << 10) / std::max<size_t>(1, ol), 1, oh); if (oc == COMPRESSION_CCITTFAX4) rps = oh; TIFFSetField(o, TIFFTAG_ROWSPERSTRIP, rps);
    try {
        std::vector<u8> src(line * h), dst(ol * oh);
        for (int p = 0; p < planes && ok; p++) {
            if (TIFFIsTiled(t)) {
                uint32_t tw = 0, th = 0; TIFFGetField(t, TIFFTAG_TILEWIDTH, &tw); TIFFGetField(t, TIFFTAG_TILELENGTH, &th); if (!tw || !th || (tw * (size_t)bits & 7)) { ok = false; break; }
                std::vector<u8> b(TIFFTileSize(t)); size_t tr = TIFFTileRowSize(t);
                for (uint32_t ty = y / th * th; ty < (uint32_t)(y + h) && ok; ty += th) for (uint32_t tx = x / tw * tw; tx < (uint32_t)(x + w) && ok; tx += tw) {
                    if (TIFFReadTile(t, b.data(), tx, ty, 0, (u16)p) < 0) { ok = false; break; }
                    size_t at = (size_t)tx * bits / 8, len = std::min(tr, line - at); for (uint32_t r = 0; r < th; r++) if (ty + r >= (uint32_t)y && ty + r < (uint32_t)(y + h)) memcpy(&src[line * (ty + r - y) + at], &b[tr * r], len);
                }
            } else {
                uint32_t sr = H; TIFFGetFieldDefaulted(t, TIFFTAG_ROWSPERSTRIP, &sr); if (!sr || sr > H) sr = H; std::vector<u8> b(TIFFStripSize(t)); size_t sl = TIFFScanlineSize(t); if (sl != line) { ok = false; break; }
                for (uint32_t sy = y / sr * sr; sy < (uint32_t)(y + h) && ok; sy += sr) {
                    uint32_t rn = std::min(sr, H - sy); tmsize_t want = (tmsize_t)(sl * rn); if (TIFFReadEncodedStrip(t, TIFFComputeStrip(t, sy, (u16)p), b.data(), want) != want) { ok = false; break; }
                    for (uint32_t r = 0; r < rn; r++) if (sy + r >= (uint32_t)y && sy + r < (uint32_t)(y + h)) memcpy(&src[line * (sy + r - y)], &b[sl * r], sl);
                }
            }
            if (!ok) break;
            cutTurn(src.data(), line, bits, x, 0, w, h, orient, dst.data(), ol, rows);
            for (uint32_t r = 0; r < (uint32_t)oh && ok; r += rps) { tmsize_t c = (tmsize_t)(ol * std::min<uint32_t>(rps, oh - r)); if (TIFFWriteEncodedStrip(o, TIFFComputeStrip(o, r, (u16)p), &dst[ol * r], c) != c) ok = false; }
        }
    } catch (...) { ok = false; }
    if (ok && !TIFFWriteDirectory(o)) ok = false;
    TIFFClose(o); TIFFClose(t);
    if (!ok || g.b.empty() || !(*out = (u8*)malloc(g.b.size()))) return 0;
    memcpy(*out, g.b.data(), g.b.size()); *outLen = g.b.size(); return 1;
}

// ---------------------------------------------------------------- camera RAW
static OkImg* loadRaw(const u8* d, size_t n, int page) {
    LibRaw* r = new LibRaw();
    OkImg* o = nullptr;
    if (r->open_buffer((void*)d, n) == LIBRAW_SUCCESS) {
        auto& I = r->imgdata;
        int big = std::max(I.sizes.width, I.sizes.height), best = -1, bw = 0;
        for (int i = 0; i < I.thumbs_list.thumbcount && i < LIBRAW_THUMBNAIL_MAXCOUNT; i++) {
            auto& th = I.thumbs_list.thumblist[i];
            int m = std::max(th.twidth, th.theight);
            if (th.tformat == LIBRAW_INTERNAL_THUMBNAIL_JPEG && m > bw) { bw = m; best = i; }
        }
        if (page == 0 && best >= 0 && (bw >= 1900 || bw * 2 >= big) && r->unpack_thumb_ex(best) == LIBRAW_SUCCESS && I.thumbnail.tformat == LIBRAW_THUMBNAIL_JPEG && I.thumbnail.tlength > 1000) {
            o = (OkImg*)calloc(1, sizeof(OkImg));
            o->fmt = OK_JPEG; o->w = I.thumbnail.twidth; o->h = I.thumbnail.theight; o->pages = 1;
            o->pxLen = I.thumbnail.tlength; o->px = (u8*)malloc(o->pxLen); memcpy(o->px, I.thumbnail.thumb, o->pxLen);
            int f = I.sizes.flip; o->orient = f == 3 ? 3 : f == 5 ? 8 : f == 6 ? 6 : 1;
        }
        if (!o) {
            I.params.use_camera_wb = 1; I.params.output_bps = 8; I.params.output_color = 1; I.params.user_qual = 3; I.params.highlight = 0;
            if (r->unpack() == LIBRAW_SUCCESS && r->dcraw_process() == LIBRAW_SUCCESS) {
                int e = 0; libraw_processed_image_t* im = r->dcraw_make_mem_image(&e);
                if (im && im->type == LIBRAW_IMAGE_BITMAP && im->bits == 8 && (o = mk(im->width, im->height, OK_BGRX8, 4))) {
                    int c = im->colors;
                    rows(o->h, [&](int a, int b) { for (int y = a; y < b; y++) { const u8* s = im->data + (size_t)y * im->width * c; u8* q = o->px + (size_t)o->stride * y; for (int x = 0; x < o->w; x++, s += c, q += 4) { q[2] = s[0]; q[1] = s[c > 1 ? 1 : 0]; q[0] = s[c > 2 ? 2 : 0]; q[3] = 255; } } });
                }
                if (im) LibRaw::dcraw_clear_mem(im);
            }
            if (!o && r->unpack_thumb() == LIBRAW_SUCCESS && I.thumbnail.tformat == LIBRAW_THUMBNAIL_JPEG) {
                o = (OkImg*)calloc(1, sizeof(OkImg));
                o->fmt = OK_JPEG; o->w = I.thumbnail.twidth; o->h = I.thumbnail.theight; o->pages = 1; o->orient = 1;
                o->pxLen = I.thumbnail.tlength; o->px = (u8*)malloc(o->pxLen); memcpy(o->px, I.thumbnail.thumb, o->pxLen);
                int f = I.sizes.flip; o->orient = f == 3 ? 3 : f == 5 ? 8 : f == 6 ? 6 : 1;
            }
        }
        if (o) {
            o->bits = I.color.raw_bps ? (int)I.color.raw_bps : 14; o->exact = 1;
            strcpy(o->format, "RAW");
            snprintf(o->camera, sizeof o->camera, "%s %s", I.idata.make, I.idata.model);
        }
    }
    r->recycle(); delete r;
    return o;
}

// ---------------------------------------------------------------- FFmpeg
struct Io { const u8* d; int64_t n, p; };
static int ioRead(void* o, u8* b, int n) { Io* i = (Io*)o; if (i->p >= i->n) return AVERROR_EOF; n = (int)std::min<int64_t>(n, i->n - i->p); memcpy(b, i->d + i->p, n); i->p += n; return n; }
static int64_t ioSeek(void* o, int64_t off, int w) { Io* i = (Io*)o; if (w == AVSEEK_SIZE) return i->n; w &= ~AVSEEK_FORCE; i->p = w == SEEK_SET ? off : w == SEEK_CUR ? i->p + off : i->n + off; return i->p; }

static AVCodecID codecByExt(const char* e) {
    static const struct { const char* e; AVCodecID id; } t[] = {
        {"tga", AV_CODEC_ID_TARGA}, {"targa", AV_CODEC_ID_TARGA}, {"vda", AV_CODEC_ID_TARGA}, {"icb", AV_CODEC_ID_TARGA}, {"vst", AV_CODEC_ID_TARGA}, {"pcx", AV_CODEC_ID_PCX}, {"dcx", AV_CODEC_ID_PCX},
        {"ppm", AV_CODEC_ID_PPM}, {"pnm", AV_CODEC_ID_PPM}, {"pgm", AV_CODEC_ID_PGM}, {"pbm", AV_CODEC_ID_PBM}, {"pam", AV_CODEC_ID_PAM}, {"pfm", AV_CODEC_ID_PFM}, {"phm", AV_CODEC_ID_PHM},
        {"sgi", AV_CODEC_ID_SGI}, {"rgb", AV_CODEC_ID_SGI}, {"rgba", AV_CODEC_ID_SGI}, {"bw", AV_CODEC_ID_SGI}, {"ras", AV_CODEC_ID_SUNRAST}, {"sun", AV_CODEC_ID_SUNRAST}, {"xwd", AV_CODEC_ID_XWD}, {"xbm", AV_CODEC_ID_XBM}, {"xpm", AV_CODEC_ID_XPM},
        {"dpx", AV_CODEC_ID_DPX}, {"exr", AV_CODEC_ID_EXR}, {"hdr", AV_CODEC_ID_RADIANCE_HDR}, {"rgbe", AV_CODEC_ID_RADIANCE_HDR}, {"dds", AV_CODEC_ID_DDS}, {"qoi", AV_CODEC_ID_QOI}, {"psd", AV_CODEC_ID_PSD},
        {"jp2", AV_CODEC_ID_JPEG2000}, {"j2k", AV_CODEC_ID_JPEG2000}, {"j2c", AV_CODEC_ID_JPEG2000}, {"jpc", AV_CODEC_ID_JPEG2000}, {"jpx", AV_CODEC_ID_JPEG2000}, {"jpf", AV_CODEC_ID_JPEG2000}, {"jph", AV_CODEC_ID_JPEG2000}, {"jhc", AV_CODEC_ID_JPEG2000},
        {"jls", AV_CODEC_ID_JPEGLS}, {"pct", AV_CODEC_ID_QDRAW}, {"pict", AV_CODEC_ID_QDRAW}, {"pic", AV_CODEC_ID_PICTOR}, {"cri", AV_CODEC_ID_CRI}, {"ptx", AV_CODEC_ID_PTX}, {"pix", AV_CODEC_ID_ALIAS_PIX}, {"wbmp", AV_CODEC_ID_WBMP}, {"vbn", AV_CODEC_ID_VBN},
        {"img", AV_CODEC_ID_GEM}, {"xface", AV_CODEC_ID_XFACE}, {"fits", AV_CODEC_ID_FITS}, {"fit", AV_CODEC_ID_FITS}, {"fts", AV_CODEC_ID_FITS}, {"webp", AV_CODEC_ID_WEBP}, {"jxl", AV_CODEC_ID_JPEGXL}, {"bmp", AV_CODEC_ID_BMP}, {"dib", AV_CODEC_ID_BMP}, {"png", AV_CODEC_ID_PNG},
        {"jpg", AV_CODEC_ID_MJPEG}, {"jpeg", AV_CODEC_ID_MJPEG}, {"tif", AV_CODEC_ID_TIFF}, {"tiff", AV_CODEC_ID_TIFF}, {"gif", AV_CODEC_ID_GIF}, {"im1", AV_CODEC_ID_SUNRAST}, {"im8", AV_CODEC_ID_SUNRAST}, {"im24", AV_CODEC_ID_SUNRAST}, {"im32", AV_CODEC_ID_SUNRAST}, {"sr", AV_CODEC_ID_SUNRAST}};
    for (auto& x : t) if (!strcmp(e, x.e)) return x.id;
    return AV_CODEC_ID_NONE;
}
static OkImg* frameToImg(AVFrame* f, bool deep = false) {
    const AVPixFmtDescriptor* ds = av_pix_fmt_desc_get((AVPixelFormat)f->format);
    if (!ds || f->width <= 0 || f->height <= 0) return nullptr;
    bool alpha = (ds->flags & AV_PIX_FMT_FLAG_ALPHA) || f->format == AV_PIX_FMT_PAL8;
    int bits = ds->comp[0].depth; bool flt = ds->flags & AV_PIX_FMT_FLAG_FLOAT;
    bool hdr = flt || f->color_trc == AVCOL_TRC_SMPTE2084 || f->color_trc == AVCOL_TRC_ARIB_STD_B67 || (f->color_trc == AVCOL_TRC_LINEAR && bits > 8);
    int w = f->width, h = f->height; if (deep && flt) return nullptr;
    OkImg* o = nullptr;
    AVPixelFormat df = deep ? AV_PIX_FMT_RGBA64LE : hdr ? (flt ? AV_PIX_FMT_GBRAPF32LE : AV_PIX_FMT_RGBA64LE) : AV_PIX_FMT_BGRA;
    SwsContext* s = sws_getContext(w, h, (AVPixelFormat)f->format, w, h, df, SWS_BICUBIC | SWS_ACCURATE_RND | SWS_FULL_CHR_H_INT | SWS_FULL_CHR_H_INP, nullptr, nullptr, nullptr);
    if (!s && hdr) { df = AV_PIX_FMT_RGBA64LE; s = sws_getContext(w, h, (AVPixelFormat)f->format, w, h, df, SWS_BICUBIC, nullptr, nullptr, nullptr); }
    if (!s) return nullptr;
    if (!(ds->flags & AV_PIX_FMT_FLAG_RGB)) {
        int cs = f->colorspace == AVCOL_SPC_UNSPECIFIED ? SWS_CS_ITU601 : f->colorspace;
        sws_setColorspaceDetails(s, sws_getCoefficients(cs), f->color_range == AVCOL_RANGE_JPEG, sws_getCoefficients(SWS_CS_DEFAULT), 1, 0, 1 << 16, 1 << 16);
    }
    if (deep) {
        if ((o = mk(w, h, OK_RGBA16, 8))) { u8* dp[4] = {o->px}; int dl[4] = {o->stride}; sws_scale(s, f->data, f->linesize, 0, h, dp, dl); o->trc = f->color_trc == AVCOL_TRC_UNSPECIFIED ? 0 : f->color_trc; }
    } else if (!hdr) {
        if ((o = mk(w, h, alpha ? OK_BGRA8 : OK_BGRX8, 4))) { u8* dp[4] = {o->px}; int dl[4] = {o->stride}; sws_scale(s, f->data, f->linesize, 0, h, dp, dl); }
        if (o && f->alpha_mode == AVALPHA_MODE_PREMULTIPLIED && alpha) o->fmt = OK_BGRA8P;
    } else {
        AVFrame* t = av_frame_alloc(); t->format = df; t->width = w; t->height = h;
        if (av_frame_get_buffer(t, 0) >= 0) {
            sws_scale(s, f->data, f->linesize, 0, h, t->data, t->linesize);
            int trc = f->color_trc == AVCOL_TRC_SMPTE2084 ? 16 : f->color_trc == AVCOL_TRC_ARIB_STD_B67 ? 18 : 8;
            int prim = f->color_primaries == AVCOL_PRI_UNSPECIFIED ? 0 : f->color_primaries;
            if (df == AV_PIX_FMT_GBRAPF32LE) o = fromLinear(w, h, alpha, prim, [&](int y, float* l) {
                const float *g = (float*)(t->data[0] + (ptrdiff_t)t->linesize[0] * y), *b = (float*)(t->data[1] + (ptrdiff_t)t->linesize[1] * y), *r = (float*)(t->data[2] + (ptrdiff_t)t->linesize[2] * y), *a = (float*)(t->data[3] + (ptrdiff_t)t->linesize[3] * y);
                for (int x = 0; x < w; x++, l += 4) { l[0] = r[x]; l[1] = g[x]; l[2] = b[x]; l[3] = alpha ? a[x] : 1; }
            });
            else o = fromLinear(w, h, alpha, prim, [&](int y, float* l) { const u16* p = (u16*)(t->data[0] + (ptrdiff_t)t->linesize[0] * y); for (int x = 0; x < w * 4; x++) l[x] = (x & 3) == 3 ? p[x] / 65535.f : eotf(p[x] / 65535.f, trc); });
        }
        av_frame_free(&t);
    }
    sws_freeContext(s);
    if (!o) return nullptr;
    o->bits = bits; o->exact = flt ? 0 : bits > 8 || hdr ? 2 : 1; if (deep && f->color_primaries != AVCOL_PRI_UNSPECIFIED) o->prim = f->color_primaries;
    if (!hdr && (f->color_primaries == AVCOL_PRI_SMPTE432 || f->color_primaries == AVCOL_PRI_BT2020 || f->color_primaries == AVCOL_PRI_SMPTE431)) o->prim = f->color_primaries;
    if (AVFrameSideData* sd = av_frame_get_side_data(f, AV_FRAME_DATA_ICC_PROFILE)) if (!hdr || deep) blob(&o->icc, &o->iccLen, sd->data, sd->size);
    if (AVFrameSideData* sd = av_frame_get_side_data(f, AV_FRAME_DATA_EXIF)) blob(&o->exif, &o->exifLen, sd->data, sd->size);
    if (AVFrameSideData* sd = av_frame_get_side_data(f, AV_FRAME_DATA_DISPLAYMATRIX)) if (sd->size >= 36) {
        const int32_t* m = (const int32_t*)sd->data;
        double a = av_display_rotation_get(m); bool flip = (double)m[0] * m[4] - (double)m[1] * m[3] < 0;
        int q = a == a ? ((int)lrint(-a / 90) % 4 + 4) % 4 : 0;
        static const int norm[4] = {1, 6, 3, 8}, mir[4] = {2, 7, 4, 5};
        o->orient = flip ? mir[q] : norm[q];
    }
    return o;
}
struct OkAnim {
    Io io; AVFormatContext* fc = nullptr; AVIOContext* av = nullptr; AVCodecContext* cc = nullptr; AVPacket* pk = nullptr; AVFrame* fr = nullptr;
    int st = -1; int shown = 0; bool flushed = false;
    ~OkAnim() { av_packet_free(&pk); av_frame_free(&fr); avcodec_free_context(&cc); if (fc) avformat_close_input(&fc); if (av) { av_freep(&av->buffer); avio_context_free(&av); } }
    bool open(const u8* d, size_t n) {
        io = {d, (int64_t)n, 0};
        fc = avformat_alloc_context(); av = avio_alloc_context((u8*)av_malloc(65536), 65536, 0, &io, ioRead, nullptr, ioSeek);
        fc->pb = av; fc->flags |= AVFMT_FLAG_CUSTOM_IO; fc->probesize = 8 << 20;
        if (avformat_open_input(&fc, "", nullptr, nullptr) < 0) { fc = nullptr; return false; }
        const AVCodec* c = nullptr;
        st = av_find_best_stream(fc, AVMEDIA_TYPE_VIDEO, -1, -1, &c, 0);
        if (st < 0 || !c) return false;
        cc = avcodec_alloc_context3(c); avcodec_parameters_to_context(cc, fc->streams[st]->codecpar);
        cc->thread_count = 0; cc->pkt_timebase = fc->streams[st]->time_base;
        if (avcodec_open2(cc, c, nullptr) < 0) return false;
        pk = av_packet_alloc(); fr = av_frame_alloc();
        return true;
    }
    bool rewind() {
        avcodec_flush_buffers(cc); flushed = false;
        if (av_seek_frame(fc, st, 0, AVSEEK_FLAG_BACKWARD) >= 0) return true;
        return avformat_seek_file(fc, -1, INT64_MIN, 0, INT64_MAX, AVSEEK_FLAG_BYTE) >= 0;
    }
    bool frame() {
        for (;;) {
            int r = avcodec_receive_frame(cc, fr);
            if (r >= 0) return true;
            if (r == AVERROR_EOF) return false;
            if (flushed) return false;
            r = av_read_frame(fc, pk);
            if (r < 0) { avcodec_send_packet(cc, nullptr); flushed = true; continue; }
            if (pk->stream_index == st) avcodec_send_packet(cc, pk);
            av_packet_unref(pk);
        }
    }
};
static OkImg* animFrame(OkAnim* a, bool deep = false) {
    if (!a->frame()) return nullptr;
    OkImg* o = frameToImg(a->fr, deep);
    if (o) {
        double ms = a->fr->duration > 0 ? a->fr->duration * av_q2d(a->fc->streams[a->st]->time_base) * 1000 : 0;
        o->delayMs = ms < 11 ? 100 : (int)lrint(ms);        // browsers' rule for 0 and 10 ms delays
        a->shown++;
    }
    av_frame_unref(a->fr);
    return o;
}
EXPORT OkAnim* ok_anim_open(const u8* d, size_t n) { av_log_set_level(AV_LOG_QUIET); OkAnim* a = new OkAnim; if (!a->open(d, n)) { delete a; return nullptr; } return a; }
EXPORT OkImg* ok_anim_next(OkAnim* a) {          // loops for ever; the caller keeps the data alive
    OkImg* o = animFrame(a);
    if (!o && a->shown > 0) { a->shown = 0; if (a->rewind()) o = animFrame(a); }
    return o;
}
EXPORT void ok_anim_close(OkAnim* a) { delete a; }

static OkImg* loadByCodec(const u8* d, size_t n, AVCodecID id, bool deep) {
    const AVCodec* c = avcodec_find_decoder(id);
    if (!c) return nullptr;
    AVCodecContext* cc = avcodec_alloc_context3(c); AVPacket* p = av_packet_alloc(); AVFrame* f = av_frame_alloc();
    OkImg* o = nullptr;
    cc->thread_count = 0;
    if (avcodec_open2(cc, c, nullptr) >= 0 && av_new_packet(p, (int)std::min<size_t>(n, INT32_MAX - 64)) >= 0) {
        memcpy(p->data, d, p->size);
        if (avcodec_send_packet(cc, p) >= 0) { avcodec_send_packet(cc, nullptr); if (avcodec_receive_frame(cc, f) >= 0) o = frameToImg(f, deep); }
    }
    av_frame_free(&f); av_packet_free(&p); avcodec_free_context(&cc);
    return o;
}
static void upperName(OkImg* o, const char* ext) { if (o && !o->format[0]) { snprintf(o->format, sizeof o->format, "%s", ext); for (char* p = o->format; *p; p++) if (*p >= 'a' && *p <= 'z') *p -= 32; } }
static OkImg* loadFF(const u8* d, size_t n, const char* ext, bool trustExt, bool deep = false) {
    av_log_set_level(AV_LOG_QUIET);
    OkImg* o = nullptr;
    AVCodecID id = codecByExt(ext);
    if (trustExt && id) o = loadByCodec(d, n, id, deep);
    if (!o) {
        OkAnim a;
        if (a.open(d, n)) {
            o = animFrame(&a, deep);
            if (o) { const char* cn = avcodec_get_name(a.cc->codec_id); if (cn) { snprintf(o->format, sizeof o->format, "%s", cn); upperName(o, o->format); for (char* p = o->format; *p; p++) if (*p >= 'a' && *p <= 'z') *p -= 32; } o->delayMs = 0; }
        }
    }
    if (!o && !trustExt && id) o = loadByCodec(d, n, id, deep);
    if (o && ext[0]) { o->format[0] = 0; upperName(o, ext); }
    return o;
}

// ---------------------------------------------------------------- entry point
static bool isRawExt(const char* e) {
    static const char* t[] = {"3fr", "ari", "arw", "bay", "braw", "crw", "cr2", "cr3", "cap", "data", "dcs", "dcr", "dng", "drf", "eip", "erf", "fff", "gpr", "iiq", "k25", "kdc", "mdc", "mef", "mos", "mrw", "nef", "nrw", "obm", "orf", "pef", "ptx", "pxn", "r3d", "raf", "raw", "rwl", "rw2", "rwz", "sr2", "srf", "srw", "x3f", "sti"};
    for (auto x : t) if (!strcmp(e, x)) return true;
    return false;
}
static OkImg* loadAny(const u8* d, size_t n, const char* ext, int page, bool deep) {
    if (n < 8) return nullptr;
    av_log_set_level(AV_LOG_QUIET);
    OkImg* o = nullptr;
    bool tiff = (!memcmp(d, "II*\0", 4) || !memcmp(d, "MM\0*", 4) || !memcmp(d, "II+\0", 4) || !memcmp(d, "MM\0+", 4));
    bool ftyp = n > 12 && !memcmp(d + 4, "ftyp", 4);
    bool raw = isRawExt(ext);
    if (deep && (raw || tiff)) return nullptr;
    if (raw && !(ftyp && strcmp(ext, "cr3"))) { o = loadRaw(d, n, page); if (o) return o; }
    if (tiff) { o = loadTiff(d, n, page); if (!o) o = loadRaw(d, n, page); if (!o) o = loadFF(d, n, "tif", true); return o; }
    if (ftyp && !memcmp(d + 8, "crx ", 4)) return deep ? nullptr : loadRaw(d, n, page);
    if (ftyp) { o = loadHeif(d, n, deep); if (o) return o; }
    static const char* noMagic[] = {"tga", "targa", "vda", "icb", "vst", "xbm", "wbmp", "pct", "pict", "pix", "ptx", "img", "vbn", "sr", "pcx"};
    bool te = false; for (auto x : noMagic) if (!strcmp(ext, x)) te = true;
    o = loadFF(d, n, ext, te, deep);
    if (!o && !raw && !deep) o = loadRaw(d, n, page);
    return o;
}
EXPORT OkImg* ok_image_load(const u8* d, size_t n, const char* ext, int page) { return loadAny(d, n, ext, page, false); }
EXPORT OkImg* ok_image_deep(const u8* d, size_t n, const char* ext, int page) { OkImg* o = loadAny(d, n, ext, page, true); if (o && o->fmt != OK_RGBA16) { ok_image_free(o); o = nullptr; } return o; }
EXPORT void ok_free(void* p) { free(p); }
EXPORT const char* ok_media_version(void) { static char b[200]; snprintf(b, sizeof b, "FFmpeg %s; libheif %s; LibRaw %s; %s", av_version_info(), heif_get_version(), LibRaw::version(), "libtiff"); return b; }
