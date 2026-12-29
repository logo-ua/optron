#pragma once
#include "common.h"

enum Kind { K_NONE, K_IMAGE, K_VECTOR, K_VIDEO, K_AUDIO };
Kind kindByExt(const wstring& path);
Kind kindOf(const wstring& path);                      // extension first, then a look inside
inline int family(Kind k) { return k == K_IMAGE || k == K_VECTOR ? 1 : k == K_VIDEO ? 2 : k == K_AUDIO ? 3 : 0; }
std::vector<wstring> listFolder(const wstring& dir, int fam);   // supported files of one family, natural order
bool isTextFile(const wstring& path);                 // plain text shown by Quick Look
wstring openDialog(HWND h, const wstring& dir);
wstring saveDialog(HWND h, const wstring& name, const wchar_t* ext, const wchar_t* label);
bool trashFile(HWND h, const wstring& path);            // to the recycle bin; Windows itself asks when a drive has none
bool recycleFile(HWND h, const wstring& path);          // only if it really lands in the recycle bin
void revealFile(const wstring& path);
bool copyToClipboard(HWND h, const uint8_t* bgra, int w, int h2, const wstring& file);
bool copyText(HWND h, const wstring& s);
wstring clipboardPath(HWND h);
void registerApp();                                    // "Open with" and Default apps entries for the current user
void unregisterApp();
bool isRegistered(); void nameKinds();
void openDefaultsPage(HWND h);
bool agentEnabled(); void setAgentEnabled(bool on);    // Space in Explorer: autostart entry and the running helper
int runAgent();                                        // agent.cpp
#define AGENT_CLASS L"Optron.Agent"
#define QL_CLASS L"Optron.QuickLook"
#define QL_COPYDATA 0x4F4B4F01                          // WM_COPYDATA: path to preview
#define OPEN_COPYDATA 0x4F4B4F02                        // WM_COPYDATA: open in this window
int reuseGroup(const wstring& path);                   // 1 pictures, 2 video and audio, 0 always a new window
#define WM_QL_CLOSE (WM_APP + 60)
#define WM_QL_TOPMOST (WM_APP + 61)
#define APP_ID L"Optron.Viewer"
void startMenuLink(); void moveFromOko();              // used by the installer
