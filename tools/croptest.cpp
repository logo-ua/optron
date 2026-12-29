// test tool: cuts frames out of files. croptest list.txt : lines "in|out|x|y|w|h|turns|page", x.. in pixels as seen (EXIF orientation and turns applied); prints what was really cut
#include "../src/crop.h"
#include "../src/files.h"
#include <stdio.h>
int wmain(int n, wchar_t** a) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED); Bytes l; readFile(a[1], l); string s((char*)l.data(), l.size()); size_t p = 0;
    while (p < s.size()) {
        size_t e = s.find('\n', p); if (e == string::npos) e = s.size(); wstring f = widen(s.substr(p, e - p)); p = e + 1; std::vector<wstring> v; size_t q = 0; for (size_t i = 0; i <= f.size(); i++) if (i == f.size() || f[i] == L'|') { v.push_back(f.substr(q, i - q)); q = i + 1; } if (v.size() < 8) continue;
        LoadOpt o; o.page = _wtoi(v[7].c_str()); PicPtr c = loadPicture(v[0], nullptr, o); LoadOpt k = o; k.keepPixels = true; if (!c) c = loadPicture(v[0], nullptr, k); if (!c) { printf("ERR open\n"); continue; }
        int turns = _wtoi(v[6].c_str()), sw = c->orient >= 5 ? c->h : c->w, sh = c->orient >= 5 ? c->w : c->h; CropJob j; j.path = v[0]; j.as = c->crop; j.deep = c->deep; j.page = o.page; j.orient = turned(c->orient, turns); RectI r = {_wtoi(v[2].c_str()), _wtoi(v[3].c_str()), _wtoi(v[4].c_str()), _wtoi(v[5].c_str())};
        j.r = storedRect(j.orient, sw, sh, r); int R = j.r.x + j.r.w, B = j.r.y + j.r.h; j.r.x = j.r.x / c->gridW * c->gridW; j.r.y = j.r.y / c->gridH * c->gridH; j.r.w = R - j.r.x; j.r.h = B - j.r.y; r = shownRect(j.orient, sw, sh, j.r);
        Bytes d, b; wstring x; readFile(v[0], d); double t = nowSec(); bool ok = c->crop && cropBytes(d, j, b, x); double ms = (nowSec() - t) * 1000; wstring out = v[1] + L"." + x; if (ok) writeFile(out, b.data(), b.size());
        printf("%s\t%d\t%s\t%d %d %d %d\t%d\t%d %d %d %d\t%d\t%d %d\t%.0f\t%zu\t%zu\t%d\n", ok ? "OK" : "ERR", (int)c->crop, narrow(x).c_str(), j.r.x, j.r.y, j.r.w, j.r.h, j.orient, r.x, r.y, r.w, r.h, c->orient, sw, sh, ms, d.size(), b.size(), c->pages); fflush(stdout);
    }
    return 0;
}
