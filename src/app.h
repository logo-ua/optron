#pragma once
#include "files.h"
#include "image.h"
#include "media.h"
#include "text.h"
#include "vec.h"
#include <map>
#include <random>
#include <unordered_map>

enum { WM_PIC = WM_APP + 1, WM_VEC, WM_TILE, WM_FOLDER, WM_MPVEV, WM_MPVFR, WM_FOUND, WM_SMTC, WM_TAGS, WM_CROP };
enum { T_LIVE = 1, T_WAKE, T_CLICK, T_HOLD, T_SHOW, T_QLEXIT, T_RELAX, T_REST, T_DEVICE };

enum : uint32_t { ID_CLOSE = 1, ID_MIN, ID_MAX, ID_INFO, ID_MORE, ID_DETACH, ID_ZOUT, ID_ZPCT, ID_ZIN, ID_ROT, ID_TRASH, ID_FULL, ID_PREV, ID_NEXT, ID_PPREV, ID_PNEXT, ID_SKB, ID_PLAY, ID_SKF, ID_SCRUB, ID_VOL, ID_VOLS, ID_SUBS, ID_LOOP, ID_OPEN, ID_QLT, ID_DEF, ID_OK, ID_CANCEL, ID_WITH, ID_PWOK, ID_FN, ID_FP, ID_FX, ID_A_UI = 200, ID_A_MENU, ID_A_INFO, ID_A_HELP, ID_A_ASK, ID_A_SIDEL, ID_A_SIDER, ID_A_TIP, ID_A_IN, ID_A_CAP, ID_A_TOPL, ID_A_TITLE, ID_EQON = 300, ID_EQV, ID_PL, ID_SHUF, ID_PLBAR, ID_EQP = 310, ID_EQ = 321, ID_CROP = 330, ID_CROPX, ID_CROPS, ID_CROPC, ID_CROPR = 340, ID_A_FRAME = 350, ID_MENU = 1000, ID_LIST = 100000 };     // interface elements

namespace pal {                                           // colours of the dashboard: near-black glass and cobalt light
inline const Color glass = rgb(0x02040A), well = rgb(0x070F2D), facet = rgb(0x0D1C54), cob = rgb(0x1C4EFF), cobDeep = rgb(0x1740D1), sky = rgb(0x5CB4FF), ice = rgb(0xE8F2FF), mist = rgb(0xA3BDE4), dim = rgb(0x6F8BB8),
    line = rgb(0x8CB2F0, .2f), red = rgb(0xFF5548), amber = rgb(0xFFB42E), white = rgb(0xFFFFFF);
}
struct View { double z = 1, x = 0, y = 0; };             // screen = page * z + (x, y)
struct RectD { double x, y, w, h; };
struct MenuItem { wstring label, key; int id = 0; bool check = false, sub = false, sep = false, dis = false; };

struct PageTex { GTex t; double scale = 0; int x = 0, y = 0, w = 0, h = 0; bool whole = false; };
struct PageState { PageTex base, hi; bool busy = false; };
struct Loaded { int gen; wstring path; PicPtr pic; VecResult vec; bool preload = false; };
struct Found { int id, page = -1, ch = -1, len = 0; };
struct Tag { wstring title, artist; double dur = -1; };
struct TagMsg { std::vector<std::pair<wstring, Tag>> v; };
struct TileMsg { int gen, page; bool hi; PageTex t; int lum; };
struct CropDone;

class App {
  public:
    HWND h = nullptr;
    Gfx g; Text tx; Media md;
    float S = 1;                                          // DPI scale
    uint64_t born = 0;                                    // start of the process that opened the current file
    bool ql = false, full = false, shown = false, provisional = false, maxed = false;

    bool create(bool quickLook);
    int run();
    void open(const wstring& path, bool keepList = false, bool running = false);
    LRESULT proc(UINT m, WPARAM w, LPARAM l);
    static constexpr int EQN = 6;                         // equaliser bands
    static constexpr float EQMAX = 12;                    // and their range in dB

  private:
    // ------------------------------------------------ document
    Kind kind = K_NONE; wstring path, again; std::atomic<int> gen{0}; int page = 0; double openT = 0;
    PicPtr pic; VecPtr vec; std::vector<PageState> pst; std::shared_ptr<Bytes> vecPreview;
    bool loading = false, failed = false, askPw = false, card = false; wstring failText; VecErr vecErr = VE_NONE;
    std::vector<wstring> list; int idx = -1; wstring listDir; int listFam = 0; int listGen = 0; int dirn = 1;
    std::map<wstring, PicPtr> cache; std::vector<wstring> cacheOrder;
    Worker load_, pre_, raster_, misc_, find_, tags_;
    HANDLE devReady_ = nullptr;
    GTex cardTex; wstring cardType; FILETIME cardTime = {};
    wstring pw; bool pwBad = false;
    GTex prevTex; float prevFade = 0; RectF prevRect; int prevRot = 0; ImgOpt prevOpt;     // cross-fade between pictures
    double animDue = 0; int lum = -1;

    bool ensureDevice(); void openPicture(); void openVectorDoc(); void openMedia(bool running); void openUnknown();
    void picReady(Loaded* l); void vecReady(Loaded* l); void contentReady(double w, double hh, bool px);
    void fail(const wstring& why); void reload(); void closeDoc();
    void scanFolder(); void preload(); void go(int d); void goTo(int i); void setPage(int p);
    bool rested = false; bool cached(const wstring& p, PicPtr& out); void putCache(const wstring& p, PicPtr x);
    void doTrash(); void doCopy(); void doSaveFrame(); wstring fileFacts();

    // ------------------------------------------------ canvas
    View cur, tgt; int rot = 0; bool fit = true, moving = false; std::vector<RectD> lay; double cw = 0, ch = 0;
    bool loupe = false; View loupeBack; bool loupeFit = false;
    double zoomT = 0;
    bool canvasMode() const { return pic || vec; }
    bool multi() const { return vec && vec->pages.size() > 1; }
    double unit() const { return vec ? S : 1; }
    void layout(); View fitView(); void clampView(View& v); void zoomAt(double f, double sx, double sy, bool smooth = true); void setZoom(double z); void doFit(); void scrollBy(double dx, double dy, bool smooth = true);
    void rotate(int d); void stepView(); void drawPicture(); void drawVector(); void requestTiles(); int pageAtCenter(); void toPage(int p, bool smooth = true);
    RectF pageRect(int i, const View& v); bool canPan();
    // text selection
    struct Pos { int page = -1, ch = -1; }; Pos selA, selB; bool selecting = false; wstring findText; Pos findPos; int findLen = 0; bool finding = false, findBusy = false; double findT = 0; std::atomic<int> findId{0};
    Pos posAt(float x, float y, int reach); bool screenToPage(float x, float y, int& p, double& px, double& py); wstring selText(); void drawSelection(int p); void findNext(int d); void found(Found* r); void endFind() { findId++; findBusy = finding = false; findPos = Pos(); findLen = 0; } void selClear() { selA = selB = Pos(); }

    // ------------------------------------------------ framing (cropui.cpp)
    struct { bool on = false, busy = false, moved = false, tall = false, skip = false; double x = 0, y = 0, w = 0, h = 0; int sx = 0, sy = 0, sw = 0, sh = 0, ratio = 0, grab = 0; double gx = 0, gy = 0, t = 0; float px = 0, py = 0; RectD was = {}; float bw[3] = {}, tabs = 0, tools = 0, ends = 0; wstring name; bool pan = false; } fr; std::atomic<int> saving{0};      // x..h: the frame in pixels of the picture as it is seen, sx..sh: as it is stored
    bool canCrop() const; bool cropWhole() const; void startCrop(); void endCrop(); bool cropSides(int& a, int& b) const; void cropSize(double& w, double& hh, double mw, double mh) const; void cropSettle(bool keep); void cropRatio(int r); void cropSwap(); void cropTurn(int d);
    RectF cropBox(); int cropAt(float x, float y); LPCWSTR cropCursor(); void cropGrab(float x, float y); void cropDrag(); void cropStep(); void cropKey(WPARAM k, bool ctrl, bool shift); void saveCrop(bool replace); void cropSaved(int G, CropDone* d);
    RectF cropArea(); void drawCrop(float a); wstring cropNote(); int cropRows(); void drawCropBar(float a);

    // ------------------------------------------------ media view
    RTex vid; bool vidDirty = false, vidPend = false, vidOk = false; double scrubT = -1; bool scrub = false; bool loop = false; bool sized = false; RectF vidRect();
    void drawMedia(); void drawAudio(); void drawAudioUi(); void mediaEvents(); void mediaState(); Session smtc; bool awake = false;

    // ------------------------------------------------ music (music.cpp)
    static constexpr float PLW = 380;                     // what the playlist adds to the window; height of its rows, of its heading and of the room below
    static constexpr float ROWH = 46, LHEAD = 72, LFOOT = 22;
    bool plOn = true, plWas = false, listBusy = false, audioWait = false, shuffle = false; int rep = 0, skipDir = 0, badRun = 0, tagList = -1;     // rep: 0 stop after the last track, 1 all, 2 one
    std::vector<int> order; std::mt19937 rng; std::unordered_map<wstring, Tag> tags; std::atomic<int> tagGen{0}, tagFrom{0};
    double plY = 0, plCur = 0, plClick = 0, volT = -10; int plFor = -1; float plGrab = 0, plH = 0; RectF plBox, eqBox;
    bool eqView = false, eqOn = false; float eqG[EQN] = {}, eqKey[EQN + 1] = {}; int eqHeld = -1; double eqSaveT = 0; float eqAcc = 0; GTex eqFill;
    bool listOpen() const; float paneW() const; void pick(int i); int nextIndex(int d); bool hasNext(int d) const; void applyLoop(); void setRepeat(int r); void toggleLoop(); void toggleShuffle(); void toggleList(); void toggleEqView(); void fitList(); void audioReady(); void folderReady(); bool skipBroken();
    std::vector<wstring> burst; void opened(const wstring& p, uint64_t t); void openMany(std::vector<wstring> f); wstring firstIn(const wstring& dir); void loadTags(); void gotTags(TagMsg* m); wstring trackTitle(const wstring& p, wstring* artist = nullptr); void drawList(RectF r, bool head);
    void queueNext(); void loadEq(); void setEq(bool save); int eqBand(float x, float y) const; void drawEq(RectF r); void drawNoCover(RectF v, float c, float light); bool musicWheel(float n, bool horiz); void changeVol(double v);

    // ------------------------------------------------ interface
    int wheelMode = 0;
    // What makes a frame: dirty – something has changed; live – something is still moving; tick – only the player's clock has moved on.
    float dt = 0; double last = 0; bool live = false, dirty = true, inFrame = false, tick = false, quiet = false, asleep = false, unseen = false; int panes = 0; double wakeT = 1e18, tickT = 1e18, coverT = 0; uint64_t seen = 0; uint32_t vidSer = 0; enum { TK_MARK, TK_PAST, TK_LEFT, TK_SIGN, TK_N }; struct Tick { RectF r; double due = 1e18; } ticks[TK_N]; int tickOnly = -1;      // places that change with the clock: the mark, the digits on both sides, the sign of the current track
    float mx = -1, my = -1; bool lb = false, evDown = false, evUp = false, inside = false; uint32_t active = 0, hot = 0, hotPrev = 0; double hotSince = 0;
    double mouseT = 0; float uiA = 0; bool uiWant = false; bool curHidden = false;
    std::unordered_map<uint32_t, float> an; std::vector<RectF> blocks, blocksPrev; int layer = 0, topLayer = 0;
    bool infoOn = false, helpOn = false, confirmDel = false;
    std::vector<MenuItem> menu; bool menuOn = false; float menuX = 0, menuY = 0; int menuPage = 0, menuRoot = 0; bool subUp = false; float menuA = 0; int menuSel = -1;
    wstring toastText; double toastT = -10; Ico toastIco = I_COUNT;
    wstring tipText; RectF tipRect; uint32_t tipId = 0;
    struct { bool on = false; float x0 = 0, y0 = 0; double vx = 0, vy = 0; bool moved = false; bool win = false; double t = 0; } drag;
    int wheelAcc = 0; LPCWSTR cursor = IDC_ARROW;
    WINDOWPLACEMENT wpl = {sizeof(WINDOWPLACEMENT)};
    std::vector<std::function<void()>> later;             // actions of buttons, run after the frame is drawn
    float helpA = 0, infoA = 0, askA = 0;

    void setupWindow(); void showFirst(double w, double hh, bool px); void placeWindow(double w, double hh, bool center); void toggleFull(); void detach(); void hideQl();
    void frame(); void drawTick(); void shownFrame(double t); void count(double t, bool whole); void invalidate() { dirty = true; } void wakeAt(double sec) { wakeT = std::min(wakeT, sec); } void tickAt(int k, double due, RectF r) { if (tickOnly >= 0 && k != tickOnly) return; ticks[k] = {there(r), due}; tickT = std::min(tickT, due); } void arm(); bool covered(); uint64_t stamp(); void relax(); void forget(); bool slide = false; double slideT = 0; void doPrint(); void toggleSlide(); void poke();
    float anim(uint32_t id, float to, float speed = 16);
    // In a language that is written from right to left the interface is drawn as in a mirror, and the mouse is read there. What always goes from
    // left to right – the picture, the time line, the buttons of the player, the curve of the equaliser – is drawn with turn(false).
    void turn(bool on) { if (g.flip != on) { g.flip = on; mx = W() - 1 - mx; } }
    RectF there(RectF r) const { if (g.flip) r.x = W() - r.r(); return r; }      // from the place where something is drawn to the place in the window, or back
    void solid(RectF r) { blocks.push_back(there(r)); }
    bool over(RectF r); bool click(uint32_t id, RectF r, bool* hov = nullptr, bool* down = nullptr);
    // controls: straight edges, corners cut off, light only on what is on
    void plate(RectF r, Cut k, float a, bool block = true);                      // pane of dark glass over whatever is behind it
    void facets(RectF r, float cut, float a, bool right);                        // the glass of a gauge: dense outside, clear towards the middle
    void backdrop(float yh); void drawHorizon(float y, float a, bool pane);      // empty glass and the line with the strip below it
    void drawMark(float cx, float cy, float r, float a);
    bool iconBtn(uint32_t id, RectF r, Ico ic, const wstring& tip, float a, bool on = false, float px = 20, bool dis = false);
    bool button(uint32_t id, RectF r, const wstring& s, float a, int look = 0);  // look: 0 quiet, 1 the main one of the screen, 2 dangerous, 3 out of use
    bool tab(uint32_t id, RectF r, const wstring& s, float a, bool on, bool dis = false);      // a word that is lit when it is chosen
    void lit(RectF r, float a); RectF console(float w, float hh, float a);       // the small horizon under what is on; a plate standing on the lower edge
    bool overUi() const { for (auto& b : blocksPrev) if (b.has(mx, my)) return true; return false; }
    bool playBtn(RectF r, float a, bool can);
    bool toggle(uint32_t id, float x, float cy, bool on, float a);
    float slider(uint32_t id, RectF r, float v, float a, bool& held, bool& released);
    void drawTimeline(float x, float w, float y, float a);
    float drawVolume(float x, float cy, float w, float a, bool number);          // icon, fins, number; returns the width it took
    void tipFor(uint32_t id, RectF r, const wstring& s); bool covers(RectF q);
    double ign = 0; float wake(int i); float sweep();                            // the light comes on once, when a window opens
    void toast(const wstring& s, Ico i = I_COUNT);
    void drawUi(); void drawTop(float a); void drawCaption(float a); int capAt(float x, float y) const; void mouseLeft(bool nc); void track(bool nc); bool trackNc = false;
    static constexpr float CAPW = 46, CAPH = 48, BAR = 56, STRIP = 92, STRIP2 = 148, WIDE = 560, LISTW = 760;    // caption buttons, as in Windows 11 applications with a tall title bar; the strip under the horizon, in a narrow window it has two rows; from which widths the player is wide and shows the playlist beside
    int capN() const { return ql ? 2 : 3; } float capW() const { return D(CAPW) * capN(); }
    void drawPicBar(float a); void drawMediaBar(float a); void drawSides(float a); void drawInfo(); void drawMenu(); void drawToast(); void drawTip(); void drawStart(); void drawHelp(); void drawConfirm(); void drawPassword(); void drawFind(); void drawBusy(float cx, float cy, float a, int n = 9); void drawFail(float cx); void drawCard();
    void openMenu(float x, float y, int pg = 0); void goMenu(int pg); float menuMx = 0, menuMy = 0; void buildMenu(int pg); void runMenu(int id); void speak(int lang); void about();
    void key(WPARAM k, bool ctrl, bool shift, bool alt); void chr(wchar_t c); void pasteText(); void wheel(float n, bool ctrl, bool shift, bool horiz); void lbDown(float x, float y); void lbUp(float x, float y); void mouseMove(float x, float y, bool nc = false); void dbl(float x, float y);
    float W() const { return (float)g.vw; } float H() const { return (float)g.vh; }
    float D(float v) const { return roundf(v * S); }
};
extern App* gApp;
