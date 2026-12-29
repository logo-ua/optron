// C interface between Optron.exe and its lazily loaded engines (optron-media.dll, optron-vector.dll)
#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
enum OkFmt {
    OK_BGRA8 = 0,        // straight alpha
    OK_BGRA8P = 1,       // premultiplied
    OK_BGRX8 = 2,        // opaque
    OK_CMYK8 = 3,        // C,M,Y,K, 255 = full ink
    OK_GRAY8 = 4,
    OK_LAB8 = 5,         // L 0..255, a/b offset 128, 4 bytes per pixel (last = 255)
    OK_JPEG = 6,         // px holds a complete JPEG file (RAW preview)
    OK_RGBA16 = 7        // straight alpha, 16 bits a channel, as decoded: for saving, not for the screen
};
typedef struct OkImg {
    int w, h, stride, fmt;
    uint8_t* px; size_t pxLen;
    uint8_t* icc; int iccLen;
    uint8_t* exif; int exifLen;          // TIFF header of the EXIF block
    int orient;                          // EXIF orientation still to be applied, 1..8
    int page, pages;
    int bits;                            // per channel in the file
    int prim, trc;                       // CICP primaries / transfer when there is no ICC profile, 0 = sRGB
    int delayMs;                         // animations
    int exact;                           // how a part of it can be saved without loss: 0 not at all, 1 the pixels here are all there is, 2 ok_image_deep gives the full depth, 3 ok_tiff_crop cuts the file itself
    char format[64];                     // e.g. "HEIC", "TIFF · LZW"
    char camera[96];
} OkImg;
typedef struct OkTags { double dur; char title[384], artist[384]; } OkTags;   // UTF-8; dur < 0 when unknown
typedef struct OkAnim OkAnim;
typedef struct OkSvg OkSvg;
typedef struct OkCdr { int pages; char** svg; size_t* svgLen; uint8_t* preview; size_t previewLen; int version; } OkCdr;
#ifdef __cplusplus
}
#endif
