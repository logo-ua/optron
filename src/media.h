#pragma once
#include "image.h"

struct Track { int id = 0; char type = 'v'; wstring title, lang, codec; bool selected = false, external = false, art = false; int w = 0, h = 0, ch = 0, rate = 0; double fps = 0; };
struct mpv_handle; struct mpv_render_context;

class Media {
  public:
    static bool available();
    bool create(Gfx* g, HWND h, UINT msgEvent, UINT msgFrame);
    void destroy();
    bool alive() const { return m_ != nullptr; }
    void load(const wstring& path, bool paused = false);
    void queue(const wstring& path);                  // follows the current file without a pause; empty: nothing follows
    bool queued() const { return !next_.empty(); }
    wstring playing;                                  // the queued file that has just started (ME_NEXT)
    void stop();
    unsigned pump();                                  // drains events, returns ME_* bits
    enum { ME_LOADED = 1, ME_ENDED = 2, ME_ERROR = 4, ME_SIZE = 8, ME_STATE = 16, ME_TRACKS = 32, ME_EOF = 64, ME_RESTART = 128, ME_NEXT = 256 };
    bool frameReady();                                // a new picture is waiting
    bool render(const RTex& t);                             // draw the current picture into t
    void skip();                                      // consume a frame without drawing (minimised window)

    // state mirrored from the player
    double pos = 0, dur = 0, vol = 100, speed = 1, fps = 0, vbr = 0, abr = 0;
    bool paused = false, eof = false, loaded = false, seeking = false, mute = false, stalled = false, seekable = true;
    int vw = 0, vh = 0;                               // display size of the picture, 0 = none
    std::vector<Track> tracks;
    wstring title, artist, album, year, vcodec, acodec, hw, subText;
    std::vector<double> chapters;
    wstring error;

    bool hasVideo() const;                            // moving picture, not cover art
    bool hasArt() const;
    const Track* sel(char type) const;
    void playPause(); void setPause(bool p);
    void seekTo(double t, bool exact); void seekBy(double d);
    void setVol(double v); void setMute(bool m); void setSpeed(double s);
    void setTrack(char type, int id);                 // id 0 = off
    void addSub(const wstring& path);
    void step(int dir);
    void saveFrame(const wstring& path);
    void saveResume();
    void setLoop(bool on);
    void setEq(bool on, const float* gain, bool live);   // six gains in dB; live: while a band is being dragged
    void subPos(int percent);
    InfoList info() const;
  private:
    mpv_handle* m_ = nullptr; mpv_render_context* r_ = nullptr; Gfx* g_ = nullptr;
    int dw_ = 0, dh_ = 0, rot_ = 0; HWND hwnd_ = nullptr; UINT me_ = 0, mf_ = 0; std::atomic<bool> pe_{false}, pf_{false}; bool seekBusy_ = false; double seekNext_ = -1; bool seekExact_ = false;
    struct Sent { wstring path; bool queued; }; std::vector<Sent> sent_; std::map<int64_t, Sent> ids_; int loads_ = 0; wstring next_;      // files handed to the player
    void reset();
    string af_; bool afLive_ = false;                 // filter string, and whether the running filters are ahead of it
    void ask(bool all);
    void cmd(std::initializer_list<const char*> a, uint64_t id = 0);
    void set(const char* name, const char* v);
    void doSeek(double t, bool exact);
};

class Session {                                           // smtc.cpp: media keys, the volume flyout and the lock screen
  public:
    Session(); ~Session();
    void update(HWND h, UINT msg, bool playing, bool video, bool prev, bool next, const wstring& title, const wstring& artist);
    void close();
  private:
    struct Impl; std::unique_ptr<Impl> p_; bool dead_ = false; wstring key_;
};
