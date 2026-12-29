#pragma once
#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <objbase.h>
#include <shellapi.h>
#include <wrl/client.h>
#include <stdint.h>
#include <math.h>
#include <string.h>
#include <algorithm>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include <atomic>

using Microsoft::WRL::ComPtr;
using std::wstring;
using std::string;
typedef std::vector<uint8_t> Bytes;
#include "lang.h"

struct RectF {
    float x = 0, y = 0, w = 0, h = 0;
    float r() const { return x + w; }
    float b() const { return y + h; }
    float cx() const { return x + w * 0.5f; }
    float cy() const { return y + h * 0.5f; }
    bool has(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    RectF grow(float d) const { return {x - d, y - d, w + 2 * d, h + 2 * d}; }
    RectF snap() const { float a = roundf(x), c = roundf(y); return {a, c, roundf(x + w) - a, roundf(y + h) - c}; }
};
struct Color {
    float r = 0, g = 0, b = 0, a = 1;
    Color with(float k) const { return {r, g, b, a * k}; }
};
inline Color rgb(uint32_t v, float a = 1) { return {((v >> 16) & 255) / 255.f, ((v >> 8) & 255) / 255.f, (v & 255) / 255.f, a}; }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline Color mix(Color a, Color b, float t) { return {lerpf(a.r, b.r, t), lerpf(a.g, b.g, t), lerpf(a.b, b.b, t), lerpf(a.a, b.a, t)}; }
template <class T> inline T clampv(T v, T a, T b) { return v < a ? a : (v > b ? b : v); }
inline float ease(float t) { t = clampv(t, 0.f, 1.f); return t * t * (3 - 2 * t); }
inline float easeOut(float t) { t = 1 - clampv(t, 0.f, 1.f); return 1 - t * t * t; }

// ---- time
inline double nowSec() {
    static LARGE_INTEGER f = [] { LARGE_INTEGER q; QueryPerformanceFrequency(&q); return q; }();
    LARGE_INTEGER c; QueryPerformanceCounter(&c);
    return double(c.QuadPart) / double(f.QuadPart);
}

// ---- strings and files (util.cpp)
wstring widen(const char* s, int n = -1);
wstring widen(const string& s);
string narrow(const wstring& s);
wstring fmt(const wchar_t* f, ...);
wstring lower(wstring s);
wstring extOf(const wstring& path);                 // lower case, without the dot
wstring nameOf(const wstring& path);
wstring dirOf(const wstring& path);
wstring exeDir();
wstring exePath();
bool fileExists(const wstring& p);
int64_t fileSize(const wstring& p);
bool readFile(const wstring& path, Bytes& out, int64_t limit = -1);
bool writeFile(const wstring& path, const void* p, size_t n);
wstring sizeText(int64_t bytes);
wstring timeText(double sec, bool forceHours = false);
wstring dateText(const FILETIME& ft); wstring dateText(int year, int month, int day, int hour, int minute);
wstring tempFile(const wchar_t* ext);
wstring fixCyrillic(const wstring& s);
void olog(const char* f, ...);                      // debug log, only when OPTRON_LOG is set

// ---- settings in HKCU\Software\Optron
int regGet(const wchar_t* name, int def);
void regSet(const wchar_t* name, int v);
wstring regGetS(const wchar_t* name, const wchar_t* def = L"");
void regSetS(const wchar_t* name, const wstring& v);

// ---- worker with cancellable latest-wins jobs
class Worker {
  public:
    ~Worker();
    void post(std::function<void()> fn);
    void clear();                                   // drop jobs that have not started
    void stop();
  private:
    void run();
    std::vector<std::function<void()>> q_;
    std::mutex m_;
    HANDLE ev_ = nullptr, th_ = nullptr;
    std::atomic<bool> quit_{false};
};
void parallelRows(int rows, const std::function<void(int, int)>& fn, int minPer = 64);
