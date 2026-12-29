#include "media.h"
#include <mpv/client.h>
#include <mpv/render.h>
#include <mpv/render_d3d11.h>
#include <shlobj.h>

#define MPV_FUNCS(X) X(mpv_create) X(mpv_initialize) X(mpv_terminate_destroy) X(mpv_set_option_string) X(mpv_command_async) X(mpv_set_property_async) X(mpv_observe_property) X(mpv_get_property_async) X(mpv_wait_event) \
    X(mpv_set_wakeup_callback) X(mpv_error_string) X(mpv_request_log_messages) X(mpv_render_context_create) X(mpv_render_context_render) X(mpv_render_context_update) X(mpv_render_context_set_update_callback) X(mpv_render_context_report_swap) X(mpv_render_context_free)
namespace {
struct Mpv {
#define X(n) decltype(&::n) n = nullptr;
    MPV_FUNCS(X)
#undef X
    bool ok = false;
};
Mpv& M() {
    static Mpv m; static std::once_flag f;
    std::call_once(f, [] {
        MediaDll* d = mediaDll(); if (!d) return;
        bool all = true;
#define X(n) (FARPROC&)m.n = GetProcAddress(d->h, #n); if (!m.n) { olog("no " #n); all = false; }
        MPV_FUNCS(X)
#undef X
        m.ok = all;
    });
    return m;
}
enum { P_POS = 1, P_DUR, P_PAUSE, P_EOF, P_VOL, P_MUTE, P_SPEED, P_DW, P_DH, P_TRACKS, P_META, P_TITLE, P_VCODEC, P_ACODEC, P_HW, P_FPS, P_VBR, P_ABR, P_CACHE, P_CHAP, P_SEEKABLE, P_ROT };
enum { R_SEEK = 1000, R_LOAD };
const struct { int id; const char* n; mpv_format f; } g_props[] = {
    {P_POS, "time-pos", MPV_FORMAT_DOUBLE}, {P_DUR, "duration", MPV_FORMAT_DOUBLE}, {P_PAUSE, "pause", MPV_FORMAT_FLAG}, {P_EOF, "eof-reached", MPV_FORMAT_FLAG}, {P_VOL, "volume", MPV_FORMAT_DOUBLE}, {P_MUTE, "mute", MPV_FORMAT_FLAG}, {P_SPEED, "speed", MPV_FORMAT_DOUBLE},
    {P_DW, "dwidth", MPV_FORMAT_INT64}, {P_DH, "dheight", MPV_FORMAT_INT64}, {P_TRACKS, "track-list", MPV_FORMAT_NODE}, {P_META, "metadata", MPV_FORMAT_NODE}, {P_TITLE, "media-title", MPV_FORMAT_STRING}, {P_VCODEC, "video-codec", MPV_FORMAT_STRING}, {P_ACODEC, "audio-codec", MPV_FORMAT_STRING},
    {P_HW, "hwdec-current", MPV_FORMAT_STRING}, {P_FPS, "container-fps", MPV_FORMAT_DOUBLE}, {P_VBR, "video-bitrate", MPV_FORMAT_DOUBLE}, {P_ABR, "audio-bitrate", MPV_FORMAT_DOUBLE}, {P_CACHE, "paused-for-cache", MPV_FORMAT_FLAG}, {P_CHAP, "chapter-list", MPV_FORMAT_NODE}, {P_SEEKABLE, "seekable", MPV_FORMAT_FLAG}, {P_ROT, "video-out-params/rotate", MPV_FORMAT_INT64}};
wstring nodeStr(const mpv_node* n) { return n && n->format == MPV_FORMAT_STRING ? fixCyrillic(widen(n->u.string)) : L""; }
const mpv_node* key(const mpv_node* n, const char* k) { if (n->format != MPV_FORMAT_NODE_MAP) return nullptr; for (int i = 0; i < n->u.list->num; i++) if (!strcmp(n->u.list->keys[i], k)) return &n->u.list->values[i]; return nullptr; }
const mpv_node* keyI(const mpv_node* n, const char* k) { if (n->format != MPV_FORMAT_NODE_MAP) return nullptr; for (int i = 0; i < n->u.list->num; i++) if (!_stricmp(n->u.list->keys[i], k)) return &n->u.list->values[i]; return nullptr; }
int64_t nodeInt(const mpv_node* n) { return !n ? 0 : n->format == MPV_FORMAT_INT64 ? n->u.int64 : n->format == MPV_FORMAT_DOUBLE ? (int64_t)n->u.double_ : n->format == MPV_FORMAT_FLAG ? n->u.flag : 0; }
wstring dataDir() { wchar_t* p = nullptr; wstring r; if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &p))) r = wstring(p) + L"\\Optron"; CoTaskMemFree(p); return r; }
}   // namespace

bool Media::available() { return M().ok; }

bool Media::create(Gfx* g, HWND h, UINT me, UINT mf) {
    if (m_) return true;
    auto& L = M(); if (!L.ok) return false;
    g_ = g; hwnd_ = h; me_ = me; mf_ = mf;
    m_ = L.mpv_create(); if (!m_) return false;
    wstring dd = dataDir(); CreateDirectoryW(dd.c_str(), nullptr); string dir = narrow(dd);
    string cache = dir + "\\shaders", later = dir + "\\resume";
    // a film speaks the language of the program when it can; in English, that is without a choice, it speaks as it was made
    static const char *kSubs[LA_COUNT] = {"en,eng", "uk,ukr,ua,en", "ru,rus,en", "ro,rum,ron,en", "he,heb,iw,en"}, *kSound[LA_COUNT] = {"", "uk,ukr,ua", "ru,rus", "ro,rum,ron", "he,heb,iw"};
    const char* opt[][2] = {
        {"vo", "libmpv"}, {"hwdec", "auto-safe"}, {"config", "no"}, {"terminal", "no"}, {"load-scripts", "no"}, {"input-default-bindings", "no"}, {"input-vo-keyboard", "no"}, {"input-media-keys", "no"},
        {"osd-level", "0"}, {"osd-bar", "no"}, {"idle", "yes"}, {"keep-open", "yes"}, {"prefetch-playlist", "yes"}, {"image-display-duration", "inf"}, {"sub-auto", "fuzzy"}, {"audio-file-auto", "exact"}, {"cover-art-auto", "fuzzy"},
        {"slang", kSubs[gLang]}, {"alang", kSound[gLang]}, {"sub-codepage", "auto"}, {"volume-max", "150"}, {"audio-client-name", "OPTRON"},
        {"deinterlace", "auto"}, {"demuxer-max-bytes", "64MiB"}, {"demuxer-max-back-bytes", "24MiB"}, {"scale", "bicubic_fast"}, {"cscale", "bilinear"}, {"dscale", "mitchell"}, {"sigmoid-upscaling", "no"}, {"linear-downscaling", "no"}, {"hdr-compute-peak", "no"},
        {"background-color", "#000000"}, {"sub-font", "Segoe UI Semibold"}, {"sub-font-size", "42"}, {"sub-border-size", "2.2"}, {"sub-shadow-offset", "0"}, {"sub-margin-y", "34"},
        {"gpu-shader-cache", "yes"}, {"gpu-shader-cache-dir", cache.c_str()}, {"watch-later-dir", later.c_str()}, {"watch-later-options", "start,aid,sid"}, {"resume-playback", "yes"}, {"audio-display", "embedded-first"}, {"force-seekable", "no"}};
    for (auto& o : opt) { int e = L.mpv_set_option_string(m_, o[0], o[1]); if (e < 0) olog("mpv option %s=%s: %s", o[0], o[1], L.mpv_error_string(e)); }
    wchar_t lg[8]; if (GetEnvironmentVariableW(L"OPTRON_LOG", lg, 8)) L.mpv_request_log_messages(m_, "v"); else L.mpv_request_log_messages(m_, "error");
    wchar_t ho[32]; if (GetEnvironmentVariableW(L"OPTRON_HWDEC", ho, 32)) L.mpv_set_option_string(m_, "hwdec", narrow(ho).c_str());
    wchar_t ao[32]; if (GetEnvironmentVariableW(L"OPTRON_AO", ao, 32)) L.mpv_set_option_string(m_, "ao", narrow(ao).c_str());
    if (L.mpv_initialize(m_) < 0) { L.mpv_terminate_destroy(m_); m_ = nullptr; return false; }
    int adv = 1; mpv_d3d11_init_params ip = {g->dev.Get()};
    mpv_render_param rp[] = {{MPV_RENDER_PARAM_API_TYPE, (void*)MPV_RENDER_API_TYPE_D3D11}, {MPV_RENDER_PARAM_D3D11_INIT_PARAMS, &ip}, {MPV_RENDER_PARAM_ADVANCED_CONTROL, &adv}, {MPV_RENDER_PARAM_INVALID, nullptr}};
    int e = L.mpv_render_context_create(&r_, m_, rp);
    if (e < 0) { olog("render context: %s", L.mpv_error_string(e)); r_ = nullptr; }
    else L.mpv_render_context_set_update_callback(r_, [](void* p) { Media* t = (Media*)p; if (!t->pf_.exchange(true)) PostMessageW(t->hwnd_, t->mf_, 0, 0); }, this);
    L.mpv_set_wakeup_callback(m_, [](void* p) { Media* t = (Media*)p; if (!t->pe_.exchange(true)) PostMessageW(t->hwnd_, t->me_, 0, 0); }, this);
    for (auto& o : g_props) L.mpv_observe_property(m_, o.id, o.n, o.f);
    af_.clear(); afLive_ = false; sent_.clear(); ids_.clear(); loads_ = 0; next_.clear(); return true;
}
void Media::destroy() {
    if (!m_) return;
    auto& L = M();
    L.mpv_set_wakeup_callback(m_, nullptr, nullptr);
    if (r_) { L.mpv_render_context_set_update_callback(r_, nullptr, nullptr); L.mpv_render_context_free(r_); r_ = nullptr; }
    L.mpv_terminate_destroy(m_); m_ = nullptr; loaded = false;
}
// Values that are the same in the next file (size, length, artist) produce no change event, so they are asked for explicitly.
void Media::ask(bool all) { if (m_) for (auto& o : g_props) if (all || o.id == P_DW || o.id == P_DH || o.id == P_ROT) M().mpv_get_property_async(m_, o.id, o.n, o.f); }
void Media::cmd(std::initializer_list<const char*> a, uint64_t id) { if (!m_) return; std::vector<const char*> v(a); v.push_back(nullptr); M().mpv_command_async(m_, id, v.data()); }
void Media::set(const char* n, const char* v) { if (m_) M().mpv_set_property_async(m_, 0, n, MPV_FORMAT_STRING, &v); }

void Media::reset() {
    loaded = eof = seeking = stalled = false; pos = dur = 0; vw = vh = dw_ = dh_ = rot_ = 0; tracks.clear(); title = artist = album = year = L""; error = L""; chapters.clear(); fps = vbr = abr = 0; seekBusy_ = false; seekNext_ = -1; vcodec = acodec = hw = L"";
}
void Media::load(const wstring& path, bool startPaused) {
    reset(); if (!m_) return; paused = startPaused; next_.clear(); set("pause", startPaused ? "yes" : "no"); loads_++; sent_.push_back({path, false}); cmd({"loadfile", narrow(path).c_str(), "replace"}, R_LOAD);
}
void Media::queue(const wstring& path) {
    if (!m_ || path == next_) return; next_ = path; cmd({"playlist-clear"}); if (!path.empty()) { sent_.push_back({path, true}); cmd({"loadfile", narrow(path).c_str(), "append", "-1", "resume-playback=no"}, R_LOAD); }
}
void Media::stop() { cmd({"stop"}); loaded = false; vw = vh = 0; tracks.clear(); next_.clear(); }

unsigned Media::pump() {
    unsigned f = 0; pe_ = false;
    if (!m_) return 0;
    auto& L = M();
    for (;;) {
        mpv_event* e = L.mpv_wait_event(m_, 0);
        if (e->event_id == MPV_EVENT_NONE) break;
        switch (e->event_id) {
        case MPV_EVENT_LOG_MESSAGE: { auto* l = (mpv_event_log_message*)e->data; olog("mpv %s: %s: %.*s", l->level, l->prefix, (int)strcspn(l->text, "\n"), l->text); break; }
        case MPV_EVENT_START_FILE: {                           // events of a file that is already being replaced are of no interest
            if (loads_ > 0 || !e->data) break; auto i = ids_.find(((mpv_event_start_file*)e->data)->playlist_entry_id); if (i == ids_.end()) break; Sent s = i->second; ids_.clear();
            if (s.queued) { reset(); playing = s.path; next_.clear(); f = ME_NEXT; } break; }
        case MPV_EVENT_FILE_LOADED: if (loads_ > 0) break; loaded = true; vw = vh = dw_ = dh_ = rot_ = 0; f |= ME_LOADED; ask(true); break;
        case MPV_EVENT_VIDEO_RECONFIG: ask(false); break;
        case MPV_EVENT_PLAYBACK_RESTART: seeking = false; f |= ME_RESTART; break;
        case MPV_EVENT_END_FILE: { auto* n = (mpv_event_end_file*)e->data; if (loads_ > 0) break; if (n->reason == MPV_END_FILE_REASON_ERROR) { error = widen(L.mpv_error_string(n->error)); f |= ME_ERROR; } else if (n->reason == MPV_END_FILE_REASON_EOF) f |= ME_ENDED; break; }
        case MPV_EVENT_COMMAND_REPLY: if (e->reply_userdata == R_SEEK) { seekBusy_ = false; if (seekNext_ >= 0) { double t = seekNext_; seekNext_ = -1; doSeek(t, seekExact_); } }
            else if (e->reply_userdata == R_LOAD && !sent_.empty()) { Sent s = sent_.front(); sent_.erase(sent_.begin()); if (!s.queued) loads_--; if (e->error >= 0 && e->data) if (auto* n = key(&((mpv_event_command*)e->data)->result, "playlist_entry_id")) ids_[nodeInt(n)] = s; }
            break;
        case MPV_EVENT_GET_PROPERTY_REPLY: case MPV_EVENT_PROPERTY_CHANGE: {
            static mpv_event_property nil = {}; auto* p = e->error < 0 || !e->data ? &nil : (mpv_event_property*)e->data; int id = (int)e->reply_userdata; bool none = p->format == MPV_FORMAT_NONE;
            double d = none ? 0 : p->format == MPV_FORMAT_DOUBLE ? *(double*)p->data : 0; bool b = !none && p->format == MPV_FORMAT_FLAG && *(int*)p->data; int64_t i = !none && p->format == MPV_FORMAT_INT64 ? *(int64_t*)p->data : 0;
            wstring s = !none && p->format == MPV_FORMAT_STRING ? widen(*(char**)p->data) : L"";
            switch (id) {
            case P_POS: if (!none) pos = d; break;
            case P_DUR: dur = d; f |= ME_STATE; break;
            case P_PAUSE: paused = b; f |= ME_STATE; break;
            case P_EOF: if (b && !eof) f |= ME_EOF; eof = b; f |= ME_STATE; break;
            case P_VOL: vol = d; f |= ME_STATE; break; case P_MUTE: mute = b; f |= ME_STATE; break; case P_SPEED: speed = none ? 1 : d; f |= ME_STATE; break;
            case P_DW: dw_ = (int)i; f |= ME_SIZE; break; case P_DH: dh_ = (int)i; f |= ME_SIZE; break; case P_ROT: rot_ = (int)i; f |= ME_SIZE; break;
            case P_TITLE: title = fixCyrillic(s); f |= ME_STATE; break;
            case P_VCODEC: vcodec = s; break; case P_ACODEC: acodec = s; break; case P_HW: hw = s; break; case P_FPS: fps = d; break; case P_VBR: vbr = d; break; case P_ABR: abr = d; break;
            case P_CACHE: stalled = b; f |= ME_STATE; break; case P_SEEKABLE: seekable = none || b; break;
            case P_META: artist = album = year = L""; if (!none) { auto* n = (mpv_node*)p->data; artist = nodeStr(keyI(n, "artist")); if (artist.empty()) artist = nodeStr(keyI(n, "album_artist")); album = nodeStr(keyI(n, "album")); year = nodeStr(keyI(n, "date")).substr(0, 4); } f |= ME_STATE; break;
            case P_CHAP: chapters.clear(); if (!none) { auto* n = (mpv_node*)p->data; if (n->format == MPV_FORMAT_NODE_ARRAY) for (int k = 0; k < n->u.list->num; k++) if (auto* t = key(&n->u.list->values[k], "time")) if (t->format == MPV_FORMAT_DOUBLE) chapters.push_back(t->u.double_); } break;
            case P_TRACKS: {
                tracks.clear(); f |= ME_TRACKS;
                if (none) break;
                auto* n = (mpv_node*)p->data; if (n->format != MPV_FORMAT_NODE_ARRAY) break;
                for (int k = 0; k < n->u.list->num; k++) {
                    auto* q = &n->u.list->values[k]; Track t; t.id = (int)nodeInt(key(q, "id")); wstring ty = nodeStr(key(q, "type")); t.type = ty == L"video" ? 'v' : ty == L"audio" ? 'a' : 's';
                    t.title = nodeStr(key(q, "title")); t.lang = nodeStr(key(q, "lang")); t.codec = nodeStr(key(q, "codec")); t.selected = nodeInt(key(q, "selected")) != 0; t.external = nodeInt(key(q, "external")) != 0; t.art = nodeInt(key(q, "albumart")) != 0 || nodeInt(key(q, "image")) != 0;
                    t.w = (int)nodeInt(key(q, "demux-w")); t.h = (int)nodeInt(key(q, "demux-h")); t.ch = (int)nodeInt(key(q, "demux-channel-count")); t.rate = (int)nodeInt(key(q, "demux-samplerate")); if (auto* z = key(q, "demux-fps")) if (z->format == MPV_FORMAT_DOUBLE) t.fps = z->u.double_;
                    tracks.push_back(t);
                }
                break; }
            }
            break; }
        default: break;
        }
    }
    if (f & ME_SIZE) { bool turn = rot_ % 180 == 90; vw = turn ? dh_ : dw_; vh = turn ? dw_ : dh_; }      // phones store upright video lying on its side
    return f;
}
bool Media::frameReady() { pf_ = false; return r_ && (M().mpv_render_context_update(r_) & MPV_RENDER_UPDATE_FRAME); }
bool Media::render(const RTex& t) {
    if (!r_ || !t.tex) return false;
    g_->ctx->ClearState();
    mpv_d3d11_fbo fb = {t.tex.Get()}; int block = 0;
    mpv_render_param p[] = {{MPV_RENDER_PARAM_D3D11_FBO, &fb}, {MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME, &block}, {MPV_RENDER_PARAM_INVALID, nullptr}};
    int e = M().mpv_render_context_render(r_, p);
    M().mpv_render_context_report_swap(r_);
    if (e < 0) olog("render: %s", M().mpv_error_string(e));
    return e >= 0;
}
void Media::skip() {
    int one = 1, block = 0; mpv_render_param p[] = {{MPV_RENDER_PARAM_SKIP_RENDERING, &one}, {MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME, &block}, {MPV_RENDER_PARAM_INVALID, nullptr}};
    if (r_) { M().mpv_render_context_render(r_, p); M().mpv_render_context_report_swap(r_); }
}
const Track* Media::sel(char ty) const { for (auto& t : tracks) if (t.type == ty && t.selected) return &t; return nullptr; }
bool Media::hasVideo() const { for (auto& t : tracks) if (t.type == 'v' && !t.art) return true; return false; }
bool Media::hasArt() const { for (auto& t : tracks) if (t.type == 'v' && t.art) return true; return false; }
void Media::setPause(bool p) { if (!p && eof) seekTo(0, true); set("pause", p ? "yes" : "no"); paused = p; }
void Media::playPause() { setPause(!(paused || eof) ? true : false); }
void Media::doSeek(double t, bool ex) {
    seekBusy_ = true; seeking = true; char b[64]; snprintf(b, sizeof b, "%.3f", t); for (char* c = b; *c; c++) if (*c == ',') *c = '.';
    cmd({"seek", b, ex ? "absolute+exact" : "absolute+keyframes"}, R_SEEK);
}
void Media::seekTo(double t, bool ex) {
    if (!m_ || !loaded) return;
    t = clampv(t, 0.0, std::max(0.0, dur > 0 ? dur - 0.05 : t)); pos = t; eof = false;
    if (seekBusy_) { seekNext_ = t; seekExact_ = ex; return; }
    doSeek(t, ex);
}
void Media::seekBy(double d) { seekTo(pos + d, true); }
void Media::setVol(double v) { vol = clampv(v, 0.0, 150.0); set("volume", narrow(fmt(L"%d", (int)lround(vol))).c_str()); if (mute && v > 0) setMute(false); }
void Media::setMute(bool m) { mute = m; set("mute", m ? "yes" : "no"); }
void Media::setSpeed(double s) { speed = clampv(s, 0.25, 4.0); char b[32]; snprintf(b, 32, "%d.%02d", (int)speed, (int)lround(speed * 100) % 100); set("speed", b); }
void Media::setTrack(char ty, int id) { char b[16]; snprintf(b, 16, "%d", id); set(ty == 'a' ? "aid" : ty == 's' ? "sid" : "vid", id ? b : "no"); }
void Media::addSub(const wstring& p) { cmd({"sub-add", narrow(p).c_str(), "select"}); }
void Media::step(int d) { cmd({d > 0 ? "frame-step" : "frame-back-step"}); paused = true; }
void Media::saveFrame(const wstring& p) { cmd({"screenshot-to-file", narrow(p).c_str(), "video"}); }
void Media::saveResume() { double lim = hasVideo() ? 600 : 1200; if (loaded && dur > lim) { if (pos > 30 && pos < dur * 0.95) cmd({"write-watch-later-config"}); else cmd({"delete-watch-later-config"}); } }      // films and audiobooks, not songs
void Media::subPos(int p) { set("sub-pos", narrow(fmt(L"%d", p)).c_str()); }
void Media::setLoop(bool on) { set("loop-file", on ? "inf" : "no"); }
// Equaliser: six filters 1.5 octaves apart. Neighbours overlap, so the wanted levels are first turned into filter gains by the
// inverse of that overlap; the sound then follows the drawn curve to within half a decibel. Half of the highest boost is taken
// off in advance and a limiter catches the rest, so loud recordings neither clip nor become much quieter.
void Media::setEq(bool on, const float* g, bool live) {
    static const double inv[6][6] = {{1.126, -.242, .025, -.002, 0, 0}, {-.214, 1.108, -.266, .027, -.002, 0}, {.047, -.271, 1.125, -.260, .021, -.002}, {-.004, .027, -.260, 1.100, -.207, .026}, {0, -.002, .021, -.206, 1.058, -.209}, {0, 0, -.001, .008, -.101, 1.077}};
    static const int hz[6] = {115, 170, 450, 1200, 3500, 5500};      // in recordings with a low sampling rate the top filters rest
    static const char *const name[6] = {"lowshelf@b0", "equalizer@b1", "equalizer@b2", "equalizer@b3", "equalizer@b4", "highshelf@b5"}, *const shape[6] = {"f=115:t=s:w=1", "f=170:t=q:w=0.8", "f=450:t=q:w=0.8", "f=1200:t=q:w=0.8", "f=3500:t=q:w=0.8", "f=5500:t=s:w=0.8"};
    auto num = [](double v) { int c = (int)lround(v * 100); char b[24]; snprintf(b, sizeof b, "%s%d.%02d", c < 0 ? "-" : "", abs(c) / 100, abs(c) % 100); return string(b); };
    bool flat = true; for (int i = 0; i < 6; i++) if (g[i] != 0) flat = false; if (flat && !(live && !af_.empty())) on = false;      // nothing to change: the sound passes untouched
    string s, f[6], pre; double top = 0; for (int i = 0; i < 6; i++) { double v = 0; for (int k = 0; k < 6; k++) v += inv[i][k] * g[k]; f[i] = num(v); top = std::max(top, (double)g[i]); } pre = num(-std::min(top / 2, 6.0)) + "dB";
    if (on) { s = "@eq:lavfi=[aformat=sample_fmts=dblp,volume@pre=" + pre; for (int i = 0; i < 6; i++) s += string(",") + name[i] + "=" + shape[i] + ":g=" + f[i]; s += ",alimiter=limit=0.98:attack=5:release=60:level=0:latency=1]"; }
    if (live && on && !af_.empty()) { cmd({"af-command", "eq", "volume", pre.c_str(), "volume@pre"}); const Track* a = sel('a'); int rate = a ? a->rate : 0; for (int i = 0; i < 6; i++) if (!rate || rate > 2 * hz[i]) cmd({"af-command", "eq", "gain", f[i].c_str(), name[i]}); af_ = s; afLive_ = true; return; }
    if (s != af_ || afLive_) { af_ = s; afLive_ = false; set("af", s.c_str()); }
}

InfoList Media::info() const {
    InfoList r; const Track *v = sel('v'), *a = sel('a');
    auto up = [](wstring s) { CharUpperBuffW(&s[0], (DWORD)s.size()); return s; };
    if (dur > 0) r.push_back({T(W_duration), timeText(dur)});
    if (v && !v->art) {
        r.push_back({T(W_dims), ltr(fmt(L"%d × %d", vw ? vw : v->w, vh ? vh : v->h))});
        wstring f = fps > 0 ? decimal(fmt(T(W_fps), fps)) : L"";
        r.push_back({T(W_video), up(v->codec.empty() ? vcodec : v->codec) + f});
        if (vbr > 1000) r.push_back({T(W_bitrate), decimal(fmt(T(W_mbps), vbr / 1e6))});
        r.push_back({T(W_decoding), hw.empty() || hw == L"no" ? T(W_by_cpu) : T(W_by_gpu)});
    }
    if (a) {
        wstring s = up(a->codec.empty() ? acodec : a->codec); if (a->ch) s += a->ch == 1 ? T(W_mono) : a->ch == 2 ? T(W_stereo) : a->ch == 6 ? L"  ·  5.1" : a->ch == 8 ? L"  ·  7.1" : fmt(T(W_channels), a->ch);
        if (a->rate) s += decimal(fmt(T(W_khz), a->rate / 1000.0));
        r.push_back({T(W_f_audio), s}); if (!(v && !v->art) && abr > 1000) r.push_back({T(W_bitrate), fmt(T(W_kbps), (int)lround(abr / 1000))});
    }
    if (!album.empty()) r.push_back({T(W_album), album}); if (!year.empty()) r.push_back({T(W_year), year});
    return r;
}
