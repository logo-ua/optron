#include <initializer_list>
#include <windows.h>
// stand-in for an Explorer window: same class names, focus in the file list
LRESULT CALLBACK P(HWND h, UINT m, WPARAM w, LPARAM l) { if (m == WM_PAINT) { PAINTSTRUCT p; HDC d = BeginPaint(h, &p); RECT r; GetClientRect(h, &r); FillRect(d, &r, (HBRUSH)GetStockObject(LTGRAY_BRUSH)); EndPaint(h, &p); return 0; } if (m == WM_DESTROY && !GetParent(h)) PostQuitMessage(0); return DefWindowProcW(h, m, w, l); }
int WINAPI WinMain(HINSTANCE i, HINSTANCE, LPSTR, int) {
    for (auto c : {L"CabinetWClass", L"SHELLDLL_DefView", L"DirectUIHWND"}) { WNDCLASSW w = {}; w.lpfnWndProc = P; w.hInstance = i; w.lpszClassName = c; RegisterClassW(&w); }
    HWND a = CreateWindowExW(0, L"CabinetWClass", L"FakeExplorer", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 500, 400, 0, 0, i, 0), b = CreateWindowExW(0, L"SHELLDLL_DefView", L"", WS_CHILD | WS_VISIBLE, 0, 0, 480, 360, a, 0, i, 0), c = CreateWindowExW(0, L"DirectUIHWND", L"", WS_CHILD | WS_VISIBLE, 0, 0, 480, 360, b, 0, i, 0);
    SetForegroundWindow(a); SetFocus(c); MSG m; while (GetMessageW(&m, 0, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); } return 0;
}
