#pragma once
#include "image.h"

struct SizeD { double w = 0, h = 0; };
class VecSource {                                     // anything that can be redrawn sharply at any scale
  public:
    virtual ~VecSource() {}
    std::vector<SizeD> pages;                         // CSS pixels (1/96 inch) at 100 %
    bool paper = true;                                // draw on white paper; otherwise transparent
    InfoList info;
    wstring format;
    // region (ox, oy, w, h) of the page scaled by 'scale'; premultiplied BGRA
    virtual bool render(int page, double scale, int ox, int oy, int w, int h, uint32_t* px) = 0;
    // text and links (PDF only); coordinates are page pixels at 100 %
    virtual bool hasText() { return false; }
    virtual int charAt(int page, double x, double y, int reach) { return -1; }      // 0 on the glyph, 1 close by, 2 nearest on the page
    virtual int charCount(int page) { return 0; }
    virtual void rangeRects(int page, int a, int b, std::vector<RectF>& out) {}
    virtual wstring rangeText(int page, int a, int b) { return L""; }
    virtual void wordAt(int page, int i, int& a, int& b) { a = b = i; }
    virtual bool linkAt(int page, double x, double y, wstring& uri, int& dest) { return false; }
    virtual int find(int page, const wstring& what, int from, int& len) { return -1; }
};
typedef std::shared_ptr<VecSource> VecPtr;
enum VecErr { VE_NONE, VE_FAIL, VE_PASSWORD, VE_ENGINE };
struct VecResult { VecPtr src; VecErr err = VE_FAIL; std::shared_ptr<Bytes> preview; string previewExt; };
enum VecKind { VK_NONE, VK_PDF, VK_PS, VK_SVG, VK_CDR, VK_META };
VecKind vecKind(const wstring& path, const uint8_t* head, size_t n);
VecResult openVector(const wstring& path, const string& password, const std::function<bool()>& cancelled);
VecPtr openText(const Bytes& d);                       // textdoc.cpp
int psChild(const wchar_t* in, const wchar_t* out);   // child process entry: PostScript -> PDF with Ghostscript
