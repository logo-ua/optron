// optron-vector.dll: SVG rendering (resvg) and CorelDRAW parsing (libcdr -> SVG)
#include "engine.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <resvg.h>
#include <librevenge/librevenge.h>
#include <librevenge-stream/librevenge-stream.h>
#include <libcdr/libcdr.h>
#define EXPORT extern "C" __declspec(dllexport)

struct OkSvg { resvg_render_tree* tree = nullptr; float w = 0, h = 0; };

static std::mutex g_m;
static resvg_options* g_fonts = nullptr;              // shared options with the system fonts, loaded on first use
static bool hasText(const char* d, size_t n) {
    for (size_t i = 0; i + 6 < n; i++) if (d[i] == '<') {
        const char* p = d + i + 1; const char* e = d + n;
        const char* q = p; while (q < e && q < p + 24 && (isalnum((unsigned char)*q) || *q == '-' || *q == '_')) q++;
        if (q < e && *q == ':') p = q + 1;
        if (e - p > 4 && !memcmp(p, "text", 4)) return true;
    }
    return false;
}
EXPORT OkSvg* ok_svg_open(const char* d, size_t n, const char* dir) {
    bool gz = n > 2 && (uint8_t)d[0] == 0x1f && (uint8_t)d[1] == 0x8b;
    bool text = gz || hasText(d, n);
    std::lock_guard<std::mutex> g(g_m);
    resvg_options* o = nullptr;
    if (text) {
        if (!g_fonts) {
            g_fonts = resvg_options_create();
            resvg_options_load_system_fonts(g_fonts);
            resvg_options_set_font_family(g_fonts, "Arial"); resvg_options_set_sans_serif_family(g_fonts, "Arial");
            resvg_options_set_serif_family(g_fonts, "Times New Roman"); resvg_options_set_monospace_family(g_fonts, "Consolas");
            resvg_options_set_cursive_family(g_fonts, "Comic Sans MS"); resvg_options_set_fantasy_family(g_fonts, "Impact");
            resvg_options_set_languages(g_fonts, "uk, en");
        }
        o = g_fonts;
    } else o = resvg_options_create();
    if (dir && *dir) resvg_options_set_resources_dir(o, dir);
    OkSvg* s = new OkSvg;
    int32_t e = resvg_parse_tree_from_data(d, n, o, &s->tree);
    if (!text) resvg_options_destroy(o);
    if (e != RESVG_OK || !s->tree) { delete s; return nullptr; }
    resvg_size z = resvg_get_image_size(s->tree);
    s->w = z.width; s->h = z.height;
    return s;
}
EXPORT void ok_svg_size(OkSvg* s, float* w, float* h) { *w = s->w; *h = s->h; }
EXPORT void ok_svg_close(OkSvg* s) { if (s) { resvg_tree_destroy(s->tree); delete s; } }
// renders the region (ox, oy, w, h) of the picture scaled by 'scale' into premultiplied BGRA
EXPORT int ok_svg_render(OkSvg* s, double scale, int ox, int oy, int w, int h, uint8_t* out, int stride) {
    std::vector<uint8_t> tmp;
    uint8_t* px = out;
    if (stride != w * 4) { tmp.resize((size_t)w * h * 4); px = tmp.data(); }
    memset(px, 0, (size_t)w * h * 4);
    resvg_transform t = resvg_transform_identity();
    t.a = t.d = (float)scale; t.e = (float)-ox; t.f = (float)-oy;
    resvg_render(s->tree, t, w, h, (char*)px);
    for (int y = 0; y < h; y++) {
        const uint8_t* p = px + (size_t)w * 4 * y; uint8_t* q = out + (size_t)stride * y;
        for (int x = 0; x < w; x++, p += 4, q += 4) { uint8_t r = p[0], g = p[1], b = p[2], a = p[3]; q[0] = b; q[1] = g; q[2] = r; q[3] = a; }
    }
    return 1;
}

// ---------------------------------------------------------------- CorelDRAW
static int cdrVersion(const uint8_t* d, size_t n) {
    if (n < 16 || memcmp(d, "RIFF", 4)) return 0;
    if (!memcmp(d + 8, "CDR", 3) || !memcmp(d + 8, "cdr", 3)) { char c = (char)d[11]; if (c >= '4' && c <= '9') return c - '0'; if (c >= 'A' && c <= 'Z') return c - 'A' + 10; if (c == ' ') return 3; }
    return 0;
}
static void setPreview(OkCdr* c, const uint8_t* p, size_t n) { if (n <= c->previewLen) return; free(c->preview); c->preview = (uint8_t*)malloc(n); memcpy(c->preview, p, n); c->previewLen = n; }
static void dispPreview(OkCdr* c, const uint8_t* d, size_t n) {        // DISP chunk = clipboard format + DIB
    for (size_t p = 12; p + 8 < n && p < (size_t(4) << 20);) {
        uint32_t sz; memcpy(&sz, d + p + 4, 4);
        if (!memcmp(d + p, "DISP", 4) && sz > 44 && p + 8 + sz <= n) {
            const uint8_t* b = d + p + 12; uint32_t bn = sz - 4; uint32_t hs, used; uint16_t bc; memcpy(&hs, b, 4); memcpy(&bc, b + 14, 2); memcpy(&used, b + 32, 4);
            if (hs < 40 || hs > 200) return;
            uint32_t pal = bc <= 8 ? (used ? used : 1u << bc) * 4 : 0, off = 14 + hs + pal;
            std::vector<uint8_t> f(14 + bn); uint32_t tot = (uint32_t)f.size(); f[0] = 'B'; f[1] = 'M'; memcpy(&f[2], &tot, 4); memcpy(&f[10], &off, 4); memcpy(&f[14], b, bn);
            setPreview(c, f.data(), f.size()); return;
        }
        if (!memcmp(d + p, "LIST", 4)) p += 12; else p += 8 + sz + (sz & 1);
    }
}
EXPORT void ok_cdr_free(OkCdr* c) { if (!c) return; for (int i = 0; i < c->pages; i++) free(c->svg[i]); free(c->svg); free(c->svgLen); free(c->preview); free(c); }
EXPORT OkCdr* ok_cdr_open(const uint8_t* d, size_t n) {
    OkCdr* c = (OkCdr*)calloc(1, sizeof(OkCdr));
    try {
        librevenge::RVNGStringStream in(d, (unsigned)n);
        librevenge::RVNGStringVector out;
        c->version = cdrVersion(d, n);
        if (in.isStructured()) {
            for (unsigned i = 0; i < in.subStreamCount(); i++) {
                const char* nm = in.subStreamName(i); if (!nm) continue;
                std::string s = nm; std::string l = s; std::transform(l.begin(), l.end(), l.begin(), ::tolower);
                bool pv = (l.find("thumbnail") != std::string::npos || l.find("preview") != std::string::npos) && (l.ends_with(".png") || l.ends_with(".bmp") || l.ends_with(".jpg"));
                bool riff = !c->version && (l.ends_with("riffdata.cdr") || l.ends_with("root.dat"));
                if (!pv && !riff) continue;
                librevenge::RVNGInputStream* ss = in.getSubStreamByName(nm); if (!ss) continue;
                std::vector<uint8_t> b;
                while (!ss->isEnd() && b.size() < (size_t(64) << 20)) { unsigned long got = 0; const unsigned char* p = ss->read(riff ? 64 : 1 << 20, got); if (!p || !got) break; b.insert(b.end(), p, p + got); if (riff) break; }
                delete ss;
                if (pv) setPreview(c, b.data(), b.size()); else c->version = cdrVersion(b.data(), b.size());
            }
        } else dispPreview(c, d, n);
        in.seek(0, librevenge::RVNG_SEEK_SET);
        librevenge::RVNGSVGDrawingGenerator gen(out, "");
        bool ok = false;
        if (libcdr::CDRDocument::isSupported(&in)) { in.seek(0, librevenge::RVNG_SEEK_SET); ok = libcdr::CDRDocument::parse(&in, &gen); }
        else { in.seek(0, librevenge::RVNG_SEEK_SET); if (libcdr::CMXDocument::isSupported(&in)) { in.seek(0, librevenge::RVNG_SEEK_SET); ok = libcdr::CMXDocument::parse(&in, &gen); } }
        if (ok && out.size()) {
            c->svg = (char**)calloc(out.size(), sizeof(char*)); c->svgLen = (size_t*)calloc(out.size(), sizeof(size_t));
            for (unsigned i = 0; i < out.size(); i++) {
                std::string s = out[i].cstr();
                if (s.find("<path") == std::string::npos && s.find("<text") == std::string::npos && s.find("<image") == std::string::npos && s.find("<rect") == std::string::npos && s.find("<poly") == std::string::npos && s.find("<ellipse") == std::string::npos && out.size() > 1) continue;   // empty page
                c->svg[c->pages] = (char*)malloc(s.size() + 1); memcpy(c->svg[c->pages], s.c_str(), s.size() + 1); c->svgLen[c->pages] = s.size(); c->pages++;
            }
        }
    } catch (...) {}
    if (!c->pages && !c->preview) { ok_cdr_free(c); return nullptr; }
    return c;
}
