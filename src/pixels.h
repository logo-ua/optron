// A part of a picture, turned if needed, for pixels of any depth: they are only moved, never changed. Shared by the program and its picture engine
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Orientation as in EXIF, 1..8: which stored pixel of a w x h picture is seen at (x, y)
inline void orientFrom(int o, int w, int h, int x, int y, int& sx, int& sy) {
    switch (o) {
        case 2: sx = w - 1 - x; sy = y; break; case 3: sx = w - 1 - x; sy = h - 1 - y; break; case 4: sx = x; sy = h - 1 - y; break; case 5: sx = y; sy = x; break;
        case 6: sx = y; sy = h - 1 - x; break; case 7: sx = w - 1 - y; sy = h - 1 - x; break; case 8: sx = w - 1 - y; sy = x; break; default: sx = x; sy = y;
    }
}
inline void copyBits(uint8_t* d, size_t db, const uint8_t* s, size_t sb, size_t n) {      // the highest bit of a byte comes first
    if (!((db | sb) & 7)) { size_t k = n >> 3; memcpy(d + (db >> 3), s + (sb >> 3), k); db += k << 3; sb += k << 3; n -= k << 3; }
    while (n) {
        size_t a = 8 - (db & 7), b = 8 - (sb & 7), k = a < b ? a : b; if (k > n) k = n;
        unsigned v = s[sb >> 3] >> (b - k) & ((1u << k) - 1), m = ((1u << k) - 1) << (a - k); uint8_t& q = d[db >> 3]; q = uint8_t((q & ~m) | v << (a - k)); db += k; sb += k; n -= k;
    }
}
template <size_t N> inline void movePixels(uint8_t* d, const uint8_t* s, ptrdiff_t step, int n) { for (; n > 0; n--, d += N, s += step) memcpy(d, s, N); }
// s: stored rows with 'bits' a pixel; x, y, w, h: the part in stored coordinates; the result is w x h, or h x w when it is turned on its side. par(rows, fn(from, to)) runs rows in parallel
template <class Par> inline void cutTurn(const uint8_t* s, size_t stride, int bits, int x, int y, int w, int h, int o, uint8_t* d, size_t dstride, Par par) {
    int W = o >= 5 ? h : w, H = o >= 5 ? w : h;
    par(H, [=](int a, int e) {
        for (int Y = a; Y < e; Y++) {
            uint8_t* q = d + dstride * Y; int x0, y0, x1, y1; orientFrom(o, w, h, 0, Y, x0, y0); orientFrom(o, w, h, 1, Y, x1, y1); int dx = x1 - x0, dy = y1 - y0;
            if (bits & 7) {
                memset(q, 0, dstride); size_t row = (size_t)(y + y0);
                if (dx == 1) copyBits(q, 0, s + stride * row, (size_t)(x + x0) * bits, (size_t)W * bits);
                else for (int X = 0; X < W; X++) copyBits(q, (size_t)X * bits, s + stride * (size_t)(y + y0 + dy * X), (size_t)(x + x0 + dx * X) * bits, bits);
                continue;
            }
            size_t n = bits >> 3; const uint8_t* p = s + stride * (size_t)(y + y0) + n * (size_t)(x + x0);
            if (dx == 1) { memcpy(q, p, n * W); continue; }
            ptrdiff_t step = (ptrdiff_t)n * dx + (ptrdiff_t)stride * dy;
            switch (n) { case 1: movePixels<1>(q, p, step, W); break; case 2: movePixels<2>(q, p, step, W); break; case 3: movePixels<3>(q, p, step, W); break; case 4: movePixels<4>(q, p, step, W); break; case 6: movePixels<6>(q, p, step, W); break; case 8: movePixels<8>(q, p, step, W); break;
                default: for (int X = 0; X < W; X++, q += n, p += step) memcpy(q, p, n); }
        }
    });
}
