// Background helper for "press Space in Explorer". Sleeps until Explorer is in front, loads nothing that it does not need.
#include "files.h"
#include <exdisp.h>
#include <servprov.h>
#include <shlguid.h>
#include <shlobj.h>
#include <shobjidl.h>

static const wchar_t* kRun = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static wstring runCmd() { return L"\"" + exePath() + L"\" --agent"; }
bool agentEnabled() { wchar_t b[2048]; DWORD n = sizeof b; return RegGetValueW(HKEY_CURRENT_USER, kRun, L"Optron", RRF_RT_REG_SZ, nullptr, b, &n) == 0 && !_wcsicmp(b, runCmd().c_str()); }
static void spawn(const wstring& args) { wstring c = L"\"" + exePath() + L"\" " + args; STARTUPINFOW si = {sizeof si}; PROCESS_INFORMATION pi; if (CreateProcessW(nullptr, &c[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); } }
void setAgentEnabled(bool on) {
    HWND a = FindWindowW(AGENT_CLASS, nullptr);
    if (on) { wstring c = runCmd(); RegSetKeyValueW(HKEY_CURRENT_USER, kRun, L"Optron", REG_SZ, c.c_str(), DWORD((c.size() + 1) * 2)); if (!a) spawn(L"--agent"); }
    else { RegDeleteKeyValueW(HKEY_CURRENT_USER, kRun, L"Optron"); if (a) PostMessageW(a, WM_CLOSE, 0, 0); }
}

enum { WM_SPACE = WM_APP + 1, WM_ESC, WM_SEL };
static HWND g_wnd; static std::atomic<bool> g_open{false};
static wstring g_path; static double g_pending = 0;

static bool cls(HWND w, const wchar_t* n) { wchar_t c[96]; return GetClassNameW(w, c, 96) && !wcscmp(c, n); }
static bool isShellWindow(HWND f) { return cls(f, L"CabinetWClass") || cls(f, L"ExploreWClass") || cls(f, L"Progman") || cls(f, L"WorkerW"); }
// the file list itself must have the focus: not the address bar, search box or a name being edited
static bool fileListFocused() {
    HWND f = GetForegroundWindow(); if (!f || !isShellWindow(f)) return false;
    GUITHREADINFO gi = {sizeof gi}; if (!GetGUIThreadInfo(GetWindowThreadProcessId(f, nullptr), &gi)) return false;
    if ((gi.flags & (GUI_CARETBLINKING | GUI_INMENUMODE | GUI_POPUPMENUMODE | GUI_INMOVESIZE | GUI_SYSTEMMENUMODE)) || gi.hwndCaret || !gi.hwndFocus || cls(gi.hwndFocus, L"Edit")) return false;
    for (HWND w = gi.hwndFocus; w; w = GetAncestor(w, GA_PARENT)) if (cls(w, L"SHELLDLL_DefView")) return true;
    return false;
}
static LRESULT CALLBACK kbHook(int code, WPARAM w, LPARAM l) {
    static bool held = false; static DWORD lastChar = 0;
    if (code == HC_ACTION) {
        const KBDLLHOOKSTRUCT* k = (const KBDLLHOOKSTRUCT*)l; DWORD v = k->vkCode; bool down = w == WM_KEYDOWN;
        if (v == VK_SPACE) {
            if (!down) held = false;
            else if (!held) {
                held = true; bool mod = (GetAsyncKeyState(VK_CONTROL) | GetAsyncKeyState(VK_MENU) | GetAsyncKeyState(VK_SHIFT) | GetAsyncKeyState(VK_LWIN) | GetAsyncKeyState(VK_RWIN)) & 0x8000;
                if (!mod && k->time - lastChar > 900 && fileListFocused()) PostMessageW(g_wnd, WM_SPACE, 0, 0);      // a space typed inside a name keeps working
            }
        } else if (down) {
            if ((v >= '0' && v <= '9') || (v >= 'A' && v <= 'Z') || (v >= VK_OEM_1 && v <= VK_OEM_102)) lastChar = k->time;
            if (g_open) {
                if (v == VK_ESCAPE && fileListFocused()) { PostMessageW(g_wnd, WM_ESC, 0, 0); return 1; }
                if (v == VK_RETURN && fileListFocused()) PostMessageW(g_wnd, WM_ESC, 0, 0);
                if (v >= VK_PRIOR && v <= VK_DOWN) PostMessageW(g_wnd, WM_SEL, 0, 0);
            }
        }
    }
    return CallNextHookEx(nullptr, code, w, l);
}
// The keyboard is watched only while Explorer or the desktop is in front; in every other program nothing is hooked.
static void arm(bool on) {
    static HHOOK h = nullptr;
    if (on && !h) h = SetWindowsHookExW(WH_KEYBOARD_LL, kbHook, GetModuleHandleW(nullptr), 0); else if (!on && h) { UnhookWindowsHookEx(h); h = nullptr; }
}
static void rearm() { HWND f = GetForegroundWindow(); arm(f && isShellWindow(f)); }
static void CALLBACK frontChanged(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) { rearm(); }
static DWORD WINAPI hookThread(void*) {                    // own thread: a slow Explorer must never delay typing
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); MSG m; PeekMessageW(&m, nullptr, 0, 0, PM_NOREMOVE);
    HWINEVENTHOOK e = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, frontChanged, 0, 0, WINEVENT_OUTOFCONTEXT);
    rearm(); SetCoalescableTimer(nullptr, 0, 2000, nullptr, 1000);      // Windows can drop a notification; a lazy look every two seconds repairs that
    while (GetMessageW(&m, nullptr, 0, 0) > 0) { if (m.message == WM_TIMER) rearm(); else DispatchMessageW(&m); }
    if (e) UnhookWinEvent(e);
    arm(false); return 0;
}
static wstring fromBrowser(IShellBrowser* sb) {
    ComPtr<IShellView> sv; ComPtr<IFolderView2> fv; ComPtr<IShellItemArray> a; DWORD n = 0;
    if (FAILED(sb->QueryActiveShellView(&sv)) || FAILED(sv.As(&fv)) || fv->GetSelection(FALSE, &a) != S_OK || !a || FAILED(a->GetCount(&n)) || !n) return L"";
    ComPtr<IShellItem> it; PWSTR p = nullptr; wstring r;
    if (FAILED(a->GetItemAt(0, &it)) || FAILED(it->GetDisplayName(SIGDN_FILESYSPATH, &p)) || !p) return L"";
    r = p; CoTaskMemFree(p);
    if (extOf(r) == L"lnk") { ComPtr<IShellLinkW> s; ComPtr<IPersistFile> pf; wchar_t t[4096] = {}; if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(s.GetAddressOf()))) && SUCCEEDED(s.As(&pf)) && SUCCEEDED(pf->Load(r.c_str(), STGM_READ)) && SUCCEEDED(s->GetPath(t, 4096, nullptr, 0)) && fileExists(t)) r = t; }
    return r;
}
static ComPtr<IShellBrowser> browserOf(IDispatch* d) { ComPtr<IServiceProvider> sp; ComPtr<IShellBrowser> sb; if (d && SUCCEEDED(d->QueryInterface(IID_PPV_ARGS(sp.GetAddressOf())))) sp->QueryService(SID_STopLevelBrowser, IID_PPV_ARGS(sb.GetAddressOf())); return sb; }
static wstring selectedFile() {
#ifdef OPTRON_TEST                                            // test build: the selection comes from a text file
    { wchar_t e[1024]; Bytes b; if (GetEnvironmentVariableW(L"OPTRON_SEL", e, 1024) && readFile(e, b)) { while (!b.empty() && b.back() <= 32) b.pop_back(); return widen((const char*)b.data(), (int)b.size()); } }
#endif
    HWND top = GetForegroundWindow(); if (!top || !isShellWindow(top)) return L"";
    static HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE); (void)com;      // not before the first Space
    ComPtr<IShellWindows> sw; if (FAILED(CoCreateInstance(CLSID_ShellWindows, nullptr, CLSCTX_ALL, IID_PPV_ARGS(sw.GetAddressOf())))) return L"";
    if (cls(top, L"Progman") || cls(top, L"WorkerW")) {
        VARIANT loc, no; VariantInit(&loc); VariantInit(&no); loc.vt = VT_I4; loc.lVal = CSIDL_DESKTOP; long hw = 0; ComPtr<IDispatch> d;
        if (sw->FindWindowSW(&loc, &no, SWC_DESKTOP, &hw, SWFO_NEEDDISPATCH, &d) == S_OK) if (auto sb = browserOf(d.Get())) return fromBrowser(sb.Get());
        return L"";
    }
    HWND tab = FindWindowExW(top, nullptr, L"ShellTabWindowClass", nullptr); long n = 0; sw->get_Count(&n);      // Windows 11: the front tab is the first child
    for (long i = 0; i < n; i++) {
        VARIANT v; VariantInit(&v); v.vt = VT_I4; v.lVal = i; ComPtr<IDispatch> d; if (sw->Item(v, &d) != S_OK || !d) continue;
        ComPtr<IWebBrowserApp> wb; SHANDLE_PTR hw = 0; if (FAILED(d.As(&wb)) || FAILED(wb->get_HWND(&hw)) || (HWND)hw != top) continue;
        auto sb = browserOf(d.Get()); if (!sb) continue; HWND tw = nullptr; if (tab && SUCCEEDED(sb->GetWindow(&tw)) && tw != tab) continue;
        return fromBrowser(sb.Get());
    }
    return L"";
}
static HWND viewer() { HWND q = nullptr; while ((q = FindWindowExW(nullptr, q, QL_CLASS, nullptr))) if (!GetPropW(q, L"OptronDetached")) return q; return nullptr; }
static void showFile(const wstring& p) {
    g_path = p; g_open = true; HWND q = viewer();
    if (q) { COPYDATASTRUCT c = {QL_COPYDATA, DWORD((p.size() + 1) * 2), (void*)p.c_str()}; DWORD_PTR r; SendMessageTimeoutW(q, WM_COPYDATA, (WPARAM)g_wnd, (LPARAM)&c, SMTO_ABORTIFHUNG, 1500, &r); }
    else spawn(L"--ql \"" + p + L"\"");
    g_pending = nowSec() + 4; SetTimer(g_wnd, 1, 160, nullptr);
}
static void closeView() { if (HWND q = viewer()) PostMessageW(q, WM_QL_CLOSE, 0, 0); g_open = false; g_path.clear(); KillTimer(g_wnd, 1); }
static void follow() { wstring p = selectedFile(); if (!p.empty() && p != g_path && g_open) showFile(p); }
static LRESULT CALLBACK agentProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    static bool top = true;
    switch (m) {
    case WM_SPACE: { olog("agent: space"); HWND q = viewer(); if (g_open && q && IsWindowVisible(q)) { closeView(); return 0; } if (g_open && nowSec() < g_pending) return 0; wstring p = selectedFile(); if (!p.empty()) { top = true; showFile(p); } return 0; }
    case WM_ESC: olog("agent: esc"); closeView(); return 0;
    case WM_SEL: SetTimer(h, 2, 45, nullptr); return 0;
    case WM_TIMER:
        if (w == 2) { KillTimer(h, 2); follow(); return 0; }
        else {
            HWND q = viewer(); bool vis = q && IsWindowVisible(q); if (vis) g_pending = 0;
            if (!vis) { if (nowSec() > g_pending) { g_open = false; g_path.clear(); KillTimer(h, 1); } return 0; }
            HWND f = GetForegroundWindow(); DWORD fp = 0, qp = 0; GetWindowThreadProcessId(f, &fp); GetWindowThreadProcessId(q, &qp); bool sh = f && (isShellWindow(f) || fp == qp || cls(f, L"Shell_TrayWnd"));
            if (sh != top) { top = sh; PostMessageW(q, WM_QL_TOPMOST, sh, 0); }       // step back when another program is in front
            if (sh && fileListFocused()) follow();
        }
        return 0;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
int runAgent() {
    HANDLE mx = CreateMutexW(nullptr, TRUE, L"Local\\Optron.Agent"); if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;
    WNDCLASSW wc = {}; wc.lpfnWndProc = agentProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = AGENT_CLASS; RegisterClassW(&wc);
    g_wnd = CreateWindowExW(WS_EX_TOOLWINDOW, AGENT_CLASS, L"Optron", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, wc.hInstance, nullptr);
    DWORD id; HANDLE t = CreateThread(nullptr, 65536, hookThread, nullptr, STACK_SIZE_PARAM_IS_A_RESERVATION, &id);
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
    MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    PostThreadMessageW(id, WM_QUIT, 0, 0); WaitForSingleObject(t, 1000); CloseHandle(t); CloseHandle(mx);
    return 0;
}
