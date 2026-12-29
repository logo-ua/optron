// The Windows media session: media keys on keyboards and headsets, the volume flyout and the lock screen
#include "media.h"
#include <roapi.h>
#include <systemmediatransportcontrolsinterop.h>
#include <windows.media.h>
#include <winstring.h>
namespace M = ABI::Windows::Media;
typedef ABI::Windows::Foundation::ITypedEventHandler<M::SystemMediaTransportControls*, M::SystemMediaTransportControlsButtonPressedEventArgs*> Handler;
namespace {
struct Rt {                                               // looked up at run time: nothing is loaded until something plays
    decltype(&::RoGetActivationFactory) factory = nullptr; decltype(&::WindowsCreateString) create = nullptr; decltype(&::WindowsDeleteString) free = nullptr; bool ok = false;
    Rt() { HMODULE h = LoadLibraryExW(L"combase.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); if (!h) return; (FARPROC&)factory = GetProcAddress(h, "RoGetActivationFactory"); (FARPROC&)create = GetProcAddress(h, "WindowsCreateString"); (FARPROC&)free = GetProcAddress(h, "WindowsDeleteString"); ok = factory && create && free; }
};
Rt& rt() { static Rt r; return r; }
struct Str { HSTRING s = nullptr; Str(const wstring& t) { rt().create(t.c_str(), (UINT32)t.size(), &s); } ~Str() { rt().free(s); } Str(const Str&) = delete; };
class Buttons : public Handler {                           // called on a system thread, so it only posts a message
  public:
    Buttons(HWND h, UINT m) : h_(h), m_(m) {}
    virtual ~Buttons() {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID i, void** o) override { if (!o) return E_POINTER; if (i == __uuidof(IUnknown) || i == __uuidof(IAgileObject) || i == __uuidof(Handler)) { *o = static_cast<Handler*>(this); AddRef(); return S_OK; } *o = nullptr; return E_NOINTERFACE; }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++n_; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG n = --n_; if (!n) delete this; return n; }
    HRESULT STDMETHODCALLTYPE Invoke(M::ISystemMediaTransportControls*, M::ISystemMediaTransportControlsButtonPressedEventArgs* a) override { M::SystemMediaTransportControlsButton b; if (a && SUCCEEDED(a->get_Button(&b))) PostMessageW(h_, m_, (WPARAM)b, 0); return S_OK; }
  private:
    std::atomic<ULONG> n_{1}; HWND h_; UINT m_;
};
}
struct Session::Impl { ComPtr<M::ISystemMediaTransportControls> c; EventRegistrationToken tok = {}; bool reg = false; };
Session::Session() {} Session::~Session() { close(); }
void Session::update(HWND h, UINT msg, bool playing, bool video, bool prev, bool next, const wstring& title, const wstring& artist) {
    if (dead_) return;
    if (!p_) {
        dead_ = true; if (!rt().ok) return;
        Str cls(L"Windows.Media.SystemMediaTransportControls"); ComPtr<ISystemMediaTransportControlsInterop> io; auto p = std::make_unique<Impl>();
        if (FAILED(rt().factory(cls.s, __uuidof(ISystemMediaTransportControlsInterop), (void**)io.GetAddressOf())) || FAILED(io->GetForWindow(h, __uuidof(M::ISystemMediaTransportControls), (void**)p->c.GetAddressOf())) || !p->c) { olog("no media session"); return; }
        Buttons* b = new Buttons(h, msg); p->reg = SUCCEEDED(p->c->add_ButtonPressed(b, &p->tok)); b->Release(); p->c->put_IsPlayEnabled(TRUE); p->c->put_IsPauseEnabled(TRUE); p_ = std::move(p); dead_ = false; key_.clear(); olog("media session ready, buttons %d", p_->reg);
    }
    auto& c = *p_->c.Get(); wstring k = title + L'\n' + artist + (video ? L"\nv" : L"\na");
    c.put_IsEnabled(TRUE); c.put_IsPreviousEnabled(prev); c.put_IsNextEnabled(next); c.put_PlaybackStatus(playing ? M::MediaPlaybackStatus_Playing : M::MediaPlaybackStatus_Paused);
    if (k == key_) return; key_ = k;
    ComPtr<M::ISystemMediaTransportControlsDisplayUpdater> u; if (FAILED(c.get_DisplayUpdater(&u)) || !u) return; Str t(title), a(artist);
    if (video) { ComPtr<M::IVideoDisplayProperties> v; if (SUCCEEDED(u->put_Type(M::MediaPlaybackType_Video)) && SUCCEEDED(u->get_VideoProperties(&v)) && v) { v->put_Title(t.s); v->put_Subtitle(a.s); } }
    else { ComPtr<M::IMusicDisplayProperties> v; if (SUCCEEDED(u->put_Type(M::MediaPlaybackType_Music)) && SUCCEEDED(u->get_MusicProperties(&v)) && v) { v->put_Title(t.s); v->put_Artist(a.s); } }
    u->Update();
}
void Session::close() { if (!p_) return; p_->c->put_PlaybackStatus(M::MediaPlaybackStatus_Closed); p_->c->put_IsEnabled(FALSE); if (p_->reg) p_->c->remove_ButtonPressed(p_->tok); p_.reset(); }
