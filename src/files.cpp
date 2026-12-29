#include "files.h"
#include <shlobj.h>
#include <shlwapi.h>
#include <shobjidl.h>
#include <exdisp.h>
#include <servprov.h>
#include <shlguid.h>
#include <unordered_map>
#include <unordered_set>
#include <propkey.h>
#include <propsys.h>
#include <thread>

static const wchar_t* kImage = L"jpg jpeg jpe jfif jif png apng gif bmp dib webp tif tiff heic heif hif heics avif avifs jxl jp2 j2k j2c jpc jpx jpf jph tga targa pcx ppm pgm pbm pnm pam pfm sgi rgb ras sun xwd xbm xpm dpx exr hdr dds qoi ico cur icns jxr wdp hdp jls pct pict psd psb fits "
    L"3fr arw cr2 cr3 crw dcr dng erf fff gpr iiq k25 kdc mef mos mrw nef nrw orf pef raf raw rw2 rwl sr2 srf srw x3f";
static const wchar_t* kVector = L"pdf ai eps epsf epsi ps cdr cdt cmx svg svgz wmf emf";
static const wchar_t* kVideo = L"mp4 m4v mov qt mkv mk3d webm avi divx xvid wmv asf flv f4v mpg mpeg mpe m1v m2v mpv m2ts mts m2t ts tp trp vob evo ogv ogm 3gp 3g2 3gpp rm rmvb dv mxf mjpg mjpeg h264 264 h265 265 hevc h266 vvc av1 ivf obu y4m nut amv bik bk2 smk roq wtv dvr-ms nsv vro mod tod insv lrv gxf swf";
static const wchar_t* kAudio = L"mp3 m4a m4b m4r aac flac wav wave ogg oga opus wma aiff aif aifc alac ape wv tta tak mka weba ac3 eac3 ec3 dts dtshd thd truehd mlp mp2 mp1 mpa mpc amr awb au snd caf ra dsf dff spx gsm w64 rf64 voc adx oma aa3 at3 mus m3u m3u8 pls cue";

static const std::unordered_map<wstring, Kind>& table() {
    static const std::unordered_map<wstring, Kind> t = [] {
        std::unordered_map<wstring, Kind> m;
        auto add = [&](const wchar_t* s, Kind k) { wstring w; for (;; s++) { if (*s && *s != L' ') w += *s; else { if (!w.empty()) m[w] = k; w.clear(); if (!*s) break; } } };
        add(kImage, K_IMAGE); add(kVector, K_VECTOR); add(kVideo, K_VIDEO); add(kAudio, K_AUDIO);
        return m;
    }();
    return t;
}
Kind kindByExt(const wstring& p) { auto i = table().find(extOf(p)); return i == table().end() ? K_NONE : i->second; }
int reuseGroup(const wstring& p) { Kind k = kindByExt(p); wstring e = extOf(p); return k == K_IMAGE || (k == K_VECTOR && e != L"pdf" && e != L"ps") ? 1 : k == K_VIDEO || k == K_AUDIO ? 2 : 0; }
Kind kindOf(const wstring& p) {
    Kind k = kindByExt(p);
    Bytes b; if (!readFile(p, b, 4096) || b.size() < 12) return k;
    const uint8_t* d = b.data(); size_t n = b.size();
    auto is = [&](size_t o, const char* s) { size_t l = strlen(s); return o + l <= n && !memcmp(d + o, s, l); };
    // contents win over a wrong extension for the common, unmistakable types
    if (is(0, "\xFF\xD8\xFF") || is(0, "\x89PNG") || is(0, "GIF8") || is(0, "8BPS") || (is(0, "RIFF") && is(8, "WEBP"))) return K_IMAGE;
    if (is(0, "%PDF-") || is(0, "\xC5\xD0\xD3\xC6")) return K_VECTOR;
    if (is(4, "ftyp")) { if (is(8, "heic") || is(8, "heix") || is(8, "mif1") || is(8, "avif") || is(8, "avis") || is(8, "hevc") || is(8, "msf1") || is(8, "crx ")) return K_IMAGE; if (k == K_NONE || k == K_IMAGE) return is(8, "M4A") ? K_AUDIO : K_VIDEO; }
    if (k != K_NONE) return k;
    if (is(0, "II*\0") || (d[0] == 'M' && d[1] == 'M' && d[2] == 0 && d[3] == 42) || is(0, "BM") || is(0, "\xFF\x0A")) return K_IMAGE;
    if (is(0, "%!PS") || is(0, "<svg") || (is(0, "RIFF") && (is(8, "CDR") || is(8, "cdr")))) return K_VECTOR;
    if (is(0, "\x1A\x45\xDF\xA3") || (is(0, "RIFF") && is(8, "AVI ")) || is(0, "FLV") || is(0, "\x30\x26\xB2\x75") || (n > 4 && !d[0] && !d[1] && d[2] == 1 && (d[3] == 0xBA || d[3] == 0xB3)) || (d[0] == 0x47 && n > 376 && d[188] == 0x47 && d[376] == 0x47)) return K_VIDEO;
    if (is(0, "ID3") || is(0, "fLaC") || is(0, "OggS") || (is(0, "RIFF") && is(8, "WAVE")) || (d[0] == 0xFF && (d[1] & 0xE6) == 0xE2)) return K_AUDIO;
    string s((const char*)d, std::min<size_t>(n, 2048)); if (s.find("<svg") != string::npos) return K_VECTOR;
    return K_NONE;
}
// when the folder is open in Explorer, follow the order shown there (date, size, type...)
static std::vector<wstring> explorerOrder(const wstring& dir) {
    std::vector<wstring> r; ComPtr<IShellWindows> sw; long n = 0;
    if (FAILED(CoCreateInstance(CLSID_ShellWindows, nullptr, CLSCTX_ALL, IID_PPV_ARGS(sw.GetAddressOf()))) || FAILED(sw->get_Count(&n))) return r;
    for (long i = 0; i < n && r.empty(); i++) {
        VARIANT v; VariantInit(&v); v.vt = VT_I4; v.lVal = i; ComPtr<IDispatch> d; ComPtr<IServiceProvider> sp; ComPtr<IShellBrowser> sb; ComPtr<IShellView> vw; ComPtr<IFolderView2> fv; ComPtr<IPersistFolder2> pf; PIDLIST_ABSOLUTE id = nullptr; PWSTR nm = nullptr;
        if (sw->Item(v, &d) != S_OK || !d || FAILED(d.As(&sp)) || FAILED(sp->QueryService(SID_STopLevelBrowser, IID_PPV_ARGS(sb.GetAddressOf()))) || FAILED(sb->QueryActiveShellView(&vw)) || FAILED(vw.As(&fv)) || FAILED(fv->GetFolder(IID_PPV_ARGS(pf.GetAddressOf()))) || FAILED(pf->GetCurFolder(&id))) continue;
        bool same = SUCCEEDED(SHGetNameFromIDList(id, SIGDN_FILESYSPATH, &nm)) && nm && !_wcsicmp(nm, dir.c_str()); CoTaskMemFree(nm); CoTaskMemFree(id); if (!same) continue;
        ComPtr<IShellItemArray> a; DWORD c = 0; if (FAILED(fv->Items(SVGIO_ALLVIEW | SVGIO_FLAG_VIEWORDER, IID_PPV_ARGS(a.GetAddressOf()))) || FAILED(a->GetCount(&c)) || c > 6000) continue;
        for (DWORD k = 0; k < c; k++) { ComPtr<IShellItem> it; PWSTR p = nullptr; if (SUCCEEDED(a->GetItemAt(k, &it)) && SUCCEEDED(it->GetDisplayName(SIGDN_FILESYSPATH, &p)) && p) r.push_back(p); CoTaskMemFree(p); }
    }
    return r;
}
std::vector<wstring> listFolder(const wstring& dir, int fam) {
    std::vector<wstring> r; WIN32_FIND_DATAW f; wstring base = dir.empty() ? L"." : dir;
    HANDLE h = FindFirstFileExW((base + L"\\*").c_str(), FindExInfoBasic, &f, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE) return r;
    do {
        if (f.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN)) continue;
        if (f.cFileName[0] == L'.' && f.cFileName[1] == L'_') continue;                      // macOS sidecar files
        Kind k = kindByExt(f.cFileName); wstring e = extOf(f.cFileName);
        if (family(k) == fam && e != L"m3u" && e != L"m3u8" && e != L"pls" && e != L"cue") r.push_back(dir + L"\\" + f.cFileName);
    } while (FindNextFileW(h, &f));
    FindClose(h);
    std::sort(r.begin(), r.end(), [](const wstring& a, const wstring& b) { return StrCmpLogicalW(a.c_str(), b.c_str()) < 0; });
    if (r.size() > 1) {
        std::vector<wstring> o = explorerOrder(dir);
        if (!o.empty()) {
            std::unordered_map<wstring, size_t> pos; for (size_t i = 0; i < o.size(); i++) pos.emplace(lower(o[i]), i);
            std::vector<std::pair<size_t, wstring>> t; for (size_t i = 0; i < r.size(); i++) { auto k = pos.find(lower(r[i])); t.push_back({k == pos.end() ? o.size() + i : k->second, r[i]}); }
            std::stable_sort(t.begin(), t.end(), [](auto& a, auto& b) { return a.first < b.first; }); for (size_t i = 0; i < r.size(); i++) r[i] = t[i].second;
        }
    }
    return r;
}
bool isTextFile(const wstring& p) {
    static const std::unordered_set<wstring> t = {L"txt", L"log", L"md", L"json", L"xml", L"csv", L"tsv", L"ini", L"cfg", L"conf", L"yml", L"yaml", L"toml", L"srt", L"ass", L"ssa", L"vtt", L"nfo", L"bat", L"cmd", L"ps1", L"sh", L"py", L"js", L"ts", L"jsx", L"tsx", L"c", L"cc", L"cpp", L"h", L"hpp", L"cs", L"java", L"kt", L"go", L"rs", L"php", L"css", L"scss", L"html", L"htm", L"sql", L"reg", L"inf", L"tex", L"lua", L"gitignore"};
    return t.count(extOf(p)) > 0;
}
static wstring filterFor(const wchar_t* s) { wstring r; bool st = true; for (; *s; s++) { if (*s == L' ') { st = true; continue; } if (st) { r += r.empty() ? L"*." : L";*."; st = false; } r += *s; } return r; }
wstring openDialog(HWND h, const wstring& dir) {
    ComPtr<IFileOpenDialog> d; if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(d.GetAddressOf())))) return L"";
    wstring im = filterFor(kImage), ve = filterFor(kVector), vi = filterFor(kVideo), au = filterFor(kAudio), all = im + L";" + ve + L";" + vi + L";" + au;
    COMDLG_FILTERSPEC fs[] = {{T(W_f_all), all.c_str()}, {T(W_f_images), im.c_str()}, {T(W_f_vector), ve.c_str()}, {T(W_f_video), vi.c_str()}, {T(W_f_audio), au.c_str()}, {T(W_f_any), L"*.*"}};
    d->SetFileTypes(6, fs); d->SetTitle(T(W_open_word));
    if (!dir.empty()) { ComPtr<IShellItem> s; if (SUCCEEDED(SHCreateItemFromParsingName(dir.c_str(), nullptr, IID_PPV_ARGS(s.GetAddressOf())))) d->SetDefaultFolder(s.Get()); }
    if (FAILED(d->Show(h))) return L"";
    ComPtr<IShellItem> r; PWSTR p = nullptr; wstring o; if (SUCCEEDED(d->GetResult(&r)) && SUCCEEDED(r->GetDisplayName(SIGDN_FILESYSPATH, &p))) { o = p; CoTaskMemFree(p); }
    return o;
}
wstring saveDialog(HWND h, const wstring& name, const wchar_t* ext, const wchar_t* label) {
    ComPtr<IFileSaveDialog> d; if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(d.GetAddressOf())))) return L"";
    wstring f = wstring(L"*.") + ext; COMDLG_FILTERSPEC fs[] = {{label, f.c_str()}}; d->SetFileTypes(1, fs); d->SetFileName(name.c_str()); d->SetDefaultExtension(ext);
    if (FAILED(d->Show(h))) return L"";
    ComPtr<IShellItem> r; PWSTR p = nullptr; wstring o; if (SUCCEEDED(d->GetResult(&r)) && SUCCEEDED(r->GetDisplayName(SIGDN_FILESYSPATH, &p))) { o = p; CoTaskMemFree(p); }
    return o;
}
namespace {
struct OnlyRecycle : IFileOperationProgressSink {        // stops the shell before it would delete a file for good
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID r, void** o) override { if (r == __uuidof(IUnknown) || r == __uuidof(IFileOperationProgressSink)) { *o = this; return S_OK; } *o = nullptr; return E_NOINTERFACE; }
    ULONG STDMETHODCALLTYPE AddRef() override { return 2; } ULONG STDMETHODCALLTYPE Release() override { return 1; }      // lives on the stack
    HRESULT STDMETHODCALLTYPE PreDeleteItem(DWORD f, IShellItem*) override { return f & TSF_DELETE_RECYCLE_IF_POSSIBLE ? S_OK : E_ABORT; }
    HRESULT STDMETHODCALLTYPE StartOperations() override { return S_OK; } HRESULT STDMETHODCALLTYPE FinishOperations(HRESULT) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PreRenameItem(DWORD, IShellItem*, LPCWSTR) override { return S_OK; } HRESULT STDMETHODCALLTYPE PostRenameItem(DWORD, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PreMoveItem(DWORD, IShellItem*, IShellItem*, LPCWSTR) override { return S_OK; } HRESULT STDMETHODCALLTYPE PostMoveItem(DWORD, IShellItem*, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PreCopyItem(DWORD, IShellItem*, IShellItem*, LPCWSTR) override { return S_OK; } HRESULT STDMETHODCALLTYPE PostCopyItem(DWORD, IShellItem*, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PostDeleteItem(DWORD, IShellItem*, HRESULT, IShellItem*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PreNewItem(DWORD, IShellItem*, LPCWSTR) override { return S_OK; } HRESULT STDMETHODCALLTYPE PostNewItem(DWORD, IShellItem*, LPCWSTR, LPCWSTR, DWORD, HRESULT, IShellItem*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE UpdateProgress(UINT, UINT) override { return S_OK; } HRESULT STDMETHODCALLTYPE ResetTimer() override { return S_OK; } HRESULT STDMETHODCALLTYPE PauseTimer() override { return S_OK; } HRESULT STDMETHODCALLTYPE ResumeTimer() override { return S_OK; }
};
bool shellDelete(HWND h, const wstring& path, DWORD flags, IFileOperationProgressSink* sink) {
    ComPtr<IFileOperation> op; ComPtr<IShellItem> it;
    if (FAILED(CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_ALL, IID_PPV_ARGS(op.GetAddressOf()))) || FAILED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(it.GetAddressOf())))) return false;
    if (h) op->SetOwnerWindow(h); op->SetOperationFlags(FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOFX_RECYCLEONDELETE | flags);
    if (FAILED(op->DeleteItem(it.Get(), sink)) || FAILED(op->PerformOperations())) return false;
    BOOL ab = FALSE; op->GetAnyOperationsAborted(&ab); return !ab && !fileExists(path);
}
}   // namespace
bool trashFile(HWND h, const wstring& path) {
#ifdef OPTRON_TEST
    return DeleteFileW(path.c_str());                      // Wine has no recycle bin interface
#endif
    return shellDelete(h, path, FOF_WANTNUKEWARNING, nullptr);
}
bool recycleFile(HWND, const wstring& path) {
#ifdef OPTRON_TEST
    if (GetEnvironmentVariableW(L"OPTRON_NOBIN", nullptr, 0)) return false;      // a drive without a recycle bin
    CreateDirectoryW(L"Z:\\tmp\\bin", nullptr); return MoveFileExW(path.c_str(), (L"Z:\\tmp\\bin\\" + nameOf(path)).c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED);
#endif
    bool ok = false; std::thread([&] {                     // the shell wants a thread of its own kind for this, the workers are of the other one
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE); { OnlyRecycle s; ok = shellDelete(nullptr, path, FOF_NOERRORUI | FOFX_EARLYFAILURE, &s); } CoUninitialize();
    }).join();
    return ok;
}
void revealFile(const wstring& p) { PIDLIST_ABSOLUTE id = nullptr; if (SUCCEEDED(SHParseDisplayName(p.c_str(), nullptr, &id, 0, nullptr))) { SHOpenFolderAndSelectItems(id, 0, nullptr, 0); CoTaskMemFree(id); } }
static HGLOBAL gmem(const void* p, size_t n) { HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, n); if (h) { memcpy(GlobalLock(h), p, n); GlobalUnlock(h); } return h; }
bool copyToClipboard(HWND h, const uint8_t* bgra, int w, int H, const wstring& file) {
    if (!OpenClipboard(h)) return false;
    EmptyClipboard();
    if (bgra) {
        size_t n = (size_t)w * H * 4; Bytes b(sizeof(BITMAPV5HEADER) + n); BITMAPV5HEADER* v = (BITMAPV5HEADER*)b.data();
        v->bV5Size = sizeof *v; v->bV5Width = w; v->bV5Height = H; v->bV5Planes = 1; v->bV5BitCount = 32; v->bV5Compression = BI_BITFIELDS; v->bV5SizeImage = (DWORD)n; v->bV5RedMask = 0xFF0000; v->bV5GreenMask = 0xFF00; v->bV5BlueMask = 0xFF; v->bV5AlphaMask = 0xFF000000; v->bV5CSType = LCS_sRGB; v->bV5Intent = LCS_GM_IMAGES;
        for (int y = 0; y < H; y++) { const uint8_t* s = bgra + (size_t)w * 4 * (H - 1 - y); uint8_t* d = b.data() + sizeof *v + (size_t)w * 4 * y; for (int x = 0; x < w; x++, s += 4, d += 4) { int a = s[3]; if (a == 255 || !a) memcpy(d, s, 4); else { d[0] = (uint8_t)std::min(255, s[0] * 255 / a); d[1] = (uint8_t)std::min(255, s[1] * 255 / a); d[2] = (uint8_t)std::min(255, s[2] * 255 / a); d[3] = (uint8_t)a; } } }
        SetClipboardData(CF_DIBV5, gmem(b.data(), b.size()));
    }
    if (!file.empty()) { Bytes b(sizeof(DROPFILES) + (file.size() + 2) * 2); DROPFILES* d = (DROPFILES*)b.data(); d->pFiles = sizeof *d; d->fWide = TRUE; memcpy(b.data() + sizeof *d, file.c_str(), file.size() * 2); SetClipboardData(CF_HDROP, gmem(b.data(), b.size())); }
    CloseClipboard(); return true;
}
bool copyText(HWND h, const wstring& s) { if (!OpenClipboard(h)) return false; EmptyClipboard(); SetClipboardData(CF_UNICODETEXT, gmem(s.c_str(), (s.size() + 1) * 2)); CloseClipboard(); return true; }
wstring clipboardPath(HWND h) {
    wstring r; if (!OpenClipboard(h)) return r;
    if (HANDLE d = GetClipboardData(CF_HDROP)) { wchar_t b[4096]; if (DragQueryFileW((HDROP)d, 0, b, 4096)) r = b; }
    else if (HANDLE t = GetClipboardData(CF_UNICODETEXT)) { if (auto* p = (const wchar_t*)GlobalLock(t)) { wstring s(p); GlobalUnlock(t); size_t e = s.find_first_of(L"\r\n"); if (e != wstring::npos) s.resize(e); while (!s.empty() && (s.back() == L' ' || s.back() == L'"')) s.pop_back(); while (!s.empty() && (s[0] == L' ' || s[0] == L'"')) s.erase(0, 1); if (fileExists(s) || !s.compare(0, 7, L"http://") || !s.compare(0, 8, L"https://")) r = s; } }
    CloseClipboard(); return r;
}

// ---------------------------------------------------------------- registration for the current user (no administrator rights)
static void rs(const wstring& key, const wchar_t* name, const wstring& v) { RegSetKeyValueW(HKEY_CURRENT_USER, key.c_str(), name, REG_SZ, v.c_str(), DWORD((v.size() + 1) * 2)); }
// file classes; icons are resources of the program, see res/filetypes.py. The classes keep the name the program had before version 2.0:
// types that the user has given to it in Windows settings are tied to these names
struct Class { const wchar_t* id; Word name; int icon; const wchar_t* ext; };      // ext: formats that have a class of their own
static const Class kClass[] = {{L"Oko.Image", W_t_image, 201, nullptr}, {L"Oko.Video", W_f_video, 202, nullptr}, {L"Oko.Audio", W_f_audio, 203, nullptr}, {L"Oko.Document", W_t_document, 210, nullptr},
    {L"Oko.Pdf", W_t_pdf, 204, L" pdf "}, {L"Oko.Psd", W_t_psd, 205, L" psd psb "}, {L"Oko.Ai", W_t_ai, 206, L" ai "}, {L"Oko.Eps", W_t_eps, 207, L" eps epsf epsi ps "}, {L"Oko.Cdr", W_t_cdr, 208, L" cdr cdt "}, {L"Oko.Svg", W_t_svg, 209, L" svg svgz "}};
static wstring baseId(Kind k) { return k == K_IMAGE ? L"Oko.Image" : k == K_VECTOR ? L"Oko.Document" : k == K_VIDEO ? L"Oko.Video" : L"Oko.Audio"; }
static wstring classOf(const wstring& ext, Kind k) { for (auto& c : kClass) if (c.ext && wcsstr(c.ext, (L" " + ext + L" ").c_str())) return c.id; return baseId(k); }
static wstring gs(const wstring& key, const wchar_t* name) { wchar_t b[512]; DWORD n = sizeof b; return RegGetValueW(HKEY_CURRENT_USER, key.c_str(), name, RRF_RT_REG_SZ, nullptr, b, &n) ? L"" : b; }
static wstring userChoice(const wstring& ext) { return gs(L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\FileExts\\" + ext + L"\\UserChoice", L"ProgId"); }
void registerApp() {
    wstring exe = exePath(), cmd = L"\"" + exe + L"\" \"%1\"", cl = L"Software\\Classes\\", icon = exe + L",0";
    // version 1.0 had one class for PDF and drawings alike; types the user has already given to it keep it, so it takes the icon that suits them
    bool pdf = false, other = false; for (auto& e : table()) if (e.second == K_VECTOR && userChoice(L"." + e.first) == L"Oko.Document") (e.first == L"pdf" ? pdf : other) = true; int old = pdf ? other ? 211 : 204 : 210;
    for (auto& c : kClass) {
        wstring k = cl + c.id; rs(k, nullptr, T(c.name)); rs(k, L"FriendlyTypeName", T(c.name)); rs(k + L"\\DefaultIcon", nullptr, exe + fmt(L",-%d", c.ext || c.icon != 210 ? c.icon : old));
        rs(k + L"\\shell\\open\\command", nullptr, cmd); rs(k + L"\\Application", L"ApplicationName", L"OPTRON"); rs(k + L"\\Application", L"ApplicationIcon", icon);
    }
    wstring a = cl + L"Applications\\Optron.exe"; rs(a, L"FriendlyAppName", L"OPTRON"); rs(a + L"\\shell\\open\\command", nullptr, cmd); rs(a + L"\\DefaultIcon", nullptr, icon);
    wstring c = L"Software\\Optron\\Capabilities"; rs(c, L"ApplicationName", L"OPTRON"); rs(c, L"ApplicationCompany", L"Gamer Centre"); rs(c, L"ApplicationDescription", T(W_app_about)); rs(c, L"ApplicationIcon", icon);
    for (auto& e : table()) {
        wstring x = L"." + e.first, id = classOf(e.first, e.second), was = baseId(e.second), ow = cl + x + L"\\OpenWithProgids", chosen = userChoice(x), own = gs(L"Software\\Optron\\Owned", x.c_str());
        rs(c + L"\\FileAssociations", x.c_str(), id); rs(a + L"\\SupportedTypes", x.c_str(), L""); RegSetKeyValueW(HKEY_CURRENT_USER, ow.c_str(), id.c_str(), REG_NONE, nullptr, 0);
        if (id != was && chosen != was) RegDeleteKeyValueW(HKEY_CURRENT_USER, ow.c_str(), was.c_str());
        if (!own.empty() && own == gs(cl + x, nullptr)) { if (own != id) { rs(cl + x, nullptr, id); rs(L"Software\\Optron\\Owned", x.c_str(), id); } continue; }      // ours since the last installation
        // types nothing on this computer opens yet (often CDR, AI, EPS, PSD, HEIC) open in the program at once; the rest stays as the user set it
        wchar_t b[1024]; DWORD n = 1024; if (!chosen.empty()) continue;
        if (SUCCEEDED(AssocQueryStringW(ASSOCF_NONE, ASSOCSTR_EXECUTABLE, x.c_str(), nullptr, b, &n)) && lower(nameOf(b)) != L"openwith.exe" && lower(nameOf(b)) != L"rundll32.exe") continue;
        rs(cl + x, nullptr, id); rs(L"Software\\Optron\\Owned", x.c_str(), id);
    }
    rs(L"Software\\RegisteredApplications", L"Optron", c);
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}
void nameKinds() {                                         // the names Explorer shows for the files, in the language that has just been chosen
    for (auto& c : kClass) { wstring k = wstring(L"Software\\Classes\\") + c.id; rs(k, nullptr, T(c.name)); rs(k, L"FriendlyTypeName", T(c.name)); }
    rs(L"Software\\Optron\\Capabilities", L"ApplicationDescription", T(W_app_about)); SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}
void unregisterApp() {
    wstring cl = L"Software\\Classes\\";
    for (auto& c : kClass) RegDeleteTreeW(HKEY_CURRENT_USER, (cl + c.id).c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, (cl + L"Applications\\Optron.exe").c_str());
    for (auto& e : table()) {
        wstring x = L"." + e.first, ow = cl + x + L"\\OpenWithProgids"; for (auto& id : {classOf(e.first, e.second), baseId(e.second)}) RegDeleteKeyValueW(HKEY_CURRENT_USER, ow.c_str(), id.c_str());
        wstring own = gs(L"Software\\Optron\\Owned", x.c_str()); if (!own.empty() && own == gs(cl + x, nullptr)) RegDeleteKeyValueW(HKEY_CURRENT_USER, (cl + x).c_str(), nullptr);
    }
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Optron\\Owned");
    RegDeleteKeyValueW(HKEY_CURRENT_USER, L"Software\\RegisteredApplications", L"Optron");
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Optron\\Capabilities");
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}
bool isRegistered() { wchar_t b[2048]; DWORD n = sizeof b; return RegGetValueW(HKEY_CURRENT_USER, L"Software\\Classes\\Oko.Image\\shell\\open\\command", nullptr, RRF_RT_REG_SZ, nullptr, b, &n) == 0 && wstring(b).find(exePath()) != wstring::npos; }
void openDefaultsPage(HWND h) { ShellExecuteW(h, L"open", L"ms-settings:defaultapps?registeredAppUser=Optron", nullptr, nullptr, SW_SHOWNORMAL); }

// The shortcut carries the same identity as the running program, so a pinned icon and an open window share one taskbar button
static void makeLink(const wstring& p) {
    ComPtr<IShellLinkW> s; ComPtr<IPropertyStore> ps; ComPtr<IPersistFile> f; if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(s.GetAddressOf())))) return;
    s->SetPath(exePath().c_str()); s->SetWorkingDirectory(exeDir().c_str()); s->SetIconLocation(exePath().c_str(), 0); s->SetDescription(T(W_app_short));
    if (SUCCEEDED(s.As(&ps))) { PROPVARIANT v; PropVariantInit(&v); v.vt = VT_LPWSTR; v.pwszVal = (PWSTR)APP_ID; ps->SetValue(PKEY_AppUserModel_ID, v); ps->Commit(); }
    if (SUCCEEDED(s.As(&f))) f->Save(p.c_str(), TRUE);
}
static wstring folder(REFKNOWNFOLDERID id) { PWSTR d = nullptr; wstring r; if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_CREATE, nullptr, &d))) r = d; CoTaskMemFree(d); return r; }
void startMenuLink() { CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); wstring d = folder(FOLDERID_Programs); if (d.empty()) return; MoveFileW((d + L"\\Optron.lnk").c_str(), (d + L"\\OPTRON.lnk").c_str()); makeLink(d + L"\\OPTRON.lnk"); }      // the name of the shortcut is what the Start menu shows
// Before version 2.0 the program was called Oko. Its settings, remembered places in films and pinned taskbar button move over, its own entries go.
void moveFromOko() {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); const HKEY U = HKEY_CURRENT_USER; HKEY o, n; DWORD made = 0; wstring data = folder(FOLDERID_LocalAppData), menu = folder(FOLDERID_Programs), pins = folder(FOLDERID_RoamingAppData) + L"\\Microsoft\\Internet Explorer\\Quick Launch\\User Pinned\\TaskBar\\Oko.lnk";
    if (!RegOpenKeyExW(U, L"Software\\Oko", 0, KEY_READ, &o)) {
        if (!RegCreateKeyExW(U, L"Software\\Optron", 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &n, &made)) { if (made == REG_CREATED_NEW_KEY) { RegCopyTreeW(o, nullptr, n); RegDeleteTreeW(n, L"Capabilities"); RegDeleteValueW(n, L"Theme"); } RegCloseKey(n); }
        RegCloseKey(o); RegDeleteTreeW(U, L"Software\\Oko");
    }
    RegDeleteKeyValueW(U, L"Software\\RegisteredApplications", L"Oko"); RegDeleteTreeW(U, L"Software\\Classes\\Applications\\Oko.exe"); RegDeleteKeyValueW(U, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", L"Oko"); RegDeleteTreeW(U, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Oko");
    if (!data.empty() && GetFileAttributesW((data + L"\\Optron").c_str()) == INVALID_FILE_ATTRIBUTES) MoveFileW((data + L"\\Oko").c_str(), (data + L"\\Optron").c_str());
    if (!menu.empty()) DeleteFileW((menu + L"\\Oko.lnk").c_str()); if (fileExists(pins)) makeLink(pins);
}
