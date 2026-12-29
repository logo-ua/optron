#pragma once
#include "gfx.h"
#include "../engine/engine.h"
#include <map>

typedef std::vector<std::pair<wstring, wstring>> InfoList;

struct MediaDll {                                     // picture half of optron-media.dll (the player half is in media.cpp)
    HMODULE h = nullptr;
    OkImg* (*image_load)(const uint8_t*, size_t, const char* ext, int page) = nullptr;
    void (*image_free)(OkImg*) = nullptr;
    OkAnim* (*anim_open)(const uint8_t*, size_t) = nullptr;
    OkImg* (*anim_next)(OkAnim*) = nullptr;
    void (*anim_close)(OkAnim*) = nullptr;
    const char* (*version)() = nullptr;
    int (*tags)(const char* path, OkTags*) = nullptr;
    OkImg* (*image_deep)(const uint8_t*, size_t, const char* ext, int page) = nullptr;      // for saving parts of pictures, see crop.cpp
    int (*tiff_crop)(const uint8_t*, size_t, int page, int x, int y, int w, int h, int orient, uint8_t** out, size_t* n, uint64_t* dir) = nullptr;
    void (*free)(void*) = nullptr;
};
MediaDll* mediaDll();                                 // loads on first use, null when missing

struct Frame { Bytes px; int w = 0, h = 0, delay = 0; bool alpha = false; };
class Anim {                                          // decodes ahead on its own thread
  public:
    static std::shared_ptr<Anim> open(std::shared_ptr<Bytes> data);
    ~Anim();
    bool next(Frame& f);                              // false when nothing is ready yet
    int frames = 0;
  private:
    std::shared_ptr<Bytes> data_; OkAnim* a_ = nullptr;
    std::vector<Frame> q_; std::mutex m_; HANDLE th_ = nullptr, ev_ = nullptr; std::atomic<bool> quit_{false};
    void run();
};

// How a frame can be cut out of a picture without loss: not at all; in the format of the file; as the JPEG photo inside a RAW file; as PNG from the decoded pixels
enum CropAs { CROP_NO, CROP_SAME, CROP_JPEG, CROP_PNG };

struct Picture {
    int w = 0, h = 0;                                 // after orientation
    bool alpha = false, light = false;                // light: mostly light artwork, wants a dark backdrop
    int page = 0, pages = 1;
    GTex tex;                                         // whole picture, or a reduced overview when it is huge
    float texScale = 1;                               // overview pixels per picture pixel
    std::shared_ptr<Bytes> px;                        // BGRA premultiplied; kept only for huge pictures
    std::map<uint32_t, GTex> tiles;
    std::shared_ptr<Anim> anim; Frame first;
    wstring format; InfoList info;
    size_t bytes = 0;
    CropAs crop = CROP_NO; bool deep = false;         // deep: more than 8 bits a channel, to be decoded once more for saving
    int orient = 1, gridW = 1, gridH = 1;             // how it is stored; a frame can begin only on this grid of stored pixels
    std::shared_ptr<Bytes> keep;                      // decoded pixels, when the caller asked for them (clipboard)
};
typedef std::shared_ptr<Picture> PicPtr;

struct LoadOpt { int page = 0; bool keepPixels = false; std::function<bool()> cancelled; };
PicPtr loadPicture(const wstring& path, Gfx* g, const LoadOpt& o);
PicPtr pictureFromMemory(const uint8_t* d, size_t n, const char* ext, Gfx* g, const LoadOpt& o);

// building blocks shared with other modules
struct Raw {                                          // straight from a decoder
    int w = 0, h = 0, stride = 0, fmt = OK_BGRX8;
    Bytes px, icc, exif;
    int orient = 1, page = 0, pages = 1, bits = 8, prim = 0, trc = 0;
    wstring format, camera, note;
    CropAs crop = CROP_NO; bool deep = false; int gridW = 1, gridH = 1;
};
bool decodeFile(const Bytes& d, const string& ext, int page, Raw& r);      // any picture, without colour management
bool bmpCuts(const uint8_t* d, size_t n);             // plain pixels, no packing
Bytes profileFor(int prim);                           // ICC profile for wide primaries given only by a number
bool decodePsd(const Bytes& d, Raw& r);
bool decodeWic(const uint8_t* d, size_t n, int page, Raw& r);
bool decodeJpeg(const uint8_t* d, size_t n, Raw& r);
bool toDisplay(Raw& r, Bytes& out, int& w, int& h, bool& alpha, wstring& profile);   // colour management, orientation, premultiply
struct ExifInfo { int orient = 1; wstring camera, lens, expo, date, gps; };
bool parseExif(const uint8_t* t, size_t n, ExifInfo& e);
bool shellThumb(const wstring& path, int size, Bytes& px, int& w, int& h, bool iconOk);
void downscale(const uint8_t* s, int sw, int sh, uint8_t* d, int dw, int dh);
