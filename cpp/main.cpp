
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <string>
#include <vector>
#include "engine.hpp"

using namespace std;

static wstring W(const string& s) {
  if (s.empty()) return L"";
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  wstring w(n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
  return w;
}
static string U(const wstring& w) {
  if (w.empty()) return "";
  int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  string s(n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
  return s;
}
static string pct(double v) { char b[64]; snprintf(b, sizeof(b), "%.1f%%", v * 100.0); return b; }

enum {
  IDC_SCENARIO = 1001, IDC_MAIN_SET, IDC_MAIN_COUNT, IDC_ADD_MAIN, IDC_MAIN_LIST, IDC_REMOVE_MAIN,
  IDC_SIDE_SET, IDC_ADD_SIDE, IDC_SIDE_LIST, IDC_REMOVE_SIDE,
  IDC_TRIALS, IDC_BUDGET, IDC_BACKFILL, IDC_MAX_DEPTH, IDC_MAX_SETS, IDC_MIN_EXIST, IDC_MAX_MISSING, IDC_RATIO, IDC_ALLOW_NEW,
  IDC_TEAM_COMMON, IDC_TEAM_UNCOMMON, IDC_TEAM_RARE, IDC_RUN, IDC_STATUS, IDC_RELIC_LIST
};

static const char* COMP_LABELS[6] = {"4 光辉", "2 光辉 2 完整", "2 光辉 2 垃圾", "4 无瑕", "4 完整", "2 完整 2 垃圾"};

static const COLORREF C_BG = RGB(11, 18, 32);
static const COLORREF C_PANEL = RGB(16, 26, 44);
static const COLORREF C_CARD = RGB(17, 29, 51);
static const COLORREF C_BORDER = RGB(35, 50, 76);
static const COLORREF C_TEXT = RGB(226, 232, 240);
static const COLORREF C_MUTED = RGB(148, 163, 184);
static const COLORREF C_ACCENT = RGB(56, 189, 248);
static const COLORREF C_GREEN = RGB(34, 197, 94);
static const COLORREF C_RED = RGB(248, 113, 113);

static void roundRect(HDC dc, int x, int y, int w, int h, COLORREF fill, COLORREF border, int r = 10) {
  HBRUSH br = CreateSolidBrush(fill);
  HPEN pen = CreatePen(PS_SOLID, 1, border);
  HGDIOBJ ob = SelectObject(dc, br); HGDIOBJ op = SelectObject(dc, pen);
  RoundRect(dc, x, y, x + w, y + h, r, r);
  SelectObject(dc, ob); SelectObject(dc, op);
  DeleteObject(br); DeleteObject(pen);
}

struct App {
  HWND hwnd = nullptr;
  HWND hScenario{}, hMainSet{}, hMainCount{}, hAddMain{}, hMainList{}, hRemoveMain{};
  HWND hSideSet{}, hAddSide{}, hSideList{}, hRemoveSide{};
  HWND hTrials{}, hBudget{}, hBackfill{}, hMaxDepth{}, hMaxSets{}, hMinExist{}, hMaxMissing{}, hRatio{}, hAllowNew{};
  HWND hTeamCommon{}, hTeamUncommon{}, hTeamRare{}, hRun{}, hStatus{}, hRelicList{};
  vector<PeriodData> periods;
  vector<ScenarioData> scenarios;
  const PeriodData* period = nullptr;
  int scenarioIndex = 0;
  vector<pair<int,int>> mainGoals;
  vector<int> sideGoals;
  HFONT font = nullptr, mono = nullptr, fontTitle = nullptr, fontCard = nullptr, fontSmall = nullptr;
  HBRUSH bgBrush = nullptr, panelBrush = nullptr, editBrush = nullptr, listBrush = nullptr;
  SimResult result;
  bool hasResult = false;
  int selectedMetric = 0;

  const PeriodData* findPeriod(const string& id) {
    for (auto& p : periods) if (p.id == id) return &p;
    return periods.empty() ? nullptr : &periods[0];
  }
  void addCombo(HWND cb, const string& s) { SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)W(s).c_str()); }
  HWND makeLabel(int x, int y, int w, int h, const char* text, HFONT f = nullptr) {
    HWND c = CreateWindowExW(0, L"STATIC", W(text).c_str(), WS_CHILD|WS_VISIBLE|SS_LEFT, x, y, w, h, hwnd, nullptr, nullptr, nullptr);
    SendMessageW(c, WM_SETFONT, (WPARAM)(f ? f : font), TRUE); return c;
  }
  HWND makeButton(int id, int x, int y, int w, int h, const char* text) {
    HWND c = CreateWindowExW(0, L"BUTTON", W(text).c_str(), WS_CHILD|WS_VISIBLE|BS_OWNERDRAW, x, y, w, h, hwnd, (HMENU)(INT_PTR)id, nullptr, nullptr);
    SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE); return c;
  }
  HWND makeEdit(int id, int x, int y, int w, int h, const char* text, DWORD extra = 0) {
    HWND c = CreateWindowExW(0, L"EDIT", W(text).c_str(), WS_CHILD|WS_VISIBLE|WS_BORDER|ES_AUTOHSCROLL|extra, x, y, w, h, hwnd, (HMENU)(INT_PTR)id, nullptr, nullptr);
    SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE); return c;
  }
  HWND makeCombo(int id, int x, int y, int w, int h) {
    HWND c = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST|WS_VSCROLL, x, y, w, h, hwnd, (HMENU)(INT_PTR)id, nullptr, nullptr);
    SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE); return c;
  }
  HWND makeList(int id, int x, int y, int w, int h) {
    HWND c = CreateWindowExW(0, L"LISTBOX", L"", WS_CHILD|WS_VISIBLE|WS_BORDER|LBS_NOTIFY|WS_VSCROLL|LBS_NOINTEGRALHEIGHT, x, y, w, h, hwnd, (HMENU)(INT_PTR)id, nullptr, nullptr);
    SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE); return c;
  }
  int getInt(HWND h, int def) { wchar_t b[64]; GetWindowTextW(h, b, 64); if (!b[0]) return def; return _wtoi(b); }
  double getDouble(HWND h, double def) { wchar_t b[64]; GetWindowTextW(h, b, 64); if (!b[0]) return def; return _wtof(b); }
  void setText(HWND h, const string& s) { string t; t.reserve(s.size()+16); for (char c : s) { if (c == '\n') t += "\r\n"; else t += c; } SetWindowTextW(h, W(t).c_str()); }
  string getName(int setIndex) { return period ? period->sets[setIndex].name : ""; }
  void refreshMainCombo() {
    SendMessageW(hMainSet, CB_RESETCONTENT, 0, 0);
    if (!period) return;
    for (int s = 0; s < (int)period->sets.size(); ++s) addCombo(hMainSet, period->sets[s].name);
    SendMessageW(hMainSet, CB_SETCURSEL, 0, 0);
  }
  void refreshSideCombo() {
    SendMessageW(hSideSet, CB_RESETCONTENT, 0, 0);
    if (!period) return;
    for (int s = 0; s < (int)period->sets.size(); ++s) {
      if (find_if(mainGoals.begin(), mainGoals.end(), [&](auto& g){ return g.first == s; }) != mainGoals.end()) continue;
      addCombo(hSideSet, period->sets[s].name);
    }
    SendMessageW(hSideSet, CB_SETCURSEL, 0, 0);
  }
  void refreshMainList() {
    SendMessageW(hMainList, LB_RESETCONTENT, 0, 0);
    for (auto& g : mainGoals) { string s = getName(g.first) + "  ×" + to_string(g.second); SendMessageW(hMainList, LB_ADDSTRING, 0, (LPARAM)W(s).c_str()); }
  }
  void refreshSideList() {
    SendMessageW(hSideList, LB_RESETCONTENT, 0, 0);
    for (int s : sideGoals) SendMessageW(hSideList, LB_ADDSTRING, 0, (LPARAM)W(getName(s)).c_str());
  }
  void refreshRelicList() {
    SendMessageW(hRelicList, LB_RESETCONTENT, 0, 0);
    if (!period) return;
    for (auto& r : period->relics) SendMessageW(hRelicList, LB_ADDSTRING, 0, (LPARAM)W(r.name).c_str());
  }
  void refreshGoalLists() { refreshMainList(); refreshSideList(); refreshSideCombo(); }
  void loadScenario(int idx) {
    if (idx < 0 || idx >= (int)scenarios.size()) return;
    scenarioIndex = idx;
    period = findPeriod(scenarios[idx].period);
    mainGoals = scenarios[idx].goals;
    sideGoals.clear();
    hasResult = false;
    refreshMainCombo(); refreshSideCombo(); refreshGoalLists(); refreshRelicList();
    InvalidateRect(hwnd, nullptr, TRUE);
  }
  void initControls() {
    periods = buildPeriods();
    scenarios = buildScenarios(periods);
    hScenario = makeCombo(IDC_SCENARIO, 150, 14, 390, 200);
    for (auto& sc : scenarios) addCombo(hScenario, sc.label);
    makeLabel(20, 18, 125, 22, "00 Prime 重生");
    makeLabel(20, 62, 80, 22, "01 目标 / 主目标");
    hMainSet = makeCombo(IDC_MAIN_SET, 100, 58, 220, 200);
    hMainCount = makeEdit(IDC_MAIN_COUNT, 328, 58, 58, 24, "1", ES_NUMBER);
    hAddMain = makeButton(IDC_ADD_MAIN, 392, 57, 76, 26, "添加");
    hMainList = makeList(IDC_MAIN_LIST, 100, 90, 360, 94);
    hRemoveMain = makeButton(IDC_REMOVE_MAIN, 468, 90, 70, 26, "移除");
    makeLabel(20, 210, 80, 22, "副目标");
    hSideSet = makeCombo(IDC_SIDE_SET, 100, 206, 292, 200);
    hAddSide = makeButton(IDC_ADD_SIDE, 400, 205, 76, 26, "添加");
    hSideList = makeList(IDC_SIDE_LIST, 100, 238, 360, 86);
    hRemoveSide = makeButton(IDC_REMOVE_SIDE, 468, 238, 70, 26, "移除");

    makeLabel(20, 348, 160, 22, "02 模拟设置");
    makeLabel(20, 374, 80, 22, "模拟次数");
    hTrials = makeEdit(IDC_TRIALS, 100, 370, 100, 24, "25000", ES_NUMBER);
    makeLabel(215, 374, 110, 22, "预算上限/人");
    hBudget = makeEdit(IDC_BUDGET, 328, 370, 80, 24, "1000", ES_NUMBER);

    makeLabel(20, 408, 145, 22, "03 副产物补齐设置");
    hBackfill = CreateWindowExW(0, L"BUTTON", L"启用", WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX, 168, 406, 70, 24, hwnd, (HMENU)(INT_PTR)IDC_BACKFILL, nullptr, nullptr);
    SendMessageW(hBackfill, WM_SETFONT, (WPARAM)font, TRUE);
    makeLabel(245, 408, 80, 22, "最大深度");
    hMaxDepth = makeEdit(IDC_MAX_DEPTH, 322, 406, 48, 24, "2", ES_NUMBER);
    makeLabel(385, 408, 90, 22, "每套装上限");
    hMaxSets = makeEdit(IDC_MAX_SETS, 478, 406, 48, 24, "10", ES_NUMBER);
    makeLabel(20, 440, 100, 22, "已有部件下限");
    hMinExist = makeEdit(IDC_MIN_EXIST, 124, 438, 48, 24, "2", ES_NUMBER);
    makeLabel(180, 440, 80, 22, "缺口上限");
    hMaxMissing = makeEdit(IDC_MAX_MISSING, 260, 438, 48, 24, "2", ES_NUMBER);
    makeLabel(325, 440, 95, 22, "预计成本比例");
    hRatio = makeEdit(IDC_RATIO, 425, 438, 56, 24, "0.80");
    hAllowNew = CreateWindowExW(0, L"BUTTON", L"允许补齐中触发新候选", WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX, 100, 468, 260, 24, hwnd, (HMENU)(INT_PTR)IDC_ALLOW_NEW, nullptr, nullptr);
    SendMessageW(hAllowNew, WM_SETFONT, (WPARAM)font, TRUE);

    makeLabel(20, 514, 160, 22, "04 组队构成");
    makeLabel(20, 542, 80, 22, "常见奖励");
    makeLabel(20, 572, 80, 22, "罕见奖励");
    makeLabel(20, 602, 80, 22, "稀有奖励");
    hTeamCommon = makeCombo(IDC_TEAM_COMMON, 100, 538, 180, 200);
    hTeamUncommon = makeCombo(IDC_TEAM_UNCOMMON, 100, 568, 180, 200);
    hTeamRare = makeCombo(IDC_TEAM_RARE, 100, 598, 180, 200);
    for (int i = 0; i < 6; ++i) { addCombo(hTeamCommon, COMP_LABELS[i]); addCombo(hTeamUncommon, COMP_LABELS[i]); addCombo(hTeamRare, COMP_LABELS[i]); }
    SendMessageW(hTeamCommon, CB_SETCURSEL, 4, 0);
    SendMessageW(hTeamUncommon, CB_SETCURSEL, 0, 0);
    SendMessageW(hTeamRare, CB_SETCURSEL, 0, 0);

    hRun = makeButton(IDC_RUN, 100, 632, 180, 34, "运行模拟");
    hStatus = makeLabel(20, 676, 500, 22, "就绪");

    makeLabel(20, 704, 160, 22, "05 遗物清单");
    hRelicList = makeList(IDC_RELIC_LIST, 100, 700, 360, 160);
  }
  void run() {
    if (!period) return;
    SimConfig cfg;
    cfg.goals = mainGoals;
    cfg.sideGoals = sideGoals;
    cfg.trials = max(1, getInt(hTrials, 25000));
    cfg.budget = max(0, getInt(hBudget, 1000));
    cfg.team[0] = (int)SendMessageW(hTeamCommon, CB_GETCURSEL, 0, 0);
    cfg.team[1] = (int)SendMessageW(hTeamUncommon, CB_GETCURSEL, 0, 0);
    cfg.team[2] = (int)SendMessageW(hTeamRare, CB_GETCURSEL, 0, 0);
    if (cfg.team[0] < 0) cfg.team[0] = 4; if (cfg.team[1] < 0) cfg.team[1] = 0; if (cfg.team[2] < 0) cfg.team[2] = 0;
    cfg.backfillEnabled = SendMessageW(hBackfill, BM_GETCHECK, 0, 0) == BST_CHECKED;
    cfg.maxDepth = max(0, getInt(hMaxDepth, 2));
    cfg.maxSets = max(0, getInt(hMaxSets, 10));
    cfg.minExisting = max(0, getInt(hMinExist, 2));
    cfg.maxMissing = max(0, getInt(hMaxMissing, 2));
    cfg.maxBudgetRatio = getDouble(hRatio, 0.8);
    cfg.allowNewCandidates = SendMessageW(hAllowNew, BM_GETCHECK, 0, 0) == BST_CHECKED;
    setText(hStatus, "正在模拟…");
    UpdateWindow(hwnd);
    result = runSimulation(*period, cfg);
    hasResult = true;
    selectedMetric = 0;
    setText(hStatus, "完成 · " + to_string(result.trials) + " 次模拟");
    InvalidateRect(hwnd, nullptr, TRUE);
    UpdateWindow(hwnd);
  }
  void text(HDC dc, const string& s, int x, int y, int w, int h, COLORREF col, HFONT f, UINT flags = DT_LEFT|DT_TOP|DT_SINGLELINE|DT_END_ELLIPSIS) {
    HGDIOBJ old = SelectObject(dc, f);
    SetTextColor(dc, col); SetBkMode(dc, TRANSPARENT);
    RECT r = {x, y, x + w, y + h};
    DrawTextW(dc, W(s).c_str(), -1, &r, flags);
    SelectObject(dc, old);
  }
  void paintSidebar(HDC dc) {
    roundRect(dc, 8, 8, 548, 44, C_PANEL, C_BORDER);
    roundRect(dc, 8, 56, 548, 142, C_PANEL, C_BORDER);
    roundRect(dc, 8, 202, 548, 132, C_PANEL, C_BORDER);
    roundRect(dc, 8, 340, 548, 160, C_PANEL, C_BORDER);
    roundRect(dc, 8, 506, 548, 160, C_PANEL, C_BORDER);
    roundRect(dc, 8, 700, 548, 166, C_PANEL, C_BORDER);
  }
  void paintChart(HDC dc, int x, int y, int w, int h) {
    roundRect(dc, x, y, w, h, C_CARD, C_BORDER);
    text(dc, "主目标完成轮数分布 · 成功率曲线", x + 16, y + 12, w - 32, 24, C_TEXT, font);
    int gx = x + 52, gy = y + 52, gw = w - 78, gh = h - 92;
    for (int i = 0; i <= 4; ++i) {
      int yy = gy + gh - gh * i / 4;
      HPEN pen = CreatePen(PS_SOLID, 1, RGB(31, 44, 66)); HGDIOBJ op = SelectObject(dc, pen);
      MoveToEx(dc, gx, yy, nullptr); LineTo(dc, gx + gw, yy); SelectObject(dc, op); DeleteObject(pen);
      text(dc, to_string(i * 25) + "%", x + 8, yy - 8, 38, 18, C_MUTED, fontSmall, DT_RIGHT|DT_TOP|DT_SINGLELINE);
    }
    if (!hasResult || result.mainSuccess <= 0 || result.mainHist.empty()) { text(dc, "运行后显示曲线", x + 20, y + h/2, w - 40, 24, C_MUTED, font); return; }
    int maxX = max(12, result.mainP99 + 2);
    if (maxX >= (int)result.mainHist.size()) maxX = (int)result.mainHist.size() - 1;
    if (maxX < 1) maxX = 1;
    double total = max(1, result.mainSuccess);
    double acc = 0.0;
    vector<POINT> pts;
    for (int i = 0; i <= maxX; ++i) {
      if (i < (int)result.mainHist.size()) acc += result.mainHist[i];
      double v = min(1.0, acc / total);
      int px = gx + (int)((double)i / maxX * gw);
      int py = gy + gh - (int)(v * gh);
      pts.push_back({px, py});
    }
    HPEN line = CreatePen(PS_SOLID, 2, C_ACCENT); HGDIOBJ op = SelectObject(dc, line);
    for (size_t i = 1; i < pts.size(); ++i) { MoveToEx(dc, pts[i-1].x, pts[i-1].y, nullptr); LineTo(dc, pts[i].x, pts[i].y); }
    SelectObject(dc, op); DeleteObject(line);
    int qv[4] = {result.mainP50, result.mainP90, result.mainP95, result.mainP99};
    const char* qn[4] = {"P50", "P90", "P95", "P99"};
    for (int k = 0; k < 4; ++k) {
      if (qv[k] < 0 || qv[k] > maxX) continue;
      int px = gx + (int)((double)qv[k] / maxX * gw);
      HPEN vp = CreatePen(PS_DOT, 1, (k == selectedMetric ? C_ACCENT : RGB(71, 85, 105))); HGDIOBJ ov = SelectObject(dc, vp);
      MoveToEx(dc, px, gy, nullptr); LineTo(dc, px, gy + gh); SelectObject(dc, ov); DeleteObject(vp);
      text(dc, qn[k], px - 18, gy + gh + 8, 40, 18, (k == selectedMetric ? C_ACCENT : C_MUTED), fontSmall, DT_CENTER|DT_TOP|DT_SINGLELINE);
    }
    text(dc, "0", gx - 6, gy + gh + 8, 20, 18, C_MUTED, fontSmall);
    text(dc, to_string(maxX), gx + gw - 18, gy + gh + 8, 40, 18, C_MUTED, fontSmall, DT_RIGHT|DT_TOP|DT_SINGLELINE);
  }
  void paintRight(HDC dc) {
    roundRect(dc, 580, 8, 812, 884, C_PANEL, C_BORDER);
    if (scenarios.empty()) return;
    string title = scenarios[scenarioIndex].label;
    text(dc, "SIMULATION REPORT", 606, 20, 300, 18, C_ACCENT, fontSmall);
    text(dc, title, 606, 40, 720, 32, C_TEXT, fontTitle);
    text(dc, "Warframe 虚空遗物 · 有界递归蒙特卡洛规划器", 606, 76, 720, 20, C_MUTED, fontSmall);
    if (!hasResult) {
      text(dc, "请选择目标并点击「运行模拟」", 606, 180, 720, 32, C_MUTED, font);
      text(dc, "主目标 / 副目标、模拟次数、预算、组队构成和副产物补齐参数都在左侧设置。", 606, 220, 720, 24, C_MUTED, fontSmall);
      return;
    }
    int qv[4] = {result.mainP50, result.mainP90, result.mainP95, result.mainP99};
    const char* qn[4] = {"P50", "P90", "P95", "P99"};
    for (int i = 0; i < 4; ++i) {
      int x = 606 + i * 180, y = 112;
      roundRect(dc, x, y, 170, 86, C_CARD, i == selectedMetric ? C_ACCENT : C_BORDER, 10);
      text(dc, qn[i], x + 14, y + 10, 80, 20, i == selectedMetric ? C_ACCENT : C_MUTED, fontSmall);
      string val = qv[i] >= 0 ? to_string(qv[i]) : "-";
      text(dc, val, x + 14, y + 30, 120, 40, C_TEXT, fontCard);
      text(dc, "轮", x + 132, y + 48, 24, 20, C_MUTED, fontSmall);
    }
    int y = 210;
    roundRect(dc, 606, y, 388, 58, C_CARD, C_BORDER);
    text(dc, "主目标成功率", 622, y + 10, 180, 20, C_MUTED, fontSmall);
    text(dc, pct(result.mainRate), 622, y + 28, 180, 26, C_GREEN, fontCard);
    roundRect(dc, 1008, y, 384, 58, C_CARD, C_BORDER);
    text(dc, "主目标 + 补齐成功率", 1024, y + 10, 240, 20, C_MUTED, fontSmall);
    text(dc, pct(result.fullRate), 1024, y + 28, 180, 26, C_GREEN, fontCard);
    paintChart(dc, 606, 280, 786, 260);
    int yy = 556;
    text(dc, "总开箱轮数", 606, yy, 150, 20, C_MUTED, fontSmall);
    string rs = "P50 " + to_string(result.roundsP50) + "   P90 " + to_string(result.roundsP90) + "   P95 " + to_string(result.roundsP95) + "   P99 " + to_string(result.roundsP99);
    text(dc, rs, 606, yy + 20, 760, 24, C_TEXT, font);
    text(dc, "目标遗物消耗（全队）", 606, yy + 52, 200, 20, C_MUTED, fontSmall);
    string rl = "P50 " + to_string(result.relicsP50) + "   P90 " + to_string(result.relicsP90) + "   P95 " + to_string(result.relicsP95) + "   P99 " + to_string(result.relicsP99);
    text(dc, rl, 606, yy + 72, 760, 24, C_TEXT, font);
    text(dc, "停止原因", 606, 666, 200, 20, C_MUTED, fontSmall);
    int sy = 690;
    for (size_t i = 0; i < result.stops.size() && i < 5; ++i) {
      string name = result.stops[i].first;
      double v = result.stops[i].second;
      text(dc, name, 606, sy, 260, 20, C_TEXT, fontSmall);
      int bx = 820, bw = 430;
      roundRect(dc, bx, sy + 3, bw, 12, RGB(30, 41, 59), C_BORDER, 4);
      int fillw = max(2, (int)(bw * v));
      roundRect(dc, bx, sy + 3, fillw, 12, C_ACCENT, C_ACCENT, 4);
      text(dc, pct(v), bx + bw + 10, sy, 70, 20, C_MUTED, fontSmall);
      sy += 28;
    }
  }
  void paint(HDC dc) {
    HBRUSH b = CreateSolidBrush(C_BG); RECT full = {0,0,2000,1200}; FillRect(dc, &full, b); DeleteObject(b);
    paintSidebar(dc);
    paintRight(dc);
  }
};

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  App* app = (App*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
  if (msg == WM_CREATE) {
    app = new App(); app->hwnd = hwnd;
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)app);
    app->bgBrush = CreateSolidBrush(C_BG);
    app->panelBrush = CreateSolidBrush(C_PANEL);
    app->editBrush = CreateSolidBrush(RGB(15, 23, 42));
    app->listBrush = CreateSolidBrush(RGB(15, 23, 42));
    app->font = CreateFontW(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    app->mono = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH, L"Consolas");
    app->fontTitle = CreateFontW(-24, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    app->fontCard = CreateFontW(-30, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    app->fontSmall = CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    app->initControls();
    int sel = 0; for (int i=0;i<(int)app->scenarios.size();++i) if (app->scenarios[i].id == "current:sevagoth_prime") { sel = i; break; }
    SendMessageW(app->hScenario, CB_SETCURSEL, sel, 0);
    app->loadScenario(sel);
    PostMessageW(hwnd, WM_APP + 1, 0, 0);
    return 0;
  }
  if (!app) return DefWindowProcW(hwnd, msg, wp, lp);
  if (msg == WM_APP + 1) { app->run(); return 0; }
  if (msg == WM_ERASEBKGND) return 1;
  if (msg == WM_PAINT) {
    PAINTSTRUCT ps; HDC dc = BeginPaint(hwnd, &ps); app->paint(dc); EndPaint(hwnd, &ps); return 0;
  }
  if (msg == WM_CTLCOLORSTATIC) {
    HDC dc = (HDC)wp; SetTextColor(dc, C_TEXT); SetBkColor(dc, C_PANEL); return (LRESULT)app->panelBrush;
  }
  if (msg == WM_CTLCOLORBTN) {
    HDC dc = (HDC)wp; SetTextColor(dc, C_TEXT); SetBkColor(dc, C_PANEL); return (LRESULT)app->panelBrush;
  }
  if (msg == WM_CTLCOLOREDIT) {
    HDC dc = (HDC)wp; SetTextColor(dc, C_TEXT); SetBkColor(dc, RGB(15, 23, 42)); return (LRESULT)app->editBrush;
  }
  if (msg == WM_CTLCOLORLISTBOX) {
    HDC dc = (HDC)wp; SetTextColor(dc, C_TEXT); SetBkColor(dc, RGB(15, 23, 42)); return (LRESULT)app->listBrush;
  }
  if (msg == WM_DRAWITEM) {
    LPDRAWITEMSTRUCT di = (LPDRAWITEMSTRUCT)lp;
    bool primary = di->CtlID == IDC_RUN;
    COLORREF fill = primary ? RGB(37, 99, 235) : RGB(30, 41, 59);
    if (di->itemState & ODS_SELECTED) fill = primary ? RGB(29, 78, 216) : RGB(51, 65, 85);
    roundRect(di->hDC, di->rcItem.left, di->rcItem.top, di->rcItem.right - di->rcItem.left, di->rcItem.bottom - di->rcItem.top, fill, C_BORDER, 6);
    wchar_t buf[128]; GetWindowTextW(di->hwndItem, buf, 128);
    SetBkMode(di->hDC, TRANSPARENT); SetTextColor(di->hDC, C_TEXT);
    HGDIOBJ old = SelectObject(di->hDC, app->font); DrawTextW(di->hDC, buf, -1, &di->rcItem, DT_CENTER|DT_VCENTER|DT_SINGLELINE); SelectObject(di->hDC, old);
    return TRUE;
  }
  if (msg == WM_LBUTTONDOWN) {
    int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
    if (app->hasResult && y >= 112 && y <= 198) {
      for (int i = 0; i < 4; ++i) if (x >= 606 + i*180 && x <= 606 + i*180 + 170) { app->selectedMetric = i; InvalidateRect(hwnd, nullptr, FALSE); break; }
    }
    return 0;
  }
  if (msg == WM_COMMAND) {
    int id = LOWORD(wp), code = HIWORD(wp);
    if (id == IDC_SCENARIO && code == CBN_SELCHANGE) {
      int idx = (int)SendMessageW(app->hScenario, CB_GETCURSEL, 0, 0); app->loadScenario(idx);
    } else if (id == IDC_ADD_MAIN) {
      int s = (int)SendMessageW(app->hMainSet, CB_GETCURSEL, 0, 0); int cnt = max(1, app->getInt(app->hMainCount, 1));
      bool found = false; for (auto& g : app->mainGoals) if (g.first == s) { g.second = cnt; found = true; break; }
      if (!found && s >= 0) app->mainGoals.push_back({s, cnt});
      app->refreshGoalLists();
    } else if (id == IDC_REMOVE_MAIN) {
      int sel = (int)SendMessageW(app->hMainList, LB_GETCURSEL, 0, 0);
      if (sel >= 0 && sel < (int)app->mainGoals.size()) { app->mainGoals.erase(app->mainGoals.begin() + sel); app->refreshGoalLists(); }
    } else if (id == IDC_ADD_SIDE) {
      int s = (int)SendMessageW(app->hSideSet, CB_GETCURSEL, 0, 0);
      if (s >= 0) {
        bool isMain = false; for (auto& g : app->mainGoals) if (g.first == s) isMain = true;
        if (!isMain && find(app->sideGoals.begin(), app->sideGoals.end(), s) == app->sideGoals.end()) app->sideGoals.push_back(s);
        app->refreshGoalLists();
      }
    } else if (id == IDC_REMOVE_SIDE) {
      int sel = (int)SendMessageW(app->hSideList, LB_GETCURSEL, 0, 0);
      if (sel >= 0 && sel < (int)app->sideGoals.size()) { app->sideGoals.erase(app->sideGoals.begin() + sel); app->refreshGoalLists(); }
    } else if (id == IDC_RUN && code == BN_CLICKED) { app->run();
    }
    return 0;
  }
  if (msg == WM_DESTROY) { PostQuitMessage(0); return 0; }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
  SetProcessDPIAware();
  InitCommonControls();
  WNDCLASSW wc{}; wc.lpfnWndProc = WndProc; wc.hInstance = hInst; wc.lpszClassName = L"RelicPlannerNative";
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.hbrBackground = nullptr;
  RegisterClassW(&wc);
  HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Warframe 虚空遗物 · Prime 重生规划器", WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,
                              30, 30, 1416, 940, nullptr, nullptr, hInst, nullptr);
  ShowWindow(hwnd, SW_SHOW); UpdateWindow(hwnd);
  MSG msg; while (GetMessageW(&msg, nullptr, 0, 0)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
  return 0;
}
