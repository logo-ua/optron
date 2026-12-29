#include "app.h"
#include <shlwapi.h>
using namespace pal;

// Music: the folder of the opened file is the playlist. Left the cover (or the equaliser) and the controls, right the tracks.
static wstring stem(const wstring& p) { wstring n = nameOf(p); size_t d = n.find_last_of(L'.'); if (d != wstring::npos && d > 0) n.resize(d); return n; }
static wstring longTime(double s) { int m = (int)lround(s / 60); if (m < 1) return fmt(T(W_s_d), (int)lround(s)); return m < 60 ? fmt(T(W_min_d), m) : m % 60 ? fmt(T(W_hour_min), m / 60, m % 60) : fmt(T(W_hour_d), m / 60); }

// ================================================================= playlist
bool App::listOpen() const { return kind == K_AUDIO && plOn && !ql && (list.size() > 1 || (listBusy && plWas)); }
float App::paneW() const { return listOpen() && W() >= D(LISTW) ? clampv(roundf(W() * .42f), D(340), D(470)) : 0; }      // 0 also when a narrow window shows the list in place of the cover
bool App::hasNext(int d) const {
    int n = (int)list.size(); if (n < 2 || idx < 0) return false; if (kind == K_AUDIO && rep == 1) return true;
    int p = idx; if (kind == K_AUDIO && shuffle) { if ((int)order.size() != n) return d > 0; for (p = 0; p < n - 1 && order[p] != idx;) p++; } return p + d >= 0 && p + d < n;
}
int App::nextIndex(int d) {                               // the file a step away, -1 when there is none
    int n = (int)list.size(); if (n < 2 || idx < 0) return -1;
    if (kind != K_AUDIO) { int i = idx + d; return i < 0 || i >= n ? -1 : i; }
    if (!shuffle) { int i = idx + d; return i >= 0 && i < n ? i : rep == 1 ? (i + n) % n : -1; }
    auto deal = [&](int first) { order.resize(n); for (int i = 0; i < n; i++) order[i] = i; for (int i = n - 1; i > 0; i--) std::swap(order[i], order[rng() % (i + 1)]); for (int i = 0; i < n; i++) if (order[i] == first) std::swap(order[0], order[i]); };
    if ((int)order.size() != n) deal(idx);
    int p = 0; while (p < n && order[p] != idx) p++;
    p += d; if (p >= 0 && p < n) return order[p];
    if (rep != 1) return -1;
    if (p < 0) return order[n - 1];
    deal(idx); return order[1];                           // a new round never starts with the track that has just ended
}
void App::pick(int i) {                                   // a track chosen by hand: the shuffled order goes on from it and loses nothing
    if (kind == K_AUDIO && shuffle && order.size() == list.size()) { auto c = std::find(order.begin(), order.end(), idx), t = std::find(order.begin(), order.end(), i); if (c < t) std::rotate(c + 1, t, t + 1); else if (t < c) std::rotate(t, t + 1, c + 1); }
    goTo(i);
}
void App::applyLoop() { md.setLoop(kind == K_AUDIO ? rep == 2 || (rep == 1 && list.size() < 2) : loop); }
void App::queueNext() { if (md.eof) return; int i = sized && !ql && rep != 2 ? nextIndex(1) : -1; md.queue(i >= 0 ? list[i] : L""); }      // handed over in advance, so that tracks follow each other without a pause
void App::setRepeat(int r) { rep = r; regSet(L"Repeat", rep == 1); toast(rep == 0 ? T(W_loop_off) : rep == 1 ? T(W_loop_all) : T(W_loop_one), I_LOOP); applyLoop(); if (md.loaded && kind == K_AUDIO) queueNext(); mediaState(); }
void App::toggleLoop() {
    if (kind == K_AUDIO) { setRepeat(list.size() < 2 ? (rep ? 0 : 2) : (rep + 1) % 3); return; }
    loop = !loop; toast(loop ? T(W_loop_on) : T(W_loop_off), I_LOOP); applyLoop();
}
void App::toggleShuffle() { shuffle = !shuffle; order.clear(); regSet(L"Shuffle", shuffle); toast(shuffle ? T(W_shuffled) : T(W_ordered), I_SHUF); if (md.loaded) queueNext(); mediaState(); }
void App::toggleList() { if (list.size() < 2) { toast(T(W_one_track), I_LIST); return; } plOn = !plOn; regSet(L"List", plOn); plFor = -1; fitList(); if (plOn && paneW() <= 0) eqView = false; invalidate(); }
void App::toggleEqView() { eqView = !eqView; invalidate(); }
void App::fitList() {                                     // the window grows by the width of the playlist and shrinks back
    bool on = listOpen(); if (on == plWas) return; plWas = on;
    if (!shown || provisional || ql || full || kind != K_AUDIO || IsZoomed(h) || IsIconic(h)) return;
    RECT r; GetWindowRect(h, &r); int w = r.right - r.left, d = (int)D(PLW); MONITORINFO mi = {sizeof mi}; GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi); int most = mi.rcWork.right - mi.rcWork.left;
    if (on ? w >= (int)D(LISTW + 60) : w < (int)D(LISTW)) return;
    w = on ? std::min(w + d, most) : std::max(w - d, (int)D(420)); int x = std::max<int>(mi.rcWork.left, std::min<int>(rtl() ? r.right - w : r.left, mi.rcWork.right - w));
    SetWindowPos(h, nullptr, x, r.top, w, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
}
void App::audioReady() {                                  // the window opens as soon as it is known whether there is a playlist to show
    if (listBusy && !ql && !shown && nowSec() - openT < .6) { audioWait = true; SetTimer(h, T_SHOW, 300, nullptr); return; }
    audioWait = false; loadTags(); bool side = listOpen(); float w = side ? 600 + PLW : 600, hh = ql ? 600.f : 700.f; RECT r; GetWindowRect(h, &r); bool tiny = r.bottom - r.top < (int)D(500) || r.right - r.left < (int)D(340);
    if (!shown) { plWas = side; showFirst(w, hh, false); } else if ((ql || provisional || tiny) && !full && !IsZoomed(h)) { plWas = side; placeWindow(D(w), D(hh), ql || provisional); } else fitList();      // tiny: the window of a small video
}
void App::folderReady() {
    listBusy = false; order.clear(); plFor = -1; if (kind != K_AUDIO) return;
    loadTags(); applyLoop(); if (md.loaded) { queueNext(); mediaState(); } if (audioWait) audioReady(); else fitList();
}
bool App::skipBroken() {                                  // a damaged file in the middle of the playlist does not stop the music
    if (!skipDir || kind != K_AUDIO || ql || ++badRun >= (int)list.size()) return false;
    int d = skipDir, i = nextIndex(d); if (i < 0) return false; wstring n = nameOf(path); goTo(i); skipDir = d; toast(T(W_skipped) + apart(n)); return true;
}
void App::opened(const wstring& p, uint64_t t) {          // songs selected in Explorer arrive one by one, each from its own process
    bool more = t && born && t - born + 700 < 1400 && kind == K_AUDIO && kindByExt(p) == K_AUDIO && !_wcsicmp(dirOf(p).c_str(), dirOf(path).c_str()); born = t;
    if (!more) { burst.assign(1, p); open(p); return; }
    if (burst.empty()) burst.push_back(path); if (std::find(burst.begin(), burst.end(), p) == burst.end()) burst.push_back(p); openMany(burst);
}
void App::openMany(std::vector<wstring> f) {              // several files at once are a playlist of their own
    if (f.empty()) return; int fam = family(kindOf(f[0])); std::vector<wstring> v; for (auto& p : f) if (fam && family(kindOf(p)) == fam) v.push_back(p);
    if (v.size() < 2 || ql) { open(f[0]); return; }
    std::sort(v.begin(), v.end(), [](const wstring& a, const wstring& b) { return StrCmpLogicalW(a.c_str(), b.c_str()) < 0; });
    ++listGen; list = v; listDir = L"*"; listFam = fam; idx = 0; if (failed || _wcsicmp(path.c_str(), v[0].c_str())) open(v[0], true); folderReady();
}
wstring App::firstIn(const wstring& dir) {                // a folder opens with the kind of file it holds most of
    std::vector<wstring> best; for (int fam : {3, 1, 2}) { auto v = listFolder(dir, fam); if (v.size() > best.size()) best.swap(v); } return best.empty() ? L"" : best[0];
}
static Tag readTag(const wstring& p) {
    Tag t; DWORD at = GetFileAttributesW(p.c_str()); if (at == INVALID_FILE_ATTRIBUTES || (at & (FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_RECALL_ON_OPEN | FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS))) return t;      // reading a file that is only in the cloud would download it
    MediaDll* m = mediaDll(); OkTags* o = (OkTags*)calloc(1, sizeof(OkTags)); if (m && m->tags && o && m->tags(narrow(p).c_str(), o)) { t.title = fixCyrillic(widen(o->title)); t.artist = fixCyrillic(widen(o->artist)); t.dur = o->dur; }
    free(o); return t;
}
void App::loadTags() {                                    // names and lengths come in the background, the visible part first
    if (tagList == listGen || listBusy || ql || list.size() < 2) return; tagList = listGen; int G = ++tagGen; tags_.clear();
    std::vector<wstring> f = list; std::vector<char> have(f.size()); for (size_t i = 0; i < f.size(); i++) have[i] = tags.count(f[i]) > 0; tagFrom = std::max(0, idx - 4); HWND w = h;
    tags_.post([=, this]() mutable {
        size_t n = f.size(); TagMsg* m = new TagMsg; double t0 = nowSec();
        for (size_t left = n; left-- > 0;) {
            if (tagGen != G) break;
            size_t s = (size_t)clampv(tagFrom.load(), 0, (int)n - 1), i = n; for (size_t k = 0; k < n; k++) if (!have[(s + k) % n]) { i = (s + k) % n; break; }
            if (i == n) break;
            have[i] = 1; m->v.push_back({f[i], readTag(f[i])});
            if (m->v.size() >= 32 || nowSec() - t0 > .1) { PostMessageW(w, WM_TAGS, 0, (LPARAM)m); m = new TagMsg; t0 = nowSec(); }
        }
        PostMessageW(w, WM_TAGS, 1, (LPARAM)m);
    });
}
void App::gotTags(TagMsg* m) { for (auto& t : m->v) tags[t.first] = std::move(t.second); invalidate(); }
wstring App::trackTitle(const wstring& p, wstring* artist) {
    auto t = tags.find(p); bool now = p == path && md.loaded; if (artist) *artist = now && !md.artist.empty() ? md.artist : t != tags.end() ? t->second.artist : L"";
    if (now && !md.title.empty() && md.title != nameOf(p)) return md.title; return t != tags.end() && !t->second.title.empty() ? t->second.title : stem(p);
}
void App::drawList(RectF r, bool head) {
    int n = (int)list.size(); float rh = D(ROWH), y0 = r.y;
    if (head) {
        facets(r, D(28), 1, true);
        double sum = 0; bool all = true; for (auto& p : list) { auto t = tags.find(p); if (t == tags.end()) { all = false; break; } if (t->second.dur > 0) sum += t->second.dur; }
        wstring s = (idx >= 0 ? fmt(T(W_d_of_d), idx + 1, n) : L"") + (all && sum > 0 ? L"  ·  " + longTime(sum) : L"");
        float x = r.x + D(24), mw = r.w - D(60); tx.draw(listDir == L"*" ? T(W_chosen) : nameOf(listDir), x, r.y + D(30), D(19), ice, W_MED, 0, listDir == L"*" ? 0 : TF_NAME, mw); tx.draw(s, x, r.y + D(53), D(14), mist, W_REG, 0, TF_TNUM, mw); y0 += D(LHEAD);
    }
    RectF v = head ? RectF{r.x + D(10), y0, r.w - D(28), r.b() - y0 - D(LFOOT)} : RectF{r.x, y0, r.w, r.b() - y0}; v.h = std::max(1.f, floorf(v.h / rh)) * rh; plBox = there(head ? r : v); solid(v); if (!n) return;      // the heading moves the window like any title bar
    double most = std::max(0.0, (double)n * rh - v.h); if (v.h != plH) { plH = v.h; if (plFor >= 0) plFor = -2; }
    if (plFor != idx && idx >= 0) { double y = (double)idx * rh; bool first = plFor == -1; if (first) plY = 0; if (y < plY || y + rh > plY + v.h) plY = floor((y - v.h / 2 + rh / 2) / rh + .5) * rh; plY = clampv(plY, 0.0, most); if (first) plCur = plY; plFor = idx; }      // the current track stays in sight
    plY = clampv(plY, 0.0, most); if (fabs(plY - plCur) > .4) { plCur += (plY - plCur) * (1 - exp(-dt * 20.0)); live = true; } else plCur = plY;
    int a = std::max(0, (int)(plCur / rh)), b = std::min(n - 1, (int)((plCur + v.h) / rh)); tagFrom = a; bool in = v.has(mx, my), play = md.loaded && !md.paused && !md.eof; double now = nowSec(); bool moves = play && idx >= a && idx <= b && GetForegroundWindow() == h;
    float wide = n > 999 ? D(12) : 0, lw = std::max(2.f, 2.5f * S); g.clip(&v);
    for (int i = a; i <= b; i++) {
        RectF q = {v.x + D(4), roundf(v.y + (float)(i * (double)rh - plCur)), v.w - D(most > 0 ? 18 : 8), rh - D(2)}; bool cur = i == idx, ho = false, dn = false, c = in && click(ID_LIST + (uint32_t)i, q, &ho, &dn); const wstring& p = list[i]; Cut k = {D(9), 0, D(9), 0};
        if (cur) { g.grad(q, k, mix(facet, cob, ho ? .34f : .22f), mix(facet, cob, .08f).with(.75f), 1, 0); g.rect({q.x, q.y + D(9) * CUTH, lw, q.h - D(9) * CUTH}, sky); } else if (ho) g.box(q, k, facet.with(dn ? .95f : .7f));
        float nx = q.x + D(24) + wide / 2; if (cur && moves && !ho) tickAt(TK_SIGN, now + .066, RectF{nx - D(14), q.cy() - D(12), D(32), D(24)}.snap());
        if (ho) tx.drawIcon(cur && play ? I_PAUSE : I_PLAY, nx, q.cy(), D(20), ice);
        else if (cur) { float w = std::max(1.6f, 2 * S); for (int j = 0; j < 4; j++) { float hh = D(5) + D(11) * (play ? .5f + .5f * sinf((float)fmod(now * (5.1 + j * 1.3), 6.2831853) + j * 1.9f) : .1f); g.box({nx - D(9) + j * D(5), q.cy() + D(8) - hh, w, hh}, {}, mix(sky, ice, play ? hh / D(16) : 0), SLANT); } }
        else tx.draw(fmt(L"%d", i + 1), nx, q.cy(), D(14), dim, W_REG, .5f, TF_TNUM);
        auto t = tags.find(p); double d = cur && md.dur > 0 ? md.dur : t != tags.end() ? t->second.dur : -1; float x = q.x + D(48) + wide, xr = q.r() - D(14); if (d > 0) { wstring s = timeText(d); tx.draw(s, xr, q.cy(), D(14), mist, W_REG, 1, TF_TNUM); xr -= tx.width(s, D(14), W_REG, TF_TNUM) + D(12); }
        wstring ar, ti = trackTitle(p, &ar); bool two = !ar.empty(); tx.draw(ti, x, q.cy() - (two ? D(9) : 0), D(15), ice, cur ? W_MED : W_REG, 0, TF_NAME, xr - x); if (two) tx.draw(ar, x, q.cy() + D(10), D(14), mist, W_REG, 0, TF_NAME, xr - x);
        if (c) later.push_back([=, this] { double t = nowSec(); if (i != idx) { plClick = t; pick(i); } else if (t - plClick > .6) md.playPause(); });      // the second half of a double click must not pause the track
    }
    g.clip(nullptr);
    if (most > 0) {                                       // scroll bar, clear of the window edge that resizes
        float hh = std::max(D(30), v.h * v.h / (n * rh)), ty = v.y + (v.h - hh) * (float)(plCur / most); RectF z = {v.r() - D(13), v.y, D(13), v.h}; bool ho, dn; click(ID_PLBAR, z, &ho, &dn);
        if (active == ID_PLBAR) { if (evDown) plGrab = my >= ty && my <= ty + hh ? my - ty : hh / 2; plY = plCur = clampv((my - plGrab - v.y) / (v.h - hh) * most, 0.0, most); live = true; }
        float k = anim(ID_PLBAR, active == ID_PLBAR || ho ? 1.f : in ? .5f : 0, 14), w = D(2) + D(2) * std::max(0.f, k * 2 - 1); g.rect({v.r() - D(5) - w / 2, ty, w, hh}, mix(mist.with(.28f), sky, std::max(0.f, k * 2 - 1)));
    }
}

// ================================================================= equaliser
static const struct { Word name; float g[App::EQN]; } kEq[] = {{W_eq_flat, {0, 0, 0, 0, 0, 0}}, {W_eq_bass, {7, 4.5f, 1, 0, 0, 0}}, {W_eq_voice, {-4, -1, 2.5f, 4, 3, -1}}, {W_eq_rock, {5, 3, -1.5f, 0, 3, 4.5f}}, {W_eq_treble, {0, 0, 0, 1, 4, 7}}};
static float eqCurve(const float* v, float t) {            // monotone cubic through the points: smooth and without false bumps
    const int n = App::EQN; if (t <= 0) return v[0]; if (t >= n - 1) return v[n - 1];
    auto slope = [&](int i) { if (i <= 0 || i >= n - 1) return 0.f; float a = v[i] - v[i - 1], b = v[i + 1] - v[i]; return a * b <= 0 ? 0.f : 2 * a * b / (a + b); };
    int i = (int)t; float u = t - i, a = slope(i), b = slope(i + 1), u2 = u * u, u3 = u2 * u; return (2 * u3 - 3 * u2 + 1) * v[i] + (u3 - 2 * u2 + u) * a + (3 * u2 - 2 * u3) * v[i + 1] + (u3 - u2) * b;
}
void App::loadEq() { wstring s = regGetS(L"Eq"); int v[EQN] = {}; if (swscanf(s.c_str(), L"%d,%d,%d,%d,%d,%d", v, v + 1, v + 2, v + 3, v + 4, v + 5) == EQN) for (int i = 0; i < EQN; i++) eqG[i] = clampv(v[i] / 2.f, -EQMAX, EQMAX); eqOn = regGet(L"EqOn", 0) != 0; }
void App::setEq(bool save) {
    md.setEq(kind == K_AUDIO && eqOn, eqG, !save); invalidate(); if (!save) return; eqSaveT = 0;
    wstring s; for (int i = 0; i < EQN; i++) s += fmt(i ? L",%d" : L"%d", (int)lround(eqG[i] * 2)); regSetS(L"Eq", s); regSet(L"EqOn", eqOn);
}
bool App::musicWheel(float n, bool horiz) {                // over the playlist the wheel scrolls, over the equaliser it moves a band, elsewhere it is the volume
    if (kind != K_AUDIO) return false;
    if (plBox.w > 0 && plBox.has(mx, my)) { if (!horiz) { plY -= n * D(ROWH) * 3; plFor = idx; invalidate(); } return true; }
    int b = eqBand(mx, my); if (b < 0) return false; if (horiz) return true;
    if (eqAcc * n < 0) eqAcc = 0; eqAcc += n; int k = (int)(eqAcc * 2); if (!k) return true; eqAcc -= k / 2.f; eqG[b] = clampv(eqG[b] + k / 2.f, -EQMAX, EQMAX); eqOn = true; setEq(false); eqSaveT = nowSec() + .5; return true;
}
void App::changeVol(double v) {
    md.setVol(v); regSet(L"Volume", (int)lround(std::min(100.0, md.vol))); volT = nowSec(); invalidate();
    if (kind == K_VIDEO) toast(percent((int)lround(md.vol)), md.vol < 1 ? I_VOL0 : md.vol < 50 ? I_VOL1 : I_VOL2);
}
int App::eqBand(float x, float y) const { return eqBox.w > 0 && eqBox.has(x, y) ? clampv((int)((x - eqBox.x) / eqBox.w * EQN), 0, EQN - 1) : -1; }
void App::drawEq(RectF r) {
    const wchar_t* hz[EQN] = {L"60", L"170", L"450", T(W_hz_12), T(W_hz_35), T(W_hz_120)}; float a = anim(ID_EQ - 1, eqOn ? 1.f : .4f, 16);
    tx.draw(T(W_eq), r.x, r.y + D(16), D(21), ice, W_MED); if (toggle(ID_EQON, r.r() - D(52), r.y + D(16), eqOn, 1)) { eqOn = !eqOn; setEq(true); }
    // ready-made settings are tabs, a small horizon lies under the open one
    int sel = -1, np = (int)(sizeof kEq / sizeof *kEq); for (int i = 0; i < np; i++) { bool same = true; for (int k = 0; k < EQN; k++) if (fabsf(eqG[k] - kEq[i].g[k]) > .26f) same = false; if (same) sel = i; }
    float ch = D(38), tw = 0, ws[8], fs = D(15), y = r.b() - ch, lw = std::max(1.f, 2 * S); for (int i = 0; i < np; i++) tw += ws[i] = tx.width(T(kEq[i].name), fs, W_MED); float gap = clampv((r.w - tw) / np, D(8), D(56)), x = r.x + (r.w - tw - gap * np) / 2;
    g.rect({r.x, r.b() - std::max(1.f, roundf(S)), r.w, std::max(1.f, roundf(S))}, line);
    for (int i = 0; i < np; i++) {
        RectF q = {roundf(x), y, roundf(ws[i] + gap), ch}; bool ho, dn, c = click(ID_EQP + (uint32_t)i, q, &ho, &dn), on = sel == i && eqOn; float v = anim(ID_EQP + (uint32_t)i, on ? 1.f : 0, 20); x += ws[i] + gap;
        if (v > .01f) { RectF z = {q.x, q.y, q.w, q.h}; g.clip(&z); g.spot(q.cx(), q.b(), q.w * .5f, D(12), cob.with(.85f * v)); g.clip(nullptr); g.horizon({q.x, q.b() - lw, q.w, lw}, ice.with(v), sky.with(.8f * v)); }
        tx.draw(T(kEq[i].name), q.cx(), q.cy() - D(2), fs, on || ho ? ice : mist, on ? W_MED : W_REG, .5f); if (c) { for (int k = 0; k < EQN; k++) eqG[k] = kEq[i].g[k]; eqOn = true; setEq(true); }
    }
    // the curve; fins fill the space between it and the middle
    solid({r.x, y, r.w, ch}); RectF p = there(RectF{r.x, r.y + D(38), r.w, y - D(8) - (r.y + D(38))}.snap()), c = RectF{p.x, p.y + D(22), p.w, p.h - D(22) - D(30)}.snap(); turn(false); eqBox = p; solid(p);
    float mid = c.cy(), amp = c.h / 2 - D(6), cw1 = p.w / EQN; int band = -1; bool ho, dn; click(ID_EQ, p, &ho, &dn); bool drags = active == ID_EQ;
    if (drags) { if (evDown) eqHeld = eqBand(mx, my); if (eqHeld >= 0) { float v = clampv((mid - my) / amp * EQMAX, -EQMAX, EQMAX); v = fabsf(v) < .6f ? 0 : roundf(v * 2) / 2; if (v != eqG[eqHeld] || !eqOn) { eqG[eqHeld] = v; eqOn = true; setEq(false); } if (evUp) setEq(true); } band = eqHeld; } else if (ho) band = eqBand(mx, my);
    int w = (int)c.w, hh = (int)c.h; bool same = eqFill && eqFill.w == w && eqFill.h == hh && eqKey[EQN] == S; for (int i = 0; i < EQN && same; i++) same = eqKey[i] == eqG[i];
    if (!same && w > 8 && hh > 8) {
        std::copy(eqG, eqG + EQN, eqKey); eqKey[EQN] = S; std::vector<uint32_t> px((size_t)w * hh); float m = mid - c.y, half = 1.1f * S, st = w / roundf(w / (7 * S)), th = std::max(1.5f, 1.8f * S); std::vector<float> ys(w + 1); for (int i = 0; i <= w; i++) ys[i] = m - eqCurve(eqG, (float)i / w * EQN - .5f) / EQMAX * amp;
        auto put = [&](size_t o, Color col, float al) { uint32_t s = px[o], q = (uint32_t)clampv(al * 255 + .5f, 0.f, 255.f), inv = 255 - q; auto ch1 = [&](int sh, float f) { return std::min(255u, (uint32_t)(f * q + .5f) + ((s >> sh & 255) * inv + 127) / 255) << sh; }; px[o] = ch1(0, col.b) | ch1(8, col.g) | ch1(16, col.r) | std::min(255u, q + ((s >> 24) * inv + 127) / 255) << 24; };
        for (int i = 0; i < w; i++) {                      // column by column, only where there is something to draw
            float yy = (ys[i] + ys[i + 1]) / 2, k = 1 / sqrtf(1 + powf(ys[i + 1] - ys[i], 2)), far_ = 13 * S / k; auto row = [&](float y) { return clampv((int)floorf(y), 0, hh); };
            for (int j = row(std::min(yy, m) - 1), e = row(std::max(yy, m) + 2); j < e; j++) {
                float yj = j + .5f, u = (i + .5f) + (yj - m) * SLANT, fin = clampv(.5f - (fabsf(u - (floorf(u / st) + .5f) * st) - th / 2) * .92f, 0.f, 1.f), in = clampv((yy < m ? std::min(yj - yy, m - yj) : std::min(yy - yj, yj - m)) + .5f, 0.f, 1.f), l = std::min(1.f, fabsf(yj - m) / (amp * .8f));
                if (fin * in > .004f) put((size_t)j * w + i, l < .5f ? mix(cob, sky, l * 2) : mix(sky, ice, l * 2 - 1), fin * in * (.45f + .5f * l));
            }
            for (int j = row(yy - far_), e = row(yy + far_ + 1); j < e; j++) {
                float q = fabsf(j + .5f - yy) * k, ln = clampv(half + .5f - q, 0.f, 1.f), gl = expf(-q * q / (25 * S * S)) * .20f; if (gl > .004f) put((size_t)j * w + i, sky, gl); if (ln > .004f) put((size_t)j * w + i, mix(sky, ice, .45f), ln);
            }
        }
        eqFill = g.makeTexture(w, hh, DXGI_FORMAT_B8G8R8A8_UNORM, px.data(), w * 4);
    }
    g.rect({p.x, roundf(mid), p.w, std::max(1.f, roundf(S))}, rgb(0x8CB2F0, .28f)); if (eqFill) g.texture(eqFill, c, a, {}, true);
    for (int i = 0; i < EQN; i++) {
        float nx = p.x + cw1 * (i + .5f), ny = mid - eqG[i] / EQMAX * amp, k = anim(ID_EQ + 1 + (uint32_t)i, band == i ? (drags ? 1.f : .7f) : 0, 20); g.dot(nx, ny, D(16) + D(10) * k, sky.with((.34f + .1f * k) * a)); g.dot(nx, ny, D(8) + D(3) * k, mix(mist, white, (a - .4f) / .6f));
        tx.draw(hz[i], nx, p.b() - D(13), D(14), mist, W_REG, .5f, TF_TNUM); wstring s = eqG[i] == 0 ? L"0" : fmt(eqG[i] > 0 ? L"+%g" : L"−%g", fabsf(eqG[i])); s = decimal(s); if (k > .3f) s += T(W_db);
        bool below = eqG[i] < 0 ? ny + D(24) < p.b() - D(26) : ny - D(24) < p.y + D(6); tx.draw(s, nx, below ? ny + D(24) : ny - D(22), D(14), mix(mist, ice, k).with(.35f + .65f * a), k > .3f ? W_MED : W_REG, .5f, TF_TNUM);      // the number stays clear of the fins
    }
    turn(rtl());
}

// ================================================================= the player
void App::drawAudio() { backdrop(H() - D(W() >= D(WIDE) ? STRIP : STRIP2)); }
void App::drawNoCover(RectF v, float c, float light) {      // facets of glass that meet in one point, with a note
    float d = c * CUTH; Pt o = {v.x + v.w * .60f, v.y + v.h * .44f}, e[7] = {{v.x, v.y + d}, {v.x + c, v.y}, {v.r(), v.y}, {v.r(), v.b() - d}, {v.r() - c, v.b()}, {v.x, v.b()}, {v.x, v.y + d}}; static const float al[6] = {.62f, .34f, .13f, .40f, .20f, .46f}; g.box(v, {c, 0, c, 0}, well);
    for (int i = 0; i < 6; i++) { Pt m = {(e[i].x + e[i + 1].x) / 2, (e[i].y + e[i + 1].y) / 2}; g.quad(e[i], e[i + 1], o, o, cob.with(al[i]), cob.with(al[i] * .30f), m, o); }
    tx.drawIcon(I_COVER, v.cx(), v.cy(), v.w * .46f, mix(mist, ice, light));
}
void App::drawAudioUi() {
    bool many = ((list.size() > 1 && idx >= 0) || (listBusy && plWas)) && !ql, wide = W() >= D(WIDE); float pw = paneW(), PW = W() - pw, cx = roundf(PW / 2), yh = H() - D(wide ? STRIP : STRIP2), pad = D(wide ? 28 : 20); bool side = pw > 0, stack = listOpen() && !side; plBox = eqBox = {};
    float top = D(CAPH + 6), low = yh - D(44); bool eq = eqView && !ql && !failed, title = !failed && (eq ? low - top > D(390) : !stack); float tb = title ? D(78) : 0; drawHorizon(yh, 1, false);
    if (failed && !stack) drawFail(cx);
    else if (eq) { float ew = std::min(PW - D(48), D(540)), eh = std::min(low - tb - top - D(6), D(400)); drawEq(RectF{cx - ew / 2, top + D(6) + std::max(0.f, (low - tb - top - D(6) - eh) / 2), ew, eh}.snap()); }
    else if (stack) drawList({D(8), D(CAPH), PW - D(16), yh - D(38) - D(CAPH)}, false);
    else {
        float room = low - tb - top, c = clampv(std::min(PW - D(96), room - D(18)), D(90), D(480)), pl = an.count(ID_A_IN) ? an[ID_A_IN] : 0; RectF v = RectF{cx - c / 2, top + (room - c) / 2, c, c}.snap(); Cut k = {D(26), 0, D(26), 0};
        if (vidOk && vid.w > 0) { float q = std::min(v.w / vid.w, v.h / vid.h); v = RectF{cx - vid.w * q / 2, v.cy() - vid.h * q / 2, vid.w * q, vid.h * q}.snap(); }
        g.halo(v, D(12), D(34), cob.with(.10f + .26f * pl)); Cut o = {k.tl + D(4), 0, k.br + D(4), 0}; g.frame(v.grow(D(9)), o, std::max(1.f, 1.2f * S), mix(rgb(0x8CB2F0, .30f), sky.with(.75f), pl));      // a line around the cover, lit while the music plays
        if (vidOk) g.texture(vid, v, 1, k); else drawNoCover(v, k.tl, pl);
    }
    if (title) { wstring ar, ti = trackTitle(path, &ar); float w = PW - D(56), fs = D(wide ? 25 : 19); tx.draw(ti, cx, low - (ar.empty() ? D(30) : D(44)), fs, ice, W_MED, .5f, TF_NAME, w); if (!ar.empty()) tx.draw(ar, cx, low - D(13), D(16), mist, W_REG, .5f, TF_NAME, w); }
    if (side) {                                           // the pane is as tall as its tracks need
        float y = D(CAPH + 6), room = yh - D(44) - y - D(LHEAD + LFOOT); int rows = clampv((int)(room / D(ROWH)), 1, std::max(4, (int)list.size())); drawList({W() - pw, y, pw - D(20), rows * D(ROWH) + D(LHEAD + LFOOT)}, true);
    }
    // the strip under the horizon
    solid({0, yh, W(), H() - yh}); double dur = md.dur, pos = scrub && scrubT >= 0 ? scrubT : md.pos; bool hrs = dur >= 3600, can = md.loaded && !failed; float ty = yh + D(18);
    turn(false); if (can && dur > 0) { tx.draw(timeText(pos, hrs), pad, ty, D(14), ice, W_REG, 0, TF_TNUM); tx.draw(L"−" + timeText(std::max(0.0, floor(dur + .5) - floor(pos)), hrs), W() - pad, ty, D(14), mist, W_REG, 1, TF_TNUM); }
    float b = D(42), w = D(66), hh = D(48), mid = roundf(W() / 2), cy = yh + D(wide ? 53 : 56), far_ = wide ? D(33 + 8 + 42 + 24) : W() / 2 - pad - D(12); RectF p = {mid - w / 2, cy - hh / 2, w, hh};
    auto at = [&](float x) { return RectF{roundf(x - b / 2), roundf(cy - b / 2), b, b}; };
    if (playBtn(p, 1, can)) md.playPause();
    if (many) {
        if (iconBtn(ID_SKB, at(mid - D(33 + 8 + 21)), I_SKIPB, K(W_prev, L"PgUp"), 1, false, 24, !hasNext(-1))) later.push_back([this] { go(-1); });
        if (iconBtn(ID_SKF, at(mid + D(33 + 8 + 21)), I_SKIPF, K(W_next, L"PgDn"), 1, false, 24, !hasNext(1))) later.push_back([this] { go(1); });
        if (iconBtn(ID_SHUF, at(mid - far_), I_SHUF, T(W_shuffle), 1, shuffle)) toggleShuffle();
    }
    if (!ql && iconBtn(ID_LOOP, at(mid + (many || !wide ? far_ : D(33 + 8 + 21))), rep == 2 ? I_LOOP1 : I_LOOP, rep == 0 ? K(W_m_loop, L"L") : rep == 1 ? K(W_loop_all, L"L") : K(W_loop_one, L"L"), 1, rep != 0)) toggleLoop();
    turn(rtl()); if (!wide) cy = yh + D(112); float xr = W() - pad + D(9) - b / 2, xl = pad - D(9), from = wide ? xl : ql ? xl : xl + b + D(10), to = wide ? mid - far_ - D(26) : ql ? W() - xl : xr - b / 2 - D(10); if (!wide) to = std::min(to, from + D(320));
    if (!ql) {
        if (many) { if (iconBtn(ID_PL, at(xr), I_LIST, plOn ? K(W_playlist_hide, L"T") : K(W_playlist, L"T"), 1, plOn)) later.push_back([this] { toggleList(); }); }
        if (iconBtn(ID_EQV, at(wide ? xr - (many ? b : 0) : xl + b / 2), I_EQ, eqOn ? K(W_eq_on, L"E") : K(W_eq, L"E"), 1, eqView)) later.push_back([this] { toggleEqView(); }); if (eqOn && !eqView) g.dot(at(wide ? xr - (many ? b : 0) : xl + b / 2).r() - D(7), cy - D(13), D(5), sky);      // the dot: sound is being shaped
    }
    float room = to - from - D(38 + 4 + 15); bool num = room > D(110); if (num) room -= D(44); room = std::min(room, D(wide ? 150 : 210)); if (!wide && !ql) from += std::max(0.f, (to - from - D(38 + 4 + 15) - (num ? D(44) : 0) - room) / 2); drawVolume(from, cy, std::max(D(36), room), 1, num);
    turn(false); drawTimeline(pad, W() - 2 * pad, yh, 1); turn(rtl());
}
