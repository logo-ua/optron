// test tool: decode every file given in a list and write small previews (same decoders as the app)
#include "../src/files.h"
#include "../src/image.h"
#include "../src/vec.h"
#include <stdio.h>
int wmain(int n, wchar_t** a) {
    if (n > 3 && !wcscmp(a[1], L"--ps2pdf")) return psChild(a[2], a[3]);
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    Bytes l; readFile(a[1], l); wstring out = a[2]; int box = n > 3 ? _wtoi(a[3]) : 360; string s((char*)l.data(), l.size()); size_t p = 0; int i = 0;
    while (p < s.size()) {
        size_t e = s.find('\n', p); if (e == string::npos) e = s.size(); wstring f = widen(s.substr(p, e - p)); p = e + 1; if (f.empty()) continue;
        double t = nowSec(); Kind k = kindOf(f); int w = 0, h = 0; std::vector<uint32_t> px; string note; int pages = 1;
        if (k == K_VECTOR) {
            VecResult r = openVector(f, "", nullptr);
            if (r.src) { pages = (int)r.src->pages.size(); double sc = std::min(box / r.src->pages[0].w, box / r.src->pages[0].h); w = std::max(1, (int)lround(r.src->pages[0].w * sc)); h = std::max(1, (int)lround(r.src->pages[0].h * sc)); px.resize((size_t)w * h); r.src->render(0, sc, 0, 0, w, h, px.data()); note = narrow(r.src->format); }
            else { note = "ERR " + std::to_string(r.err) + (r.preview ? " preview" : ""); if (r.preview) { LoadOpt o; o.keepPixels = true; if (PicPtr q = pictureFromMemory(r.preview->data(), r.preview->size(), r.previewExt.c_str(), nullptr, o)) { w = q->w; h = q->h; px.assign((uint32_t*)q->keep->data(), (uint32_t*)q->keep->data() + (size_t)w * h); } } }
        } else if (k == K_IMAGE || k == K_NONE) {
            LoadOpt o; o.keepPixels = true; PicPtr q = loadPicture(f, nullptr, o);
            if (q && q->keep) { w = q->w; h = q->h; px.assign((uint32_t*)q->keep->data(), (uint32_t*)q->keep->data() + (size_t)w * h); pages = q->pages; for (auto& x : q->info) if (x.first == L"Формат" || x.first == L"Колір" || x.first == L"Камера") note += narrow(x.second) + " | "; } else note = "ERR";
        } else note = "media";
        double ms = (nowSec() - t) * 1000; int ow = w, oh = h;
        if (w > box || h > box) { double sc = std::min((double)box / w, (double)box / h); int nw = std::max(1, (int)(w * sc)), nh = std::max(1, (int)(h * sc)); std::vector<uint32_t> d((size_t)nw * nh); downscale((uint8_t*)px.data(), w, h, (uint8_t*)d.data(), nw, nh); px.swap(d); w = nw; h = nh; }
        printf("%d\t%dx%d\t%d\t%.0f\t%s\t%s\n", i, ow, oh, pages, ms, note.c_str(), narrow(nameOf(f)).c_str()); fflush(stdout);
        if (w > 0) { Bytes b((size_t)w * h * 4 + 8); memcpy(&b[0], &w, 4); memcpy(&b[4], &h, 4); memcpy(&b[8], px.data(), (size_t)w * h * 4); writeFile(out + fmt(L"\\%04d.raw", i), b.data(), b.size()); }
        i++;
    }
    return 0;
}
