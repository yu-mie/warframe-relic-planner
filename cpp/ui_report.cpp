// ui_report.cpp — 原 Web 右侧报告区的 GDI 绘制（实现 ui_report.hpp 声明的接口）
// 坐标基准：review/ui-spec.md §5（1416×940 客户区，内容列 954 宽）。
// 原点取 paintReport 的 area.left/area.top；段内坐标以“内容顶部”为 0，绘制时整体减去 st.scrollY。
#define NOMINMAX
#include "ui_theme.hpp"
#include "ui_report.hpp"
#include <gdiplus.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

using namespace ui;

namespace {

// ---------- 颜色/几何小工具 ----------
static COLORREF mixc(COLORREF a, COLORREF b, double t) {
  if (t < 0.0) t = 0.0;
  if (t > 1.0) t = 1.0;
  int r = (int)(GetRValue(a) + (GetRValue(b) - GetRValue(a)) * t + 0.5);
  int g = (int)(GetGValue(a) + (GetGValue(b) - GetGValue(a)) * t + 0.5);
  int bl = (int)(GetBValue(a) + (GetBValue(b) - GetBValue(a)) * t + 0.5);
  return RGB(r, g, bl);
}

static HFONT mkFont(int px, int weight, bool mono) {
  LOGFONTW lf;
  ZeroMemory(&lf, sizeof(lf));
  lf.lfHeight = -px;
  lf.lfWeight = weight;
  lf.lfCharSet = DEFAULT_CHARSET;
  lf.lfQuality = CLEARTYPE_QUALITY;
  lf.lfPitchAndFamily = DEFAULT_PITCH | FF_DONTCARE;
  const wchar_t* face = mono ? L"Cascadia Code" : L"Segoe UI";
  lstrcpynW(lf.lfFaceName, face, LF_FACESIZE);
  return CreateFontIndirectW(&lf);
}

struct Fonts {
  HFONT eyebrow, h2, meta, metaBold, statLabel, statValue, statUnit, statSub, statJump;
  HFONT insight, insightBold, insightIco, insightSm, insightBoldSm;
  HFONT h3, rsub, th, tdStrong, tdMono, badge, bodySm;
  HFONT kp, kpBold, kpMono, kpMonoBold, legend, tick, axis;
  HFONT stopLabel, stopVal, btn, emptyGlyph, emptyH2, emptyP, emptyTip;
  HFONT detailVal, detailSub, chip, tooltip, tooltipMono;
};

static void initFonts(Fonts& f) {
  // 全局字号：标题/强调 16、正文 14、描述/副文案/表头/单位 12（h2 21 保持主标题层级）
  f.eyebrow = mkFont(11, FW_NORMAL, true);
  f.h2 = mkFont(21, FW_BOLD, false);
  f.meta = mkFont(13, FW_NORMAL, false);
  f.metaBold = mkFont(13, FW_SEMIBOLD, false);
  f.statLabel = mkFont(12, FW_NORMAL, false);
  f.statValue = mkFont(30, FW_BOLD, true);
  f.statUnit = mkFont(14, FW_MEDIUM, false);
  f.statSub = mkFont(12, FW_NORMAL, false);
  f.statJump = mkFont(12, FW_NORMAL, false);
  f.insight = mkFont(14, FW_NORMAL, false);
  f.insightBold = mkFont(14, FW_SEMIBOLD, false);
  f.insightIco = mkFont(18, FW_NORMAL, false);
  f.insightSm = mkFont(13, FW_NORMAL, false);
  f.insightBoldSm = mkFont(13, FW_SEMIBOLD, false);
  f.h3 = mkFont(16, FW_BOLD, false);
  f.rsub = mkFont(12, FW_NORMAL, false);
  f.th = mkFont(12, FW_SEMIBOLD, false);
  f.tdStrong = mkFont(14, FW_SEMIBOLD, false);
  f.tdMono = mkFont(14, FW_NORMAL, true);
  f.badge = mkFont(11, FW_NORMAL, false);
  f.bodySm = mkFont(12, FW_NORMAL, false);
  f.kp = mkFont(12, FW_NORMAL, false);
  f.kpBold = mkFont(12, FW_SEMIBOLD, false);
  f.kpMono = mkFont(12, FW_NORMAL, true);
  f.kpMonoBold = mkFont(12, FW_SEMIBOLD, true);
  f.legend = mkFont(13, FW_NORMAL, false);
  f.tick = mkFont(12, FW_NORMAL, true);
  f.axis = mkFont(11, FW_NORMAL, true);
  f.stopLabel = mkFont(14, FW_NORMAL, false);
  f.stopVal = mkFont(12, FW_NORMAL, true);
  f.btn = mkFont(14, FW_SEMIBOLD, false);
  f.emptyGlyph = mkFont(38, FW_NORMAL, false);
  f.emptyH2 = mkFont(24, FW_BOLD, false);
  f.emptyP = mkFont(14, FW_NORMAL, false);
  f.emptyTip = mkFont(12, FW_NORMAL, false);
  f.detailVal = mkFont(20, FW_BOLD, false);
  f.detailSub = mkFont(15, FW_SEMIBOLD, false);
  f.chip = mkFont(13, FW_NORMAL, false);
  f.tooltip = mkFont(12, FW_NORMAL, false);
  f.tooltipMono = mkFont(12, FW_NORMAL, true);
}

static Fonts& F() {
  static Fonts f;
  static bool init = false;
  if (!init) { init = true; initFonts(f); }
  return f;
}

static void dtext(HDC dc, const std::string& s, int x, int y, int w, int h, COLORREF col, HFONT f,
                  UINT flags = DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS, int ls = 0) {
  if (s.empty()) return;
  HGDIOBJ old = SelectObject(dc, f);
  int oldLs = 0;
  if (ls != 0) oldLs = SetTextCharacterExtra(dc, ls);
  SetTextColor(dc, col);
  SetBkMode(dc, TRANSPARENT);
  RECT r = { x, y, x + w, y + h };
  std::wstring ws = ui::W(s);
  DrawTextW(dc, ws.c_str(), -1, &r, flags);
  if (ls != 0) SetTextCharacterExtra(dc, oldLs);
  SelectObject(dc, old);
}

// 性能：逐字符宽度缓存（GDI GetTextExtentPoint32W 很贵；实测整串宽度 == 逐字宽度之和，diff 0）
static std::unordered_map<long long, int> g_charW;

static int charWidth(HDC dc, HFONT f, wchar_t ch) {
  unsigned long long key = ((unsigned long long)(UINT_PTR)f << 16) ^ (unsigned long long)(unsigned short)ch;
  std::unordered_map<long long, int>::iterator it = g_charW.find((long long)key);
  if (it != g_charW.end()) return it->second;
  HGDIOBJ old = SelectObject(dc, f);
  SIZE sz; sz.cx = 0; sz.cy = 0;
  GetTextExtentPoint32W(dc, &ch, 1, &sz);
  SelectObject(dc, old);
  g_charW[(long long)key] = sz.cx;
  return sz.cx;
}

static int textWidth(HDC dc, const std::string& s, HFONT f, int ls = 0) {
  if (s.empty()) return 0;
  std::wstring ws = ui::W(s);
  int w = 0;
  for (size_t i = 0; i < ws.size(); ++i) w += charWidth(dc, f, ws[i]);
  if (ls != 0) w += ls * (int)ws.size();
  return w;
}

static int measureWrappedHeight(HDC dc, const std::string& s, int w, HFONT f) {
  HGDIOBJ old = SelectObject(dc, f);
  RECT rc = { 0, 0, w, 0 };
  std::wstring ws = ui::W(s);
  DrawTextW(dc, ws.c_str(), -1, &rc, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX);
  SelectObject(dc, old);
  return rc.bottom - rc.top;
}

// 性能：渐变统一走 msimg32 GradientFill（一次调用替代逐行/逐列 CreateSolidBrush）
static inline COLOR16 c16(BYTE v) { return (COLOR16)((unsigned)v << 8); }

static void fillVGrad(HDC dc, int x, int y, int w, int h, COLORREF top, COLORREF bot) {
  if (w <= 0 || h <= 0) return;
  TRIVERTEX v[2];
  v[0].x = x; v[0].y = y;
  v[0].Red = c16(GetRValue(top)); v[0].Green = c16(GetGValue(top)); v[0].Blue = c16(GetBValue(top)); v[0].Alpha = 0;
  v[1].x = x + w; v[1].y = y + h;
  v[1].Red = c16(GetRValue(bot)); v[1].Green = c16(GetGValue(bot)); v[1].Blue = c16(GetBValue(bot)); v[1].Alpha = 0;
  GRADIENT_RECT g; g.UpperLeft = 0; g.LowerRight = 1;
  GradientFill(dc, v, 2, &g, 1, GRADIENT_FILL_RECT_V);
}

static void fillHGrad(HDC dc, int x, int y, int w, int h, COLORREF a, COLORREF b) {
  if (w <= 0 || h <= 0) return;
  TRIVERTEX v[2];
  v[0].x = x; v[0].y = y;
  v[0].Red = c16(GetRValue(a)); v[0].Green = c16(GetGValue(a)); v[0].Blue = c16(GetBValue(a)); v[0].Alpha = 0;
  v[1].x = x + w; v[1].y = y + h;
  v[1].Red = c16(GetRValue(b)); v[1].Green = c16(GetGValue(b)); v[1].Blue = c16(GetBValue(b)); v[1].Alpha = 0;
  GRADIENT_RECT g; g.UpperLeft = 0; g.LowerRight = 1;
  GradientFill(dc, v, 2, &g, 1, GRADIENT_FILL_RECT_H);
}

// ---------- GDI+ 抗锯齿：KPI 顶部 accent 条（不改配色；2px 圆角条 + 卡片顶部圆角平滑） ----------
static ULONG_PTR g_gdipToken = 0;
static void ensureGdip() {
  if (g_gdipToken) return;
  Gdiplus::GdiplusStartupInput inp;
  Gdiplus::GdiplusStartup(&g_gdipToken, &inp, nullptr);
}

static void aaTopBar(HDC dc, int x, int y, int w, int hCard, int radius, COLORREF col) {
  if (w <= 2 || hCard <= 2) return;
  ensureGdip();
  Gdiplus::Graphics g(dc);
  g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
  g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
  g.SetClip(Gdiplus::RectF((Gdiplus::REAL)x, (Gdiplus::REAL)y, (Gdiplus::REAL)w, 2.0f));
  Gdiplus::REAL fx = (Gdiplus::REAL)x, fy = (Gdiplus::REAL)y;
  Gdiplus::REAL fw = (Gdiplus::REAL)w, fh = (Gdiplus::REAL)hCard;
  Gdiplus::REAL d = (Gdiplus::REAL)(radius * 2);
  Gdiplus::GraphicsPath path;
  path.AddArc(fx, fy, d, d, 180.0f, 90.0f);
  path.AddArc(fx + fw - d, fy, d, d, 270.0f, 90.0f);
  path.AddArc(fx + fw - d, fy + fh - d, d, d, 0.0f, 90.0f);
  path.AddArc(fx, fy + fh - d, d, d, 90.0f, 90.0f);
  path.CloseFigure();
  Gdiplus::SolidBrush br(Gdiplus::Color(255, GetRValue(col), GetGValue(col), GetBValue(col)));
  g.FillPath(&br, &path);
}

static void rrect(HDC dc, int x, int y, int w, int h, int radius, COLORREF fill, COLORREF border) {
  HBRUSH br = CreateSolidBrush(fill);
  HPEN pen = CreatePen(PS_SOLID, 1, border);
  HGDIOBJ ob = SelectObject(dc, br);
  HGDIOBJ op = SelectObject(dc, pen);
  RoundRect(dc, x, y, x + w, y + h, radius * 2, radius * 2);
  SelectObject(dc, ob);
  SelectObject(dc, op);
  DeleteObject(br);
  DeleteObject(pen);
}

static void rrectOutline(HDC dc, int x, int y, int w, int h, int radius, COLORREF border) {
  HPEN pen = CreatePen(PS_SOLID, 1, border);
  HGDIOBJ op = SelectObject(dc, pen);
  HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
  RoundRect(dc, x, y, x + w, y + h, radius * 2, radius * 2);
  SelectObject(dc, op);
  SelectObject(dc, ob);
  DeleteObject(pen);
}

static void gradRound(HDC dc, int x, int y, int w, int h, int radius, COLORREF top, COLORREF bot, COLORREF border) {
  HRGN rgn = CreateRoundRectRgn(x, y, x + w + 1, y + h + 1, radius * 2, radius * 2);
  int saved = SaveDC(dc);
  SelectClipRgn(dc, rgn);
  fillVGrad(dc, x, y, w, h, top, bot);
  RestoreDC(dc, saved);
  DeleteObject(rgn);
  rrectOutline(dc, x, y, w, h, radius, border);
}

static std::string fmtFixed(double v, int decimals) {
  char b[64];
  std::snprintf(b, sizeof(b), "%.*f", decimals, v);
  return std::string(b);
}

static std::vector<std::string> splitLines(const std::string& s) {
  std::vector<std::string> out;
  std::string cur;
  for (size_t i = 0; i < s.size(); ++i) {
    char c = s[i];
    if (c == 10) { if (!cur.empty()) out.push_back(cur); cur.clear(); }
    else if (c != 13) cur.push_back(c);
  }
  if (!cur.empty()) out.push_back(cur);
  if (out.empty()) out.push_back("未知错误");
  return out;
}

// ---------- 富文本片段（不同颜色/字体拼在一行） ----------
struct Run { std::string s; COLORREF col; HFONT f; };

static int runsWidth(HDC dc, const std::vector<Run>& runs) {
  int w = 0;
  for (size_t i = 0; i < runs.size(); ++i) w += textWidth(dc, runs[i].s, runs[i].f);
  return w;
}

static void drawRuns(HDC dc, int x, int y, int h, const std::vector<Run>& runs) {
  if (runs.empty()) return;
  HGDIOBJ old = SelectObject(dc, runs[0].f);
  SetBkMode(dc, TRANSPARENT);
  int cx = x;
  for (size_t i = 0; i < runs.size(); ++i) {
    SelectObject(dc, runs[i].f);
    int tw = textWidth(dc, runs[i].s, runs[i].f);
    SetTextColor(dc, runs[i].col);
    RECT rc = { cx, y, cx + tw + 2, y + h };
    std::wstring ws = ui::W(runs[i].s);
    DrawTextW(dc, ws.c_str(), -1, &rc, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
    cx += tw;
  }
  SelectObject(dc, old);
}

// ---------- meta 行：把数字/哈希段画成 --text 600，其余 --muted，分隔符 --muted-2 ----------
static bool isDigitCh(unsigned char c) { return c >= 48 && c <= 57; }
static bool isTokCh(unsigned char c) {
  return isDigitCh(c) || (c >= 65 && c <= 90) || (c >= 97 && c <= 122) || c == 46 || c == 44 || c == 37 || c == 45;
}

static void drawMeta(HDC dc, int x, int y, int w, int h, const std::string& s) {
  Fonts& f = F();
  int curX = x;
  int limit = x + w;
  size_t i = 0;
  while (i < s.size()) {
    unsigned char c = (unsigned char)s[i];
    if (isTokCh(c)) {
      size_t j = i; bool hasDigit = false;
      while (j < s.size() && isTokCh((unsigned char)s[j])) { if (isDigitCh((unsigned char)s[j])) hasDigit = true; ++j; }
      std::string tok = s.substr(i, j - i);
      HFONT fn = hasDigit ? f.metaBold : f.meta;
      int tw = textWidth(dc, tok, fn);
      if (curX + tw > limit) break;
      dtext(dc, tok, curX, y, tw + 2, h, hasDigit ? TEXT : MUTED, fn);
      curX += tw; i = j;
    } else if (c == 0xC2 && i + 1 < s.size() && (unsigned char)s[i + 1] == 0xB7) {
      int tw = textWidth(dc, "·", f.meta);
      dtext(dc, "·", curX, y, tw + 2, h, MUTED2, f.meta);
      curX += tw; i += 2;
    } else {
      size_t j = i;
      while (j < s.size()) {
        unsigned char cj = (unsigned char)s[j];
        if (isTokCh(cj)) break;
        if (cj == 0xC2 && j + 1 < s.size() && (unsigned char)s[j + 1] == 0xB7) break;
        ++j;
      }
      std::string chunk = s.substr(i, j - i);
      int tw = textWidth(dc, chunk, f.meta);
      if (curX + tw > limit) break;
      dtext(dc, chunk, curX, y, tw + 2, h, MUTED, f.meta);
      curX += tw; i = j;
    }
  }
}

// ---------- 全局布局状态（paintReport 写入，reportHitTest 复用） ----------
static RECT g_hit[4];
static int g_areaLeft = 438, g_areaTop = 93;
static bool g_havePaint = false;

// 设计基准（954 宽，相对内容顶部；stale 时下方整体 +72；其余位置由 computeLayout 动态计算）
static const int Y_KPI = 96;
static const int H_KPI = 145;
static const int GAP_KPI = 12;
static const int H_INSIGHT = 47;
static const int H_CARD1 = 368;

static const COLORREF C_CARD_TOP = RGB(16, 25, 44);
static const COLORREF C_CARD_BOT = RGB(10, 15, 29);
static const COLORREF C_KPI_BOT = RGB(9, 14, 28);
static const COLORREF C_TABLE_HEAD = RGB(17, 23, 39);
static const COLORREF C_TABLE_LINE = RGB(22, 29, 44);
static const COLORREF C_TICK = RGB(123, 138, 168);
static const COLORREF C_AXIS = RGB(101, 115, 143);
static const COLORREF C_INSIGHT_TXT = RGB(211, 236, 250);
static const COLORREF C_STALE_TXT = RGB(189, 234, 255);
static const COLORREF C_ERR_TXT = RGB(254, 202, 202);
static const COLORREF C_IMPORTANT = RGB(240, 212, 158);

// ---------- 自适应布局（按内容列宽度重排；954 宽时与 ui-spec 完全一致） ----------
struct Layout {
  int W = 954;
  int kpiCols = 6, kpiRows = 1, kpiW = 149, kpiH = 145;
  int yKpi = 96;
  int yInsight = 256, insightH = 47;
  int yCard1 = 317, card1H = 368;
  int tableNote2Y = 331, tableNote2H = 20;
  int yCard2 = 699, card2H = 505;
  int kpRows = 2, kpBaseY = 394, chartNoteY = 467, chartNoteH = 20;
  int yCard3 = 1218, card3H = 169, stopCols = 4;
  int yDetail = 0, detailH = 0;
  bool hasDetail = false;
  int total = 1467;
};

static std::string tableNote1Text(const SimResult& r) {
  long long censored = (long long)r.trials - r.mainSuccess;
  if (censored < 0) censored = 0;
  return "未完成 trial 不会被丢弃：无条件口径把未完成的 " + std::to_string(censored) + " 次主目标 trial 记为 " +
         std::to_string(r.budget + 1) + " 轮（预算上限（最大轮数）+ 1，视为无穷大 / 删失）；条件口径只统计成功 trial，会更乐观。看条件分位时请同时看成功率：当前主目标成功率 " + ui::pct(r.mainRate) + "。";
}
static std::string tableNote2Text() {
  return "P50 约 50% 情况够用；P90 约 90% 情况够用；P95 约 95% 情况够用；P99 为高置信档位，约 99% 情况够用（仍有约 1% 长尾）。";
}
static std::string chartNoteText() {
  return "曲线是在当前触发规则与策略下，按“在 b 轮内完成”的累计比例计算。曲线回答“给定预算上限够不够稳”，P50 / P90 / P95 / P99 回答“不同把握下需要多少轮”。";
}

// 最近一次绘制的报告内容总高（含底部留白）；reportContentHeight() 返回它（窄窗会变高）
static int g_lastTotal = 1467;
static int g_detailTop = -1;              // 明细卡顶部的内容坐标 Y（相对 report area top）；-1 = 未打开
static RECT g_detailClose = { 0, 0, 0, 0 }; // 明细「收起」按钮（内容坐标）
// 图表 hover 用的几何（内容坐标：x 相对 area.left，y 相对内容顶）与最近一次 layout 的 dy
static bool g_chartValid = false;
static int g_chartPlotL = 0, g_chartPlotR = 0, g_chartPlotT = 0, g_chartPlotB = 0;
static int g_chartBudget = 0;
static int g_contentDy = 0;

// ---------- 报告头 ----------
static void paintHead(HDC dc, int L, int W, int y, const std::string& eyebrow, const std::string& title, const std::string& meta, const SimResult* r) {
  Fonts& f = F();
  dtext(dc, eyebrow, L, y, W, 18, GOLD, f.eyebrow, DT_LEFT | DT_TOP | DT_SINGLELINE, 2);
  dtext(dc, title, L, y + 23, W, 40, TEXT, f.h2, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
  std::string m = meta;
  if (m.empty() && r) {
    m = ui::fmtInt(r->trials) + " 次 trial · 预算上限 " + std::to_string(r->budget) + " 遗物/人 · 用时 " + fmtFixed(r->elapsedSeconds, 2) + "s";
  }
  if (!m.empty()) drawMeta(dc, L, y + 65, W, 22, m);
}

// ---------- KPI 卡 ----------
// KPI 副文案（布局测量与绘制共用）
static std::string kpiSubText(int i, const SimResult& r) {
  switch (i) {
    case 0: return "预算上限 " + ui::fmtInt(r.budget) + " 遗物/人内 · " + ui::fmtInt(r.mainSuccess) + " / " + ui::fmtInt(r.trials) + " 次 trial";
    case 1: return "主目标 + 队列清空（所有触发的补齐层都完成；depth 不够则记 0）";
    case 2: return "约 50% 的 trial 不超过该轮数";
    case 3: return "约 90% 的 trial 不超过该轮数";
    case 4: return "约 95% 的 trial 不超过该轮数";
    default: return "约 99% 的 trial 不超过该轮数";
  }
}

static void paintKpiCard(HDC dc, int x, int y, int w, int h, COLORREF accent, bool selected) {
  gradRound(dc, x, y, w, h, 16, C_CARD_TOP, C_KPI_BOT, BORDER);
  HRGN rgn = CreateRoundRectRgn(x, y, x + w + 1, y + h + 1, 32, 32);
  int saved = SaveDC(dc);
  SelectClipRgn(dc, rgn);
  HBRUSH gb = CreateSolidBrush(mixc(C_CARD_TOP, accent, 0.10));
  HGDIOBJ ob = SelectObject(dc, gb);
  HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
  Ellipse(dc, x + w - 70, y - 55, x + w + 50, y + 65);
  SelectObject(dc, ob);
  SelectObject(dc, op);
  DeleteObject(gb);
  RestoreDC(dc, saved);
  DeleteObject(rgn);
  aaTopBar(dc, x, y, w, h, 16, accent);
  if (selected) {
    rrectOutline(dc, x, y, w, h, 16, mixc(C_CARD_TOP, GOLD, 0.55));
    rrectOutline(dc, x + 1, y + 1, w - 2, h - 2, 15, mixc(C_CARD_TOP, GOLD, 0.30));
  }
}

static void paintKpis(HDC dc, int L, int W, int y, int localY, const SimResult& r, int selected, const Layout& g) {
  Fonts& f = F();
  (void)W;
  int gap = GAP_KPI;
  int cw = g.kpiW;
  int ch = g.kpiH;
  if (cw < 60) return;
  struct KD { std::string label, value, unit, sub, jump; COLORREF accent; COLORREF vcol; bool pcard; };
  KD c[6];
  for (int i = 0; i < 6; ++i) { c[i].accent = GOLD; c[i].vcol = TEXT; c[i].pcard = false; }
  c[0].label = "主目标成功率";
  c[0].value = ui::pct(r.mainRate);
  for (int i = 0; i < 6; ++i) c[i].sub = kpiSubText(i, r);
  c[0].accent = GOLD;
  c[1].label = "主目标 + 补齐成功率";
  c[1].value = ui::pct(r.fullRate);
  c[1].accent = CYAN;
  const char* pl[4] = { "典型情况 P50", "偏保守 P90", "更保守 P95", "高置信 P99" };
  const char* pq[4] = { "50", "90", "95", "99" };
  int pv[4] = { r.mainP50, r.mainP90, r.mainP95, r.mainP99 };   // 原 Web：main.conditional 分位
  COLORREF pa[4] = { GREEN, VIOLET, ORANGE, CYAN };
  for (int k = 0; k < 4; ++k) {
    int i = k + 2;
    c[i].label = pl[k];
    c[i].pcard = true;
    c[i].accent = pa[k];
    c[i].jump = std::string("查看 P") + pq[k] + " 分位统计 →";
    if (pv[k] < 0) { c[i].value = "—"; c[i].vcol = MUTED2; }
    else if (pv[k] >= r.budget + 1) { c[i].value = ">" + std::to_string(r.budget); c[i].vcol = ORANGE; }
    else { c[i].value = std::to_string(pv[k]); c[i].unit = "轮"; }
  }
  for (int i = 0; i < 6; ++i) {
    int col = i % g.kpiCols, row = i / g.kpiCols;
    int x = L + col * (cw + gap);
    int cy = y + row * (ch + gap);
    bool sel = (i >= 2 && selected == i - 2);
    paintKpiCard(dc, x, cy, cw, ch, c[i].accent, sel);
    dtext(dc, c[i].label, x + 16, cy + 15, cw - 24, 18, MUTED, f.statLabel, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
    int vw = textWidth(dc, c[i].value, f.statValue, -1);
    dtext(dc, c[i].value, x + 16, cy + 34, cw - 20, 44, c[i].vcol, f.statValue, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX, -1);
    if (!c[i].unit.empty()) {
      dtext(dc, c[i].unit, x + 16 + vw + 3, cy + 52, 30, 20, MUTED, f.statUnit, DT_LEFT | DT_TOP | DT_SINGLELINE);
    }
    int jumpY = ch - 30;
    int subH = c[i].pcard ? (jumpY - 78 - 4) : (ch - 78 - 10);
    if (subH < 20) subH = 20;
    dtext(dc, c[i].sub, x + 16, cy + 78, cw - 32, subH, MUTED2, f.statSub, DT_LEFT | DT_TOP | DT_WORDBREAK);
    if (c[i].pcard) {
      dtext(dc, c[i].jump, x + 16, cy + jumpY, cw - 18, 20, GOLD, f.statJump, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
      g_hit[i - 2].left = x - L;
      g_hit[i - 2].top = localY + row * (ch + gap);
      g_hit[i - 2].right = x - L + cw;
      g_hit[i - 2].bottom = localY + row * (ch + gap) + ch;
    }
  }
}

// ---------- ✦ 怎么读 洞察条（富文本按宽自动折行，对应原 .insight flex-wrap） ----------
struct Atom { std::wstring w; COLORREF col; HFONT f; int cw; };

static std::vector<Run> insightRuns(const SimResult& r) {
  Fonts& f = F();
  std::string s1 = "怎么读：";
  std::string s2 = "P50 约一半情况够用，P90 约九成，P95 约九成五，";
  std::string s3 = "P99 是高置信档位";
  std::string s4 = "（约 99% 情况够用）。在预算上限 " + std::to_string(r.budget) + " 遗物/人内，主目标成功率为 " + ui::pct(r.mainRate) + "。";
  std::vector<Run> runs;
  runs.push_back({ s1, RGB(255, 255, 255), f.insightBold });
  runs.push_back({ s2, C_INSIGHT_TXT, f.insight });
  runs.push_back({ s3, RGB(255, 255, 255), f.insightBold });
  runs.push_back({ s4, C_INSIGHT_TXT, f.insight });
  return runs;
}

static std::vector<Atom> makeAtoms(HDC dc, const std::vector<Run>& runs) {
  std::vector<Atom> out;
  for (size_t ri = 0; ri < runs.size(); ++ri) {
    std::wstring ws = ui::W(runs[ri].s);
    size_t i = 0;
    while (i < ws.size()) {
      size_t j;
      if (ws[i] < 128) { j = i; while (j < ws.size() && ws[j] < 128) ++j; }
      else { j = i + 1; }
      Atom at;
      at.w = ws.substr(i, j - i);
      at.col = runs[ri].col;
      at.f = runs[ri].f;
      int cw = 0;
      for (size_t k = 0; k < at.w.size(); ++k) cw += charWidth(dc, at.f, at.w[k]);
      at.cw = cw;
      out.push_back(at);
      i = j;
    }
  }
  return out;
}

static std::vector<std::vector<Atom>> wrapAtoms(const std::vector<Atom>& atoms, int maxW) {
  std::vector<std::vector<Atom>> lines;
  std::vector<Atom> cur;
  int cw = 0;
  for (size_t i = 0; i < atoms.size(); ++i) {
    const Atom& at = atoms[i];
    if (!cur.empty() && cw + at.cw > maxW) {
      lines.push_back(cur);
      cur.clear();
      cw = 0;
      if (at.w == L" ") continue;
    }
    cur.push_back(at);
    cw += at.cw;
  }
  if (!cur.empty()) lines.push_back(cur);
  return lines;
}

// 954 宽：13px 放不下一行时回退到 12px（与原 Web 12.8px 单行的观感一致）；再窄则按原子自动折行
// 全局字号：洞察正文 14px（不再回退缩小；宽度不够时按原子自动换行）
static std::vector<Run> insightChosenRuns(HDC dc, int W, const SimResult& r) {
  (void)dc; (void)W;
  return insightRuns(r);
}

// ---------- 快速折行：自己按字符/单词贪心断行（不再用昂贵的 DrawTextW DT_WORDBREAK），带缓存 ----------
struct WrapEntry { std::string s; int w; HFONT f; std::vector<std::string> lines; };
static std::vector<WrapEntry> g_wrapCache;

static int fontLineHeight(HDC dc, HFONT f) {
  HGDIOBJ old = SelectObject(dc, f);
  TEXTMETRICW tm; GetTextMetricsW(dc, &tm);
  SelectObject(dc, old);
  int lh = tm.tmHeight;
  if (lh < 10) lh = 15;
  return lh;
}
static int fontAscent(HDC dc, HFONT f) {
  HGDIOBJ old = SelectObject(dc, f);
  TEXTMETRICW tm; GetTextMetricsW(dc, &tm);
  SelectObject(dc, old);
  return tm.tmAscent;
}

static std::vector<std::string> buildWrappedLines(HDC dc, const std::string& s, int maxW, HFONT f) {
  std::vector<std::string> out;
  std::wstring ws = ui::W(s);
  std::wstring cur;
  int cw = 0;
  size_t i = 0;
  while (i < ws.size()) {
    size_t j;
    if (ws[i] < 128) { j = i; while (j < ws.size() && ws[j] < 128) ++j; }
    else { j = i + 1; }
    int aw = 0;
    for (size_t k = i; k < j; ++k) aw += charWidth(dc, f, ws[k]);
    if (!cur.empty() && cw + aw > maxW) {
      out.push_back(ui::U(cur));
      cur.clear();
      cw = 0;
      if (j == i + 1 && ws[i] == L' ') { i = j; continue; }
    }
    cur.append(ws, i, j - i);
    cw += aw;
    i = j;
  }
  if (!cur.empty()) out.push_back(ui::U(cur));
  if (out.empty()) out.push_back(std::string());
  return out;
}

static const std::vector<std::string>& wrappedLines(HDC dc, const std::string& s, int maxW, HFONT f) {
  for (size_t i = 0; i < g_wrapCache.size(); ++i) {
    if (g_wrapCache[i].w == maxW && g_wrapCache[i].f == f && g_wrapCache[i].s == s) return g_wrapCache[i].lines;
  }
  WrapEntry e; e.s = s; e.w = maxW; e.f = f; e.lines = buildWrappedLines(dc, s, maxW, f);
  if (g_wrapCache.size() >= 32) g_wrapCache.erase(g_wrapCache.begin());
  g_wrapCache.push_back(e);
  return g_wrapCache.back().lines;
}

// 折行后的总高（等价于 DrawTextW DT_CALCRECT|DT_WORDBREAK 的结果，但便宜得多）
static int wrappedHeight(HDC dc, const std::string& s, int maxW, HFONT f) {
  const std::vector<std::string>& ls = wrappedLines(dc, s, maxW, f);
  int h = (int)ls.size() * fontLineHeight(dc, f);
  if (h < 20) h = 20;
  return h;
}

static void drawWrapped(HDC dc, const std::string& s, int x, int y, int maxW, int maxH, COLORREF col, HFONT f) {
  const std::vector<std::string>& ls = wrappedLines(dc, s, maxW, f);
  int lh = fontLineHeight(dc, f);
  for (size_t i = 0; i < ls.size(); ++i) {
    int ly = y + (int)i * lh;
    if (ly >= y + maxH) break;
    dtext(dc, ls[i], x, ly, maxW + 6, lh + 2, col, f, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
  }
}

static int insightLineCount(HDC dc, int W, const SimResult& r) {
  int maxW = W - 54;
  if (maxW < 80) maxW = 80;
  std::vector<Atom> atoms = makeAtoms(dc, insightChosenRuns(dc, W, r));
  int n = (int)wrapAtoms(atoms, maxW).size();
  return n < 1 ? 1 : n;
}

static void paintInsight(HDC dc, int L, int W, int y, int h, const SimResult& r) {
  Fonts& f = F();
  HRGN rgn = CreateRoundRectRgn(L, y, L + W + 1, y + h + 1, 26, 26);
  int saved = SaveDC(dc);
  SelectClipRgn(dc, rgn);
  fillHGrad(dc, L, y, W, h, RGB(13, 25, 37), RGB(7, 11, 20));
  RestoreDC(dc, saved);
  DeleteObject(rgn);
  rrectOutline(dc, L, y, W, h, 13, mixc(BG, CYAN, 0.24));
  dtext(dc, "✦", L + 13, y + 10, 24, 26, CYAN, f.insightIco, DT_LEFT | DT_TOP | DT_SINGLELINE);
  int maxW = W - 54;
  if (maxW < 80) maxW = 80;
  std::vector<Atom> atoms = makeAtoms(dc, insightChosenRuns(dc, W, r));
  std::vector<std::vector<Atom>> lines = wrapAtoms(atoms, maxW);
  HGDIOBJ old = SelectObject(dc, f.insight);
  SetBkMode(dc, TRANSPARENT);
  int ly = y + 12;
  for (size_t li = 0; li < lines.size(); ++li) {
    int cx = L + 38;
    size_t ai = 0;
    while (ai < lines[li].size()) {
      const Atom& a0 = lines[li][ai];
      std::wstring txt = a0.w;
      int wsum = a0.cw;
      size_t bi = ai + 1;
      while (bi < lines[li].size() && lines[li][bi].f == a0.f && lines[li][bi].col == a0.col) {
        txt += lines[li][bi].w;
        wsum += lines[li][bi].cw;
        ++bi;
      }
      SelectObject(dc, a0.f);
      SetTextColor(dc, a0.col);
      RECT rc = { cx, ly, cx + wsum + 4, ly + 26 };
      DrawTextW(dc, txt.c_str(), (int)txt.size(), &rc, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
      cx += wsum;
      ai = bi;
    }
    ly += 23;
  }
  SelectObject(dc, old);
}

// ---------- stale banner ----------
static void paintStaleBanner(HDC dc, int L, int W, int y) {
  Fonts& f = F();
  int h = 60;
  rrect(dc, L, y, W, h, 11, RGB(13, 23, 35), mixc(BG, CYAN, 0.30));
  dtext(dc, "配置已修改，当前显示的是上一次模拟的结果。", L + 13, y + 19, W - 130, 22, C_STALE_TXT, f.meta, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
  int bw = 78, bh = 38;
  int bx = L + W - 13 - bw;
  int by = y + 11;
  rrect(dc, bx, by, bw, bh, 10, RGB(16, 24, 38), BORDER);
  dtext(dc, "重新运行", bx, by, bw, bh, TEXT, f.btn, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

// ---------- 完成轮数 5 行表 ----------
static int drawBadge(HDC dc, int x, int y, const std::string& text, int kind) {
  Fonts& f = F();
  int tw = textWidth(dc, text, f.badge);
  int bw = tw + 14;
  int bh = 19;
  COLORREF col, bd, fl;
  if (kind == 0) { col = ORANGE; bd = mixc(C_CARD_TOP, ORANGE, 0.36); fl = mixc(C_CARD_TOP, ORANGE, 0.07); }
  else if (kind == 1) { col = GREEN; bd = mixc(C_CARD_TOP, GREEN, 0.36); fl = mixc(C_CARD_TOP, GREEN, 0.07); }
  else { col = MUTED; bd = BORDER; fl = C_CARD_TOP; }
  rrect(dc, x, y, bw, bh, 10, fl, bd);
  dtext(dc, text, x, y, bw, bh, col, f.badge, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  return bw;
}

static std::string qCellText(int v, int budget, COLORREF& col) {
  if (v < 0) { col = MUTED2; return "—"; }
  if (v >= budget + 1) { col = ORANGE; return ">" + std::to_string(budget); }
  col = TEXT;
  return std::to_string(v);
}

static void paintTableCard(HDC dc, int L, int W, int y, const SimResult& r, const Layout& g) {
  Fonts& f = F();
  gradRound(dc, L, y, W, g.card1H, 17, C_CARD_TOP, C_CARD_BOT, BORDER);
  dtext(dc, "完成轮数：P50 / P90 / P95 / P99", L + 18, y + 15, W - 330, 24, TEXT, f.h3);
  dtext(dc, "P 分位为最近秩法：最小的 x，使至少 q 比例的 trial 不超过 x", L + 18, y + 18, W - 36, 18, MUTED2, f.rsub,
        DT_RIGHT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
  int tx = L + 19, ty = y + 52, tw = W - 38, th = 219;
  HRGN rgn = CreateRoundRectRgn(tx, ty, tx + tw + 1, ty + th + 1, 24, 24);
  int saved = SaveDC(dc);
  SelectClipRgn(dc, rgn);
  fillRect(dc, tx, ty, tw, 33, C_TABLE_HEAD);
  fillRect(dc, tx, ty + 32, tw, 1, BORDER);
  for (int i = 0; i < 5; ++i) {
    int ry = ty + 33 + i * 37;
    if (i > 0) fillRect(dc, tx, ry, tw, 1, C_TABLE_LINE);
  }
  RestoreDC(dc, saved);
  DeleteObject(rgn);
  rrectOutline(dc, tx, ty, tw, th, 12, BORDER);

  double sc = (double)tw / 916.0;
  int cq = (int)std::lround(94.3 * sc);
  int cs = (int)std::lround(148.0 * sc);
  int c0 = tw - 4 * cq - cs;

  int hy = ty + 8;
  dtext(dc, "口径", tx + 11, hy, c0 - 20, 18, MUTED, f.th, DT_LEFT | DT_TOP | DT_SINGLELINE);
  const char* qh[4] = { "P50", "P90", "P95", "P99" };
  for (int k = 0; k < 4; ++k) {
    int right = tx + c0 + (k + 1) * cq - 11;
    dtext(dc, qh[k], right - 70, hy, 70, 18, MUTED, f.th, DT_RIGHT | DT_TOP | DT_SINGLELINE);
  }
  dtext(dc, "样本数", tx + tw - 11 - 80, hy, 80, 18, MUTED, f.th, DT_RIGHT | DT_TOP | DT_SINGLELINE);

  int vals[5][4] = {
    { r.mainUncondP50, r.mainUncondP90, r.mainUncondP95, r.mainUncondP99 },
    { r.mainP50, r.mainP90, r.mainP95, r.mainP99 },
    { r.fullUncondP50, r.fullUncondP90, r.fullUncondP95, r.fullUncondP99 },
    { r.fullP50, r.fullP90, r.fullP95, r.fullP99 },
    { r.roundsP50, r.roundsP90, r.roundsP95, r.roundsP99 }
  };
  long long samples[5] = { r.trials, r.mainSuccess, r.trials, r.fullSuccess, r.trials };
  const char* bn[5] = { "无条件", "条件", "无条件", "条件", "实际" };
  int bk[5] = { 0, 1, 0, 1, 2 };
  const char* rn[5] = { "主目标", "主目标", "主目标 + 补齐", "主目标 + 补齐", "总轮数（全部 trial）" };
  for (int i = 0; i < 5; ++i) {
    int ry = ty + 33 + i * 37;
    int bw = drawBadge(dc, tx + 11, ry + 9, bn[i], bk[i]);
    dtext(dc, rn[i], tx + 11 + bw + 8, ry + 7, c0 - bw - 30, 22, TEXT, f.tdStrong, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
    for (int k = 0; k < 4; ++k) {
      int right = tx + c0 + (k + 1) * cq - 11;
      COLORREF col = TEXT;
      std::string s = qCellText(vals[i][k], r.budget, col);
      dtext(dc, s, right - 80, ry + 7, 80, 22, col, f.tdMono, DT_RIGHT | DT_TOP | DT_SINGLELINE);
    }
    dtext(dc, ui::fmtInt(samples[i]), tx + tw - 11 - 100, ry + 7, 100, 22, TEXT, f.tdMono, DT_RIGHT | DT_TOP | DT_SINGLELINE);
  }

  drawWrapped(dc, tableNote1Text(r), L + 19, y + 281, W - 38, g.tableNote2Y - 281 - 4, MUTED2, f.bodySm);
  drawWrapped(dc, tableNote2Text(), L + 19, y + g.tableNote2Y, W - 38, g.tableNote2H, MUTED2, f.bodySm);
}

// ---------- 开箱轮数—成功率曲线 ----------
struct CurveData { int B = 0; std::vector<double> cm, cf; };

static CurveData buildCurve(const SimResult& r) {
  CurveData cd;
  int B = r.budget > 0 ? r.budget : 0;
  int trials = r.trials > 0 ? r.trials : 1;
  cd.B = B;
  cd.cm.assign(B + 1, 0.0);
  cd.cf.assign(B + 1, 0.0);
  long long sm = 0, sf = 0;
  for (int b = 0; b <= B; ++b) {
    if (b < (int)r.mainAllHist.size()) sm += r.mainAllHist[b];
    if (b < (int)r.fullAllHist.size()) sf += r.fullAllHist[b];
    cd.cm[b] = std::min(1.0, (double)sm / (double)trials);
    cd.cf[b] = std::min(1.0, (double)sf / (double)trials);
  }
  if (r.mainAllHist.empty() && r.mainRate > 0.0) {
    for (int b = 0; b <= B; ++b) {
      double v = 0.0;
      if (r.mainP99 >= 0 && b >= r.mainP99) v = 0.99;
      else if (r.mainP95 >= 0 && b >= r.mainP95) v = 0.95;
      else if (r.mainP90 >= 0 && b >= r.mainP90) v = 0.90;
      else if (r.mainP50 >= 0 && b >= r.mainP50) v = 0.50;
      cd.cm[b] = std::min(r.mainRate, v);
      cd.cf[b] = std::min(r.fullRate, cd.cm[b]);
    }
    cd.cm[B] = r.mainRate;
    cd.cf[B] = r.fullRate;
  }
  return cd;
}

struct Kp { int b; std::string tags; };

// 与原 Web stats.py 一致：关键点预算 = {0, B} ∪ main/full 条件分位(0..B)；标签只按 main 条件分位匹配
static std::vector<Kp> buildKeyPoints(const SimResult& r) {
  int B = r.budget > 0 ? r.budget : 0;
  std::vector<int> bs;
  auto add = [&](int v) {
    if (v < 0 || v > B) return;
    for (size_t i = 0; i < bs.size(); ++i) if (bs[i] == v) return;
    bs.push_back(v);
  };
  add(0);
  add(B);
  add(r.mainP50); add(r.mainP90); add(r.mainP95); add(r.mainP99);
  add(r.fullP50); add(r.fullP90); add(r.fullP95); add(r.fullP99);
  std::sort(bs.begin(), bs.end());
  std::vector<Kp> out;
  for (size_t i = 0; i < bs.size(); ++i) {
    int b = bs[i];
    std::string tg;
    auto pushTag = [&](const char* t) { if (!tg.empty()) tg += " / "; tg += t; };
    if (b == B) pushTag("预算上限");
    if (r.mainP50 >= 0 && b == r.mainP50) pushTag("P50");
    if (r.mainP90 >= 0 && b == r.mainP90) pushTag("P90");
    if (r.mainP95 >= 0 && b == r.mainP95) pushTag("P95");
    if (r.mainP99 >= 0 && b == r.mainP99) pushTag("P99");
    out.push_back({ b, tg });
  }
  return out;
}

static std::vector<Run> kpRuns(const Kp& kp, double mv, double fv, bool& important) {
  Fonts& f = F();
  important = !kp.tags.empty();
  std::vector<Run> runs;
  if (important) runs.push_back({ kp.tags + " ", C_IMPORTANT, f.kpBold });
  runs.push_back({ std::to_string(kp.b), TEXT, f.kpMonoBold });
  runs.push_back({ " 轮 → 主目标 ", MUTED, f.kp });
  runs.push_back({ ui::pct(mv), TEXT, f.kpMonoBold });
  runs.push_back({ " / 补齐 ", MUTED, f.kp });
  runs.push_back({ ui::pct(fv), TEXT, f.kpMonoBold });
  return runs;
}

struct KpBox { int x, y, w; size_t idx; };

static int layoutKps(HDC dc, int L, int W, int baseY, const std::vector<Kp>& kps, const CurveData& cd, std::vector<KpBox>* out) {
  int px = L + 19, maxX = L + W - 19;
  int curX = px, rowY = baseY;
  if (out) out->clear();
  int rows = 1;
  for (size_t i = 0; i < kps.size(); ++i) {
    int bb = kps[i].b;
    if (bb > cd.B) bb = cd.B;
    if (bb < 0) bb = 0;
    double mv = cd.cm.empty() ? 0.0 : cd.cm[bb];
    double fv = cd.cf.empty() ? 0.0 : cd.cf[bb];
    bool imp = false;
    std::vector<Run> runs = kpRuns(kps[i], mv, fv, imp);
    int w = runsWidth(dc, runs) + 20;
    if (curX + w > maxX && curX > px) { curX = px; rowY += 35; }
    if (out) out->push_back({ curX, rowY, w, i });
    curX += w + 7;
    rows = (rowY - baseY) / 35 + 1;
  }
  return rows;
}

static int kpRowCount(HDC dc, int L, int W, const SimResult& r) {
  CurveData cd = buildCurve(r);
  std::vector<Kp> kps = buildKeyPoints(r);
  return layoutKps(dc, L, W, 0, kps, cd, nullptr);
}

static void paintChartCard(HDC dc, int L, int W, int y, const SimResult& r, const Layout& g) {
  Fonts& f = F();
  gradRound(dc, L, y, W, g.card2H, 17, C_CARD_TOP, C_CARD_BOT, BORDER);
  dtext(dc, "开箱轮数—成功率曲线", L + 18, y + 15, W - 380, 24, TEXT, f.h3);
  dtext(dc, "把开箱轮数从 0 拉到上限时，成功比例如何上升", L + 18, y + 18, W - 36, 18, MUTED2, f.rsub,
        DT_RIGHT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);

  int lx = L + 19, ly = y + 52;
  fillRect(dc, lx, ly + 8, 22, 3, GOLD);
  int t1 = textWidth(dc, "主目标", f.legend);
  dtext(dc, "主目标", lx + 28, ly, t1 + 4, 18, MUTED, f.legend, DT_LEFT | DT_TOP | DT_SINGLELINE);
  int lx2 = lx + 28 + t1 + 16;
  fillRect(dc, lx2, ly + 8, 22, 3, CYAN);
  dtext(dc, "主目标 + 已触发补齐", lx2 + 28, ly, 220, 18, MUTED, f.legend, DT_LEFT | DT_TOP | DT_SINGLELINE);

  CurveData cd = buildCurve(r);
  int B = cd.B;
  const std::vector<double>& cm = cd.cm;
  const std::vector<double>& cf = cd.cf;

  int cx = L + 19, cy = y + 79, cw = W - 38, ch = 305;
  double sx = (double)cw / 900.0;
  double sy = (double)ch / 300.0;
  int padL = (int)std::lround(54 * sx);
  int padR = (int)std::lround(22 * sx);
  int padT = (int)std::lround(22 * sy);
  int padB = (int)std::lround(42 * sy);
  int pl = cx + padL, pr = cx + cw - padR, pt = cy + padT, pb = cy + ch - padB;
  int pw = pr - pl, ph = pb - pt;
  if (pw < 10 || ph < 10) return;
  auto xOf = [&](int b) -> int { return B > 0 ? pl + (int)std::lround((double)b / (double)B * pw) : pl; };
  auto yOf = [&](double v) -> int { return pb - (int)std::lround(v * ph); };
  // 记录 hover 用几何（内容坐标；供 paintReportOverlay 使用）
  g_chartValid = true;
  g_chartPlotL = pl - L;
  g_chartPlotR = pr - L;
  g_chartPlotT = (pt - y) + g.yCard2 + g_contentDy;
  g_chartPlotB = (pb - y) + g.yCard2 + g_contentDy;
  g_chartBudget = B;

  // 底图网格（面积外可见）
  for (int i = 0; i <= 6; ++i) {
    int b = (int)std::lround((double)B * i / 6.0);
    int gx = xOf(b);
    fillRect(dc, gx, pt, 1, ph, RGB(22, 32, 51));
    dtext(dc, std::to_string(b), gx - 30, cy + ch - padB + 4, 60, 16, C_TICK, f.tick, DT_CENTER | DT_TOP | DT_SINGLELINE);
  }
  for (int k = 0; k <= 4; ++k) {
    int gy = yOf(k * 0.25);
    fillRect(dc, pl, gy, pw + 1, 1, RGB(28, 39, 61));
    dtext(dc, std::to_string(k * 25) + "%", pl - 48, gy - 8, 38, 16, C_TICK, f.tick, DT_RIGHT | DT_TOP | DT_SINGLELINE);
  }
  dtext(dc, "开箱轮数", pr - 80, cy + ch - 20, 80, 16, C_AXIS, f.axis, DT_RIGHT | DT_TOP | DT_SINGLELINE);

  auto areaColAt = [&](int yy) -> COLORREF {
    double a = 0.24 * (double)(pb - yy) / (double)ph;
    if (a < 0.0) a = 0.0;
    return mixc(RGB(13, 22, 38), GOLD, a);
  };
  if (B > 0) {
    std::vector<POINT> poly;
    poly.reserve(B + 3);
    POINT st0; st0.x = pl; st0.y = pb; poly.push_back(st0);
    for (int b = 0; b <= B; ++b) { POINT p0; p0.x = xOf(b); p0.y = yOf(cm[b]); poly.push_back(p0); }
    POINT en0; en0.x = pr; en0.y = pb; poly.push_back(en0);
    HRGN ar = CreatePolygonRgn(poly.data(), (int)poly.size(), ALTERNATE);
    int saved = SaveDC(dc);
    SelectClipRgn(dc, ar);
    fillVGrad(dc, pl, pt, pw + 2, ph + 1, areaColAt(pt), areaColAt(pb));
    // 原 Web：网格在面积之下、半透明面积透出网格 → 这里在面积之上以相同 alpha 混合重画网格线
    for (int k = 0; k <= 4; ++k) {
      int gy = yOf(k * 0.25);
      fillRect(dc, pl, gy, pw + 1, 1, mixc(areaColAt(gy), RGB(120, 145, 200), 0.14));
    }
    {
      COLORREF gt = mixc(areaColAt(pt), RGB(120, 145, 200), 0.08);
      COLORREF gb = mixc(areaColAt(pb), RGB(120, 145, 200), 0.08);
      for (int i = 0; i <= 6; ++i) {
        int b = (int)std::lround((double)B * i / 6.0);
        fillVGrad(dc, xOf(b), pt, 1, ph + 1, gt, gb);
      }
    }
    RestoreDC(dc, saved);
    DeleteObject(ar);
  }
  {
    int saved = SaveDC(dc);
    IntersectClipRect(dc, pl - 3, pt - 3, pr + 4, pb + 4);
    if (B > 0) {
      std::vector<POINT> pts;
      pts.reserve(B + 1);
      // 原 Web SVG 绘制顺序：面积 → 金 main → 青 full（青色压在最上）
      for (int b = 0; b <= B; ++b) { POINT p0; p0.x = xOf(b); p0.y = yOf(cm[b]); pts.push_back(p0); }
      HPEN pen = CreatePen(PS_SOLID, 2, GOLD);
      HGDIOBJ op = SelectObject(dc, pen);
      Polyline(dc, pts.data(), (int)pts.size());
      SelectObject(dc, op);
      DeleteObject(pen);
      pts.clear();
      for (int b = 0; b <= B; ++b) { POINT p0; p0.x = xOf(b); p0.y = yOf(cf[b]); pts.push_back(p0); }
      pen = CreatePen(PS_SOLID, 2, CYAN);
      op = SelectObject(dc, pen);
      Polyline(dc, pts.data(), (int)pts.size());
      SelectObject(dc, op);
      DeleteObject(pen);
    }
    RestoreDC(dc, saved);
  }

  // 关键点胶囊（条件分位）
  std::vector<Kp> kps = buildKeyPoints(r);
  std::vector<KpBox> boxes;
  layoutKps(dc, L, W, y + g.kpBaseY, kps, cd, &boxes);
  for (size_t i = 0; i < boxes.size(); ++i) {
    const KpBox& bx = boxes[i];
    int bb = kps[bx.idx].b;
    if (bb > B) bb = B;
    if (bb < 0) bb = 0;
    double mv = cm.empty() ? 0.0 : cm[bb];
    double fv = cf.empty() ? 0.0 : cf[bb];
    bool imp = false;
    std::vector<Run> runs = kpRuns(kps[bx.idx], mv, fv, imp);
    rrect(dc, bx.x, bx.y, bx.w, 28, 14, RGB(9, 14, 26), imp ? mixc(C_CARD_TOP, GOLD, 0.42) : BORDER);
    drawRuns(dc, bx.x + 10, bx.y + 6, 18, runs);
  }

  drawWrapped(dc, chartNoteText(), L + 19, y + g.chartNoteY, W - 38, g.chartNoteH, MUTED2, f.bodySm);
}

// ---------- 停止原因 ----------
static void paintStopCard(HDC dc, int L, int W, int y, const SimResult& r, const Layout& g) {
  Fonts& f = F();
  gradRound(dc, L, y, W, g.card3H, 17, C_CARD_TOP, C_CARD_BOT, BORDER);
  dtext(dc, "停止原因", L + 18, y + 15, 300, 24, TEXT, f.h3);
  dtext(dc, "每次 trial 恰好有一个停止原因", L + 18, y + 18, W - 36, 18, MUTED2, f.rsub,
        DT_RIGHT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);

  const COLORREF amber = RGB(251, 191, 36);
  const COLORREF slate = RGB(148, 163, 184);
  const char* defLab[5] = { "目标完成", "预算耗尽", "达到最大递归深度", "达到每套装补齐上限", "无可行遗物" };
  std::string lab[5];
  double share[5];
  long long cnt[5];
  for (int i = 0; i < 5; ++i) {
    lab[i] = defLab[i];
    share[i] = 0.0;
    cnt[i] = 0;
  }
  for (int i = 0; i < 5; ++i) {
    if (i < (int)r.stops.size()) {
      if (!r.stops[i].first.empty()) lab[i] = r.stops[i].first;
      share[i] = r.stops[i].second;
    }
    if (i < (int)r.stopCounts.size()) cnt[i] = r.stopCounts[i];
    else cnt[i] = (long long)std::llround(share[i] * (double)(r.trials > 0 ? r.trials : 0));
    if (share[i] < 0.0) share[i] = 0.0;
  }
  // engine 旧文案兜底：第 5 项统一为原 Web 的「无可行遗物」
  for (int i = 0; i < 5; ++i) {
    if (lab[i] == "无可用遗物" || lab[i] == "无可行遗物") lab[i] = "无可行遗物";
  }
  // STOP_COLORS：goal=绿、budget=红、depth=紫、backfill=琥珀、no_feasible=灰（按语义映射，避免顺序耦合）
  COLORREF scol[5];
  for (int i = 0; i < 5; ++i) {
    const std::string& L0 = lab[i];
    if (L0.find("目标完成") != std::string::npos) scol[i] = GREEN;
    else if (L0.find("预算耗尽") != std::string::npos) scol[i] = RED;
    else if (L0.find("递归深度") != std::string::npos) scol[i] = VIOLET;
    else if (L0.find("补齐上限") != std::string::npos) scol[i] = amber;
    else scol[i] = slate;
  }

  int tx = L + 19, tw = W - 38;
  int sy = y + 52;
  HRGN rgn = CreateRoundRectRgn(tx, sy, tx + tw + 1, sy + 13, 12, 12);
  int saved = SaveDC(dc);
  SelectClipRgn(dc, rgn);
  fillRect(dc, tx, sy, tw, 12, RGB(18, 22, 30));
  double acc = 0.0;
  for (int i = 0; i < 5; ++i) {
    double nextAcc = acc + share[i];
    int x0 = tx + (int)std::lround(acc * (double)tw);
    int x1 = tx + (int)std::lround(nextAcc * (double)tw);
    if (x1 > x0) fillRect(dc, x0, sy, x1 - x0, 12, scol[i]);
    acc = nextAcc;
  }
  RestoreDC(dc, saved);
  DeleteObject(rgn);

  int gx = tx, gy = y + 77, gap = 8;
  int cols = g.stopCols;
  if (cols < 1) cols = 1;
  int iw = (tw - gap * (cols - 1)) / cols, ih = 33;
  COLORREF cb = RGB(13, 22, 38);
  for (int i = 0; i < 5; ++i) {
    int ix = gx + (i % cols) * (iw + gap);
    int iy = gy + (i / cols) * (ih + gap);
    bool zero = (share[i] <= 1e-12 || cnt[i] == 0);
    double op = zero ? 0.45 : 1.0;
    rrect(dc, ix, iy, iw, ih, 9, mixc(cb, RGB(9, 14, 27), op), mixc(cb, BORDER, op));
    HBRUSH db = CreateSolidBrush(mixc(cb, scol[i], op));
    HGDIOBJ ob = SelectObject(dc, db);
    HGDIOBJ opn = SelectObject(dc, GetStockObject(NULL_PEN));
    Ellipse(dc, ix + 9, iy + (ih - 8) / 2, ix + 17, iy + (ih - 8) / 2 + 8);
    SelectObject(dc, ob);
    SelectObject(dc, opn);
    DeleteObject(db);
    std::string val = ui::fmtInt(cnt[i]) + " · " + ui::pct(share[i]);
    int vw = textWidth(dc, val, f.stopVal);
    int vx = ix + iw - 9 - vw;
    int lw = vx - 6 - (ix + 25);
    if (lw < 10) lw = 10;
    dtext(dc, lab[i], ix + 25, iy + 7, lw, 20, mixc(cb, MUTED, op), f.stopLabel, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
    dtext(dc, val, vx, iy + 8, vw + 2, 20, mixc(cb, TEXT, op), f.stopVal, DT_LEFT | DT_TOP | DT_SINGLELINE);
  }
}

// ---------- 空态 ----------
static void paintEmpty(HDC dc, int L, int W, int y0) {
  Fonts& f = F();
  int cw = 610, ch = 312;
  if (cw > W - 24) cw = W - 24;
  int x = L + (W - cw) / 2;
  int y = y0 + 135;
  HRGN rgn = CreateRoundRectRgn(x, y, x + cw + 1, y + ch + 1, 44, 44);
  int saved = SaveDC(dc);
  SelectClipRgn(dc, rgn);
  fillRect(dc, x, y, cw, ch, RGB(9, 13, 25));
  RestoreDC(dc, saved);
  DeleteObject(rgn);
  HPEN pen = CreatePen(PS_DASH, 1, RGB(36, 44, 65));
  HGDIOBJ op = SelectObject(dc, pen);
  HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
  RoundRect(dc, x, y, x + cw, y + ch, 44, 44);
  SelectObject(dc, op);
  SelectObject(dc, ob);
  DeleteObject(pen);
  dtext(dc, "◈", x, y + 40, cw, 62, GOLD, f.emptyGlyph, DT_CENTER | DT_TOP | DT_SINGLELINE);
  dtext(dc, "把“要刷多少”变成一张分布图", x, y + 101, cw, 40, TEXT, f.emptyH2, DT_CENTER | DT_TOP | DT_SINGLELINE);
  std::string p = "左侧选择当期或下一期 Prime 重生方案，设置主目标、副目标与预算上限，右侧一次运行得到：主目标成功率、主目标 + 副产物补齐成功率、P50 / P90 / P95 / P99、停止原因与开箱轮数—成功率曲线。";
  dtext(dc, p, x + (cw - 540) / 2, y + 150, 540, 78, MUTED, f.emptyP, DT_CENTER | DT_TOP | DT_WORDBREAK);
  dtext(dc, "默认方案会自动运行。P99 为高置信档位。", x, y + 232, cw, 22, MUTED2, f.emptyTip, DT_CENTER | DT_TOP | DT_SINGLELINE);
}

// ---------- 错误态（VALIDATION / 无法运行 + 红色 banner） ----------
static void paintError(HDC dc, int L, int W, int y0, const std::string& err) {
  Fonts& f = F();
  paintHead(dc, L, W, y0, "VALIDATION", "无法运行", "请修正配置后再次运行，或点击右上角“配置 JSON”编辑。", nullptr);
  int y = y0 + Y_KPI;
  std::vector<std::string> lines = splitLines(err);
  int innerW = W - 26 - 24;
  int titleH = 22;
  std::vector<int> lhs;
  int total = 0;
  for (size_t i = 0; i < lines.size(); ++i) {
    int hh = measureWrappedHeight(dc, lines[i], innerW - 4, f.meta);
    if (hh < 20) hh = 20;
    lhs.push_back(hh);
    total += hh + 2;
  }
  int bh = 10 + titleH + total + 8;
  rrect(dc, L, y, W, bh, 11, mixc(BG, RED, 0.07), mixc(BG, RED, 0.35));
  dtext(dc, "配置校验未通过：", L + 13, y + 8, W - 26, titleH, C_ERR_TXT, f.metaBold, DT_LEFT | DT_TOP | DT_SINGLELINE);
  int cy = y + 10 + titleH;
  for (size_t i = 0; i < lines.size(); ++i) {
    dtext(dc, "•", L + 13 + 10, cy, 14, 20, C_ERR_TXT, f.meta, DT_LEFT | DT_TOP | DT_SINGLELINE);
    dtext(dc, lines[i], L + 13 + 24, cy, innerW, lhs[i] + 2, C_ERR_TXT, f.meta, DT_LEFT | DT_TOP | DT_WORDBREAK);
    cy += lhs[i] + 2;
  }
}

// ---------- 分位明细 QUANTILE DETAIL（ui-spec 附录 A / 原 Web showQuantileDetail） ----------
static const int D_PAD = 18;
static const int D_TOP = 17;
static const int D_BOT = 17;

struct DetailGeom {
  int qi = 0;
  std::string label;
  int height = 0;
  int btnX = 0, btnY = 0, btnW = 56, btnH = 34;
  int yHead = 0, note1Y = 0, note1H = 0;
  int totalY = 0, totalCols = 4, totalCardW = 225, totalCardH = 34, totalRows = 2, totalPx = 12;
  int setNameW = 0, setStatusW = 0, setStatusX = 0, setMidX = 0, setMidW = 0, setSlotW = 0, setSlots = 1;
  int sub1Y = 0;
  int tableY = 0, tableH = 0;
  int note2Y = 0, note2H = 0;
  int sub2Y = 0, setsY = 0;
  std::vector<int> usageIdx;
  std::vector<int> setIdx;
  std::vector<int> setHeights;
};

static std::string detailLabel(int qi) {
  switch (qi) { case 0: return "P50"; case 1: return "P90"; case 2: return "P95"; default: return "P99"; }
}

static int pickQ4(int a, int b, int c, int d, int qi) {
  return qi == 0 ? a : qi == 1 ? b : qi == 2 ? c : d;
}

static std::string detailValStr(int v) {
  return v < 0 ? std::string("—") : ui::fmtInt(v);
}

static std::string detailNote1Text(const std::string& label) {
  return "以下数量均取该分布的 " + label + " 分位（与上方 " + label + " 卡片对应）。";
}
static std::string detailNote2Text(const std::string& label) {
  return "注意：各行开箱轮数 / 遗物数量的 " + label + " 是该行各自分布的边际分位，不能相加；同一 trial 的各个数字也不一定都达到各自的 P99。合计行按总分布单独计算，所以 " + label + "(合计) ≠ Σ " + label + "(各行)。2 光辉 2 垃圾 / 2 完整 2 垃圾 的 2 个垃圾位不计入目标遗物消耗。";
}

// 短部件名：剥掉套装名前缀（如「Sevagoth Prime 头部神经光元」→「头部神经光元」），兜底取最后一个空格后的词
static std::string shortPartName(const std::string& setName, const std::string& itemName) {
  if (!setName.empty() && itemName.size() > setName.size() && itemName.compare(0, setName.size(), setName) == 0) {
    size_t p = setName.size();
    while (p < itemName.size() && itemName[p] == 32) ++p;
    if (p < itemName.size()) return itemName.substr(p);
  }
  size_t sp = itemName.rfind(32);
  if (sp != std::string::npos && sp + 1 < itemName.size()) return itemName.substr(sp + 1);
  return itemName;
}

static std::vector<std::string> chipTextsFor(const SetQ& st, int qi) {
  std::vector<std::string> out;
  for (size_t i = 0; i < st.parts.size(); ++i) {
    const PartQ& pt = st.parts[i];
    int c = (qi >= 0 && qi < 4) ? pt.q[qi] : -1;
    out.push_back(shortPartName(st.name, pt.itemName) + " ×" + (c < 0 ? std::string("—") : ui::fmtInt(c)));
  }
  return out;
}

static std::string setKindText(const SetQ& st, const std::string& label, int qi) {
  std::string kind = st.isMain ? ("目标 " + std::to_string(st.target) + " 套") : (st.isSideGoal ? std::string("指定副目标") : std::string("副产物"));
  int got = (qi >= 0 && qi < 4) ? st.finalSets[qi] : -1;
  return kind + " · " + label + " 获得 " + (got < 0 ? std::string("—") : ui::fmtInt(got)) + " 套";
}

// 套装行常量：上下 padding、部件小容器高 / 列间距 / 行间距
static const int SET_PAD = 9;
static const int PART_H = 30;
static const int PART_GAP = 8;
static const int PART_ROW_GAP = 6;

// 套装行高：中间 N 个独立部件容器按 d.setSlots 列换行，取与其左/右内容最大者
static int setCardHeight(HDC dc, const SetQ& st, int qi, const DetailGeom& d) {
  (void)qi;
  int n = (int)st.parts.size();
  int rows = n <= 0 ? 1 : (n + d.setSlots - 1) / d.setSlots;
  int midH = rows * PART_H + (rows - 1) * PART_ROW_GAP;
  int nameH = fontLineHeight(dc, F().h3);
  int contentH = midH > nameH ? midH : nameH;
  return SET_PAD + contentH + SET_PAD;
}

// ---------- 分位明细 7 张 total 卡：统一字号 + 7 列单行紧凑布局 ----------
static const char* const TOT_LABELS[7] = { "主目标完成轮数", "总开箱轮数", "全队目标遗物消耗", "主目标套装合计", "副产物套装合计", "副产物部件合计", "部件库存合计" };
static const char* const TOT_UNITS[7] = { "轮", "轮", "个", "套", "套", "个", "个" };
static const int TOT_GAP = 6;      // 卡片间距（统一）
static const int TOT_PAD = 4;      // 卡片内左右留白
static const int TOT_GAP_A = 5;    // label 与 value 间距
static const int TOT_GAP_B = 3;    // value 与 unit 间距
static const int TOT_VPAD = 10;    // 卡片上下留白

// 7 张 total 卡的数值文案（几何测量与绘制共用）
static void detailTotals(const SimResult& r, int qi, std::string out[7]) {
  long long mainTotal = 0, sideTotal = 0, sidePartTotal = 0, partTotal = 0;
  for (int i = 0; i < (int)r.setDetails.size(); ++i) {
    const SetQ& st = r.setDetails[i];
    int q = (qi >= 0 && qi < 4) ? st.finalSets[qi] : -1;
    long long v = q > 0 ? q : 0;
    if (st.isMain) mainTotal += v; else sideTotal += v;
  }
  {
    std::vector<char> seen(r.itemInventory.size(), 0);
    for (int i = 0; i < (int)r.setDetails.size(); ++i) {
      const SetQ& st = r.setDetails[i];
      if (st.isMain) continue;
      for (size_t k = 0; k < st.parts.size(); ++k) {
        const PartQ& pt = st.parts[k];
        for (size_t j = 0; j < r.itemInventory.size(); ++j) {
          if (r.itemInventory[j].item == pt.item && !seen[j]) {
            seen[j] = 1;
            int q = (qi >= 0 && qi < 4) ? r.itemInventory[j].q[qi] : -1;
            if (q > 0) sidePartTotal += q;
            break;
          }
        }
      }
    }
    for (size_t j = 0; j < r.itemInventory.size(); ++j) {
      int q = (qi >= 0 && qi < 4) ? r.itemInventory[j].q[qi] : -1;
      if (q > 0) partTotal += q;
    }
  }
  out[0] = detailValStr(pickQ4(r.mainP50, r.mainP90, r.mainP95, r.mainP99, qi));
  out[1] = detailValStr(pickQ4(r.roundsP50, r.roundsP90, r.roundsP95, r.roundsP99, qi));
  out[2] = detailValStr(pickQ4(r.relicsP50, r.relicsP90, r.relicsP95, r.relicsP99, qi));
  out[3] = ui::fmtInt(mainTotal);
  out[4] = ui::fmtInt(sideTotal);
  out[5] = ui::fmtInt(sidePartTotal);
  out[6] = ui::fmtInt(partTotal);
}

// total 卡统一字号：label / unit = 常规，value = FW_BOLD，同一像素字号（按 7 列宽实测选定，取能塞下的最大字号）
static int g_totFontPx = 0;
static HFONT g_totFontN = nullptr, g_totFontB = nullptr;
static void ensureTotFonts(int px) {
  if (g_totFontPx == px && g_totFontN && g_totFontB) return;
  if (g_totFontN) DeleteObject(g_totFontN);
  if (g_totFontB) DeleteObject(g_totFontB);
  g_totFontN = mkFont(px, FW_NORMAL, false);
  g_totFontB = mkFont(px, FW_BOLD, false);
  g_totFontPx = px;
}

// 一张 total 卡的内容宽（label + value + unit）
static int totCardContentW(HDC dc, int i, const std::string& val) {
  return textWidth(dc, TOT_LABELS[i], g_totFontN) + TOT_GAP_A + textWidth(dc, val, g_totFontB) + TOT_GAP_B + textWidth(dc, TOT_UNITS[i], g_totFontN);
}

static DetailGeom computeDetailGeom(HDC dc, int L, int W, const SimResult& r, int qi, int cardTop) {
  Fonts& f = F();
  DetailGeom d;
  d.qi = qi;
  d.label = detailLabel(qi);
  int innerW = W - 2 * D_PAD;
  int y = cardTop + D_TOP;
  d.yHead = y;
  d.btnX = L + W - D_PAD - d.btnW;
  d.btnY = y + 2;
  y += 39 + 12;

  d.note1Y = y;
  {
    std::string t = detailNote1Text(d.label);
    int lines = (int)wrappedLines(dc, t, innerW, f.bodySm).size();
    d.note1H = lines * fontLineHeight(dc, f.bodySm);
    y += d.note1H + 12;
  }

  d.totalY = y;
  // 7 张 total 卡：统一字号（label/value/unit 同 px，value 加粗）、单行；默认 4+3 分组（4 列），窄窗 auto-fit 更少列
  {
    std::string tv[7];
    detailTotals(r, qi, tv);
    int w4 = (918 - TOT_GAP * 3) / 4; // 默认 954 宽（innerW=918）下 4 列的卡宽，用来选统一字号
    int px = 13;
    for (; px >= 8; --px) {
      HFONT fn = mkFont(px, FW_NORMAL, false), fb = mkFont(px, FW_BOLD, false);
      int need = 0;
      for (int i = 0; i < 7; ++i) {
        int w = textWidth(dc, TOT_LABELS[i], fn) + TOT_GAP_A + textWidth(dc, tv[i], fb) + TOT_GAP_B + textWidth(dc, TOT_UNITS[i], fn);
        if (w > need) need = w;
      }
      DeleteObject(fn); DeleteObject(fb);
      if (need + 2 * TOT_PAD <= w4) break;
    }
    if (px < 8) px = 8;
    d.totalPx = px;
    ensureTotFonts(px);
    d.totalCardH = fontLineHeight(dc, g_totFontN) + 2 * TOT_VPAD;
    if (d.totalCardH < 34) d.totalCardH = 34;
    int reqW = 2 * TOT_PAD;
    for (int i = 0; i < 7; ++i) {
      int w = totCardContentW(dc, i, tv[i]) + 2 * TOT_PAD;
      if (w > reqW) reqW = w;
    }
    d.totalCols = (innerW + TOT_GAP) / (reqW + TOT_GAP);
    if (d.totalCols > 4) d.totalCols = 4; // 默认 4+3（第 1 行 4 张，第 2 行 3 张）
    if (d.totalCols < 1) d.totalCols = 1;
    d.totalCardW = (innerW - TOT_GAP * (d.totalCols - 1)) / d.totalCols;
    d.totalRows = (7 + d.totalCols - 1) / d.totalCols;
    y += d.totalRows * d.totalCardH + (d.totalRows - 1) * TOT_GAP + 12;
  }

  d.sub1Y = y;
  y += 18 + 6;

  d.usageIdx.clear();
  for (int i = 0; i < (int)r.relicUsage.size(); ++i) {
    if (qi >= 0 && qi < 4 && r.relicUsage[i].targetRelics[qi] > 0) d.usageIdx.push_back(i);
  }
  d.tableY = y;
  if (!d.usageIdx.empty()) {
    d.tableH = 33 + (int)d.usageIdx.size() * 36 + 36;
    y += d.tableH;
    d.note2Y = y + 10;
    std::string t = detailNote2Text(d.label);
    int lines = (int)wrappedLines(dc, t, innerW, f.bodySm).size();
    d.note2H = lines * fontLineHeight(dc, f.bodySm);
    y = d.note2Y + d.note2H + 12;
  } else {
    d.tableH = 0;
    y += 20 + 6;
  }

  d.sub2Y = y;
  y += 18 + 6;

  d.setIdx.clear();
  for (int i = 0; i < (int)r.setDetails.size(); ++i) {
    const SetQ& st = r.setDetails[i];
    int fq = (qi >= 0 && qi < 4) ? st.finalSets[qi] : -1;
    bool anyPart = false;
    for (size_t k = 0; k < st.parts.size(); ++k) if (qi >= 0 && qi < 4 && st.parts[k].q[qi] > 0) { anyPart = true; break; }
    if (st.isMain || fq > 0 || anyPart) d.setIdx.push_back(i);
  }
  std::stable_sort(d.setIdx.begin(), d.setIdx.end(), [&r, qi](int a, int b) {
    const SetQ& A = r.setDetails[a];
    const SetQ& B = r.setDetails[b];
    int am = A.isMain ? 1 : 0, bm = B.isMain ? 1 : 0;
    if (am != bm) return am > bm;
    int af = (qi >= 0 && qi < 4 && A.finalSets[qi] > 0) ? A.finalSets[qi] : 0;
    int bf = (qi >= 0 && qi < 4 && B.finalSets[qi] > 0) ? B.finalSets[qi] : 0;
    return af > bf;
  });
  // 左：套装名(16)；中：每个部件一个独立等宽小容器（可换行）；右：gold 状态（右对齐）
  d.setNameW = 0;
  d.setStatusW = 0;
  for (size_t i = 0; i < d.setIdx.size(); ++i) {
    const SetQ& st = r.setDetails[d.setIdx[i]];
    int w1 = textWidth(dc, st.name, f.h3);
    int w2 = textWidth(dc, setKindText(st, d.label, qi), f.meta);
    if (w1 > d.setNameW) d.setNameW = w1;
    if (w2 > d.setStatusW) d.setStatusW = w2;
  }
  d.setNameW += 8;
  d.setStatusW += 4;
  { int cap = (int)(innerW * 0.30); if (d.setNameW > cap) d.setNameW = cap; if (d.setNameW < 80) d.setNameW = 80; }
  { int cap = (int)(innerW * 0.34); if (d.setStatusW > cap) d.setStatusW = cap; if (d.setStatusW < 80) d.setStatusW = 80; }
  d.setMidX = 10 + d.setNameW + 12;
  d.setStatusX = innerW - 10 - d.setStatusW;
  d.setMidW = d.setStatusX - 12 - d.setMidX;
  if (d.setMidW < 60) d.setMidW = 60;
  {
    int nMax = 1;
    for (size_t i = 0; i < d.setIdx.size(); ++i) {
      int n = (int)r.setDetails[d.setIdx[i]].parts.size();
      if (n > nMax) nMax = n;
    }
    const int minSlot = 112;
    int k = (d.setMidW + PART_GAP) / (minSlot + PART_GAP);
    if (k < 1) k = 1;
    if (k > nMax) k = nMax;
    d.setSlots = k;
    d.setSlotW = (d.setMidW - PART_GAP * (k - 1)) / k;
    if (nMax == 1 && d.setSlotW > 180) d.setSlotW = 180;
  }
  d.setsY = y;
  d.setHeights.clear();
  for (size_t i = 0; i < d.setIdx.size(); ++i) {
    int sh = setCardHeight(dc, r.setDetails[d.setIdx[i]], qi, d);
    d.setHeights.push_back(sh);
    y += sh + 7;
  }
  if (d.setIdx.empty()) y += 20;
  y += D_BOT;
  d.height = y - cardTop;
  return d;
}

static void paintDetailCard(HDC dc, int L, int W, int y, const SimResult& r, int qi) {
  Fonts& f = F();
  DetailGeom d = computeDetailGeom(dc, L, W, r, qi, y);
  gradRound(dc, L, y, W, d.height, 17, C_CARD_TOP, C_CARD_BOT, BORDER);
  int X = L + D_PAD;
  int innerW = W - 2 * D_PAD;

  // head: eyebrow + h3 + 收起
  dtext(dc, "QUANTILE DETAIL", X, d.yHead, innerW - 90, 16, GOLD, f.eyebrow, DT_LEFT | DT_TOP | DT_SINGLELINE, 2);
  dtext(dc, d.label + " 分位统计", X, d.yHead + 15, innerW - 90, 26, TEXT, f.h3, DT_LEFT | DT_TOP | DT_SINGLELINE);
  rrect(dc, d.btnX, d.btnY, d.btnW, d.btnH, 10, RGB(16, 24, 38), BORDER);
  dtext(dc, "收起", d.btnX, d.btnY, d.btnW, d.btnH, TEXT, f.btn, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

  drawWrapped(dc, detailNote1Text(d.label), X, d.note1Y, innerW, d.note1H + 4, MUTED2, f.bodySm);

  // 7 张 total 卡：统一字号单行（label 常规 / value 加粗 / unit 常规），卡内水平居中，等宽、gap 统一
  {
    std::string vals[7];
    detailTotals(r, qi, vals);
    ensureTotFonts(d.totalPx);
    int ascN = fontAscent(dc, g_totFontN);
    int ascB = fontAscent(dc, g_totFontB);
    int lhB = fontLineHeight(dc, g_totFontB);
    int rowStart = 0, row = 0;
    while (rowStart < 7) {
      int count = 7 - rowStart;
      if (count > d.totalCols) count = d.totalCols;
      int w = count > 1 ? (innerW - TOT_GAP * (count - 1)) / count : d.totalCardW;
      int iy = d.totalY + row * (d.totalCardH + TOT_GAP);
      for (int k = 0; k < count; ++k) {
        int i = rowStart + k;
        int ix = X + k * (w + TOT_GAP);
        int iw = (k == count - 1 && count > 1) ? (innerW - k * (w + TOT_GAP)) : w;
        rrect(dc, ix, iy, iw, d.totalCardH, 10, RGB(11, 18, 32), BORDER);
        int lw = textWidth(dc, TOT_LABELS[i], g_totFontN);
        int vw = textWidth(dc, vals[i], g_totFontB);
        int uw = textWidth(dc, TOT_UNITS[i], g_totFontN);
        int totalW = lw + TOT_GAP_A + vw + TOT_GAP_B + uw;
        int tx = ix + (iw - totalW) / 2;
        int ty = iy + (d.totalCardH - lhB) / 2;
        int ly = ty + (ascB - ascN);
        dtext(dc, TOT_LABELS[i], tx, ly, lw + 2, 18, MUTED, g_totFontN, DT_LEFT | DT_TOP | DT_SINGLELINE);
        tx += lw + TOT_GAP_A;
        dtext(dc, vals[i], tx, ty, vw + 2, 20, TEXT, g_totFontB, DT_LEFT | DT_TOP | DT_SINGLELINE);
        tx += vw + TOT_GAP_B;
        dtext(dc, TOT_UNITS[i], tx, ly, uw + 2, 18, MUTED, g_totFontN, DT_LEFT | DT_TOP | DT_SINGLELINE);
      }
      rowStart += count;
      ++row;
    }
  }
  // sub1 + 遗物使用表
  dtext(dc, "各遗物使用数量与开启方式（" + d.label + "）", X, d.sub1Y, innerW, 20, GOLD, f.detailSub, DT_LEFT | DT_TOP | DT_SINGLELINE);
  if (d.usageIdx.empty()) {
    dtext(dc, "该分位下没有遗物使用记录。", X, d.tableY, innerW, 20, MUTED, f.meta, DT_LEFT | DT_TOP | DT_SINGLELINE);
  } else {
    int tx = X, ty = d.tableY, tw = innerW, th = d.tableH;
    int n = (int)d.usageIdx.size();
    HRGN rgn = CreateRoundRectRgn(tx, ty, tx + tw + 1, ty + th + 1, 24, 24);
    int saved = SaveDC(dc);
    SelectClipRgn(dc, rgn);
    fillRect(dc, tx, ty, tw, 33, C_TABLE_HEAD);
    fillRect(dc, tx, ty + 32, tw, 1, BORDER);
    for (int i = 1; i < n; ++i) fillRect(dc, tx, ty + 33 + i * 36, tw, 1, C_TABLE_LINE);
    int trow = ty + 33 + n * 36;
    fillRect(dc, tx, trow, tw, 1, BORDER);
    fillRect(dc, tx, trow + 1, tw, 35, RGB(17, 23, 39));
    RestoreDC(dc, saved);
    DeleteObject(rgn);
    rrectOutline(dc, tx, ty, tw, th, 12, BORDER);

    double sc = (double)tw / 916.0;
    int base[6] = { 200, 90, 288, 160, 76, 104 };
    int cw[6]; int sum = 0;
    for (int i = 0; i < 5; ++i) { cw[i] = (int)std::lround(base[i] * sc); sum += cw[i]; }
    cw[5] = tw - sum;
    int cx[6]; int acc = 0;
    for (int i = 0; i < 6; ++i) { cx[i] = tx + acc; acc += cw[i]; }
    int hy = ty + 8;
    const char* hd[6] = { "遗物", "目标稀有度", "目标产出物", "组队构成（开启方式）", "开箱轮数", "目标遗物数量" };
    for (int i = 0; i < 6; ++i) {
      if (i < 4) dtext(dc, hd[i], cx[i] + 8, hy, cw[i] - 16, 18, MUTED, f.th, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
      else dtext(dc, hd[i], cx[i] + cw[i] - 8 - 86, hy, 86, 18, MUTED, f.th, DT_RIGHT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    for (int i = 0; i < n; ++i) {
      const RelicUsageQ& u = r.relicUsage[d.usageIdx[i]];
      int ry = ty + 33 + i * 36;
      dtext(dc, u.relicName, cx[0] + 8, ry + 8, cw[0] - 16, 20, TEXT, f.tdStrong, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
      dtext(dc, u.targetRarityLabel, cx[1] + 8, ry + 8, cw[1] - 16, 20, TEXT, f.meta, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
      std::string ti;
      for (size_t k = 0; k < u.targetItemNames.size(); ++k) { if (k) ti += " / "; ti += u.targetItemNames[k]; }
      if (ti.empty()) ti = "—";
      dtext(dc, ti, cx[2] + 8, ry + 8, cw[2] - 16, 20, MUTED, f.meta, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
      std::string mix = u.mixLabel.empty() ? u.teamLabel : u.mixLabel;
      if (mix.empty()) mix = "—";
      dtext(dc, mix, cx[3] + 8, ry + 8, cw[3] - 16, 20, MUTED, f.meta, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
      int op = (qi >= 0 && qi < 4) ? u.opens[qi] : -1;
      int tr = (qi >= 0 && qi < 4) ? u.targetRelics[qi] : -1;
      dtext(dc, detailValStr(op), cx[4] + cw[4] - 8 - 86, ry + 8, 86, 20, TEXT, f.tdMono, DT_RIGHT | DT_TOP | DT_SINGLELINE);
      dtext(dc, detailValStr(tr), cx[5] + cw[5] - 8 - 96, ry + 8, 96, 20, TEXT, f.tdMono, DT_RIGHT | DT_TOP | DT_SINGLELINE);
    }
    dtext(dc, "合计（按总分布单独计算）", cx[0] + 8, trow + 8, cw[0] - 16, 20, TEXT, f.tdStrong, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
    dtext(dc, "—", cx[1] + 8, trow + 8, 60, 20, MUTED, f.meta, DT_LEFT | DT_TOP | DT_SINGLELINE);
    dtext(dc, "—", cx[2] + 8, trow + 8, 60, 20, MUTED, f.meta, DT_LEFT | DT_TOP | DT_SINGLELINE);
    dtext(dc, "—", cx[3] + 8, trow + 8, 60, 20, MUTED, f.meta, DT_LEFT | DT_TOP | DT_SINGLELINE);
    dtext(dc, detailValStr(pickQ4(r.roundsP50, r.roundsP90, r.roundsP95, r.roundsP99, qi)), cx[4] + cw[4] - 8 - 86, trow + 8, 86, 20, TEXT, f.tdMono, DT_RIGHT | DT_TOP | DT_SINGLELINE);
    dtext(dc, detailValStr(pickQ4(r.relicsP50, r.relicsP90, r.relicsP95, r.relicsP99, qi)), cx[5] + cw[5] - 8 - 96, trow + 8, 96, 20, TEXT, f.tdMono, DT_RIGHT | DT_TOP | DT_SINGLELINE);

    drawWrapped(dc, detailNote2Text(d.label), X, d.note2Y, innerW, d.note2H + 4, MUTED2, f.bodySm);
  }

  // sub2 + 套装与部件获取
  dtext(dc, "各套装与部件获取（" + d.label + "）", X, d.sub2Y, innerW, 20, GOLD, f.detailSub, DT_LEFT | DT_TOP | DT_SINGLELINE);
  if (d.setIdx.empty()) {
    dtext(dc, "该分位下没有套装获取记录。", X, d.setsY, innerW, 20, MUTED, f.meta, DT_LEFT | DT_TOP | DT_SINGLELINE);
  } else {
    int cy = d.setsY;
    int nameLineH = fontLineHeight(dc, f.h3);
    int statusLH = fontLineHeight(dc, f.meta);
    for (size_t si = 0; si < d.setIdx.size(); ++si) {
      const SetQ& st = r.setDetails[d.setIdx[si]];
      int sh = d.setHeights[si];
      int contentH = sh - 2 * SET_PAD;
      rrect(dc, X, cy, innerW, sh, 10, RGB(11, 18, 32), BORDER);
      // 左：套装名（16 semibold，垂直居中）
      dtext(dc, st.name, X + 10, cy + SET_PAD + (contentH - nameLineH) / 2, d.setNameW - 4, 24, TEXT, f.h3, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
      // 最右：gold 状态「目标 N 套 · P50 获得 N 套」/「副产物 · ...」（右对齐，垂直居中）
      dtext(dc, setKindText(st, d.label, qi), X + d.setStatusX, cy + SET_PAD + (contentH - statusLH) / 2, d.setStatusW, 18, GOLD, f.meta, DT_RIGHT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
      // 中间：每个部件一个独立圆角小容器（等宽、内容居中、一行「蓝图 ×1」）
      std::vector<std::string> texts = chipTextsFor(st, qi);
      if (texts.empty()) texts.push_back("无部件数据");
      for (size_t k = 0; k < texts.size(); ++k) {
        int r = (int)k / d.setSlots, c = (int)k % d.setSlots;
        int bx = X + d.setMidX + c * (d.setSlotW + PART_GAP);
        int by = cy + SET_PAD + r * (PART_H + PART_ROW_GAP);
        rrect(dc, bx, by, d.setSlotW, PART_H, 8, RGB(8, 14, 26), BORDER);
        dtext(dc, texts[k], bx + 4, by, d.setSlotW - 8, PART_H, TEXT, f.chip, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
      }
      cy += sh + 7;
    }
  }
}

// ---------- 自适应布局计算（954 宽 = ui-spec 原坐标；窄窗自动增行/加高） ----------
static Layout computeLayout(HDC dc, int L, int W, const SimResult& r, int selectedMetric) {
  Fonts& f = F();
  Layout g;
  g.W = W;
  g.kpiCols = (W + GAP_KPI) / (140 + GAP_KPI);
  if (g.kpiCols > 6) g.kpiCols = 6;
  if (g.kpiCols < 1) g.kpiCols = 1;
  g.kpiRows = (6 + g.kpiCols - 1) / g.kpiCols;
  g.kpiW = (W - GAP_KPI * (g.kpiCols - 1)) / g.kpiCols;
  {
    int lh = fontLineHeight(dc, f.statSub);
    int need = 145;
    for (int i = 0; i < 6; ++i) {
      int lines = (int)wrappedLines(dc, kpiSubText(i, r), g.kpiW - 32, f.statSub).size();
      int bottom = 78 + lines * lh;
      if (i >= 2 && bottom < 115 + 20) bottom = 115 + 20;
      if (bottom + 12 > need) need = bottom + 12;
    }
    g.kpiH = need;
  }
  int kpiBlockH = g.kpiRows * g.kpiH + (g.kpiRows - 1) * GAP_KPI;
  g.yKpi = Y_KPI;
  g.yInsight = g.yKpi + kpiBlockH + 15;
  int ilines = insightLineCount(dc, W, r);
  g.insightH = 24 + ilines * 23;
  g.yCard1 = g.yInsight + g.insightH + 14;

  int n1h = wrappedHeight(dc, tableNote1Text(r), W - 38, f.bodySm);
  if (n1h < 20) n1h = 20;
  g.tableNote2Y = std::max(331, 281 + n1h + 10);
  int n2h = wrappedHeight(dc, tableNote2Text(), W - 38, f.bodySm);
  if (n2h < 20) n2h = 20;
  g.tableNote2H = n2h;
  g.card1H = std::max(H_CARD1, g.tableNote2Y + n2h + 17);

  g.yCard2 = g.yCard1 + g.card1H + 14;
  g.kpRows = kpRowCount(dc, L, W, r);
  g.kpBaseY = 394;
  int kpH = g.kpRows * 28 + (g.kpRows - 1) * 7;
  g.chartNoteY = g.kpBaseY + kpH + 10;
  int cnh = wrappedHeight(dc, chartNoteText(), W - 38, f.bodySm);
  if (cnh < 20) cnh = 20;
  g.chartNoteH = cnh;
  g.card2H = g.chartNoteY + cnh + 18;

  g.yCard3 = g.yCard2 + g.card2H + 14;
  int tw = W - 38;
  g.stopCols = (tw + 8) / (260 + 8);
  if (g.stopCols > 5) g.stopCols = 5;
  if (g.stopCols < 1) g.stopCols = 1;
  int srows = (5 + g.stopCols - 1) / g.stopCols;
  g.card3H = 77 + srows * 33 + (srows - 1) * 8 + 18;
  g.yDetail = g.yCard3 + g.card3H + 14;
  g.hasDetail = (selectedMetric >= 0 && selectedMetric <= 3);
  g.detailH = g.hasDetail ? computeDetailGeom(dc, L, W, r, selectedMetric, 0).height : 0;
  g.total = g.yCard3 + g.card3H + (g.hasDetail ? 14 + g.detailH : 0) + 80;
  return g;
}

} // namespace

namespace ui {

void paintReport(HDC dc, const RECT& area, const ReportState& st) {
  int L = area.left;
  int W = area.right - area.left;
  int y0 = area.top - st.scrollY;
  g_areaLeft = area.left;
  g_areaTop = area.top;
  g_havePaint = true;
  for (int i = 0; i < 4; ++i) { g_hit[i].left = 0; g_hit[i].top = 0; g_hit[i].right = 0; g_hit[i].bottom = 0; }
  g_detailTop = -1;
  g_detailClose.left = 0; g_detailClose.top = 0; g_detailClose.right = 0; g_detailClose.bottom = 0;
  g_chartValid = false;
  g_contentDy = 0;

  int saved = SaveDC(dc);
  IntersectClipRect(dc, area.left, area.top, area.right, area.bottom);
  SetBkMode(dc, TRANSPARENT);

  if (!st.errorText.empty()) {
    paintError(dc, L, W, y0, st.errorText);
    g_lastTotal = 240;
  } else if (!st.hasResult || st.result == nullptr) {
    paintEmpty(dc, L, W, y0);
    g_lastTotal = 663;
  } else {
    const SimResult& r = *st.result;
    Layout g = computeLayout(dc, L, W, r, st.selectedMetric);
    std::string title = st.scenarioLabel.empty() ? std::string("模拟结果") : st.scenarioLabel;
    paintHead(dc, L, W, y0, "SIMULATION REPORT", title, st.metaText, &r);
    int dy = 0;
    if (st.stale) {
      dy = 72;
      paintStaleBanner(dc, L, W, y0 + Y_KPI);
    }
    g_contentDy = dy;
    paintKpis(dc, L, W, y0 + g.yKpi + dy, g.yKpi + dy, r, st.selectedMetric, g);
    paintInsight(dc, L, W, y0 + g.yInsight + dy, g.insightH, r);
    paintTableCard(dc, L, W, y0 + g.yCard1 + dy, r, g);
    paintChartCard(dc, L, W, y0 + g.yCard2 + dy, r, g);
    paintStopCard(dc, L, W, y0 + g.yCard3 + dy, r, g);
    if (g.hasDetail) {
      int dTop = y0 + g.yDetail + dy;
      DetailGeom dg = computeDetailGeom(dc, L, W, r, st.selectedMetric, dTop);
      paintDetailCard(dc, L, W, dTop, r, st.selectedMetric);
      g_detailTop = g.yDetail + dy;
      g_detailClose.left = dg.btnX - L;
      g_detailClose.top = dg.btnY - y0;
      g_detailClose.right = g_detailClose.left + dg.btnW;
      g_detailClose.bottom = g_detailClose.top + dg.btnH;
    }
    g_lastTotal = g.total + dy;
  }
  RestoreDC(dc, saved);
}

int reportHitTest(int x, int y, int scrollY) {
  if (!g_havePaint) {
    int cw = (954 - 12 * 5) / 6;
    for (int i = 0; i < 4; ++i) {
      int lx = 438 + (i + 2) * (cw + 12);
      int ty = 93 + Y_KPI;
      if (x >= lx && x < lx + cw && y >= ty && y < ty + H_KPI) return i;
    }
    return -1;
  }
  for (int i = 0; i < 4; ++i) {
    int w = g_hit[i].right - g_hit[i].left;
    int h = g_hit[i].bottom - g_hit[i].top;
    if (w <= 0 || h <= 0) continue;
    int left = g_areaLeft + g_hit[i].left;
    int top = g_areaTop + g_hit[i].top - scrollY;
    if (x >= left && x < left + w && y >= top && y < top + h) return i;
  }
  {
    int w = g_detailClose.right - g_detailClose.left;
    int h = g_detailClose.bottom - g_detailClose.top;
    if (w > 0 && h > 0) {
      int left = g_areaLeft + g_detailClose.left;
      int top = g_areaTop + g_detailClose.top - scrollY;
      if (x >= left && x < left + w && y >= top && y < top + h) return 4;
    }
  }
  return -1;
}

int reportContentHeight() {
  return g_lastTotal;
}

int reportDetailTop() {
  return g_detailTop;
}

// ---------- 图表 hover 覆盖层（只画 虚线/圆点/tooltip，不重绘报告本体） ----------
static void hoverDot(HDC dc, int cx, int cy, COLORREF col) {
  HBRUSH b1 = CreateSolidBrush(RGB(6, 9, 18));
  HPEN p1 = CreatePen(PS_SOLID, 1, RGB(6, 9, 18));
  HGDIOBJ ob = SelectObject(dc, b1);
  HGDIOBJ op = SelectObject(dc, p1);
  Ellipse(dc, cx - 6, cy - 6, cx + 7, cy + 7);
  HBRUSH b2 = CreateSolidBrush(col);
  SelectObject(dc, b2);
  Ellipse(dc, cx - 4, cy - 4, cx + 5, cy + 5);
  SelectObject(dc, ob);
  SelectObject(dc, op);
  DeleteObject(b1); DeleteObject(b2); DeleteObject(p1);
}

// 鼠标所在预算 b（0..B）：用最近一次 paintReport 记录的图表几何（内容坐标）；图表外返回 -1。overlay 共用。
int reportHoverBudget(int x, int y, int scrollY) {
  if (!g_chartValid) return -1;
  int mx = x - g_areaLeft;
  int my = y - g_areaTop + scrollY;
  if (mx < g_chartPlotL || mx > g_chartPlotR || my < g_chartPlotT || my > g_chartPlotB) return -1;
  int B = g_chartBudget;
  int pw = g_chartPlotR - g_chartPlotL;
  if (B <= 0 || pw <= 0) return -1;
  int b = (int)std::lround((double)(mx - g_chartPlotL) / (double)pw * (double)B);
  if (b < 0) b = 0;
  if (b > B) b = B;
  return b;
}

void paintReportOverlay(HDC dc, const RECT& area, const ReportState& st) {
  if (!g_chartValid || !st.mouseInReport) return;
  if (!st.hasResult || st.result == nullptr) return;
  const SimResult& r = *st.result;
  int y0 = area.top - st.scrollY;
  int b = reportHoverBudget(st.mouseX, st.mouseY, st.scrollY);
  if (b < 0) return;
  int B = g_chartBudget;
  int pw = g_chartPlotR - g_chartPlotL;
  int ph = g_chartPlotB - g_chartPlotT;
  if (B <= 0 || pw <= 0 || ph <= 0) return;
  CurveData cd = buildCurve(r);
  double mv = (b < (int)cd.cm.size()) ? cd.cm[b] : 0.0;
  double fv = (b < (int)cd.cf.size()) ? cd.cf[b] : 0.0;
  int cx = g_chartPlotL + (int)std::lround((double)b / (double)B * (double)pw);
  int cyM = g_chartPlotB - (int)std::lround(mv * (double)ph);
  int cyF = g_chartPlotB - (int)std::lround(fv * (double)ph);
  int sx = area.left + cx;
  int syM = y0 + cyM, syF = y0 + cyF, syT = y0 + g_chartPlotT, syB = y0 + g_chartPlotB;

  int saved = SaveDC(dc);
  IntersectClipRect(dc, area.left, area.top, area.right, area.bottom);
  SetBkMode(dc, TRANSPARENT);
  // 竖直虚线（dash 3 / gap 4）
  for (int yy = syT; yy < syB; yy += 7) fillRect(dc, sx, yy, 1, 3, RGB(112, 118, 132));
  // 主/辅曲线圆点（#060912 描边 + 金/青填充）
  hoverDot(dc, sx, syM, GOLD);
  hoverDot(dc, sx, syF, CYAN);

  // tooltip 文本
  Fonts& f = F();
  char bbuf[32]; snprintf(bbuf, sizeof(bbuf), "%d", b);
  char rbuf[96];
  double rm = (b < (int)r.mainRelicAvgCurve.size()) ? r.mainRelicAvgCurve[b] : 0.0;
  double rf = (b < (int)r.fullRelicAvgCurve.size()) ? r.fullRelicAvgCurve[b] : 0.0;
  snprintf(rbuf, sizeof(rbuf), "%.1f / %.1f", rm, rf);
  std::vector<Run> ln1;
  ln1.push_back({ "开箱 ", MUTED, f.tooltip });
  ln1.push_back({ bbuf, TEXT, f.tooltipMono });
  ln1.push_back({ " 轮", MUTED, f.tooltip });
  std::vector<Run> ln2;
  ln2.push_back({ "● ", GOLD, f.tooltip });
  ln2.push_back({ "主目标 ", MUTED, f.tooltip });
  ln2.push_back({ ui::pct(mv), TEXT, f.tooltipMono });
  std::vector<Run> ln3;
  ln3.push_back({ "● ", CYAN, f.tooltip });
  ln3.push_back({ "主目标 + 补齐 ", MUTED, f.tooltip });
  ln3.push_back({ ui::pct(fv), TEXT, f.tooltipMono });
  std::vector<Run> ln4;
  ln4.push_back({ "目标遗物消耗 ", MUTED, f.tooltip });
  ln4.push_back({ rbuf, TEXT, f.tooltipMono });
  std::vector<std::vector<Run>> lines;
  lines.push_back(ln1); lines.push_back(ln2); lines.push_back(ln3); lines.push_back(ln4);
  int tw = 0;
  for (size_t i = 0; i < lines.size(); ++i) { int lw = runsWidth(dc, lines[i]); if (lw > tw) tw = lw; }
  int lineH = 19;
  int boxW = tw + 20;
  if (boxW < 158) boxW = 158;
  int boxH = 8 + (int)lines.size() * lineH + 8;
  int bx = st.mouseX + 16;
  if (bx + boxW > area.right - 4) bx = st.mouseX - 16 - boxW;
  if (bx < area.left + 4) bx = area.left + 4;
  int by = st.mouseY - 12;
  if (by < area.top + 4) by = area.top + 4;
  if (by + boxH > area.bottom - 4) by = area.bottom - boxH - 4;
  rrect(dc, bx, by, boxW, boxH, 10, RGB(8, 14, 28), mixc(BG, CYAN, 0.35));
  int ly = by + 8;
  for (size_t i = 0; i < lines.size(); ++i) {
    drawRuns(dc, bx + 10, ly, 20, lines[i]);
    ly += lineH;
  }
  RestoreDC(dc, saved);
}

} // namespace ui

