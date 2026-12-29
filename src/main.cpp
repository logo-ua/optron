#include "app.h"
#include <ole2.h>
#include <shobjidl.h>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR line, int) {
    uint64_t born = GetTickCount64();
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);      // never from the folder of the opened file
    if (!wcscmp(line, L"--agent")) return runAgent();                // before anything else, so that it stays tiny
    loadLang();
    int n = 0; LPWSTR* a = CommandLineToArgvW(GetCommandLineW(), &n);
    wstring cmd = n > 1 ? a[1] : L"";
    if (cmd == L"--ps2pdf" && n > 3) { SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX); return psChild(a[2], a[3]); }
    if (cmd == L"--unregister") { unregisterApp(); setAgentEnabled(false); if (n > 2 && !wcscmp(a[2], L"forget")) RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Optron"); return 0; }      // the settings go only when that was asked for
    if (cmd == L"--register") { moveFromOko(); registerApp(); startMenuLink(); return 0; }
    if (cmd == L"--agent-on") { setAgentEnabled(true); return 0; }
    if (cmd == L"--quit") {                                 // used by the installer before it replaces files
        for (auto c : {AGENT_CLASS, L"Optron.Window", QL_CLASS}) for (HWND q = nullptr; (q = FindWindowExW(nullptr, q, c, nullptr));) { DWORD pid = 0; GetWindowThreadProcessId(q, &pid); HANDLE pr = OpenProcess(SYNCHRONIZE, FALSE, pid); PostMessageW(q, WM_CLOSE, 0, 0); if (pr) { WaitForSingleObject(pr, 3000); CloseHandle(pr); } q = nullptr; if (!FindWindowExW(nullptr, nullptr, c, nullptr)) break; static int guard = 0; if (++guard > 30) break; }
        return 0;
    }
    HRESULT ole = OleInitialize(nullptr); (void)ole;
    SetCurrentProcessExplicitAppUserModelID(APP_ID);
    int r = 1;
    HANDLE one = nullptr;                                 // Explorer starts one process per selected file: they take turns, so that the first makes the window and the others find it
    if (!cmd.empty() && cmd != L"--ql" && cmd.compare(0, 2, L"--") && regGet(L"OneWindow", 1)) {       // like a photo viewer or a player: the next file opens in the same window
        wchar_t fp[4096]; wstring p = cmd; if (GetFullPathNameW(cmd.c_str(), 4096, fp, nullptr)) p = fp;
        if (reuseGroup(p) && (one = CreateMutexW(nullptr, FALSE, L"Local\\Optron.Open"))) WaitForSingleObject(one, 2000);
        if (int grp = reuseGroup(p)) for (HWND q = nullptr; (q = FindWindowExW(nullptr, q, L"Optron.Window", nullptr));) if ((INT_PTR)GetPropW(q, L"OptronGroup") == grp + 1) {
            DWORD pid = 0; GetWindowThreadProcessId(q, &pid); AllowSetForegroundWindow(pid); if (one) ReleaseMutex(one); wstring b = p + L'\0' + fmt(L"%llu", (unsigned long long)born); COPYDATASTRUCT c = {OPEN_COPYDATA, DWORD((b.size() + 1) * 2), (void*)b.c_str()}; DWORD_PTR ok = 0;
            if (SendMessageTimeoutW(q, WM_COPYDATA, 0, (LPARAM)&c, SMTO_ABORTIFHUNG, 1500, &ok) && ok) return 0;
        }
    }
    {
        App app; bool ql = cmd == L"--ql"; wstring p = ql ? (n > 2 ? a[2] : L"") : cmd;
        if (!app.create(ql)) return 1;
        if (!ql && agentEnabled() && !FindWindowW(AGENT_CLASS, nullptr)) setAgentEnabled(true);
        app.born = born; if (!p.empty()) app.open(p);
        if (one) { ReleaseMutex(one); CloseHandle(one); }
        r = app.run();
    }
    olog("bye");
    LocalFree(a);
    ExitProcess(r);
}
