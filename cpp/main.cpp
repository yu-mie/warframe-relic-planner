#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commctrl.h>
#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <thread>
#include <vector>
#include "engine.hpp"
#include "ui_theme.hpp"
#include "ui_report.hpp"

using namespace std;

// ---------------------------------------------------------------------------
// UI Shell (left sidebar + topbar) for the Warframe Relic Planner.
// Right-hand report is painted by ui::paintReport (cpp/ui_report.cpp).
// Baseline client area: 1416 x 940. Resizable; sidebar and report scroll
// independently with the mouse wheel.
// ---------------------------------------------------------------------------

static const int TOPBAR_H = 74;
static const int SIDE_X = 24;
static const int SIDE_W = 392;
static const int SIDE_TOP = 94;
static const int SIDE_BOTTOM_PAD = 16;
static const int REPORT_X = 438;
static const int REPORT_RIGHT_PAD = 24;
static const int CARD_W = 387;
static const int INNER_W = 355;

static const COLORREF C_CARD_TOP = RGB(16, 25, 44);
static const COLORREF C_CARD_BOT = RGB(10, 15, 29);
static const COLORREF C_PANEL_BG = RGB(12, 19, 35);
static const COLORREF C_CHIP_BG = RGB(13, 20, 36);
static const COLORREF C_CHIP_BORDER = RGB(33, 44, 69);
static const COLORREF C_INPUT_BORDER = RGB(32, 42, 63);
static const COLORREF C_INPUT_FOCUS = RGB(64, 138, 167);
static const COLORREF C_GHOST_BG = RGB(24, 35, 56);
static const COLORREF C_BTN_TEXT = RGB(26, 18, 5);
static const COLORREF C_GOLD_EDGE = RGB(82, 68, 42);
static const COLORREF C_GOLD_BG = RGB(30, 29, 32);
static const COLORREF C_VIOLET_EDGE = RGB(62, 56, 101);
static const COLORREF C_VIOLET_BG = RGB(25, 28, 49);
static const COLORREF C_RULE = RGB(28, 38, 60);
static const COLORREF C_GOLD_BORDER_SOFT = RGB(82, 68, 42);
static const COLORREF C_CYAN_BORDER_SOFT = RGB(41, 82, 99);

static const char* COMP_LABELS[6] = { "4 光辉", "2 光辉 2 完整", "2 光辉 2 垃圾", "4 无瑕", "4 完整", "2 完整 2 垃圾" };

static const char* NOTE_SIDE = "副目标会自动优先最落后 / 最稀缺的缺口；已足够下一套的副目标部件不会被顺手捡。未设为主目标/副目标的套装仍作为普通副产物候选（满足触发规则才补齐）。";
static const char* NOTE_TEAM = "分别选择开常见 / 罕见 / 稀有奖励时的 4 人精炼组合（4 光辉、2 光辉 2 完整、2 光辉 2 垃圾、4 无瑕、4 完整、2 完整 2 垃圾）。每轮 4 人同开一个遗物，开哪个遗物由软件按当前目标缺口自动选择；每轮从 4 份奖励中只选择 1 份进入库存。";

static const int F_NONE = -1;
static const int F_TRIALS = 0;
static const int F_BUDGET = 1;
static const int F_DEPTH = 2;
static const int F_MAXSETS = 3;
static const int F_MINEXIST = 4;
static const int F_MAXMISSING = 5;
static const int F_RATIO = 6;
static const int F_GOALCOUNT = 100;

static const int CB_NONE = -1;
static const int CB_PERIOD = 0;
static const int CB_MAIN_SET = 1;
static const int CB_SIDE_SET = 2;
static const int CB_TEAM0 = 3;

static COLORREF mixColor(COLORREF a, COLORREF b, double t) {
  if (t < 0) t = 0;
  if (t > 1) t = 1;
  int r = (int)(GetRValue(a) * (1 - t) + GetRValue(b) * t + 0.5);
  int g = (int)(GetGValue(a) * (1 - t) + GetGValue(b) * t + 0.5);
  int bl = (int)(GetBValue(a) * (1 - t) + GetBValue(b) * t + 0.5);
  return RGB(r, g, bl);
}
static int clampI(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Rounded card filled with a vertical gradient and a 1px border.
static void gradRound(HDC dc, int x, int y, int w, int h, COLORREF top, COLORREF bot, COLORREF border, int r) {
  if (w <= 0 || h <= 0) return;
  int saved = SaveDC(dc);
  BeginPath(dc);
  RoundRect(dc, x, y, x + w, y + h, r, r);
  EndPath(dc);
  SelectClipPath(dc, RGN_AND);
  TRIVERTEX vtx[2];
  vtx[0].x = x; vtx[0].y = y;
  vtx[0].Red = (COLOR16)(GetRValue(top) << 8); vtx[0].Green = (COLOR16)(GetGValue(top) << 8); vtx[0].Blue = (COLOR16)(GetBValue(top) << 8); vtx[0].Alpha = 0xFF00;
  vtx[1].x = x + w; vtx[1].y = y + h;
  vtx[1].Red = (COLOR16)(GetRValue(bot) << 8); vtx[1].Green = (COLOR16)(GetGValue(bot) << 8); vtx[1].Blue = (COLOR16)(GetBValue(bot) << 8); vtx[1].Alpha = 0xFF00;
  GRADIENT_RECT gr; gr.UpperLeft = 0; gr.LowerRight = 1;
  GradientFill(dc, vtx, 2, &gr, 1, GRADIENT_FILL_RECT_V);
  RestoreDC(dc, saved);
  HPEN pen = CreatePen(PS_SOLID, 1, border);
  HGDIOBJ op = SelectObject(dc, pen);
  HGDIOBJ ob = SelectObject(dc, GetStockObject(HOLLOW_BRUSH));
  RoundRect(dc, x, y, x + w, y + h, r, r);
  SelectObject(dc, op);
  SelectObject(dc, ob);
  DeleteObject(pen);
}

struct R4 {
  int x = 0, y = 0, w = 0, h = 0;
  bool in(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};
static R4 mkR(int x, int y, int w, int h) { R4 r; r.x = x; r.y = y; r.w = w; r.h = h; return r; }

struct PeriodMeta {
  string badge;
  string title;
  string date;
  vector<string> frames;
};

struct JobResult { SimResult r; };

// Layout rects are in sidebar-content coordinates (x from sidebar left, y from
// the top of card 00). Client x = SIDE_X + x, client y = SIDE_TOP - sideScroll + y.
struct Layout {
  int cardY[6] = {0,0,0,0,0,0};
  int cardH[6] = {0,0,0,0,0,0};
  int sideContentH = 0;
  R4 periodCombo, verifyBtn;
  int curPeriodY = 51, curPeriodH = 88, nextPeriodY = 147, nextPeriodH = 115;
  int schemeLabelY = 271, verifyTextY = 389;
  vector<int> mainRowY;
  vector<R4> mainCount, mainRemove;
  vector<int> mainSet;
  int mainAddY = 0;
  R4 mainAddCombo, mainAddBtn;
  int div1Y = 0;
  int sub2Y = 0;
  vector<int> sideRowY;
  vector<R4> sideRemove;
  vector<int> sideSet;
  int note1Y = 0;
  int sideAddY = 0;
  R4 sideAddCombo, sideAddBtn;
  int note2Y = 0, note2H = 0;
  R4 inTrials, inBudget, runBtn, statusR;
  R4 chkBackfill, inDepth, inMaxSets, inMinExist, inMaxMissing, inRatio, chkAllowNew;
  int hintY3 = 0, hintH3 = 0;
  R4 teamCombo[3];
  int note4Y = 0, note4H = 0;
  R4 relicViewport;
  int relicContentH = 0;
};

static bool parseIntStrict(const string& s, long long& out) {
  if (s.empty() || s.size() > 12) return false;
  long long v = 0;
  for (size_t i = 0; i < s.size(); ++i) {
    char c = s[i];
    if (c < 48 || c > 57) return false;
    v = v * 10 + (c - 48);
    if (v > 4000000000LL) return false;
  }
  out = v; return true;
}
static bool parseDoubleStrict(const string& s, double& out) {
  if (s.empty()) return false;
  char* end = nullptr;
  errno = 0;
  double v = strtod(s.c_str(), &end);
  if (end == s.c_str() || (end && *end != 0)) return false;
  if (!std::isfinite(v) || v < 0) return false;
  out = v; return true;
}

typedef BOOL (WINAPI *PFN_AlphaBlend)(HDC, int, int, int, int, HDC, int, int, int, int, BLENDFUNCTION);
static PFN_AlphaBlend g_alphaBlend = nullptr;
static bool g_alphaTried = false;
static HDC g_bdDC = nullptr;
static HBITMAP g_bdBmp = nullptr;
static HGDIOBJ g_bdOld = nullptr;
static void paintBackdrop(HDC dc, int w, int h) {
  if (!g_alphaTried) {
    g_alphaTried = true;
    HMODULE m = LoadLibraryW(L"msimg32.dll");
    if (m) g_alphaBlend = reinterpret_cast<PFN_AlphaBlend>(reinterpret_cast<void*>(GetProcAddress(m, "AlphaBlend")));
  }
  if (!g_alphaBlend) return;
  if (!g_bdDC) {
    g_bdDC = CreateCompatibleDC(dc);
    BITMAPINFO bmi;
    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = 1;
    bmi.bmiHeader.biHeight = 1;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    g_bdBmp = CreateDIBSection(dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (g_bdBmp) {
      if (bits) { unsigned char* p = (unsigned char*)bits; p[0] = 12; p[1] = 5; p[2] = 2; p[3] = 255; }
      g_bdOld = SelectObject(g_bdDC, g_bdBmp);
    }
  }
  if (!g_bdBmp) return;
  (void)g_bdOld;
  BLENDFUNCTION bf;
  bf.BlendOp = AC_SRC_OVER;
  bf.BlendFlags = 0;
  bf.SourceConstantAlpha = 190;
  bf.AlphaFormat = 0;
  g_alphaBlend(dc, 0, 0, w, h, g_bdDC, 0, 0, 1, 1, bf);
}

static void appendBench(const string& line);

struct App {
  HWND hwnd = nullptr;
  int clientW = 1416, clientH = 940;

  struct FP { HFONT lat = nullptr; HFONT cjk = nullptr; };
  FP fp11, fp12, fp13, fp13s, fp15s, fp14b, fp18b, fp18s, fp20b;
  FP mp11, mp11b, mp12, mp13;
  HFONT fGlyph15 = nullptr, fGlyph22 = nullptr;
  HDC measureDC = nullptr;

  vector<PeriodData> periods;
  vector<ScenarioData> scenarios;
  int periodIdx = 0;
  int scenarioIndex = 0;
  vector<pair<int,int>> mainGoals;
  vector<int> sideGoals;

  string trialsStr = "25000";
  string budgetStr = "1000";
  string depthStr = "2";
  string maxSetsStr = "10";
  string minExistStr = "2";
  string maxMissingStr = "2";
  string ratioStr = "0.80";
  bool backfill = false;
  bool allowNew = false;
  array<int,3> team = {4, 0, 0};

  int mainAddSel = -1;
  int sideAddSel = -1;

  int sideScroll = 0;
  int relicScroll = 0;
  int reportScroll = 0;

  int editField = F_NONE;
  string editBuffer;
  int editAnchor = 0;
  int editCaret = 0;
  bool editDragging = false;
  wchar_t editSwallowChar = 0;

  int reportMouseX = -1;
  int reportMouseY = -1;
  bool reportMouseIn = false;
  int reportHoverB = -1;      // budget index of the currently displayed overlay; -1 = none
  int reportPendX = -1;
  int reportPendY = -1;
  bool reportPend = false;
  bool reportHoverTimer = false; // WM_TIMER 4 coalescing pending

  int openCombo = CB_NONE;
  int comboScroll = 0;
  int comboHover = -1;

  bool verifyShown = false;
  string verifyTime;

  bool running = false;
  ULONGLONG runStart = 0;
  int runTrials = 0;
  SimResult result;
  bool hasResult = false;
  bool stale = false;
  bool dirtyDuringRun = false;
  string errorText;
  string resultHash;
  int selectedMetric = -1;

  string toastText;
  ULONGLONG toastUntil = 0;

  ULONGLONG sideScrollUntil = 0;
  ULONGLONG reportScrollUntil = 0;
  int hoverGutter = 0;
  bool warnOpen = false;

  Layout L;

  // ------------------------------------------------- paint caches (cycle 3)
  HDC bgDC = nullptr; HBITMAP bgBmp = nullptr; HGDIOBJ bgOld = nullptr; int bgW = 0, bgH = 0;
  HDC backDC = nullptr; HBITMAP backBmp = nullptr; HGDIOBJ backOld = nullptr; int backW = 0, backH = 0;
  HDC reportCacheDC = nullptr; HBITMAP reportCacheBmp = nullptr; HGDIOBJ reportCacheOld = nullptr;
  int reportCacheW = 0, reportCacheH = 0, reportCacheContentH = 0;
  bool reportCacheValid = false;

  // ---------------------------------------------------------------- fonts
  // Sans follows the original stack: Segoe UI for Latin, Microsoft YaHei UI for
  // CJK (GDI font-linking renders CJK wider under Segoe UI, so runs are drawn
  // with the right face explicitly to keep the original layout metrics).
  // Mono follows the original --mono: Cascadia Code (digits/Latin).
  void createFonts() {
    auto mk = [](int px, int weight, const wchar_t* face) -> HFONT {
      return CreateFontW(-px, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                         DEFAULT_PITCH, face);
    };
    auto pair = [&](int px, int weight) -> FP {
      FP f;
      f.lat = mk(px, weight, L"Segoe UI");
      f.cjk = mk(px, weight, L"Microsoft YaHei UI");
      return f;
    };
    auto mono = [&](int px, int weight) -> FP {
      FP f;
      f.lat = mk(px, weight, L"Cascadia Code");
      f.cjk = mk(px, weight, L"Microsoft YaHei UI");
      return f;
    };
    fp11 = pair(12, FW_NORMAL);   // 描述/副文案 12
    fp12 = pair(12, FW_NORMAL);   // 描述/副文案 12
    fp13 = pair(14, FW_NORMAL);   // 正文 14
    fp13s = pair(14, FW_SEMIBOLD); // 正文强调 14
    fp15s = pair(16, FW_SEMIBOLD); // 标题/强调 16
    fp14b = pair(16, FW_BOLD);     // 卡片标题 16
    fp18b = pair(18, FW_BOLD);
    fp18s = pair(18, FW_SEMIBOLD);
    fp20b = pair(20, FW_BOLD);
    mp11 = mono(12, FW_NORMAL);
    mp11b = mono(12, FW_BOLD);
    mp12 = mono(12, FW_NORMAL);
    mp13 = mono(14, FW_NORMAL);
    fGlyph15 = mk(16, FW_NORMAL, L"Segoe UI Symbol");
    fGlyph22 = mk(22, FW_NORMAL, L"Segoe UI Symbol");
    measureDC = CreateCompatibleDC(nullptr);
  }
  void destroyFonts() {
    FP fps[] = { fp11, fp12, fp13, fp13s, fp15s, fp14b, fp18b, fp18s, fp20b, mp11, mp11b, mp12, mp13 };
    for (int i = 0; i < (int)(sizeof(fps) / sizeof(fps[0])); ++i) {
      if (fps[i].lat) DeleteObject(fps[i].lat);
      if (fps[i].cjk) DeleteObject(fps[i].cjk);
    }
    if (fGlyph15) DeleteObject(fGlyph15);
    if (fGlyph22) DeleteObject(fGlyph22);
    if (measureDC) { DeleteDC(measureDC); measureDC = nullptr; }
  }
  void destroyCaches() {
    if (reportCacheDC) { if (reportCacheOld) SelectObject(reportCacheDC, reportCacheOld); DeleteDC(reportCacheDC); reportCacheDC = nullptr; reportCacheOld = nullptr; }
    if (reportCacheBmp) { DeleteObject(reportCacheBmp); reportCacheBmp = nullptr; }
    if (bgDC) { if (bgOld) SelectObject(bgDC, bgOld); DeleteDC(bgDC); bgDC = nullptr; bgOld = nullptr; }
    if (bgBmp) { DeleteObject(bgBmp); bgBmp = nullptr; }
    if (backDC) { if (backOld) SelectObject(backDC, backOld); DeleteDC(backDC); backDC = nullptr; backOld = nullptr; }
    if (backBmp) { DeleteObject(backBmp); backBmp = nullptr; }
    bgW = bgH = backW = backH = 0;
    reportCacheW = reportCacheH = reportCacheContentH = 0;
    reportCacheValid = false;
  }
  ~App() { destroyFonts(); destroyCaches(); }

  // ------------------------------------------------------ text rendering
  static bool isCjk(wchar_t ch) {
    unsigned int c = (unsigned int)ch;
    return (c >= 0x2E80 && c <= 0x9FFF) || (c >= 0xF900 && c <= 0xFAFF) ||
           (c >= 0xFF00 && c <= 0xFFEF) || (c >= 0x3000 && c <= 0x303F) ||
           (c >= 0x20000 && c <= 0x2FA1F);
  }
  struct TxtRun { wstring ws; bool cjk = false; };
  void makeRuns(const wstring& ws, vector<TxtRun>& out) {
    out.clear();
    for (size_t i = 0; i < ws.size(); ++i) {
      bool cj = isCjk(ws[i]);
      if (out.empty() || out.back().cjk != cj) { TxtRun r; r.cjk = cj; r.ws.push_back(ws[i]); out.push_back(r); }
      else out.back().ws.push_back(ws[i]);
    }
  }
  int runW(const wstring& ws, bool cjk, const FP& f, int extra) {
    HFONT fnt = cjk ? f.cjk : f.lat;
    HGDIOBJ old = SelectObject(measureDC, fnt);
    SIZE sz; sz.cx = 0; sz.cy = 0;
    if (!ws.empty()) GetTextExtentPoint32W(measureDC, ws.c_str(), (int)ws.size(), &sz);
    SelectObject(measureDC, old);
    return sz.cx + (int)ws.size() * extra;
  }
  int dwW(const FP& f, const wstring& ws, int extra = 0) {
    vector<TxtRun> runs; makeRuns(ws, runs);
    int total = 0;
    for (size_t i = 0; i < runs.size(); ++i) total += runW(runs[i].ws, runs[i].cjk, f, extra);
    return total;
  }
  int dw(const FP& f, const string& s, int extra = 0) { return dwW(f, ui::W(s), extra); }
  wstring truncW(const FP& f, const wstring& ws, int maxW, int extra) {
    if (maxW <= 0) return wstring();
    int ew = dwW(f, L"…", extra);
    wstring cur = ws;
    while (!cur.empty() && dwW(f, cur, extra) + ew > maxW) cur.pop_back();
    cur += L"…";
    return cur;
  }
  void drawRuns(HDC dc, const FP& f, const wstring& ws, int x, int y, int w, int h, COLORREF col, bool vcenter, int extra) {
    vector<TxtRun> runs; makeRuns(ws, runs);
    int cx = x;
    for (size_t i = 0; i < runs.size(); ++i) {
      HFONT fnt = runs[i].cjk ? f.cjk : f.lat;
      int rw = runW(runs[i].ws, runs[i].cjk, f, extra);
      HGDIOBJ old = SelectObject(dc, fnt);
      int oldEx = SetTextCharacterExtra(dc, extra);
      SetTextColor(dc, col);
      SetBkMode(dc, TRANSPARENT);
      RECT rr; rr.left = cx; rr.top = y; rr.right = cx + rw + 120; rr.bottom = y + h;
      UINT fl = DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | (vcenter ? DT_VCENTER : DT_TOP);
      DrawTextW(dc, runs[i].ws.c_str(), (int)runs[i].ws.size(), &rr, fl);
      SetTextCharacterExtra(dc, oldEx);
      SelectObject(dc, old);
      cx += rw;
    }
    (void)w;
  }
  void dtext(HDC dc, const string& s, int x, int y, int w, int h, COLORREF col, HFONT f, UINT flags = DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS) {
    ui::text(dc, s, x, y, w, h, col, f, flags);
  }
  void dtext(HDC dc, const string& s, int x, int y, int w, int h, COLORREF col, const FP& f, UINT flags = DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS, int extra = 0) {
    if (s.empty()) return;
    wstring ws = ui::W(s);
    bool centered = (flags & DT_CENTER) != 0;
    bool right = (flags & DT_RIGHT) != 0;
    bool vcenter = (flags & DT_VCENTER) != 0;
    bool ell = (flags & DT_END_ELLIPSIS) != 0;
    int total = dwW(f, ws, extra);
    if (ell && total > w) { ws = truncW(f, ws, w, extra); total = dwW(f, ws, extra); }
    int cx = x;
    if (centered) cx = x + (w - total) / 2;
    else if (right) cx = x + w - total;
    if (cx < x) cx = x;
    drawRuns(dc, f, ws, cx, y, w, h, col, vcenter, extra);
  }
  void wrapRuns(const FP& f, const wstring& ws, int maxW, vector<wstring>& out) {
    struct Tok { wstring s; int kind; };
    vector<Tok> toks;
    for (size_t i = 0; i < ws.size();) {
      wchar_t ch = ws[i];
      if (ch == L'\n') { Tok t; t.s = wstring(1, ch); t.kind = 2; toks.push_back(t); ++i; continue; }
      if (ch == L' ') { Tok t; t.s = wstring(1, ch); t.kind = 1; toks.push_back(t); ++i; continue; }
      if (isCjk(ch)) { Tok t; t.s = wstring(1, ch); t.kind = 0; toks.push_back(t); ++i; continue; }
      size_t j = i;
      while (j < ws.size() && ws[j] != L' ' && ws[j] != L'\n' && !isCjk(ws[j])) ++j;
      Tok t; t.s = ws.substr(i, j - i); t.kind = 0; toks.push_back(t);
      i = j;
    }
    out.clear();
    wstring cur; int curW = 0;
    for (size_t i = 0; i < toks.size(); ++i) {
      const Tok& t = toks[i];
      if (t.kind == 2) { out.push_back(cur); cur.clear(); curW = 0; continue; }
      int twv = dwW(f, t.s);
      if (t.kind == 1) {
        if (cur.empty()) continue;
        if (curW + twv > maxW) { out.push_back(cur); cur.clear(); curW = 0; continue; }
        cur += t.s; curW += twv; continue;
      }
      if (!cur.empty() && curW + twv > maxW) {
        while (!cur.empty() && cur.back() == L' ') cur.pop_back();
        out.push_back(cur); cur.clear(); curW = 0;
      }
      if (twv > maxW) {
        for (size_t k = 0; k < t.s.size(); ++k) {
          wstring cw(1, t.s[k]);
          int cwid = dwW(f, cw);
          if (!cur.empty() && curW + cwid > maxW) { out.push_back(cur); cur.clear(); curW = 0; }
          cur += cw; curW += cwid;
        }
        continue;
      }
      cur += t.s; curW += twv;
    }
    if (!cur.empty()) out.push_back(cur);
  }
  int dwrapH(const FP& f, const string& s, int width, int lineH) {
    vector<wstring> lines; wrapRuns(f, ui::W(s), width, lines);
    int n = (int)lines.size(); if (n < 1) n = 1;
    return n * lineH;
  }
  void dwrap(HDC dc, const FP& f, const string& s, int x, int y, int w, COLORREF col, int lineH) {
    vector<wstring> lines; wrapRuns(f, ui::W(s), w, lines);
    for (size_t i = 0; i < lines.size(); ++i) drawRuns(dc, f, lines[i], x, y + (int)i * lineH, w, lineH, col, false, 0);
  }

  int tw(HFONT f, const string& s) {
    HGDIOBJ old = SelectObject(measureDC, f);
    wstring ws = ui::W(s);
    SIZE sz; sz.cx = 0; sz.cy = 0;
    if (!ws.empty()) GetTextExtentPoint32W(measureDC, ws.c_str(), (int)ws.size(), &sz);
    SelectObject(measureDC, old);
    return sz.cx;
  }

  // ------------------------------------------------------------ data helpers
  PeriodMeta periodMeta(int idx) {
    string id = idx >= 0 && idx < (int)periods.size() ? periods[idx].id : string("current");
    PeriodMeta m;
    if (id == "next") {
      m.badge = "下一期";
      m.title = "2027 Prime 重生新年活动";
      m.date = "2027-01-08 03:00 至 2027-02-05 03:00";
      m.frames = { "Limbo Prime", "Trinity Prime", "Atlas Prime", "Vauban Prime", "Gauss Prime", "Grendel Prime", "Chroma Prime", "Zephyr Prime" };
    } else {
      m.badge = "当期";
      m.title = "";
      m.date = "2026-11-27 03:00 至 2027-01-08 03:20";
      m.frames = { "Sevagoth Prime", "Hydroid Prime" };
    }
    return m;
  }

  bool isMainGoal(int s) const {
    for (size_t i = 0; i < mainGoals.size(); ++i) if (mainGoals[i].first == s) return true;
    return false;
  }
  bool isSideGoal(int s) const {
    for (size_t i = 0; i < sideGoals.size(); ++i) if (sideGoals[i] == s) return true;
    return false;
  }
  void availableSets(vector<int>& out) {
    out.clear();
    if (periodIdx < 0 || periodIdx >= (int)periods.size()) return;
    const PeriodData& pd = periods[periodIdx];
    for (int s = 0; s < (int)pd.sets.size(); ++s) {
      if (!isMainGoal(s) && !isSideGoal(s)) out.push_back(s);
    }
  }
  void ensureAddSel() {
    vector<int> av; availableSets(av);
    if (std::find(av.begin(), av.end(), mainAddSel) == av.end()) mainAddSel = av.empty() ? -1 : av.front();
    if (std::find(av.begin(), av.end(), sideAddSel) == av.end()) sideAddSel = av.empty() ? -1 : av.front();
  }

  void getComboItems(int combo, vector<string>& labels, vector<int>& values, int& sel) {
    labels.clear(); values.clear(); sel = -1;
    if (combo == CB_PERIOD) {
      labels.push_back("当期"); values.push_back(0);
      labels.push_back("下一期"); values.push_back(1);
      sel = periodIdx;
    } else if (combo == CB_MAIN_SET || combo == CB_SIDE_SET) {
      vector<int> av; availableSets(av);
      const PeriodData& pd = periods[periodIdx];
      for (size_t i = 0; i < av.size(); ++i) {
        int s = av[i];
        labels.push_back(pd.sets[s].name + "（" + to_string((int)pd.sets[s].parts.size()) + " 部件）");
        values.push_back(s);
      }
      sel = (combo == CB_MAIN_SET) ? mainAddSel : sideAddSel;
    } else if (combo >= CB_TEAM0 && combo <= CB_TEAM0 + 2) {
      int k = combo - CB_TEAM0;
      for (int i = 0; i < 6; ++i) { labels.push_back(COMP_LABELS[i]); values.push_back(i); }
      sel = team[k];
    }
  }

  string fieldValue(int f) {
    switch (f) {
      case F_TRIALS: return trialsStr;
      case F_BUDGET: return budgetStr;
      case F_DEPTH: return depthStr;
      case F_MAXSETS: return maxSetsStr;
      case F_MINEXIST: return minExistStr;
      case F_MAXMISSING: return maxMissingStr;
      case F_RATIO: return ratioStr;
      default:
        if (f >= F_GOALCOUNT) {
          int i = f - F_GOALCOUNT;
          if (i >= 0 && i < (int)mainGoals.size()) return to_string(mainGoals[i].second);
        }
        return "";
    }
  }

  void applyField(int f, const string& b, bool& changed) {
    changed = false;
    auto setStr = [&](string& dst) { if (dst != b) { dst = b; changed = true; } };
    switch (f) {
      case F_TRIALS: setStr(trialsStr); break;
      case F_BUDGET: setStr(budgetStr); break;
      case F_DEPTH: setStr(depthStr); break;
      case F_MAXSETS: setStr(maxSetsStr); break;
      case F_MINEXIST: setStr(minExistStr); break;
      case F_MAXMISSING: setStr(maxMissingStr); break;
      case F_RATIO: setStr(ratioStr); break;
      default:
        if (f >= F_GOALCOUNT) {
          int i = f - F_GOALCOUNT;
          long long v = 1;
          parseIntStrict(b, v);
          if (v < 1) v = 1;
          if (v > 9999) v = 9999;
          if (i >= 0 && i < (int)mainGoals.size() && mainGoals[i].second != (int)v) {
            mainGoals[i].second = (int)v;
            changed = true;
          }
        }
        break;
    }
  }

  void markDirty() {
    if (running) dirtyDuringRun = true;
    if (hasResult) { stale = true; invalidateReportCache(); }
  }
  void startEdit(int f, const string& cur) {
    editField = f;
    editBuffer = cur;
    editAnchor = editCaret = (int)cur.size();
    editDragging = false;
    editSwallowChar = 0;
    openCombo = CB_NONE;
    comboHover = -1;
    InvalidateRect(hwnd, nullptr, FALSE);
  }
  void commitEdit() {
    if (editField == F_NONE) return;
    int f = editField;
    string b = editBuffer;
    editField = F_NONE;
    editDragging = false;
    editSwallowChar = 0;
    if (GetCapture() == hwnd) ReleaseCapture();
    bool changed = false;
    applyField(f, b, changed);
    if (changed) markDirty();
    InvalidateRect(hwnd, nullptr, FALSE);
  }
  int editSelLo() const { return min(editAnchor, editCaret); }
  int editSelHi() const { return max(editAnchor, editCaret); }
  void editClampSel() {
    int n = (int)editBuffer.size();
    editCaret = clampI(editCaret, 0, n);
    editAnchor = clampI(editAnchor, 0, n);
  }
  bool fieldRectClient(int f, R4& out) {
    R4 r;
    if (f == F_TRIALS) r = L.inTrials;
    else if (f == F_BUDGET) r = L.inBudget;
    else if (f == F_DEPTH) r = L.inDepth;
    else if (f == F_MAXSETS) r = L.inMaxSets;
    else if (f == F_MINEXIST) r = L.inMinExist;
    else if (f == F_MAXMISSING) r = L.inMaxMissing;
    else if (f == F_RATIO) r = L.inRatio;
    else if (f >= F_GOALCOUNT) {
      int i = f - F_GOALCOUNT;
      if (i < 0 || i >= (int)L.mainCount.size()) return false;
      r = L.mainCount[i];
    } else return false;
    out.x = SIDE_X + r.x; out.y = SIDE_TOP - sideScroll + r.y; out.w = r.w; out.h = r.h;
    return true;
  }
  int editCaretAtX(int clientX) {
    R4 r;
    if (!fieldRectClient(editField, r)) return (int)editBuffer.size();
    int tx = r.x + 10;
    int rel = clientX - tx;
    int n = (int)editBuffer.size();
    int best = 0, bestD = abs(rel);
    for (int i = 1; i <= n; ++i) {
      int wpx = dw(mp13, editBuffer.substr(0, i));
      int d = abs(rel - wpx);
      if (d < bestD) { bestD = d; best = i; }
    }
    return best;
  }
  void copyEditSelection() {
    int lo = editSelLo(), hi = editSelHi();
    if (lo >= hi) return;
    wstring ws = ui::W(editBuffer.substr(lo, hi - lo));
    if (ws.empty()) return;
    if (!OpenClipboard(hwnd)) return;
    EmptyClipboard();
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, (ws.size() + 1) * sizeof(wchar_t));
    if (hMem) {
      void* p = GlobalLock(hMem);
      if (p) { memcpy(p, ws.c_str(), (ws.size() + 1) * sizeof(wchar_t)); GlobalUnlock(hMem); SetClipboardData(CF_UNICODETEXT, hMem); }
      else GlobalFree(hMem);
    }
    CloseClipboard();
  }
  bool onEditKey(UINT vk) {
    if (editField == F_NONE) return false;
    editClampSel();
    bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    int n = (int)editBuffer.size();
    int lo = editSelLo(), hi = editSelHi();
    auto setPos = [&](int pos, bool extend) {
      editCaret = clampI(pos, 0, n);
      if (!extend) editAnchor = editCaret;
      InvalidateRect(hwnd, nullptr, FALSE);
    };
    auto delSel = [&]() -> bool {
      if (editAnchor == editCaret) return false;
      editBuffer.erase(lo, hi - lo);
      editAnchor = editCaret = clampI(lo, 0, (int)editBuffer.size());
      InvalidateRect(hwnd, nullptr, FALSE);
      return true;
    };
    if (vk == VK_LEFT) {
      if (ctrl) { int p = editCaret; while (p > 0 && editBuffer[p - 1] == ' ') --p; while (p > 0 && editBuffer[p - 1] != ' ') --p; setPos(p, shift); }
      else if (editAnchor != editCaret && !shift) setPos(lo, false);
      else setPos(editCaret - 1, shift);
      return true;
    }
    if (vk == VK_RIGHT) {
      if (ctrl) { int p = editCaret; while (p < n && editBuffer[p] == ' ') ++p; while (p < n && editBuffer[p] != ' ') ++p; setPos(p, shift); }
      else if (editAnchor != editCaret && !shift) setPos(hi, false);
      else setPos(editCaret + 1, shift);
      return true;
    }
    if (vk == VK_HOME) { setPos(0, shift); return true; }
    if (vk == VK_END) { setPos(n, shift); return true; }
    if (vk == VK_BACK) {
      if (!delSel() && editCaret > 0) { editBuffer.erase(editCaret - 1, 1); editAnchor = editCaret = editCaret - 1; InvalidateRect(hwnd, nullptr, FALSE); }
      editSwallowChar = 8; // TranslateMessage will also post WM_CHAR 8; ignore it once
      return true;
    }
    if (vk == VK_DELETE) {
      if (!delSel() && editCaret < n) { editBuffer.erase(editCaret, 1); editAnchor = editCaret; InvalidateRect(hwnd, nullptr, FALSE); }
      return true;
    }
    if (ctrl && vk == 'A') { editAnchor = 0; editCaret = n; InvalidateRect(hwnd, nullptr, FALSE); return true; }
    if (ctrl && vk == 'C') { copyEditSelection(); return true; }
    return false;
  }
  void onChar(wchar_t ch) {
    if (editField == F_NONE) return;
    if (editSwallowChar != 0) { wchar_t sc = editSwallowChar; editSwallowChar = 0; if (ch == sc) return; }
    editClampSel();
    bool hasSel = editAnchor != editCaret;
    auto delSel = [&]() {
      if (!hasSel) return;
      int lo = editSelLo(), hi = editSelHi();
      editBuffer.erase(lo, hi - lo);
      editAnchor = editCaret = lo;
      hasSel = false;
    };
    if (ch == 8) {
      if (hasSel) delSel();
      else if (editCaret > 0) { editBuffer.erase(editCaret - 1, 1); editAnchor = editCaret = editCaret - 1; }
    } else if (ch == 10 || ch == 13) {
      commitEdit();
      return;
    } else if (ch == 27) {
      editField = F_NONE;
      editDragging = false;
      if (GetCapture() == hwnd) ReleaseCapture();
    } else if (ch >= 32 && ch < 127) {
      char c = (char)ch;
      bool allow = (c >= 48 && c <= 57) || (editField == F_RATIO && c == 46);
      if (allow && editField == F_RATIO && c == 46) {
        string tmp = editBuffer;
        if (hasSel) tmp.erase(editSelLo(), editSelHi() - editSelLo());
        if (tmp.find('.') != string::npos) allow = false;
      }
      if (allow) {
        delSel();
        if (editBuffer.size() < 12) { editBuffer.insert(editBuffer.begin() + editCaret, c); ++editCaret; editAnchor = editCaret; }
      }
    }
    InvalidateRect(hwnd, nullptr, FALSE);
  }

  void showToast(const string& s, int ms = 2400) {
    toastText = s;
    toastUntil = GetTickCount64() + (ULONGLONG)ms;
    SetTimer(hwnd, 2, 200, nullptr);
    InvalidateRect(hwnd, nullptr, FALSE);
  }

  string backfillHintText() {
    if (!backfill) return "副产物补齐已关闭：只记录主目标过程中顺手获得的副产物。";
    if (sideGoals.empty()) return "未设置副目标：补齐候选只来自满足条件的普通副产物套装。";
    int n = (int)sideGoals.size();
    long long setsLL = 10; parseIntStrict(maxSetsStr, setsLL); int sets = (int)max(1LL, setsLL);
    long long depthLL = 2; parseIntStrict(depthStr, depthLL); int depth = (int)depthLL;
    int need = n * sets;
    if (depth < need) {
      return "当前副目标 " + to_string(n) + " 个 × 每套装上限 " + to_string(sets) + "：至少约 " + to_string(need) + " 层；普通副产物候选还会额外占用层数。当前 max_depth=" + to_string(depth) + "，很可能在清空队列前触发 depth_limit，主目标+补齐成功率会是 0（提高预算也无法解决）。";
    }
    return "当前副目标 " + to_string(n) + " 个 × 每套装上限 " + to_string(sets) + "：至少约 " + to_string(need) + " 层（普通副产物候选还会额外占用层数）；当前 max_depth=" + to_string(depth) + "。";
  }

  // ---------------------------------------------------------- config / run
  bool buildConfig(SimConfig& cfg, string& errOut) {
    vector<string> errs;
    long long tv = 0;
    if (!parseIntStrict(trialsStr, tv) || tv < 1 || tv > 1000000) errs.push_back("simulation.trials：模拟次数必须是 1~1,000,000 的整数");
    long long bv = 0;
    if (!parseIntStrict(budgetStr, bv) || bv < 0) errs.push_back("budget.value：预算上限必须是非负整数（遗物数量）");
    else if (bv > 100000) errs.push_back("budget.value：预算上限（每人遗物数，即最大开箱轮数）超过 100000，过大");
    long long dv = 0;
    if (!parseIntStrict(depthStr, dv) || dv < 0) errs.push_back("backfill.max_depth：必须是非负整数");
    else if (dv > 100) errs.push_back("backfill.max_depth：最大递归深度不能超过 100");
    long long msv = 0;
    if (!parseIntStrict(maxSetsStr, msv) || msv < 0) errs.push_back("backfill.max_sets_per_set：必须是非负整数");
    long long mev = 0;
    if (!parseIntStrict(minExistStr, mev) || mev < 0) errs.push_back("backfill.min_existing_parts：必须是非负整数");
    long long mmv = 0;
    if (!parseIntStrict(maxMissingStr, mmv) || mmv < 0) errs.push_back("backfill.max_missing_parts：必须是非负整数");
    double rv = 0;
    if (!parseDoubleStrict(ratioStr, rv)) errs.push_back("backfill.max_budget_ratio：预计补齐轮数占剩余预算比例上限必须是非负数字");
    if (!errs.empty()) {
      string s;
      for (size_t i = 0; i < errs.size(); ++i) { if (i) s += (char)10; s += errs[i]; }
      errOut = s;
      return false;
    }
    cfg = SimConfig();
    cfg.scenarioIndex = scenarioIndex;
    cfg.goals = mainGoals;
    cfg.sideGoals = sideGoals;
    cfg.trials = (int)tv;
    cfg.budget = (int)bv;
    cfg.team = team;
    cfg.backfillEnabled = backfill;
    cfg.maxDepth = (int)dv;
    cfg.maxSets = (int)msv;
    cfg.minExisting = (int)mev;
    cfg.maxMissing = (int)mmv;
    cfg.maxBudgetRatio = rv;
    cfg.allowNewCandidates = allowNew;
    errOut.clear();
    return true;
  }

  string hashConfig(const SimConfig& cfg) {
    unsigned long long h = 1469598103934665603ULL;
    auto mixStr = [&](const string& s) { for (size_t i = 0; i < s.size(); ++i) { h ^= (unsigned char)s[i]; h *= 1099511628211ULL; } };
    auto mixInt = [&](long long v) { mixStr(to_string(v)); mixStr(";"); };
    mixStr(scenarios.empty() ? string("") : scenarios[scenarioIndex].id);
    mixStr("|");
    for (size_t i = 0; i < cfg.goals.size(); ++i) { mixInt(cfg.goals[i].first); mixInt(cfg.goals[i].second); }
    mixStr("|");
    for (size_t i = 0; i < cfg.sideGoals.size(); ++i) mixInt(cfg.sideGoals[i]);
    mixStr("|"); mixInt(cfg.trials); mixInt(cfg.budget);
    mixStr("|"); mixInt(cfg.team[0]); mixInt(cfg.team[1]); mixInt(cfg.team[2]);
    mixStr("|"); mixInt(cfg.backfillEnabled ? 1 : 0); mixInt(cfg.maxDepth); mixInt(cfg.maxSets); mixInt(cfg.minExisting); mixInt(cfg.maxMissing);
    char rb[64]; snprintf(rb, sizeof(rb), "%.6f", cfg.maxBudgetRatio); mixStr(rb);
    mixStr("|"); mixInt(cfg.allowNewCandidates ? 1 : 0);
    char out[32]; snprintf(out, sizeof(out), "%012llx", h & 0xFFFFFFFFFFFFULL);
    return string(out);
  }

  void beginRun() {
    if (running) return;
    commitEdit();
    resetReportHover();
    invalidateReportCache();
    SimConfig cfg;
    string err;
    if (!buildConfig(cfg, err)) {
      errorText = err;
      hasResult = false;
      stale = false;
      dirtyDuringRun = false;
      reportScroll = 0;
      selectedMetric = -1;
      running = false;
      InvalidateRect(hwnd, nullptr, FALSE);
      return;
    }
    errorText.clear();
    running = true;
    stale = false;
    dirtyDuringRun = false;
    runStart = GetTickCount64();
    runTrials = cfg.trials;
    resultHash = hashConfig(cfg);
    PeriodData pd = periods[periodIdx >= 0 && periodIdx < (int)periods.size() ? periodIdx : 0];
    HWND h = hwnd;
    thread([h, pd, cfg]() {
      JobResult* jr = new JobResult();
      jr->r = runSimulation(pd, cfg);
      if (!PostMessageW(h, WM_APP + 2, 0, (LPARAM)jr)) delete jr;
    }).detach();
    SetTimer(hwnd, 1, 100, nullptr);
    InvalidateRect(hwnd, nullptr, FALSE);
  }

  void onRunDone(JobResult* jr) {
    if (!jr) return;
    result = jr->r;
    delete jr;
    hasResult = true;
    running = false;
    errorText.clear();
    stale = dirtyDuringRun;
    dirtyDuringRun = false;
    KillTimer(hwnd, 1);
    reportScroll = 0;
    selectedMetric = -1;
    resetReportHover();
    invalidateReportCache();
    InvalidateRect(hwnd, nullptr, FALSE);
  }

  string statusText() {
    if (!errorText.empty()) return "";
    if (running) return "正在运行 " + ui::fmtInt(runTrials) + " 次 trial…";
    if (hasResult) {
      char b[64]; snprintf(b, sizeof(b), "已完成 · 用时 %.2fs", result.elapsedSeconds);
      return string(b);
    }
    return "";
  }
  string metaText() {
    if (!hasResult) return "";
    char b[64]; snprintf(b, sizeof(b), "%.2f", result.elapsedSeconds);
    string s = ui::fmtInt(result.trials) + " 次 trial · 预算上限 " + to_string(result.budget) + " 遗物/人 · 用时 " + b + "s";
    if (!resultHash.empty()) s += " · 配置哈希 " + resultHash;
    return s;
  }

  void addMainGoal() {
    vector<int> av; availableSets(av);
    if (av.empty()) { showToast("没有可添加为主目标的套装"); return; }
    if (std::find(av.begin(), av.end(), mainAddSel) == av.end()) mainAddSel = av.front();
    mainGoals.push_back(make_pair(mainAddSel, 1));
    ensureAddSel();
    markDirty();
    InvalidateRect(hwnd, nullptr, FALSE);
  }
  void addSideGoal() {
    vector<int> av; availableSets(av);
    if (av.empty()) { showToast("没有可添加为副目标的套装"); return; }
    if (std::find(av.begin(), av.end(), sideAddSel) == av.end()) sideAddSel = av.front();
    sideGoals.push_back(sideAddSel);
    ensureAddSel();
    markDirty();
    InvalidateRect(hwnd, nullptr, FALSE);
  }
  void removeMainGoal(int i) {
    if (i >= 0 && i < (int)mainGoals.size()) { mainGoals.erase(mainGoals.begin() + i); ensureAddSel(); markDirty(); InvalidateRect(hwnd, nullptr, FALSE); }
  }
  void removeSideGoal(int i) {
    if (i >= 0 && i < (int)sideGoals.size()) { sideGoals.erase(sideGoals.begin() + i); ensureAddSel(); markDirty(); InvalidateRect(hwnd, nullptr, FALSE); }
  }

  void changePeriod(int pid) {
    if (pid == periodIdx) return;
    periodIdx = pid;
    int found = -1;
    if (pid >= 0 && pid < (int)periods.size()) {
      for (int i = 0; i < (int)scenarios.size(); ++i) {
        if (scenarios[i].period == periods[pid].id) { found = i; break; }
      }
    }
    if (found >= 0) {
      scenarioIndex = found;
      mainGoals = scenarios[found].goals;
    }
    sideGoals.clear();
    mainAddSel = -1; sideAddSel = -1;
    ensureAddSel();
    relicScroll = 0; reportScroll = 0; selectedMetric = -1;
    resetReportHover();
    invalidateReportCache();
    hasResult = false; stale = false; errorText.clear(); dirtyDuringRun = false;
    InvalidateRect(hwnd, nullptr, FALSE);
    beginRun();
  }

  void toggleVerify() {
    verifyShown = !verifyShown;
    if (verifyShown) {
      time_t t = time(nullptr);
      struct tm tmv;
      localtime_s(&tmv, &t);
      char buf[64];
      snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d", tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday, tmv.tm_hour, tmv.tm_min);
      verifyTime = buf;
      showToast("官方来源核对通过（内置快照）");
    }
    InvalidateRect(hwnd, nullptr, FALSE);
  }

  // ---------------------------------------------------------------- layout
  int periodChipRows(const PeriodMeta& pm, int w) {
    int px = 11, right = w - 11;
    int cx = px, rows = 1;
    for (size_t i = 0; i < pm.frames.size(); ++i) {
      int cw = dw(fp11, pm.frames[i]) + 12;
      if (cx + cw > right && cx > px) { cx = px; ++rows; }
      cx += cw + 4;
    }
    return rows;
  }
  void computeLayout() {
    L = Layout();
    ensureAddSel();
    int y = 0;

    // 00 Prime 重生
    L.cardY[0] = y;
    {
      PeriodMeta cur = periodMeta(0), nxt = periodMeta(1);
      int curH = 33 + periodChipRows(cur, INNER_W) * 26 + 17 + 12;
      int nxtH = 33 + periodChipRows(nxt, INNER_W) * 26 + 17 + 12;
      int py0 = 51;
      int py1 = py0 + curH + 8;
      int sch = py1 + nxtH + 9;
      L.curPeriodY = py0; L.curPeriodH = curH;
      L.nextPeriodY = py1; L.nextPeriodH = nxtH;
      L.schemeLabelY = sch;
      L.periodCombo = mkR(16, y + sch + 24, INNER_W, 38);
      L.verifyBtn = mkR(16, y + sch + 24 + 47, INNER_W, 38);
      L.verifyTextY = sch + 24 + 47 + 47;
      L.cardH[0] = sch + 24 + 47 + 38 + 25 + (verifyShown ? 84 : 0);
    }
    y += L.cardH[0] + 14;

    // 01 目标
    L.cardY[1] = y;
    {
      int cy = y;
      int yy = cy + 76;
      L.mainRowY.clear(); L.mainCount.clear(); L.mainRemove.clear(); L.mainSet.clear();
      for (int i = 0; i < (int)mainGoals.size(); ++i) {
        L.mainRowY.push_back(yy);
        L.mainCount.push_back(mkR(263, yy + 12, 62, 30));
        L.mainRemove.push_back(mkR(335, yy + 14, 26, 26));
        L.mainSet.push_back(mainGoals[i].first);
        yy += 55 + 7;
      }
      if (mainGoals.empty()) yy += 18; else yy -= 7;
      yy += 9;
      L.mainAddY = yy;
      L.mainAddCombo = mkR(16, yy, 247, 38);
      L.mainAddBtn = mkR(16 + 247 + 7, yy, INNER_W - 247 - 7, 38);
      yy += 38;
      yy += 14;
      L.div1Y = yy;
      yy += 1 + 14;
      L.sub2Y = yy;
      yy = L.sub2Y + 19 + (sideGoals.empty() ? 17 : 7);
      L.sideRowY.clear(); L.sideRemove.clear(); L.sideSet.clear();
      if (sideGoals.empty()) {
        L.note1Y = yy;
        yy += 18;
      } else {
        for (int i = 0; i < (int)sideGoals.size(); ++i) {
          L.sideRowY.push_back(yy);
          L.sideRemove.push_back(mkR(335, yy + 11, 26, 26));
          L.sideSet.push_back(sideGoals[i]);
          yy += 48 + 7;
        }
        yy -= 7;
      }
      yy += 9;
      L.sideAddY = yy;
      L.sideAddCombo = mkR(16, yy, 247, 38);
      L.sideAddBtn = mkR(16 + 247 + 7, yy, INNER_W - 247 - 7, 38);
      yy += 38;
      yy += 10;
      L.note2Y = yy;
      L.note2H = dwrapH(fp12, NOTE_SIDE, INNER_W, 18);
      yy = L.note2Y + L.note2H;
      L.cardH[1] = yy - cy + 17;
    }
    y = L.cardY[1] + L.cardH[1] + 14;

    // 02 模拟设置
    L.cardY[2] = y;
    L.cardH[2] = 216;
    L.inTrials = mkR(16, y + 73, 172, 38);
    L.inBudget = mkR(198, y + 73, 172, 38);
    L.runBtn = mkR(16, y + 126, INNER_W, 49);
    L.statusR = mkR(16, y + 182, INNER_W, 18);
    y += L.cardH[2] + 14;

    // 03 副产物补齐设置
    L.cardY[3] = y;
    {
      int c3 = y;
      L.chkBackfill = mkR(16, c3 + 50, 20, 22);
      int g3 = c3 + 80;
      L.inDepth = mkR(16, g3 + 23, 172, 38);
      L.inMaxSets = mkR(198, g3 + 23, 172, 38);
      L.inMinExist = mkR(16, g3 + 71 + 23, 172, 38);
      L.inMaxMissing = mkR(198, g3 + 71 + 23, 172, 38);
      L.inRatio = mkR(16, g3 + 142 + 23, 172, 38);
      L.chkAllowNew = mkR(198, g3 + 142 + 23, 20, 22);
      L.hintY3 = c3 + 293;
      L.hintH3 = dwrapH(fp12, backfillHintText(), INNER_W, 18);
      L.cardH[3] = (L.hintY3 - c3) + L.hintH3 + 16;
    }
    y = L.cardY[3] + L.cardH[3] + 14;

    // 04 组队构成
    L.cardY[4] = y;
    L.cardH[4] = 347;
    for (int k = 0; k < 3; ++k) {
      int rowTop = y + 51 + k * 68;
      L.teamCombo[k] = mkR(16, rowTop + 23, INNER_W, 37);
    }
    L.note4Y = y + 51 + 3 * 60 + 2 * 8 + 10;
    L.note4H = dwrapH(fp12, NOTE_TEAM, INNER_W, 18);
    y += L.cardH[4] + 14;

    // 05 遗物清单
    L.cardY[5] = y;
    L.cardH[5] = 498;
    L.relicViewport = mkR(16, y + 48, INNER_W, 430);
    y += L.cardH[5];
    L.sideContentH = y;

    // relic list content height
    int rh = 0;
    if (periodIdx >= 0 && periodIdx < (int)periods.size()) {
      const PeriodData& pd = periods[periodIdx];
      for (int i = 0; i < (int)pd.relics.size(); ++i) {
        rh += relicItem(nullptr, 0, 0, INNER_W, pd.relics[i], pd);
        if (i + 1 < (int)pd.relics.size()) rh += 8;
      }
    }
    L.relicContentH = rh;

    int sbViewH = clientH - SIDE_TOP - SIDE_BOTTOM_PAD;
    if (sbViewH < 1) sbViewH = 1;
    sideScroll = clampI(sideScroll, 0, max(0, L.sideContentH - sbViewH));
    relicScroll = clampI(relicScroll, 0, max(0, L.relicContentH - L.relicViewport.h));
  }

  // ---------------------------------------------------------- drawing utils
  void drawCardHead(HDC dc, int x, int y, const string& step, const string& title, const string& hint) {
    int hx = x + 16;
    int hy = y + 16;
    int sw = dw(mp11b, step) + 12;
    ui::roundRect(dc, hx, hy, sw, 18, C_GOLD_BG, C_GOLD_EDGE, 6, 1);
    dtext(dc, step, hx, hy, sw, 18, ui::GOLD, mp11b, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    dtext(dc, title, hx + sw + 8, hy - 3, 260, 24, ui::TEXT, fp14b, DT_LEFT | DT_TOP | DT_SINGLELINE);
    if (!hint.empty()) {
      dtext(dc, hint, x + 16, hy + 2, INNER_W, 18, ui::MUTED2, fp11, DT_RIGHT | DT_TOP | DT_SINGLELINE);
    }
  }

  void drawInput(HDC dc, int x, int y, int w, int h, const string& val, bool focused) {
    ui::roundRect(dc, x, y, w, h, ui::INPUT_BG, focused ? C_INPUT_FOCUS : C_INPUT_BORDER, 9, focused ? 2 : 1);
    int tx = x + 10;
    if (!focused) {
      dtext(dc, val, tx, y, w - 18, h, ui::TEXT, mp13, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
      return;
    }
    int n = (int)val.size();
    int lo = clampI(editSelLo(), 0, n);
    int hi = clampI(editSelHi(), 0, n);
    int saved = SaveDC(dc);
    IntersectClipRect(dc, x + 3, y + 3, x + w - 3, y + h - 3);
    if (hi > lo) {
      int x0 = tx + dw(mp13, val.substr(0, lo));
      int x1 = tx + dw(mp13, val.substr(0, hi));
      ui::fillRect(dc, x0, y + 7, x1 - x0, h - 14, RGB(46, 103, 130));
    }
    dtext(dc, val, tx, y, w - 18, h, ui::TEXT, mp13, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    int cx = tx + dw(mp13, val.substr(0, clampI(editCaret, 0, n)));
    if (cx > x + w - 8) cx = x + w - 8;
    if (cx < tx) cx = tx;
    ui::fillRect(dc, cx, y + 8, 1, h - 16, ui::GOLD2);
    RestoreDC(dc, saved);
  }

  void drawGhostButton(HDC dc, int x, int y, int w, int h, const string& label) {
    ui::roundRect(dc, x, y, w, h, C_GHOST_BG, ui::BORDER, 10, 1);
    dtext(dc, label, x, y, w, h, ui::TEXT, fp13s, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  }

  void drawPrimaryButton(HDC dc, int x, int y, int w, int h, const string& label) {
    gradRound(dc, x, y, w, h, ui::GOLD, ui::GOLD2, ui::GOLD2, 10);
    dtext(dc, label, x, y, w, h, C_BTN_TEXT, fp13s, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  }

  void drawIconButton(HDC dc, int x, int y, int w, int h, const string& glyph) {
    ui::roundRect(dc, x, y, w, h, RGB(20, 30, 48), ui::BORDER, 8, 1);
    dtext(dc, glyph, x, y, w, h, ui::MUTED, fGlyph15, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  }

  void drawCombo(HDC dc, int x, int y, int w, int h, const string& val, bool open, bool placeholder) {
    ui::roundRect(dc, x, y, w, h, ui::INPUT_BG, open ? C_INPUT_FOCUS : C_INPUT_BORDER, 9, open ? 2 : 1);
    dtext(dc, val, x + 10, y, w - 38, h, placeholder ? ui::MUTED2 : ui::TEXT, fp13, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    dtext(dc, "▾", x + w - 26, y, 18, h, ui::MUTED, fGlyph15, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  }

  void drawCheck(HDC dc, int x, int y, bool checked) {
    ui::roundRect(dc, x, y, 15, 15, checked ? ui::GOLD : ui::INPUT_BG, checked ? ui::GOLD : C_INPUT_BORDER, 4, 1);
    if (checked) {
      HPEN pen = CreatePen(PS_SOLID, 2, C_BTN_TEXT);
      HGDIOBJ op = SelectObject(dc, pen);
      MoveToEx(dc, x + 3, y + 7, nullptr);
      LineTo(dc, x + 6, y + 11);
      LineTo(dc, x + 12, y + 4);
      SelectObject(dc, op);
      DeleteObject(pen);
    }
  }

  void drawRunButton(HDC dc, int x, int y, int w, int h) {
    bool dis = running;
    COLORREF top = dis ? mixColor(C_CARD_TOP, ui::GOLD, 0.55) : ui::GOLD;
    COLORREF bot = dis ? mixColor(C_CARD_BOT, ui::GOLD2, 0.55) : ui::GOLD2;
    gradRound(dc, x, y, w, h, top, bot, dis ? RGB(110, 94, 54) : ui::GOLD2, 12);
    string lab = running ? "模拟运行中…" : "运行模拟";
    COLORREF tc = dis ? RGB(62, 50, 26) : C_BTN_TEXT;
    int pw = running ? 0 : tw(fGlyph15, "▶");
    int gap = running ? 0 : 8;
    int lw = dw(fp15s, lab);
    int total = pw + gap + lw;
    int sx = x + (w - total) / 2;
    if (!running) {
      dtext(dc, "▶", sx, y, pw + 4, h, tc, fGlyph15, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
    dtext(dc, lab, sx + pw + gap, y, lw + 4, h, tc, fp15s, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
  }

  void drawScrollbar(HDC dc, int x, int y, int h, int scroll, int content, int width) {
    if (content <= h || h <= 0) return;
    int thumbH = max(24, (int)((double)h * h / content));
    if (thumbH > h) thumbH = h;
    int maxScroll = max(1, content - h);
    int thumbY = y + (int)((double)(h - thumbH) * scroll / maxScroll);
    ui::roundRect(dc, x, y, width, h, RGB(10, 15, 26), RGB(10, 15, 26), width, 1);
    ui::roundRect(dc, x, thumbY, width, thumbH, RGB(47, 61, 91), RGB(47, 61, 91), width, 1);
  }

  // Returns the height of one relic card; draws it when dc != nullptr.
  int relicItem(HDC dc, int x, int y, int w, const RelicData& r, const PeriodData& pd) {
    int padX = 10, padY = 9;
    int left = x + padX;
    int right = x + w - padX;
    int cy = y + padY;
    if (dc) dtext(dc, r.name, left, cy, right - left, 20, ui::GOLD, fp13s, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
    cy += 20 + 5;
    static const char* labs[3] = { "常见", "罕见", "稀有" };
    static const COLORREF tagText[3] = { RGB(168, 182, 204), RGB(99, 215, 255), RGB(232, 183, 90) };
    static const COLORREF tagEdge[3] = { RGB(33, 44, 69), RGB(42, 82, 99), RGB(89, 73, 45) };
    for (int d = 0; d < 3; ++d) {
      if (r.drops[d].empty()) continue;
      int rowTop = cy;
      int tagW = dw(fp11, labs[d]) + 12;
      if (dc) {
        ui::roundRect(dc, left, rowTop, tagW, 18, C_PANEL_BG, tagEdge[d], 18, 1);
        dtext(dc, labs[d], left, rowTop, tagW, 18, tagText[d], fp11, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
      }
      int cx = left + tagW + 4;
      for (size_t k = 0; k < r.drops[d].size(); ++k) {
        int ii = r.drops[d][k];
        if (ii < 0 || ii >= (int)pd.items.size()) continue;
        const string& nm = pd.items[ii].name;
        int cw = dw(fp11, nm) + 12;
        if (cx + cw > right && cx > left) { cx = left; rowTop += 18 + 4; }
        if (dc) {
          ui::roundRect(dc, cx, rowTop, cw, 18, C_CHIP_BG, C_CHIP_BORDER, 7, 1);
          dtext(dc, nm, cx + 6, rowTop, cw - 12, 18, ui::MUTED, fp11, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
        cx += cw + 4;
      }
      cy = rowTop + 18 + 4;
    }
    return (cy - 4 + padY) - y;
  }

  // ------------------------------------------------------------ combo popup
  R4 comboAnchor(int combo) {
    R4 r = mkR(0, 0, 0, 0);
    if (combo == CB_PERIOD) r = L.periodCombo;
    else if (combo == CB_MAIN_SET) r = L.mainAddCombo;
    else if (combo == CB_SIDE_SET) r = L.sideAddCombo;
    else if (combo >= CB_TEAM0 && combo <= CB_TEAM0 + 2) r = L.teamCombo[combo - CB_TEAM0];
    R4 c; c.x = SIDE_X + r.x; c.y = SIDE_TOP - sideScroll + r.y; c.w = r.w; c.h = r.h;
    return c;
  }
  R4 comboPopupRect() {
    vector<string> labels; vector<int> values; int sel;
    getComboItems(openCombo, labels, values, sel);
    R4 a = comboAnchor(openCombo);
    int n = (int)labels.size();
    int maxH = 300;
    int h = min(maxH, n * 30 + 8);
    if (h < 38) h = 38;
    R4 p; p.x = a.x; p.w = max(a.w, 240); p.h = h;
    p.y = a.y + a.h + 2;
    if (p.y + h > clientH - 8) p.y = max(4, a.y - h - 2);
    return p;
  }
  int comboVisibleCount() {
    if (openCombo == CB_NONE) return 0;
    R4 p = comboPopupRect();
    int v = (p.h - 8) / 30;
    return v < 1 ? 1 : v;
  }
  int comboOptionAt(int x, int y) {
    if (openCombo == CB_NONE) return -1;
    R4 p = comboPopupRect();
    if (!p.in(x, y)) return -1;
    vector<string> labels; vector<int> values; int sel;
    getComboItems(openCombo, labels, values, sel);
    int idx = (y - p.y - 4) / 30;
    if (idx < 0 || idx >= comboVisibleCount()) return -1;
    int oi = comboScroll + idx;
    if (oi < 0 || oi >= (int)labels.size()) return -1;
    return oi;
  }
  void openComboMenu(int c) {
    if (running && c == CB_PERIOD) { showToast("模拟运行中，请稍候"); return; }
    openCombo = c; comboScroll = 0; comboHover = -1;
    vector<string> labels; vector<int> values; int sel;
    getComboItems(c, labels, values, sel);
    int n = (int)labels.size();
    int vis = (min(300, n * 30 + 8) - 8) / 30;
    if (vis < 1) vis = 1;
    int si = -1;
    for (int i = 0; i < n; ++i) if (values[i] == sel) { si = i; break; }
    if (si >= vis) comboScroll = si - vis + 1;
    InvalidateRect(hwnd, nullptr, FALSE);
  }
  void chooseComboOption(int oi) {
    int combo = openCombo;
    vector<string> labels; vector<int> values; int sel;
    getComboItems(combo, labels, values, sel);
    if (oi < 0 || oi >= (int)values.size()) return;
    int v = values[oi];
    if (combo == CB_PERIOD) {
      openCombo = CB_NONE; comboHover = -1;
      if (v != periodIdx) changePeriod(v);
      return;
    }
    if (combo == CB_MAIN_SET) { mainAddSel = v; }
    else if (combo == CB_SIDE_SET) { sideAddSel = v; }
    else if (combo >= CB_TEAM0 && combo <= CB_TEAM0 + 2) {
      int k = combo - CB_TEAM0;
      if (team[k] != v) { team[k] = v; markDirty(); }
    }
    openCombo = CB_NONE; comboHover = -1;
    InvalidateRect(hwnd, nullptr, FALSE);
  }
  void paintComboPopup(HDC dc) {
    if (openCombo == CB_NONE) return;
    vector<string> labels; vector<int> values; int sel;
    getComboItems(openCombo, labels, values, sel);
    int n = (int)labels.size();
    if (n == 0) return;
    R4 p = comboPopupRect();
    int sbViewH = clientH - SIDE_TOP - SIDE_BOTTOM_PAD;
    int saved = SaveDC(dc);
    IntersectClipRect(dc, SIDE_X, SIDE_TOP, SIDE_X + SIDE_W, SIDE_TOP + sbViewH);
    ui::roundRect(dc, p.x, p.y, p.w, p.h, RGB(11, 18, 34), ui::BORDER_STRONG, 10, 1);
    int selIdx = -1;
    for (int i = 0; i < n; ++i) if (values[i] == sel) { selIdx = i; break; }
    int vis = comboVisibleCount();
    for (int k = 0; k < vis; ++k) {
      int i = comboScroll + k;
      if (i >= n) break;
      int iy = p.y + 4 + k * 30;
      if (i == comboHover) ui::roundRect(dc, p.x + 4, iy, p.w - 8, 30, RGB(24, 35, 56), RGB(24, 35, 56), 7, 1);
      dtext(dc, labels[i], p.x + 12, iy, p.w - 22, 30, i == selIdx ? ui::GOLD : ui::TEXT, fp13, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    if (n > vis) {
      int trackH = p.h - 8;
      int thumbH = max(20, (int)((double)trackH * vis / n));
      if (thumbH > trackH) thumbH = trackH;
      int maxSc = max(1, n - vis);
      int ty = p.y + 4 + (int)((double)(trackH - thumbH) * comboScroll / maxSc);
      ui::roundRect(dc, p.x + p.w - 8, ty, 4, thumbH, RGB(47, 61, 91), RGB(47, 61, 91), 4, 1);
    }
    RestoreDC(dc, saved);
  }

  // ----------------------------------------------------------------- paint
  // ------------------------------------------------------- scrollbar & modal
  int gutterAt(int x, int y) {
    int sbViewH = clientH - SIDE_TOP - SIDE_BOTTOM_PAD;
    if (sbViewH <= 0) return 0;
    if (y < SIDE_TOP || y >= SIDE_TOP + sbViewH) return 0;
    if (x >= SIDE_X + SIDE_W - 7 && x < SIDE_X + SIDE_W) return 1;
    if (x >= clientW - 18 && x < clientW - 4) return 2;
    return 0;
  }
  void kickScrollbars() { SetTimer(hwnd, 3, 100, nullptr); }

  R4 warnModalRect() { R4 m; m.w = 540; m.h = 196; m.x = (clientW - m.w) / 2; m.y = (clientH - m.h) / 2; return m; }
  R4 warnCloseRect() { R4 m = warnModalRect(); return mkR(m.x + m.w - 21 - 32, m.y + 21, 32, 32); }
  R4 warnContinueRect() { R4 m = warnModalRect(); return mkR(m.x + m.w - 21 - 78, m.y + 137, 78, 38); }
  R4 warnChangeRect() { R4 m = warnModalRect(); return mkR(m.x + m.w - 21 - 78 - 8 - 66, m.y + 137, 66, 38); }
  void requestRun() {
    if (running) { showToast("模拟运行中，请稍候…"); return; }
    if (team[0] == 0) {
      warnOpen = true; openCombo = CB_NONE; comboHover = -1; editField = F_NONE;
      InvalidateRect(hwnd, nullptr, FALSE);
      return;
    }
    beginRun();
  }
  void handleWarnClick(int x, int y) {
    R4 cont = warnContinueRect();
    R4 chg = warnChangeRect();
    R4 cls = warnCloseRect();
    R4 m = warnModalRect();
    if (cont.in(x, y)) { warnOpen = false; beginRun(); return; }
    if (chg.in(x, y)) {
      warnOpen = false;
      computeLayout();
      int sbViewH = clientH - SIDE_TOP - SIDE_BOTTOM_PAD;
      sideScroll = clampI(L.cardY[4] - 24, 0, max(0, L.sideContentH - sbViewH));
      sideScrollUntil = GetTickCount64() + 1300;
      kickScrollbars();
      openComboMenu(CB_TEAM0);
      InvalidateRect(hwnd, nullptr, FALSE);
      return;
    }
    if (cls.in(x, y)) { warnOpen = false; InvalidateRect(hwnd, nullptr, FALSE); return; }
    if (!m.in(x, y)) { warnOpen = false; InvalidateRect(hwnd, nullptr, FALSE); }
  }
  void paintWarnModal(HDC dc) {
    if (!warnOpen) return;
    paintBackdrop(dc, clientW, clientH);
    R4 m = warnModalRect();
    ui::roundRect(dc, m.x, m.y, m.w, m.h, RGB(10, 17, 32), RGB(54, 69, 94), 18, 1);
    dtext(dc, "WARNING", m.x + 20, m.y + 18, 200, 16, ui::GOLD, mp11, DT_LEFT | DT_TOP | DT_SINGLELINE, 2);
    dtext(dc, "常见奖励使用了 4 光辉", m.x + 20, m.y + 34, m.w - 100, 30, ui::TEXT, fp20b, DT_LEFT | DT_TOP | DT_SINGLELINE);
    R4 cr = warnCloseRect();
    ui::roundRect(dc, cr.x, cr.y, cr.w, cr.h, C_GHOST_BG, ui::BORDER, 9, 1);
    dtext(dc, "✕", cr.x, cr.y, cr.w, cr.h, ui::MUTED, fGlyph15, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    dwrap(dc, fp12, "光辉会把掉率从常见移向罕见 / 稀有，用 4 光辉开常见奖励通常会降低常见部件的获取效率。是否更改“常见奖励”的组队构成？", m.x + 20, m.y + 72, m.w - 40, ui::MUTED, 18);
    R4 chg = warnChangeRect();
    drawGhostButton(dc, chg.x, chg.y, chg.w, chg.h, "去更改");
    R4 cont = warnContinueRect();
    drawPrimaryButton(dc, cont.x, cont.y, cont.w, cont.h, "仍然计算");
  }

  void freeBg() {
    if (bgDC) { if (bgOld) SelectObject(bgDC, bgOld); DeleteDC(bgDC); bgDC = nullptr; bgOld = nullptr; }
    if (bgBmp) { DeleteObject(bgBmp); bgBmp = nullptr; }
    bgW = bgH = 0;
  }
  void ensureBackground() {
    if (bgDC && bgW == clientW && bgH == clientH) return;
    freeBg();
    HDC screen = GetDC(hwnd);
    bgDC = CreateCompatibleDC(screen);
    bgBmp = CreateCompatibleBitmap(screen, clientW, clientH);
    bgOld = SelectObject(bgDC, bgBmp);
    ReleaseDC(hwnd, screen);
    TRIVERTEX vtx[2];
    vtx[0].x = 0; vtx[0].y = 0;
    vtx[0].Red = 7 << 8; vtx[0].Green = 11 << 8; vtx[0].Blue = 22 << 8; vtx[0].Alpha = 0xFF00;
    vtx[1].x = clientW; vtx[1].y = clientH;
    vtx[1].Red = 5 << 8; vtx[1].Green = 8 << 8; vtx[1].Blue = 16 << 8; vtx[1].Alpha = 0xFF00;
    GRADIENT_RECT gr; gr.UpperLeft = 0; gr.LowerRight = 1;
    GradientFill(bgDC, vtx, 2, &gr, 1, GRADIENT_FILL_RECT_V);
    for (int x = 0; x < clientW; x += 48) ui::fillRect(bgDC, x, 0, 1, clientH, RGB(10, 14, 24));
    for (int yy = 0; yy < clientH; yy += 48) ui::fillRect(bgDC, 0, yy, clientW, 1, RGB(10, 14, 24));
    bgW = clientW; bgH = clientH;
  }
  void paintBackground(HDC dc) {
    ensureBackground();
    if (bgDC) BitBlt(dc, 0, 0, clientW, clientH, bgDC, 0, 0, SRCCOPY);
  }

  void ensureBackbuffer(HDC ref) {
    int w = clientW, h = clientH;
    if (w <= 0 || h <= 0) return;
    if (backDC && backW == w && backH == h) return;
    if (backDC) { if (backOld) SelectObject(backDC, backOld); DeleteDC(backDC); backDC = nullptr; backOld = nullptr; }
    if (backBmp) { DeleteObject(backBmp); backBmp = nullptr; }
    backDC = CreateCompatibleDC(ref);
    backBmp = CreateCompatibleBitmap(ref, w, h);
    backOld = SelectObject(backDC, backBmp);
    backW = w; backH = h;
  }

  void paintTopbar(HDC dc) {
    ui::fillRect(dc, 0, 0, clientW, TOPBAR_H, RGB(6, 9, 18));
    gradRound(dc, 26, 16, 42, 42, RGB(52, 44, 32), RGB(18, 36, 48), RGB(101, 82, 48), 13);
    dtext(dc, "◈", 26, 16, 42, 42, ui::GOLD, fGlyph22, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    string a = "虚空遗物 ";
    string b = "· 蒙特卡洛规划器";
    int w1 = dw(fp18b, a);
    dtext(dc, a, 81, 13, w1 + 4, 28, ui::TEXT, fp18b, DT_LEFT | DT_TOP | DT_SINGLELINE);
    dtext(dc, b, 81 + w1, 13, 500, 28, ui::GOLD, fp18s, DT_LEFT | DT_TOP | DT_SINGLELINE);
    dtext(dc, "Prime 重生 · 有界递归 · 分布报告", 81, 43, 600, 20, ui::MUTED, fp12, DT_LEFT | DT_TOP | DT_SINGLELINE, 1);
    ui::fillRect(dc, 0, TOPBAR_H - 1, clientW, 1, RGB(24, 31, 47));
  }

  void drawResPeriod(HDC dc, int x, int y, int w, int h, const PeriodMeta& pm, bool isNext) {
    ui::roundRect(dc, x, y, w, h, C_PANEL_BG, isNext ? C_VIOLET_EDGE : ui::BORDER, 12, 1);
    int px = x + 11, py = y + 9;
    int bw = dw(fp11, pm.badge) + 14;
    if (isNext) {
      ui::roundRect(dc, px, py, bw, 19, C_VIOLET_BG, C_VIOLET_EDGE, 19, 1);
      dtext(dc, pm.badge, px, py, bw, 19, ui::VIOLET, mp11, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    } else {
      ui::roundRect(dc, px, py, bw, 19, C_GOLD_BG, C_GOLD_EDGE, 19, 1);
      dtext(dc, pm.badge, px, py, bw, 19, ui::GOLD, mp11, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    int right = x + w - 11;
    if (!pm.title.empty()) {
      dtext(dc, pm.title, px + bw + 8, py - 1, right - (px + bw + 8), 22, ui::TEXT, fp13s, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    int cx = px;
    int cyy = y + 33;
    for (size_t i = 0; i < pm.frames.size(); ++i) {
      int cw = dw(fp11, pm.frames[i]) + 12;
      if (cx + cw > right && cx > px) { cx = px; cyy += 22 + 4; }
      ui::roundRect(dc, cx, cyy, cw, 22, C_CHIP_BG, C_CHIP_BORDER, 7, 1);
      dtext(dc, pm.frames[i], cx + 6, cyy, cw - 12, 22, ui::MUTED, fp11, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
      cx += cw + 4;
    }
    cyy += 22 + 4;
    dtext(dc, pm.date, px, cyy + 1, right - px, 18, ui::MUTED, mp11, DT_LEFT | DT_TOP | DT_SINGLELINE);
  }

  void paintCard00(HDC dc, int ox, int oy) {
    int cy = oy + L.cardY[0];
    drawCardHead(dc, ox, oy + L.cardY[0], "00", "Prime 重生", "");
    PeriodMeta cur = periodMeta(0);
    PeriodMeta nxt = periodMeta(1);
    drawResPeriod(dc, ox + 16, cy + L.curPeriodY, INNER_W, L.curPeriodH, cur, false);
    drawResPeriod(dc, ox + 16, cy + L.nextPeriodY, INNER_W, L.nextPeriodH, nxt, true);
    dtext(dc, "重生方案", ox + 16, cy + L.schemeLabelY, 200, 18, ui::MUTED, fp12, DT_LEFT | DT_TOP | DT_SINGLELINE);
    {
      R4 c = L.periodCombo;
      drawCombo(dc, ox + c.x, oy + c.y, c.w, c.h, periodIdx == 1 ? "下一期" : "当期", openCombo == CB_PERIOD, false);
    }
    {
      R4 b = L.verifyBtn;
      drawGhostButton(dc, ox + b.x, oy + b.y, b.w, b.h, "核对官方来源");
    }
    if (verifyShown) {
      int vy = cy + L.verifyTextY;
      COLORREF okc = RGB(167, 243, 208);
      ui::roundRect(dc, ox + 18, vy + 5, 6, 6, okc, okc, 6, 1);
      ui::roundRect(dc, ox + 18, vy + 23, 6, 6, okc, okc, 6, 1);
      ui::roundRect(dc, ox + 18, vy + 41, 6, 6, okc, okc, 6, 1);
      dtext(dc, "worldState.php：核对通过（内置快照）", ox + 28, vy, INNER_W - 12, 18, okc, fp12, DT_LEFT | DT_TOP | DT_SINGLELINE);
      dtext(dc, "官方新闻页：核对通过（内置快照）", ox + 28, vy + 18, INNER_W - 12, 18, okc, fp12, DT_LEFT | DT_TOP | DT_SINGLELINE);
      dtext(dc, "官方掉落表：核对通过（内置快照）", ox + 28, vy + 36, INNER_W - 12, 18, okc, fp12, DT_LEFT | DT_TOP | DT_SINGLELINE);
      dtext(dc, "核对时间 " + verifyTime + "（本地）", ox + 16, vy + 54, INNER_W, 18, ui::MUTED2, mp11, DT_LEFT | DT_TOP | DT_SINGLELINE);
    }
  }

  void paintCard01(HDC dc, int ox, int oy) {
    const PeriodData& pd = periods[periodIdx];
    int cy = oy + L.cardY[1];
    drawCardHead(dc, ox, oy + L.cardY[1], "01", "目标", "主目标设套数 · 副目标无数量 · 瓶颈优先");
    dtext(dc, "主目标", ox + 16, cy + 50, 120, 20, ui::TEXT, fp13s, DT_LEFT | DT_TOP | DT_SINGLELINE);
    dtext(dc, "目标套数下限", ox + 16, cy + 53, INNER_W, 18, ui::MUTED2, fp11, DT_RIGHT | DT_TOP | DT_SINGLELINE);
    if (mainGoals.empty()) {
      dtext(dc, "尚未设置主目标：在下方选择一个套装添加为主目标。", ox + 16, cy + 76, INNER_W, 18, ui::MUTED2, fp12, DT_LEFT | DT_TOP | DT_SINGLELINE);
    }
    for (int i = 0; i < (int)mainGoals.size(); ++i) {
      int ry = oy + L.mainRowY[i];
      int si = mainGoals[i].first;
      if (si < 0 || si >= (int)pd.sets.size()) continue;
      const SetData& st = pd.sets[si];
      ui::roundRect(dc, ox + 16, ry, INNER_W, 55, C_PANEL_BG, C_GOLD_BORDER_SOFT, 11, 1);
      dtext(dc, st.name, ox + 27, ry + 7, 218, 20, ui::TEXT, fp13s, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
      dtext(dc, to_string((int)st.parts.size()) + " 部件", ox + 27, ry + 28, 218, 18, ui::MUTED2, fp11, DT_LEFT | DT_TOP | DT_SINGLELINE);
      R4 cin = L.mainCount[i];
      bool focused = editField == F_GOALCOUNT + i;
      drawInput(dc, ox + cin.x, oy + cin.y, cin.w, cin.h, focused ? editBuffer : to_string(mainGoals[i].second), focused);
      R4 rm = L.mainRemove[i];
      drawIconButton(dc, ox + rm.x, oy + rm.y, rm.w, rm.h, "✕");
    }
    {
      string selTxt = "— 没有可添加为主目标的套装 —";
      bool placeholder = true;
      if (mainAddSel >= 0 && mainAddSel < (int)pd.sets.size()) {
        selTxt = pd.sets[mainAddSel].name + "（" + to_string((int)pd.sets[mainAddSel].parts.size()) + " 部件）";
        placeholder = false;
      }
      R4 c = L.mainAddCombo;
      drawCombo(dc, ox + c.x, oy + c.y, c.w, c.h, selTxt, openCombo == CB_MAIN_SET, placeholder);
      R4 b = L.mainAddBtn;
      drawGhostButton(dc, ox + b.x, oy + b.y, b.w, b.h, "＋ 添加主目标");
    }
    ui::fillRect(dc, ox + 16, oy + L.div1Y, INNER_W, 1, C_RULE);
    dtext(dc, "副目标", ox + 16, oy + L.sub2Y, 120, 20, ui::TEXT, fp13s, DT_LEFT | DT_TOP | DT_SINGLELINE);
    dtext(dc, "不限制数量 · 出现时优先选择", ox + 16, oy + L.sub2Y + 3, INNER_W, 18, ui::MUTED2, fp11, DT_RIGHT | DT_TOP | DT_SINGLELINE);
    if (sideGoals.empty()) {
      dtext(dc, "尚未设置副目标：在下方选择套装添加。", ox + 16, oy + L.note1Y, INNER_W, 18, ui::MUTED2, fp12, DT_LEFT | DT_TOP | DT_SINGLELINE);
    }
    for (int i = 0; i < (int)sideGoals.size(); ++i) {
      int ry = oy + L.sideRowY[i];
      int si = sideGoals[i];
      if (si < 0 || si >= (int)pd.sets.size()) continue;
      const SetData& st = pd.sets[si];
      ui::roundRect(dc, ox + 16, ry, INNER_W, 48, C_PANEL_BG, C_CYAN_BORDER_SOFT, 11, 1);
      dtext(dc, st.name, ox + 26, ry + 5, 272, 20, ui::TEXT, fp13s, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
      dtext(dc, "副目标 · 无数量限制 · 缺口/瓶颈优先", ox + 26, ry + 26, 272, 18, ui::MUTED2, fp11, DT_LEFT | DT_TOP | DT_SINGLELINE);
      R4 rm = L.sideRemove[i];
      drawIconButton(dc, ox + rm.x, oy + rm.y, rm.w, rm.h, "✕");
    }
    {
      string selTxt = "— 没有可添加为副目标的套装 —";
      bool placeholder = true;
      if (sideAddSel >= 0 && sideAddSel < (int)pd.sets.size()) {
        selTxt = pd.sets[sideAddSel].name + "（" + to_string((int)pd.sets[sideAddSel].parts.size()) + " 部件）";
        placeholder = false;
      }
      R4 c = L.sideAddCombo;
      drawCombo(dc, ox + c.x, oy + c.y, c.w, c.h, selTxt, openCombo == CB_SIDE_SET, placeholder);
      R4 b = L.sideAddBtn;
      drawGhostButton(dc, ox + b.x, oy + b.y, b.w, b.h, "＋ 添加副目标");
    }
    dwrap(dc, fp12, NOTE_SIDE, ox + 16, oy + L.note2Y, INNER_W, ui::MUTED2, 18);
  }

  void paintCard02(HDC dc, int ox, int oy) {
    int cy = oy + L.cardY[2];
    drawCardHead(dc, ox, oy + L.cardY[2], "02", "模拟设置", "");
    dtext(dc, "模拟次数", ox + 16, cy + 51, 172, 18, ui::MUTED, fp12, DT_LEFT | DT_TOP | DT_SINGLELINE);
    dtext(dc, "预算上限（每人遗物）", ox + 198, cy + 51, 172, 18, ui::MUTED, fp12, DT_LEFT | DT_TOP | DT_SINGLELINE);
    { R4 r = L.inTrials; bool f = editField == F_TRIALS; drawInput(dc, ox + r.x, oy + r.y, r.w, r.h, f ? editBuffer : trialsStr, f); }
    { R4 r = L.inBudget; bool f = editField == F_BUDGET; drawInput(dc, ox + r.x, oy + r.y, r.w, r.h, f ? editBuffer : budgetStr, f); }
    { R4 b = L.runBtn; drawRunButton(dc, ox + b.x, oy + b.y, b.w, b.h); }
    { R4 s = L.statusR; string st = statusText(); if (!st.empty()) dtext(dc, st, ox + s.x, oy + s.y, s.w, s.h, ui::MUTED, fp12, DT_CENTER | DT_TOP | DT_SINGLELINE); }
  }

  void paintCard03(HDC dc, int ox, int oy) {
    drawCardHead(dc, ox, oy + L.cardY[3], "03", "副产物补齐设置", "");
    {
      R4 r = L.chkBackfill;
      drawCheck(dc, ox + r.x, oy + r.y + 3, backfill);
      dtext(dc, "启用副产物补齐（有界递归）", ox + r.x + 22, oy + r.y - 1, 320, 24, ui::TEXT, fp13s, DT_LEFT | DT_TOP | DT_SINGLELINE);
    }
    auto field = [&](const R4& r, const string& label, const string& val, bool focused) {
      dtext(dc, label, ox + r.x, oy + r.y - 22, r.w, 18, ui::MUTED, fp12, DT_LEFT | DT_TOP | DT_SINGLELINE);
      drawInput(dc, ox + r.x, oy + r.y, r.w, r.h, focused ? editBuffer : val, focused);
    };
    field(L.inDepth, "最大递归深度 D", depthStr, editField == F_DEPTH);
    field(L.inMaxSets, "每套装补齐上限", maxSetsStr, editField == F_MAXSETS);
    field(L.inMinExist, "已有部件下限", minExistStr, editField == F_MINEXIST);
    field(L.inMaxMissing, "缺口部件上限", maxMissingStr, editField == F_MAXMISSING);
    field(L.inRatio, "预计成本 / 剩余预算 ≤", ratioStr, editField == F_RATIO);
    {
      R4 r = L.chkAllowNew;
      drawCheck(dc, ox + r.x, oy + r.y + 3, allowNew);
      dtext(dc, "允许补齐中触发新候选", ox + r.x + 22, oy + r.y + 1, 200, 20, ui::MUTED, fp12, DT_LEFT | DT_TOP | DT_SINGLELINE);
    }
    dwrap(dc, fp12, backfillHintText(), ox + 16, oy + L.hintY3, INNER_W, ui::MUTED2, 18);
  }

  void paintCard04(HDC dc, int ox, int oy) {
    drawCardHead(dc, ox, oy + L.cardY[4], "04", "组队构成", "按奖励稀有度分别选择 · 遗物自动");
    static const char* labs[3] = { "常见奖励", "罕见奖励", "稀有奖励" };
    for (int k = 0; k < 3; ++k) {
      R4 r = L.teamCombo[k];
      dtext(dc, labs[k], ox + r.x, oy + r.y - 22, 200, 18, ui::MUTED, fp12, DT_LEFT | DT_TOP | DT_SINGLELINE);
      int ti = clampI(team[k], 0, 5);
      drawCombo(dc, ox + r.x, oy + r.y, r.w, r.h, COMP_LABELS[ti], openCombo == CB_TEAM0 + k, false);
    }
    dwrap(dc, fp12, NOTE_TEAM, ox + 16, oy + L.note4Y, INNER_W, ui::MUTED2, 18);
  }

  void paintCard05(HDC dc, int ox, int oy) {
    drawCardHead(dc, ox, oy + L.cardY[5], "05", "遗物清单", "");
    if (periodIdx < 0 || periodIdx >= (int)periods.size()) return;
    const PeriodData& pd = periods[periodIdx];
    int vx = ox + L.relicViewport.x;
    int vy = oy + L.relicViewport.y;
    int vw = L.relicViewport.w, vh = L.relicViewport.h;
    int saved = SaveDC(dc);
    IntersectClipRect(dc, vx, vy, vx + vw, vy + vh);
    int y = vy - relicScroll;
    for (int i = 0; i < (int)pd.relics.size(); ++i) {
      const RelicData& r = pd.relics[i];
      int h = relicItem(nullptr, 0, 0, vw, r, pd);
      if (y + h >= vy && y <= vy + vh) {
        ui::roundRect(dc, vx, y, vw, h, RGB(12, 20, 35), ui::BORDER, 10, 1);
        relicItem(dc, vx, y, vw, r, pd);
      }
      y += h + 8;
    }
    RestoreDC(dc, saved);
    if (L.relicContentH > vh && GetTickCount64() < sideScrollUntil) {
      int thumbH = max(20, (int)((double)vh * vh / L.relicContentH));
      if (thumbH > vh) thumbH = vh;
      int maxScroll = max(1, L.relicContentH - vh);
      int thumbY = vy + (int)((double)(vh - thumbH) * relicScroll / maxScroll);
      ui::roundRect(dc, vx + vw - 5, thumbY, 4, thumbH, RGB(47, 61, 91), RGB(47, 61, 91), 4, 1);
    }
  }

  void paintSidebar(HDC dc) {
    int sbViewH = clientH - SIDE_TOP - SIDE_BOTTOM_PAD;
    if (sbViewH <= 0) return;
    int ox = SIDE_X, oy = SIDE_TOP - sideScroll;
    int saved = SaveDC(dc);
    IntersectClipRect(dc, SIDE_X, SIDE_TOP, SIDE_X + SIDE_W, SIDE_TOP + sbViewH);
    for (int i = 0; i < 6; ++i) {
      int cy = oy + L.cardY[i];
      if (cy + L.cardH[i] < SIDE_TOP || cy > SIDE_TOP + sbViewH) continue;
      gradRound(dc, ox, cy, CARD_W, L.cardH[i], C_CARD_TOP, C_CARD_BOT, ui::BORDER, 17);
    }
    paintCard00(dc, ox, oy);
    paintCard01(dc, ox, oy);
    paintCard02(dc, ox, oy);
    paintCard03(dc, ox, oy);
    paintCard04(dc, ox, oy);
    paintCard05(dc, ox, oy);
    RestoreDC(dc, saved);
  }

  void paintLoadingOverlay(HDC dc, int left, int top, int w, int areaH) {
    int h = min(areaH, 432);
    if (w < 60 || h < 120) return;
    ui::roundRect(dc, left, top, w, h, RGB(8, 13, 26), ui::BORDER, 18, 1);
    int cx = left + w / 2;
    int cy = top + 178;
    double secs = (double)(GetTickCount64() - runStart) / 1000.0;
    int a0 = (int)(secs * 300.0) % 360;
    const double PI = 3.14159265358979323846;
    auto px = [&](int deg) { return (int)(cx + 29.0 * cos(deg * PI / 180.0)); };
    auto py = [&](int deg) { return (int)(cy - 29.0 * sin(deg * PI / 180.0)); };
    HPEN penDim = CreatePen(PS_SOLID, 2, RGB(58, 48, 26));
    HGDIOBJ op = SelectObject(dc, penDim);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(HOLLOW_BRUSH));
    Ellipse(dc, cx - 29, cy - 29, cx + 29, cy + 29);
    auto drawArc = [&](int ds, int de, COLORREF col) {
      HPEN pen = CreatePen(PS_SOLID, 2, col);
      HGDIOBJ old = SelectObject(dc, pen);
      Arc(dc, cx - 29, cy - 29, cx + 29, cy + 29, px(ds), py(ds), px(de), py(de));
      SelectObject(dc, old);
      DeleteObject(pen);
    };
    drawArc(a0, a0 + 120, ui::GOLD);
    drawArc(a0 + 150, a0 + 210, ui::CYAN);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(penDim);
    dtext(dc, "正在运行蒙特卡洛模拟", left, top + 218, w, 24, ui::TEXT, fp15s, DT_CENTER | DT_TOP | DT_SINGLELINE);
    char buf[96];
    snprintf(buf, sizeof(buf), "%s 次 trial · 已用 %.1fs", ui::fmtInt(runTrials).c_str(), secs);
    dtext(dc, buf, left, top + 258, w, 20, ui::MUTED, mp12, DT_CENTER | DT_TOP | DT_SINGLELINE);
  }

  ui::ReportState makeReportState() {
    ui::ReportState st;
    st.result = hasResult ? &result : nullptr;
    st.hasResult = hasResult;
    st.stale = stale;
    st.scenarioLabel = (scenarioIndex >= 0 && scenarioIndex < (int)scenarios.size()) ? scenarios[scenarioIndex].label : string("");
    st.metaText = metaText();
    st.errorText = errorText;
    st.selectedMetric = selectedMetric;
    st.scrollY = 0;
    st.mouseX = -1;
    st.mouseY = -1;
    st.mouseInReport = false;
    return st;
  }
  void invalidateReportCache() { reportCacheValid = false; resetReportHover(); }
  void freeReportCache() {
    if (reportCacheDC) { if (reportCacheOld) SelectObject(reportCacheDC, reportCacheOld); DeleteDC(reportCacheDC); reportCacheDC = nullptr; reportCacheOld = nullptr; }
    if (reportCacheBmp) { DeleteObject(reportCacheBmp); reportCacheBmp = nullptr; }
    reportCacheW = reportCacheH = reportCacheContentH = 0;
  }
  // Renders the whole report column once into a tall bitmap (scrollY = 0).
  // Frames then only BitBlt the visible slice, so scrolling/hover is cheap.
  void ensureReportCache() {
    int rw = clientW - REPORT_X - REPORT_RIGHT_PAD;
    int rh = clientH - SIDE_TOP;
    if (rw < 80 || rh < 60) return;
    if (reportCacheValid && reportCacheDC && reportCacheW == clientW) return;
    freeReportCache();
    int est = ui::reportContentHeight();
    if (est < rh) est = rh;
    est += 900; // headroom: detail card open can grow content in a single render pass
    for (int pass = 0; pass < 2; ++pass) {
      int bh = SIDE_TOP + est + 240;
      if (bh < rh + SIDE_TOP + 8) bh = rh + SIDE_TOP + 8;
      HDC screen = GetDC(hwnd);
      reportCacheDC = CreateCompatibleDC(screen);
      reportCacheBmp = CreateCompatibleBitmap(screen, clientW, bh);
      reportCacheOld = SelectObject(reportCacheDC, reportCacheBmp);
      ReleaseDC(hwnd, screen);
      ui::fillRect(reportCacheDC, REPORT_X, 0, rw, bh, ui::BG);
      RECT area; area.left = REPORT_X; area.top = SIDE_TOP; area.right = REPORT_X + rw; area.bottom = SIDE_TOP + est + 200;
      ui::ReportState st = makeReportState();
      ui::paintReport(reportCacheDC, area, st);
      int ch = ui::reportContentHeight();
      if (ch > est && pass == 0) {
        freeReportCache();
        est = ch;
        if (est < rh) est = rh;
        continue;
      }
      reportCacheW = clientW;
      reportCacheH = bh;
      reportCacheContentH = ch;
      break;
    }
    reportCacheValid = true;
  }
  // P card / detail close handling: set selection, re-render cache, jump scroll.
  void selectMetric(int idx) {
    bool changed = (selectedMetric != idx);
    selectedMetric = idx;
    if (changed) { resetReportHover(); invalidateReportCache(); }
    if (!running) {
      int rw = clientW - REPORT_X - REPORT_RIGHT_PAD;
      int rh = clientH - SIDE_TOP;
      if (rw >= 80 && rh >= 60) {
        if (changed || !reportCacheValid) ensureReportCache();
        int ch = reportCacheContentH > 0 ? reportCacheContentH : ui::reportContentHeight();
        int maxSc = max(0, ch - rh);
        if (idx >= 0) {
          int dt = ui::reportDetailTop();
          int target = (dt >= 0) ? (dt - 8) : maxSc;
          if (wstring(GetCommandLineW()).find(L"--paint-trace") != wstring::npos) {
            char dbg[256]; snprintf(dbg, sizeof(dbg), "detail-jump: dt=%d ch=%d rh=%d maxSc=%d target=%d", dt, ch, rh, maxSc, target);
            appendBench(dbg);
          }
          reportScroll = clampI(target, 0, maxSc);
        } else {
          reportScroll = clampI(reportScroll, 0, maxSc);
        }
        reportScrollUntil = GetTickCount64() + 1500;
        kickScrollbars();
      }
    }
    InvalidateRect(hwnd, nullptr, FALSE);
  }
  void paintReportArea(HDC dc) {
    int rw = clientW - REPORT_X - REPORT_RIGHT_PAD;
    int rh = clientH - SIDE_TOP;
    if (rw < 80 || rh < 60) return;
    if (running) {
      ui::fillRect(dc, REPORT_X, SIDE_TOP, rw, rh, ui::BG);
      paintLoadingOverlay(dc, REPORT_X, SIDE_TOP, rw, rh);
      return;
    }
    ensureReportCache();
    if (!reportCacheDC) return;
    int contentH = reportCacheContentH > 0 ? reportCacheContentH : ui::reportContentHeight();
    int maxSc = max(0, contentH - rh);
    if (reportScroll > maxSc) reportScroll = maxSc;
    if (reportScroll < 0) reportScroll = 0;
    BitBlt(dc, REPORT_X, SIDE_TOP, rw, rh, reportCacheDC, REPORT_X, SIDE_TOP + reportScroll, SRCCOPY);
    if (hasResult && reportMouseIn) {
      ui::ReportState ost = makeReportState();
      ost.scrollY = reportScroll;
      ost.mouseX = reportMouseX;
      ost.mouseY = reportMouseY;
      ost.mouseInReport = true;
      RECT area; area.left = REPORT_X; area.top = SIDE_TOP; area.right = REPORT_X + rw; area.bottom = SIDE_TOP + rh;
      ui::paintReportOverlay(dc, area, ost);
    }
  }

  void paintToast(HDC dc) {
    if (toastText.empty()) return;
    if (GetTickCount64() >= toastUntil) return;
    int twidth = dw(fp13, toastText) + 28;
    int bx = clientW - 24 - twidth;
    int by = clientH - 24 - 40;
    if (bx < 8) bx = 8;
    ui::roundRect(dc, bx, by, twidth, 36, RGB(14, 26, 46), RGB(41, 90, 110), 12, 1);
    dtext(dc, toastText, bx, by, twidth, 36, ui::TEXT, fp13, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  }

  void paint(HDC dc) {
    RECT cr; GetClientRect(hwnd, &cr);
    clientW = cr.right; clientH = cr.bottom;
    if (clientW <= 0 || clientH <= 0) return;
    paintBackground(dc);
    paintTopbar(dc);
    computeLayout();
    paintSidebar(dc);
    paintReportArea(dc);
    if (openCombo != CB_NONE) paintComboPopup(dc);
    ULONGLONG now = GetTickCount64();
    int sbViewH = clientH - SIDE_TOP - SIDE_BOTTOM_PAD;
    bool showSb = (now < sideScrollUntil) || (hoverGutter == 1);
    bool showRp = (now < reportScrollUntil) || (hoverGutter == 2);
    int rvH = clientH - SIDE_TOP;
    if (sbViewH > 0) {
      if (L.sideContentH > sbViewH && showSb) drawScrollbar(dc, SIDE_X + SIDE_W - 5, SIDE_TOP, sbViewH, sideScroll, L.sideContentH, 5);
      if (!running) {
        int ch = ui::reportContentHeight();
        if (ch > rvH && showRp) drawScrollbar(dc, clientW - 12, SIDE_TOP, rvH, reportScroll, ch, 5);
      }
    }
    paintToast(dc);
    paintWarnModal(dc);
  }

  // --------------------------------------------------------------- input
  int hitEditField(int cx, int cy) {
    if (L.inTrials.in(cx, cy)) return F_TRIALS;
    if (L.inBudget.in(cx, cy)) return F_BUDGET;
    if (L.inDepth.in(cx, cy)) return F_DEPTH;
    if (L.inMaxSets.in(cx, cy)) return F_MAXSETS;
    if (L.inMinExist.in(cx, cy)) return F_MINEXIST;
    if (L.inMaxMissing.in(cx, cy)) return F_MAXMISSING;
    if (L.inRatio.in(cx, cy)) return F_RATIO;
    for (int i = 0; i < (int)L.mainCount.size(); ++i) if (L.mainCount[i].in(cx, cy)) return F_GOALCOUNT + i;
    return F_NONE;
  }

  bool staleRunHit(int x, int y) {
    if (!(stale && hasResult && !running)) return false;
    int rw = clientW - REPORT_X - REPORT_RIGHT_PAD;
    R4 b = mkR(REPORT_X + rw - 13 - 78, SIDE_TOP - reportScroll + 96 + 11, 78, 38);
    return b.in(x, y);
  }

  void onLButtonDown(int x, int y) {
    SetFocus(hwnd);
    if (warnOpen) { handleWarnClick(x, y); return; }
    if (openCombo != CB_NONE) {
      int oi = comboOptionAt(x, y);
      if (oi >= 0) { chooseComboOption(oi); return; }
      R4 p = comboPopupRect();
      if (p.in(x, y)) return;
      openCombo = CB_NONE; comboHover = -1;
      InvalidateRect(hwnd, nullptr, FALSE);
      return;
    }
    computeLayout();
    int sbViewH = clientH - SIDE_TOP - SIDE_BOTTOM_PAD;
    bool inSidebar = x >= SIDE_X && x < SIDE_X + SIDE_W && y >= SIDE_TOP && y < SIDE_TOP + sbViewH;
    bool inReport = x >= REPORT_X && x < clientW - REPORT_RIGHT_PAD && y >= SIDE_TOP && y < clientH;
    if (inReport) {
      commitEdit();
      if (staleRunHit(x, y)) { requestRun(); return; }
      if (hasResult && !running) {
        int hit = ui::reportHitTest(x, y, reportScroll);
        if (hit >= 0 && hit <= 3) selectMetric(hit);
        else if (hit == 4) selectMetric(-1);
      }
      return;
    }
    if (!inSidebar) { commitEdit(); return; }
    if (x - SIDE_X >= SIDE_W - 6) return;
    int cx = x - SIDE_X;
    int cy = y - SIDE_TOP + sideScroll;
    int ef = hitEditField(cx, cy);
    if (ef != F_NONE) {
      if (ef != editField) { commitEdit(); startEdit(ef, fieldValue(ef)); }
      editCaret = editCaretAtX(x);
      editAnchor = editCaret;
      editDragging = true;
      SetCapture(hwnd);
      InvalidateRect(hwnd, nullptr, FALSE);
      return;
    }
    commitEdit();
    computeLayout();
    cx = x - SIDE_X;
    cy = y - SIDE_TOP + sideScroll;
    auto hit = [&](const R4& r) { return r.in(cx, cy); };
    auto hitChk = [&](const R4& r, int labelW) { return r.in(cx, cy) || (cx >= r.x + 20 && cx <= r.x + 20 + labelW && cy >= r.y - 2 && cy <= r.y + r.h + 2); };
    if (hit(L.periodCombo)) { openComboMenu(CB_PERIOD); return; }
    if (hit(L.verifyBtn)) { toggleVerify(); return; }
    if (hit(L.mainAddCombo)) { openComboMenu(CB_MAIN_SET); return; }
    if (hit(L.mainAddBtn)) { addMainGoal(); return; }
    if (hit(L.sideAddCombo)) { openComboMenu(CB_SIDE_SET); return; }
    if (hit(L.sideAddBtn)) { addSideGoal(); return; }
    if (hit(L.runBtn)) { requestRun(); return; }
    if (hitChk(L.chkBackfill, 240)) { backfill = !backfill; markDirty(); InvalidateRect(hwnd, nullptr, FALSE); return; }
    if (hitChk(L.chkAllowNew, 190)) { allowNew = !allowNew; markDirty(); InvalidateRect(hwnd, nullptr, FALSE); return; }
    for (int k = 0; k < 3; ++k) if (hit(L.teamCombo[k])) { openComboMenu(CB_TEAM0 + k); return; }
    for (int i = 0; i < (int)L.mainRemove.size(); ++i) if (hit(L.mainRemove[i])) { removeMainGoal(i); return; }
    for (int i = 0; i < (int)L.sideRemove.size(); ++i) if (hit(L.sideRemove[i])) { removeSideGoal(i); return; }
  }

  void onLButtonDblClick(int x, int y) {
    if (warnOpen || openCombo != CB_NONE) { onLButtonDown(x, y); return; }
    computeLayout();
    int sbViewH = clientH - SIDE_TOP - SIDE_BOTTOM_PAD;
    bool inSidebar = x >= SIDE_X && x < SIDE_X + SIDE_W && y >= SIDE_TOP && y < SIDE_TOP + sbViewH;
    if (!inSidebar) { onLButtonDown(x, y); return; }
    int cx = x - SIDE_X, cy = y - SIDE_TOP + sideScroll;
    int ef = hitEditField(cx, cy);
    if (ef == F_NONE) { onLButtonDown(x, y); return; }
    if (ef != editField) { commitEdit(); startEdit(ef, fieldValue(ef)); }
    int idx = editCaretAtX(x);
    int n = (int)editBuffer.size();
    auto isWord = [&](int i) { if (i < 0 || i >= n) return false; char c = editBuffer[i]; return (c >= '0' && c <= '9') || c == '.'; };
    int lo = idx, hi = idx;
    if (lo > 0 && isWord(lo - 1)) { while (lo > 0 && isWord(lo - 1)) --lo; while (hi < n && isWord(hi)) ++hi; }
    else { while (hi < n && isWord(hi)) ++hi; }
    editAnchor = lo; editCaret = hi;
    editDragging = false;
    InvalidateRect(hwnd, nullptr, FALSE);
  }
  void onLButtonUp(int x, int y) {
    (void)x; (void)y;
    if (editDragging) {
      editDragging = false;
      if (GetCapture() == hwnd) ReleaseCapture();
      InvalidateRect(hwnd, nullptr, FALSE);
    }
  }
  // Resets the chart-hover state without repainting (caller invalidates).
  void resetReportHover() {
    reportPend = false;
    reportHoverB = -1;
    reportMouseIn = false;
    reportMouseX = reportMouseY = -1;
    reportPendX = reportPendY = -1;
    if (reportHoverTimer) { KillTimer(hwnd, 4); reportHoverTimer = false; }
  }
  // Clears the hover state and repaints once, only if an overlay was displayed.
  void clearReportHover() {
    bool wasShown = reportMouseIn || reportHoverB >= 0;
    bool hadPending = reportPend || reportHoverTimer;
    resetReportHover();
    if (wasShown || hadPending) InvalidateRect(hwnd, nullptr, FALSE);
  }
  // WM_TIMER 4: one coalesced hover update using the latest pending coordinates.
  void flushReportHover() {
    if (!reportPend) return;
    reportPend = false;
    if (!hasResult || running) { resetReportHover(); return; }
    int x = reportPendX, y = reportPendY;
    if (!(x >= REPORT_X && x < clientW - REPORT_RIGHT_PAD && y >= SIDE_TOP && y < clientH)) { clearReportHover(); return; }
    int b = ui::reportHoverBudget(x, y, reportScroll);
    if (b < 0) { clearReportHover(); return; }
    if (reportMouseIn && b == reportHoverB) { reportMouseX = x; reportMouseY = y; return; } // same point: skip repaint
    reportMouseX = x; reportMouseY = y; reportHoverB = b; reportMouseIn = true;
    InvalidateRect(hwnd, nullptr, FALSE);
  }
  void onMouseLeave() {
    clearReportHover();
    if (hoverGutter != 0) { hoverGutter = 0; InvalidateRect(hwnd, nullptr, FALSE); }
  }
  void onMouseMove(int x, int y) {
    if (editDragging && editField != F_NONE) {
      int idx = editCaretAtX(x);
      if (idx != editCaret) { editCaret = idx; InvalidateRect(hwnd, nullptr, FALSE); }
      return;
    }
    // Chart hover: coalesce to ~16ms (WM_TIMER 4), skip repeated budget points.
    bool inReportRect = hasResult && !running && x >= REPORT_X && x < clientW - REPORT_RIGHT_PAD && y >= SIDE_TOP && y < clientH;
    if (!inReportRect) {
      clearReportHover(); // clears + repaints once when leaving the report
    } else {
      int hb = ui::reportHoverBudget(x, y, reportScroll);
      if (hb < 0) {
        clearReportHover(); // outside chart plot: clear overlay once
      } else if (reportMouseIn && hb == reportHoverB && !reportPend) {
        // Same budget point: only refresh the tooltip anchor silently, no repaint.
        reportMouseX = x; reportMouseY = y;
      } else {
        reportPendX = x; reportPendY = y; reportPend = true;
        if (!reportHoverTimer) { reportHoverTimer = true; SetTimer(hwnd, 4, 16, nullptr); }
      }
    }
    TRACKMOUSEEVENT tme; memset(&tme, 0, sizeof(tme));
    tme.cbSize = sizeof(tme); tme.dwFlags = TME_LEAVE; tme.hwndTrack = hwnd;
    TrackMouseEvent(&tme);
    int g = gutterAt(x, y);
    if (g != hoverGutter) { hoverGutter = g; InvalidateRect(hwnd, nullptr, FALSE); }
    if (openCombo == CB_NONE) return;
    computeLayout();
    int oi = comboOptionAt(x, y);
    if (oi != comboHover) { comboHover = oi; InvalidateRect(hwnd, nullptr, FALSE); }
  }

  void handleWheel(int delta, int sx, int sy) {
    POINT pt; pt.x = sx; pt.y = sy;
    ScreenToClient(hwnd, &pt);
    int x = pt.x, y = pt.y;
    if (warnOpen) return;
    computeLayout();
    int sbViewH = clientH - SIDE_TOP - SIDE_BOTTOM_PAD;
    int notches = delta / 120;
    if (notches == 0) notches = delta > 0 ? 1 : -1;
    if (openCombo != CB_NONE) {
      R4 p = comboPopupRect();
      if (p.in(x, y)) {
        vector<string> labels; vector<int> values; int sel;
        getComboItems(openCombo, labels, values, sel);
        int vis = comboVisibleCount();
        int maxSc = max(0, (int)labels.size() - vis);
        comboScroll = clampI(comboScroll - notches, 0, maxSc);
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
      }
    }
    if (x >= SIDE_X && x < SIDE_X + SIDE_W && y >= SIDE_TOP && y < SIDE_TOP + sbViewH) {
      R4 rv = L.relicViewport;
      int rvy = SIDE_TOP - sideScroll + rv.y;
      if (x >= SIDE_X + rv.x && x < SIDE_X + rv.x + rv.w && y >= rvy && y < rvy + rv.h && L.relicContentH > rv.h) {
        int maxSc = L.relicContentH - rv.h;
        relicScroll = clampI(relicScroll - notches * 60, 0, maxSc);
      } else {
        int maxSc = max(0, L.sideContentH - sbViewH);
        sideScroll = clampI(sideScroll - notches * 60, 0, maxSc);
      }
      sideScrollUntil = GetTickCount64() + 1300;
      kickScrollbars();
      InvalidateRect(hwnd, nullptr, FALSE);
      return;
    }
    if (x >= REPORT_X && x < clientW - REPORT_RIGHT_PAD && y >= SIDE_TOP && y < SIDE_TOP + sbViewH) {
      int ch = reportCacheContentH > 0 ? reportCacheContentH : ui::reportContentHeight();
      int rvH = clientH - SIDE_TOP;
      int maxSc = max(0, ch - rvH);
      int ns = clampI(reportScroll - notches * 72, 0, maxSc);
      reportScrollUntil = GetTickCount64() + 1300;
      kickScrollbars();
      if (ns != reportScroll) {
        reportScroll = ns;
        if (reportMouseIn) {
          int nb = ui::reportHoverBudget(reportMouseX, reportMouseY, reportScroll);
          if (nb < 0) resetReportHover(); else reportHoverB = nb;
        }
      }
      InvalidateRect(hwnd, nullptr, FALSE);
    }
  }

  bool isHandAt(int x, int y) {
    if (warnOpen) {
      return warnContinueRect().in(x, y) || warnChangeRect().in(x, y) || warnCloseRect().in(x, y);
    }
    computeLayout();
    int sbViewH = clientH - SIDE_TOP - SIDE_BOTTOM_PAD;
    if (openCombo != CB_NONE) {
      if (comboOptionAt(x, y) >= 0) return true;
      return false;
    }
    if (x >= SIDE_X && x < SIDE_X + SIDE_W && y >= SIDE_TOP && y < SIDE_TOP + sbViewH) {
      int cx = x - SIDE_X;
      int cy = y - SIDE_TOP + sideScroll;
      if (L.periodCombo.in(cx, cy) || L.verifyBtn.in(cx, cy) || L.mainAddCombo.in(cx, cy) || L.mainAddBtn.in(cx, cy) ||
          L.sideAddCombo.in(cx, cy) || L.sideAddBtn.in(cx, cy) || L.runBtn.in(cx, cy)) return true;
      if (L.chkBackfill.in(cx, cy) || L.chkAllowNew.in(cx, cy)) return true;
      if (L.inTrials.in(cx, cy) || L.inBudget.in(cx, cy) || L.inDepth.in(cx, cy) || L.inMaxSets.in(cx, cy) ||
          L.inMinExist.in(cx, cy) || L.inMaxMissing.in(cx, cy) || L.inRatio.in(cx, cy)) return true;
      for (int k = 0; k < 3; ++k) if (L.teamCombo[k].in(cx, cy)) return true;
      for (int i = 0; i < (int)L.mainRemove.size(); ++i) if (L.mainRemove[i].in(cx, cy) || L.mainCount[i].in(cx, cy)) return true;
      for (int i = 0; i < (int)L.sideRemove.size(); ++i) if (L.sideRemove[i].in(cx, cy)) return true;
      return false;
    }
    if (hasResult && !running && x >= REPORT_X && x < clientW - REPORT_RIGHT_PAD && y >= SIDE_TOP && y < clientH) {
      if (staleRunHit(x, y)) return true;
      return ui::reportHitTest(x, y, reportScroll) >= 0;
    }
    return false;
  }
};

static bool g_tracePaint = false;
static void appendBench(const string& line);

// ------------------------------------------------------------- window proc
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  App* app = (App*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
  if (msg == WM_CREATE) {
    app = new App();
    app->hwnd = hwnd;
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)app);
    app->clientW = 1416;
    app->clientH = 940;
    app->createFonts();
    app->periods = buildPeriods();
    app->scenarios = buildScenarios(app->periods);
    app->periodIdx = 0;
    app->scenarioIndex = 0;
    if (!app->scenarios.empty()) app->mainGoals = app->scenarios[0].goals;
    app->ensureAddSel();
    app->computeLayout();
    PostMessageW(hwnd, WM_APP + 1, 0, 0);
    return 0;
  }
  if (!app) return DefWindowProcW(hwnd, msg, wp, lp);
  switch (msg) {
    case WM_APP + 1:
      app->beginRun();
      return 0;
    case WM_APP + 2:
      app->onRunDone((JobResult*)lp);
      return 0;
    case WM_ERASEBKGND:
      return 1;
    case WM_SIZE:
      app->clientW = LOWORD(lp);
      app->clientH = HIWORD(lp);
      app->resetReportHover();
      app->invalidateReportCache();
      app->computeLayout();
      InvalidateRect(hwnd, nullptr, FALSE);
      return 0;
    case WM_PAINT: {
      PAINTSTRUCT ps;
      HDC dc = BeginPaint(hwnd, &ps);
      RECT cr; GetClientRect(hwnd, &cr);
      int w = cr.right, h = cr.bottom;
      if (w > 0 && h > 0) {
        app->clientW = w; app->clientH = h;
        app->ensureBackbuffer(dc);
        if (app->backDC) {
          if (g_tracePaint) {
            LARGE_INTEGER qa, qb, qc, qf;
            QueryPerformanceFrequency(&qf);
            QueryPerformanceCounter(&qa);
            app->paint(app->backDC);
            QueryPerformanceCounter(&qb);
            BitBlt(dc, 0, 0, w, h, app->backDC, 0, 0, SRCCOPY);
            QueryPerformanceCounter(&qc);
            char tb[256];
            double pm = (double)(qb.QuadPart - qa.QuadPart) * 1000.0 / (double)qf.QuadPart;
            double bm = (double)(qc.QuadPart - qb.QuadPart) * 1000.0 / (double)qf.QuadPart;
            snprintf(tb, sizeof(tb), "wm: paint=%.2fms bitblt=%.2fms (cacheValid=%d scroll=%d)", pm, bm, app->reportCacheValid ? 1 : 0, app->reportScroll);
            appendBench(tb);
          } else {
            app->paint(app->backDC);
            BitBlt(dc, 0, 0, w, h, app->backDC, 0, 0, SRCCOPY);
          }
        }
      }
      EndPaint(hwnd, &ps);
      return 0;
    }
    case WM_TIMER:
      if (wp == 1) {
        if (app->running) InvalidateRect(hwnd, nullptr, FALSE); else KillTimer(hwnd, 1);
      } else if (wp == 2) {
        if (GetTickCount64() >= app->toastUntil) { app->toastText.clear(); KillTimer(hwnd, 2); InvalidateRect(hwnd, nullptr, FALSE); }
      } else if (wp == 3) {
        ULONGLONG now = GetTickCount64();
        if (now >= app->sideScrollUntil && now >= app->reportScrollUntil) KillTimer(hwnd, 3);
        InvalidateRect(hwnd, nullptr, FALSE);
      } else if (wp == 4) {
        app->reportHoverTimer = false;
        KillTimer(hwnd, 4);
        app->flushReportHover();
      }
      return 0;
    case WM_CHAR:
      if (app->editField != F_NONE) { app->onChar((wchar_t)wp); return 0; }
      return DefWindowProcW(hwnd, msg, wp, lp);
    case WM_KEYDOWN:
      if (wp == VK_ESCAPE) {
        if (app->warnOpen) { app->warnOpen = false; InvalidateRect(hwnd, nullptr, FALSE); return 0; }
        if (app->openCombo != CB_NONE) { app->openCombo = CB_NONE; app->comboHover = -1; InvalidateRect(hwnd, nullptr, FALSE); }
        else if (app->editField != F_NONE) { app->editField = F_NONE; app->editDragging = false; if (GetCapture() == hwnd) ReleaseCapture(); InvalidateRect(hwnd, nullptr, FALSE); }
        else if (app->selectedMetric >= 0) { app->selectMetric(-1); }
        return 0;
      }
      if (wp == VK_RETURN) {
        if (app->editField != F_NONE) app->commitEdit();
        return 0;
      }
      if (app->editField != F_NONE && app->onEditKey((UINT)wp)) return 0;
      return DefWindowProcW(hwnd, msg, wp, lp);
    case WM_LBUTTONDOWN:
      app->onLButtonDown((short)LOWORD(lp), (short)HIWORD(lp));
      return 0;
    case WM_MOUSEMOVE:
      app->onMouseMove((short)LOWORD(lp), (short)HIWORD(lp));
      return 0;
    case WM_LBUTTONUP:
      app->onLButtonUp((short)LOWORD(lp), (short)HIWORD(lp));
      return 0;
    case WM_LBUTTONDBLCLK:
      app->onLButtonDblClick((short)LOWORD(lp), (short)HIWORD(lp));
      return 0;
    case WM_MOUSELEAVE:
      app->onMouseLeave();
      return 0;
    case WM_MOUSEWHEEL:
      app->handleWheel((short)HIWORD(wp), (int)(short)LOWORD(lp), (int)(short)HIWORD(lp));
      return 0;
    case WM_SETCURSOR:
      if (LOWORD(lp) == HTCLIENT) {
        POINT pt; GetCursorPos(&pt); ScreenToClient(hwnd, &pt);
        if (app->isHandAt(pt.x, pt.y)) { SetCursor(LoadCursor(nullptr, IDC_HAND)); return TRUE; }
      }
      break;
    case WM_GETMINMAXINFO: {
      MINMAXINFO* mmi = (MINMAXINFO*)lp;
      RECT mr; mr.left = 0; mr.top = 0; mr.right = 1180; mr.bottom = 760;
      AdjustWindowRectEx(&mr, WS_OVERLAPPEDWINDOW, FALSE, 0);
      mmi->ptMinTrackSize.x = mr.right - mr.left;
      mmi->ptMinTrackSize.y = mr.bottom - mr.top;
      return 0;
    }
    case WM_DESTROY:
      PostQuitMessage(0);
      return 0;
    case WM_NCDESTROY: {
      App* a = (App*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
      if (a) { SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0); delete a; }
      return DefWindowProcW(hwnd, msg, wp, lp);
    }
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

// ------------------------------------------------------------- paint bench
// Hidden benchmark mode (--bench-paint): measures paint() with QPC and writes
// %TEMP%\relic_paint_bench.txt. No effect on normal startup.
struct BenchStat { double avg = 0, mn = 0, mx = 0; };
template <class F>
static BenchStat benchStat(int iters, F&& f) {
  LARGE_INTEGER fq, t0, t1;
  QueryPerformanceFrequency(&fq);
  BenchStat s; s.mn = 1e18; double sum = 0;
  for (int i = 0; i < iters; ++i) {
    GdiFlush();
    QueryPerformanceCounter(&t0);
    f();
    GdiFlush();
    QueryPerformanceCounter(&t1);
    double ms = (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)fq.QuadPart;
    sum += ms; if (ms < s.mn) s.mn = ms; if (ms > s.mx) s.mx = ms;
  }
  s.avg = sum / (double)iters;
  return s;
}
static void appendBench(const string& line) {
  wchar_t tmp[MAX_PATH]; DWORD n = GetTempPathW(MAX_PATH, tmp);
  if (!n) return;
  wstring path(tmp, n); path += L"relic_paint_bench.txt";
  HANDLE h = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return;
  string s = line; s += "\r\n";
  DWORD wr = 0; WriteFile(h, s.data(), (DWORD)s.size(), &wr, nullptr);
  CloseHandle(h);
}
static void runPaintBench(HWND hwnd) {
  App* app = (App*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
  if (!app) return;
  if (!app->hasResult && !app->periods.empty()) {
    SimConfig cfg;
    cfg.goals = app->mainGoals; cfg.sideGoals = app->sideGoals;
    cfg.trials = 25000; cfg.budget = 1000; cfg.team = {4, 0, 0};
    cfg.backfillEnabled = false; cfg.maxDepth = 2; cfg.maxSets = 10;
    cfg.minExisting = 2; cfg.maxMissing = 2; cfg.maxBudgetRatio = 0.8;
    cfg.allowNewCandidates = false;
    app->result = runSimulation(app->periods[0], cfg);
    app->hasResult = true; app->errorText.clear(); app->stale = false;
    app->reportScroll = 0; app->selectedMetric = -1; app->runTrials = 25000;
    app->resultHash = "57c1c28a80a0";
  }
  HDC screen = GetDC(nullptr);
  HDC mem = CreateCompatibleDC(screen);
  HBITMAP bmp = CreateCompatibleBitmap(screen, 1416, 940);
  HGDIOBJ old = SelectObject(mem, bmp);
  for (int i = 0; i < 8; ++i) app->paint(mem);
  BenchStat total = benchStat(80, [&]() { app->paint(mem); });
  BenchStat c1 = benchStat(30, [&]() { app->paintBackground(mem); });
  BenchStat c2 = benchStat(30, [&]() { app->paintBackground(mem); app->paintTopbar(mem); });
  BenchStat c3 = benchStat(30, [&]() { app->paintBackground(mem); app->paintTopbar(mem); app->computeLayout(); });
  BenchStat c4 = benchStat(30, [&]() { app->paintBackground(mem); app->paintTopbar(mem); app->computeLayout(); app->paintSidebar(mem); });
  BenchStat c5 = benchStat(30, [&]() { app->paintBackground(mem); app->paintTopbar(mem); app->computeLayout(); app->paintSidebar(mem); app->paintReportArea(mem); });
  BenchStat bg = benchStat(40, [&]() { app->paintBackground(mem); });
  BenchStat top = benchStat(40, [&]() { app->paintTopbar(mem); });
  BenchStat lay = benchStat(40, [&]() { app->computeLayout(); });
  BenchStat side = benchStat(40, [&]() { app->paintSidebar(mem); });
  BenchStat rep = benchStat(40, [&]() { app->paintReportArea(mem); });
  char buf[512];
  snprintf(buf, sizeof(buf), "paint total: avg=%.2fms min=%.2fms max=%.2fms | cum bg=%.2f +top=%.2f +layout=%.2f +sidebar=%.2f +report=%.2f | solo bg=%.2f top=%.2f layout=%.2f side=%.2f report=%.2f",
           total.avg, total.mn, total.mx, c1.avg, c2.avg, c3.avg, c4.avg, c5.avg, bg.avg, top.avg, lay.avg, side.avg, rep.avg);
  appendBench(buf);
  SelectObject(mem, old); DeleteObject(bmp); DeleteDC(mem); ReleaseDC(nullptr, screen);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
  SetProcessDPIAware();
  InitCommonControls();
  WNDCLASSW wc;
  memset(&wc, 0, sizeof(wc));
  wc.style = CS_DBLCLKS;
  wc.lpfnWndProc = WndProc;
  wc.hInstance = hInst;
  wc.lpszClassName = L"RelicPlannerNative";
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  wc.hbrBackground = nullptr;
  RegisterClassW(&wc);
  DWORD style = WS_OVERLAPPEDWINDOW;
  RECT wr; wr.left = 0; wr.top = 0; wr.right = 1416; wr.bottom = 940;
  AdjustWindowRectEx(&wr, style, FALSE, 0);
  HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"虚空遗物 · 蒙特卡洛规划器", style,
                              CW_USEDEFAULT, CW_USEDEFAULT, wr.right - wr.left, wr.bottom - wr.top,
                              nullptr, nullptr, hInst, nullptr);
  if (!hwnd) return 1;
  g_tracePaint = (wstring(GetCommandLineW()).find(L"--paint-trace") != wstring::npos);
  if (wstring(GetCommandLineW()).find(L"--bench-paint") != wstring::npos) {
    runPaintBench(hwnd);
    DestroyWindow(hwnd);
    return 0;
  }
  ShowWindow(hwnd, SW_SHOW);
  UpdateWindow(hwnd);
  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
  return 0;
}
