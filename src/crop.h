#pragma once
#include "image.h"

// Cutting a frame out of a picture file without touching the quality of what stays. JPEG keeps its compressed blocks, PNG, TIFF and BMP keep their pixels,
// depth and colours; other formats are saved as PNG next to the file. EXIF, colour profiles and the rest of the metadata go along.
struct RectI { int x = 0, y = 0, w = 0, h = 0; };
int turned(int orient, int quarters);                        // EXIF orientation of a picture whose view has been turned clockwise
RectI storedRect(int orient, int w, int h, RectI shown);     // w, h: the stored picture; from what is seen to what is stored and back
RectI shownRect(int orient, int w, int h, RectI stored);

struct CropJob { wstring path; CropAs as = CROP_NO; bool deep = false, replace = false; int page = 0, orient = 1; RectI r; };      // r: stored pixels; orient: how the result has to be seen
struct CropDone { wstring path, error; bool kept = false, replaced = false; };      // kept: the drive has no recycle bin, so the original stays beside under another name
CropDone cropFile(HWND owner, const CropJob& j);
bool cropBytes(const Bytes& d, const CropJob& j, Bytes& out, wstring& ext);  // the work itself; ext: of the result
