#pragma once
// What the program says, and in which language. The texts are in words.h, one column a language.
#include <string>
#include "words.h"
enum { LA_EN, LA_UK, LA_RU, LA_RO, LA_HE, LA_COUNT };
extern int gLang;
inline const wchar_t* T(Word w) { return kWords[w][gLang]; }
std::wstring K(Word w, const wchar_t* key);            // words and the key that does the same, two spaces between them: a hint writes the key quieter
inline bool rtl() { return gLang == LA_HE; }             // written from right to left: the whole interface is turned around
bool loadLang();                                       // reads the choice; true when it is not the one that was there before
void saveLang(int l);
const wchar_t* langName(int l);                        // in the language itself
const wchar_t* langTag();                              // for the shaping of letters
std::wstring decimal(std::wstring s);                  // 1.5 or 1,5
std::wstring percent(int n);
std::wstring ltr(const std::wstring& s);               // figures and signs that keep their order among the words of Hebrew
std::wstring apart(const std::wstring& name);          // a name of a file or a song inside a sentence, with its own direction
int strong(const std::wstring& s);                     // direction of the first letter: 1 from left to right, -1 from right to left, 0 there is none
bool hebrew(const std::wstring& s);                    // has letters written from right to left
