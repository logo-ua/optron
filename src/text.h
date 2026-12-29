#pragma once
#include "gfx.h"

enum { W_LIGHT = 300, W_REG = 400, W_MED = 500 };        // Exo 2; nothing is ever bolder
enum TextFlags { TF_NONE = 0, TF_TNUM = 1, TF_CENTER = 2, TF_WRAP = 4, TF_MONO = 8, TF_NAME = 16 };      // NAME: from the user's files, goes in the direction of its first letter
struct TextTex {
    GTex t;
    float w = 0, h = 0;      // layout size in pixels
    int pad = 2;
    float baseline = 0;      // of the first line, from the top of the layout
    unsigned stamp = 0;
};
enum Ico {
    I_PLAY, I_PAUSE, I_PREV, I_NEXT, I_SKIPB, I_SKIPF, I_VOL0, I_VOL1, I_VOL2, I_PLUS, I_MINUS, I_ROTR, I_ROTL, I_FULL, I_UNFULL,
    I_TRASH, I_INFO, I_MORE, I_CLOSE, I_SUBS, I_TRACK, I_SPEED, I_CHECK, I_NOTE, I_FOLDER, I_OPEN, I_EYE, I_LOCK, I_DOC, I_FIT, I_COPY,
    I_CAMERA, I_LOOP, I_KEYB, I_WCLOSE, I_LIST, I_EQ, I_SHUF, I_LOOP1, I_ARROWL, I_ARROWR, I_ARROWU, I_ARROWD, I_COVER, I_CROP, I_SWAP, I_COUNT
};

class Text {
  public:
    bool create(Gfx* g);
    void reset();                                    // textures only (device lost / DPI change)
    const TextTex& get(const wstring& s, float px, int weight = W_REG, int flags = 0, float maxW = 0);
    const GTex& icon(Ico id, float px);
    float width(const wstring& s, float px, int weight = W_REG, int flags = 0) { return get(s, px, weight, flags).w; }
    // draw helpers; x is left / centre / right depending on align (0, 0.5, 1); cy is where the middle of the capital letters goes
    void draw(const wstring& s, float x, float cy, float px, Color c, int weight = W_REG, float align = 0, int flags = 0, float maxW = 0);
    void drawIcon(Ico id, float cx, float cy, float px, Color c);
    void drawName(float cx, float cy, float h, Color plain, Color lit);      // the name of the program as it is written in the family, h: height of its letters
    void trim();
  private:
    struct Impl;
    std::shared_ptr<Impl> p_;
    Gfx* g_ = nullptr;
};
