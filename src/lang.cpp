#include "common.h"

int gLang = LA_EN;
static const wchar_t *kTag[LA_COUNT] = {L"en", L"uk", L"ru", L"ro", L"he"}, *kFull[LA_COUNT] = {L"en-US", L"uk-UA", L"ru-RU", L"ro-RO", L"he-IL"}, *kName[LA_COUNT] = {L"English", L"Українська", L"Русский", L"Română", L"עברית"};
// one place for all the programs of the family, their installers write here as well
static const wchar_t* kFamily = L"Software\\Gamer Centre\\OPTRON";

const wchar_t* langName(int l) { return kName[l]; }
const wchar_t* langTag() { return kFull[gLang]; }
bool loadLang() {
    wchar_t b[16] = {}; DWORD n = sizeof b; int l = -1;
    if (!RegGetValueW(HKEY_CURRENT_USER, kFamily, L"Language", RRF_RT_REG_SZ, nullptr, b, &n)) for (int i = 0; i < LA_COUNT; i++) if (!wcscmp(b, kTag[i])) l = i;
    if (l < 0) {                                           // before version 2.2 there was one language only: who has used it keeps it. The first of the two names is the one from before version 2.0
        bool old = false; HKEY k; DWORD t;
        for (auto was : {L"Software\\Oko", L"Software\\Optron"}) if (!RegOpenKeyExW(HKEY_CURRENT_USER, was, 0, KEY_READ, &k)) { for (auto v : {L"Volume", L"Max"}) old = old || !RegQueryValueExW(k, v, nullptr, &t, nullptr, nullptr); RegCloseKey(k); }
        l = old ? LA_UK : LA_EN;
    }
    bool other = l != gLang; gLang = l; return other;
}
void saveLang(int l) { gLang = clampv(l, 0, LA_COUNT - 1); RegSetKeyValueW(HKEY_CURRENT_USER, kFamily, L"Language", REG_SZ, kTag[gLang], DWORD((wcslen(kTag[gLang]) + 1) * 2)); }

wstring K(Word w, const wchar_t* key) { return wstring(T(w)) + L"  " + key; }
wstring decimal(wstring s) { if (gLang == LA_UK || gLang == LA_RU || gLang == LA_RO) for (auto& c : s) if (c == L'.') c = L','; return s; }
wstring percent(int n) { return fmt(gLang == LA_EN || gLang == LA_HE ? L"%d%%" : L"%d\u00A0%%", n); }
static bool isRtl(wchar_t c) { return (c >= 0x590 && c <= 0x8FF) || (c >= 0xFB1D && c <= 0xFDFF) || (c >= 0xFE70 && c <= 0xFEFC); }
bool hebrew(const wstring& s) { for (wchar_t c : s) if (isRtl(c)) return true; return false; }
int strong(const wstring& s) { for (wchar_t c : s) { if (isRtl(c)) return -1; if (iswalpha(c)) return 1; } return 0; }
wstring ltr(const wstring& s) { return rtl() ? L"\u202A" + s + L"\u202C\u200F" : s; }      // the last mark keeps a number that follows out of it
wstring apart(const wstring& s) { return rtl() ? (strong(s) < 0 ? L"\u202B" : L"\u202A") + s + L"\u202C\u200F" : s; }
