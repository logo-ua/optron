// Titles, artists and lengths for the playlist. Only container headers are read, nothing is decoded.
#include "engine.h"
#include <string.h>
#include <string>
extern "C" {
#include <libavformat/avformat.h>
}
extern "C" __declspec(dllexport) int ok_tags(const char* path, OkTags* t) {
    memset(t, 0, sizeof *t); t->dur = -1;
    AVFormatContext* c = avformat_alloc_context(); if (!c) return 0;
    c->probesize = 1 << 19; c->max_analyze_duration = AV_TIME_BASE / 2;
    if (avformat_open_input(&c, ("file:" + std::string(path)).c_str(), nullptr, nullptr) < 0) return 0;      // frees the context itself
    auto length = [&] { if (c->duration != AV_NOPTS_VALUE && c->duration > 0) return (double)c->duration / AV_TIME_BASE; for (unsigned i = 0; i < c->nb_streams; i++) { AVStream* s = c->streams[i]; if (s->codecpar->codec_type == AVMEDIA_TYPE_AUDIO && s->duration != AV_NOPTS_VALUE && s->duration > 0) return s->duration * av_q2d(s->time_base); } return -1.0; };
    t->dur = length(); if (t->dur < 0) { avformat_find_stream_info(c, nullptr); t->dur = length(); }           // some files state no length, it follows from the bit rate
    auto get = [&](std::initializer_list<const char*> keys, char* o, size_t n) {
        for (const char* k : keys) { AVDictionaryEntry* e = av_dict_get(c->metadata, k, nullptr, 0); for (unsigned i = 0; !e && i < c->nb_streams; i++) if (c->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) e = av_dict_get(c->streams[i]->metadata, k, nullptr, 0); if (e && e->value[0]) { strncpy(o, e->value, n - 1); return; } }
    };
    get({"title"}, t->title, sizeof t->title); get({"artist", "album_artist", "performer", "composer"}, t->artist, sizeof t->artist);
    avformat_close_input(&c); return 1;
}
