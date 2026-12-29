#include "common.h"
#include <shlwapi.h>
#include <stdarg.h>
#include <stdio.h>
#include <thread>

wstring widen(const char* s, int n) {
    if (!s) return L"";
    if (n < 0) n = (int)strlen(s);
    if (!n) return L"";
    int k = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, n, nullptr, 0);
    UINT cp = CP_UTF8;
    if (k <= 0) { cp = CP_ACP; k = MultiByteToWideChar(cp, 0, s, n, nullptr, 0); }
    wstring w(k, 0);
    MultiByteToWideChar(cp, 0, s, n, &w[0], k);
    return w;
}
wstring widen(const string& s) { return widen(s.data(), (int)s.size()); }
string narrow(const wstring& s) {
    if (s.empty()) return "";
    int k = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    string r(k, 0);
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), &r[0], k, nullptr, nullptr);
    return r;
}
wstring fmt(const wchar_t* f, ...) {
    va_list a; va_start(a, f);
    wchar_t b[2048];
    int n = _vsnwprintf(b, 2047, f, a);
    va_end(a);
    if (n < 0) n = 2047;
    b[2047] = 0;
    return wstring(b, n);
}
wstring lower(wstring s) { if (!s.empty()) CharLowerBuffW(&s[0], (DWORD)s.size()); return s; }
wstring extOf(const wstring& p) {
    size_t s = p.find_last_of(L"\\/"), d = p.find_last_of(L'.');
    if (d == wstring::npos || (s != wstring::npos && d < s)) return L"";
    return lower(p.substr(d + 1));
}
wstring nameOf(const wstring& p) { size_t s = p.find_last_of(L"\\/"); return s == wstring::npos ? p : p.substr(s + 1); }
wstring dirOf(const wstring& p) { size_t s = p.find_last_of(L"\\/"); return s == wstring::npos ? L"" : p.substr(0, s); }
wstring exePath() { wchar_t b[2048]; GetModuleFileNameW(nullptr, b, 2048); return b; }
wstring exeDir() { return dirOf(exePath()); }
bool fileExists(const wstring& p) { DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
int64_t fileSize(const wstring& p) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d)) return -1;
    return (int64_t(d.nFileSizeHigh) << 32) | d.nFileSizeLow;
}
bool readFile(const wstring& path, Bytes& out, int64_t limit) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz; bool ok = GetFileSizeEx(h, &sz) != 0;
    int64_t n = ok ? sz.QuadPart : 0;
    if (limit >= 0) n = std::min(n, limit);
    if (ok) {
        try { out.resize((size_t)n); } catch (...) { ok = false; }
        int64_t p = 0;
        while (ok && p < n) {
            DWORD r = 0, want = (DWORD)std::min<int64_t>(n - p, 32 << 20);
            if (!ReadFile(h, out.data() + p, want, &r, nullptr) || !r) { ok = p > 0; out.resize((size_t)p); break; }
            p += r;
        }
    }
    CloseHandle(h);
    return ok;
}
bool writeFile(const wstring& path, const void* p, size_t n) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0; bool ok = WriteFile(h, p, (DWORD)n, &w, nullptr) && w == n;
    CloseHandle(h);
    return ok;
}
static wstring dec(double v, int digits) { return decimal(fmt(L"%.*f", digits, v)); }
wstring sizeText(int64_t b) {
    if (b < 0) return L"";
    if (b < 1000) return fmt(T(W_b_size), (int)b);
    double v = b / 1000.0;
    if (v < 1000) return dec(v, v < 10 ? 1 : 0) + T(W_kb_size);
    v /= 1000; if (v < 1000) return dec(v, v < 100 ? 1 : 0) + T(W_mb_size);
    v /= 1000; return dec(v, 2) + T(W_gb_size);
}
wstring timeText(double s, bool hours) {
    if (!(s >= 0)) s = 0;
    int t = (int)(s + 0.0001);
    int h = t / 3600, m = t / 60 % 60, c = t % 60;
    return (h || hours) ? fmt(L"%d:%02d:%02d", h, m, c) : fmt(L"%d:%02d", m, c);
}
wstring dateText(const FILETIME& ft) {
    FILETIME l; SYSTEMTIME st;
    FileTimeToLocalFileTime(&ft, &l); FileTimeToSystemTime(&l, &st);
    return dateText(st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
}
wstring dateText(int y, int mo, int d, int h, int mi) {        // in English the month is a word: 05.06 would mean two different days there
    static const wchar_t* m[] = {L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun", L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"};
    if (gLang == LA_EN && mo >= 1 && mo <= 12) return fmt(L"%d %ls %d, %02d:%02d", d, m[mo - 1], y, h, mi);
    return fmt(L"%02d.%02d.%04d, %02d:%02d", d, mo, y, h, mi);
}
wstring tempFile(const wchar_t* ext) {
    wchar_t d[MAX_PATH]; GetTempPathW(MAX_PATH, d);
    static std::atomic<int> n{0};
    return fmt(L"%soptron-%u-%u-%d.%s", d, GetCurrentProcessId(), GetTickCount(), (int)n++, ext);
}
void olog(const char* f, ...) {
    static int on = -1;
    static FILE* o = nullptr;
    if (on < 0) {
        wchar_t p[1024];
        on = GetEnvironmentVariableW(L"OPTRON_LOG", p, 1024) > 0;
        if (on) o = _wfopen(p, L"a");
    }
    if (!o) return;
    va_list a; va_start(a, f);
    fprintf(o, "[%5lu %9.3f] ", GetCurrentProcessId(), nowSec());
    vfprintf(o, f, a); fputc('\n', o); fflush(o);
    va_end(a);
}

wstring fixCyrillic(const wstring& s) {              // windows-1251 text that was read as Latin-1 ("Îñ³íí³é âàëüñ")
    int hi = 0, lat = 0; for (wchar_t c : s) { if (c > 0xFF) return s; if (c >= 0xC0 || c == 0xA8 || c == 0xB8 || c == 0xB2 || c == 0xB3 || c == 0xAF || c == 0xBF || c == 0xAA || c == 0xBA || c == 0xA5 || c == 0xB4) hi++; else if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) lat++; }
    if (hi < 2 || hi <= lat) return s;
    string b; for (wchar_t c : s) b += (char)c; wstring r(b.size(), 0); int n = MultiByteToWideChar(1251, 0, b.data(), (int)b.size(), &r[0], (int)r.size()); r.resize(std::max(0, n)); return r.empty() ? s : r;
}
static const wchar_t* kReg = L"Software\\Optron";
int regGet(const wchar_t* name, int def) {
    DWORD v = 0, n = 4;
    return RegGetValueW(HKEY_CURRENT_USER, kReg, name, RRF_RT_REG_DWORD, nullptr, &v, &n) == 0 ? (int)v : def;
}
void regSet(const wchar_t* name, int v) { DWORD d = (DWORD)v; RegSetKeyValueW(HKEY_CURRENT_USER, kReg, name, REG_DWORD, &d, 4); }
wstring regGetS(const wchar_t* name, const wchar_t* def) {
    wchar_t b[2048]; DWORD n = sizeof b;
    return RegGetValueW(HKEY_CURRENT_USER, kReg, name, RRF_RT_REG_SZ, nullptr, b, &n) == 0 ? wstring(b) : wstring(def);
}
void regSetS(const wchar_t* name, const wstring& v) { RegSetKeyValueW(HKEY_CURRENT_USER, kReg, name, REG_SZ, v.c_str(), DWORD((v.size() + 1) * 2)); }

// ---------------------------------------------------------------- worker
Worker::~Worker() { stop(); }
void Worker::post(std::function<void()> fn) {
    std::lock_guard<std::mutex> g(m_);
    if (!th_) {
        ev_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        th_ = CreateThread(nullptr, 8 << 20, [](void* p) -> DWORD {
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            ((Worker*)p)->run();
            CoUninitialize();
            return 0;
        }, this, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    }
    q_.push_back(std::move(fn));
    SetEvent(ev_);
}
void Worker::clear() { std::lock_guard<std::mutex> g(m_); q_.clear(); }
void Worker::run() {
    while (!quit_) {
        std::function<void()> f;
        {
            std::lock_guard<std::mutex> g(m_);
            if (!q_.empty()) { f = std::move(q_.front()); q_.erase(q_.begin()); }
        }
        if (f) f(); else WaitForSingleObject(ev_, INFINITE);
    }
}
void Worker::stop() {
    if (!th_) return;
    quit_ = true; clear(); SetEvent(ev_);
    WaitForSingleObject(th_, 3000);
    CloseHandle(th_); CloseHandle(ev_); th_ = ev_ = nullptr;
}

void parallelRows(int rows, const std::function<void(int, int)>& fn, int minPer) {
    int hw = (int)std::thread::hardware_concurrency();
    int n = clampv(std::min(hw, rows / std::max(1, minPer)), 1, 16);
    if (n <= 1) { fn(0, rows); return; }
    std::vector<std::thread> t;
    for (int i = 1; i < n; i++) t.emplace_back([&, i] { fn(int(int64_t(rows) * i / n), int(int64_t(rows) * (i + 1) / n)); });
    fn(0, rows / n > 0 ? int(int64_t(rows) * 1 / n) : 0);
    for (auto& x : t) x.join();
}
