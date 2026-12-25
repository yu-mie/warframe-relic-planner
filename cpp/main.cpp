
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

enum {
  IDC_SCENARIO = 1001, IDC_MAIN_SET, IDC_MAIN_COUNT, IDC_ADD_MAIN, IDC_MAIN_LIST, IDC_REMOVE_MAIN,
  IDC_SIDE_SET, IDC_ADD_SIDE, IDC_SIDE_LIST, IDC_REMOVE_SIDE,
  IDC_TRIALS, IDC_BUDGET, IDC_BACKFILL, IDC_MAX_DEPTH, IDC_MAX_SETS, IDC_MIN_EXIST, IDC_MAX_MISSING, IDC_RATIO, IDC_ALLOW_NEW,
  IDC_TEAM_COMMON, IDC_TEAM_UNCOMMON, IDC_TEAM_RARE, IDC_RUN, IDC_RESULT, IDC_STATUS
};

static const char* COMP_LABELS[6] = {"4 光辉", "2 光辉 2 完整", "2 光辉 2 垃圾", "4 无瑕", "4 完整", "2 完整 2 垃圾"};

struct App {
  HWND hwnd = nullptr;
  HWND hScenario{}, hMainSet{}, hMainCount{}, hAddMain{}, hMainList{}, hRemoveMain{};
  HWND hSideSet{}, hAddSide{}, hSideList{}, hRemoveSide{};
  HWND hTrials{}, hBudget{}, hBackfill{}, hMaxDepth{}, hMaxSets{}, hMinExist{}, hMaxMissing{}, hRatio{}, hAllowNew{};
  HWND hTeamCommon{}, hTeamUncommon{}, hTeamRare{}, hRun{}, hResult{}, hStatus{};
  vector<PeriodData> periods;
  vector<ScenarioData> scenarios;
  const PeriodData* period = nullptr;
  int scenarioIndex = 0;
  vector<pair<int,int>> mainGoals;
  vector<int> sideGoals;
  HFONT font = nullptr;
  HFONT mono = nullptr;

  const PeriodData* findPeriod(const string& id) {
    for (auto& p : periods) if (p.id == id) return &p;
    return periods.empty() ? nullptr : &periods[0];
  }
  void addCombo(HWND cb, const string& s) {
    SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)W(s).c_str());
  }
  HWND makeLabel(int x, int y, int w, int h, const char* text) {
    HWND c = CreateWindowExW(0, L"STATIC", W(text).c_str(), WS_CHILD|WS_VISIBLE|SS_LEFT, x, y, w, h, hwnd, nullptr, nullptr, nullptr);
    SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE); return c;
  }
  HWND makeButton(int id, int x, int y, int w, int h, const char* text) {
    HWND c = CreateWindowExW(0, L"BUTTON", W(text).c_str(), WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON, x, y, w, h, hwnd, (HMENU)(INT_PTR)id, nullptr, nullptr);
    SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE); return c;
  }
  HWND makeEdit(int id, int x, int y, int w, int h, const char* text, DWORD extra = 0) {
    HWND c = CreateWindowExW(0, L"EDIT", W(text).c_str(), WS_CHILD|WS_VISIBLE|WS_BORDER|ES_AUTOHSCROLL|extra, x, y, w, h, hwnd, (HMENU)(INT_PTR)id, nullptr, nullptr);
    SendMessageW(c, WM_SETFONT, (WPARAM)(id == IDC_RESULT ? mono : font), TRUE); return c;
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
  void setTextW(HWND h, const wstring& s) { SetWindowTextW(h, s.c_str()); }
  string getText(HWND h) { wchar_t b[512]; GetWindowTextW(h, b, 512); return U(b); }
  string setName(int setIndex) { return period ? period->sets[setIndex].name : ""; }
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
    for (auto& g : mainGoals) {
      string s = setName(g.first) + "  ×" + to_string(g.second);
      SendMessageW(hMainList, LB_ADDSTRING, 0, (LPARAM)W(s).c_str());
    }
  }
  void refreshSideList() {
    SendMessageW(hSideList, LB_RESETCONTENT, 0, 0);
    for (int s : sideGoals) SendMessageW(hSideList, LB_ADDSTRING, 0, (LPARAM)W(setName(s)).c_str());
  }
  void refreshGoalLists() { refreshMainList(); refreshSideList(); refreshSideCombo(); }
  void loadScenario(int idx) {
    if (idx < 0 || idx >= (int)scenarios.size()) return;
    scenarioIndex = idx;
    period = findPeriod(scenarios[idx].period);
    mainGoals = scenarios[idx].goals;
    sideGoals.clear();
    refreshMainCombo(); refreshSideCombo(); refreshGoalLists();
  }
  void initControls() {
    periods = buildPeriods();
    scenarios = buildScenarios(periods);
    hScenario = makeCombo(IDC_SCENARIO, 90, 16, 440, 200);
    for (auto& sc : scenarios) addCombo(hScenario, sc.label);
    makeLabel(10, 20, 78, 22, "重生方案");
    makeLabel(10, 62, 80, 22, "主目标");
    hMainSet = makeCombo(IDC_MAIN_SET, 90, 58, 210, 200);
    hMainCount = makeEdit(IDC_MAIN_COUNT, 308, 58, 62, 24, "1", ES_NUMBER);
    hAddMain = makeButton(IDC_ADD_MAIN, 378, 57, 78, 26, "添加");
    hMainList = makeList(IDC_MAIN_LIST, 90, 90, 366, 92);
    hRemoveMain = makeButton(IDC_REMOVE_MAIN, 462, 90, 68, 26, "移除");
    makeLabel(10, 204, 80, 22, "副目标");
    hSideSet = makeCombo(IDC_SIDE_SET, 90, 200, 300, 200);
    hAddSide = makeButton(IDC_ADD_SIDE, 398, 199, 78, 26, "添加");
    hSideList = makeList(IDC_SIDE_LIST, 90, 232, 366, 86);
    hRemoveSide = makeButton(IDC_REMOVE_SIDE, 462, 232, 68, 26, "移除");

    makeLabel(10, 338, 120, 22, "模拟设置");
    makeLabel(10, 366, 80, 22, "模拟次数");
    hTrials = makeEdit(IDC_TRIALS, 90, 362, 100, 24, "25000", ES_NUMBER);
    makeLabel(205, 366, 110, 22, "预算上限/人");
    hBudget = makeEdit(IDC_BUDGET, 318, 362, 80, 24, "1000", ES_NUMBER);

    makeLabel(10, 402, 150, 22, "副产物补齐");
    hBackfill = CreateWindowExW(0, L"BUTTON", L"启用", WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX, 90, 398, 70, 24, hwnd, (HMENU)(INT_PTR)IDC_BACKFILL, nullptr, nullptr);
    SendMessageW(hBackfill, WM_SETFONT, (WPARAM)font, TRUE);
    makeLabel(170, 402, 80, 22, "最大深度");
    hMaxDepth = makeEdit(IDC_MAX_DEPTH, 252, 398, 48, 24, "2", ES_NUMBER);
    makeLabel(310, 402, 80, 22, "每套装上限");
    hMaxSets = makeEdit(IDC_MAX_SETS, 392, 398, 48, 24, "10", ES_NUMBER);
    makeLabel(10, 434, 90, 22, "已有部件下限");
    hMinExist = makeEdit(IDC_MIN_EXIST, 108, 430, 48, 24, "2", ES_NUMBER);
    makeLabel(170, 434, 90, 22, "缺口上限");
    hMaxMissing = makeEdit(IDC_MAX_MISSING, 260, 430, 48, 24, "2", ES_NUMBER);
    makeLabel(320, 434, 100, 22, "预计成本比例");
    hRatio = makeEdit(IDC_RATIO, 430, 430, 56, 24, "0.80");
    hAllowNew = CreateWindowExW(0, L"BUTTON", L"允许补齐中触发新候选", WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX, 90, 462, 240, 24, hwnd, (HMENU)(INT_PTR)IDC_ALLOW_NEW, nullptr, nullptr);
    SendMessageW(hAllowNew, WM_SETFONT, (WPARAM)font, TRUE);

    makeLabel(10, 502, 120, 22, "组队构成");
    makeLabel(10, 530, 80, 22, "常见奖励");
    makeLabel(10, 560, 80, 22, "罕见奖励");
    makeLabel(10, 590, 80, 22, "稀有奖励");
    hTeamCommon = makeCombo(IDC_TEAM_COMMON, 90, 526, 170, 200);
    hTeamUncommon = makeCombo(IDC_TEAM_UNCOMMON, 90, 556, 170, 200);
    hTeamRare = makeCombo(IDC_TEAM_RARE, 90, 586, 170, 200);
    for (int i = 0; i < 6; ++i) { addCombo(hTeamCommon, COMP_LABELS[i]); addCombo(hTeamUncommon, COMP_LABELS[i]); addCombo(hTeamRare, COMP_LABELS[i]); }
    SendMessageW(hTeamCommon, CB_SETCURSEL, 4, 0);
    SendMessageW(hTeamUncommon, CB_SETCURSEL, 0, 0);
    SendMessageW(hTeamRare, CB_SETCURSEL, 0, 0);

    hRun = makeButton(IDC_RUN, 90, 630, 180, 34, "运行模拟");
    hStatus = makeLabel(10, 674, 520, 22, "就绪");
    hResult = makeEdit(IDC_RESULT, 580, 16, 680, 760, "点击“运行模拟”开始。", WS_VSCROLL|ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL);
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
    SimResult r = runSimulation(*period, cfg);
    setText(hResult, r.summaryText);
    setText(hStatus, "完成");
  }
};

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  App* app = (App*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
  if (msg == WM_CREATE) {
    app = new App(); app->hwnd = hwnd;
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)app);
    app->font = CreateFontW(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    app->mono = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH, L"Consolas");
    app->initControls();
    int sel = 0; for (int i=0;i<(int)app->scenarios.size();++i) if (app->scenarios[i].id == "current:sevagoth_prime") { sel = i; break; }
    SendMessageW(app->hScenario, CB_SETCURSEL, sel, 0);
    app->loadScenario(sel);
    PostMessageW(hwnd, WM_APP + 1, 0, 0);
    return 0;
  }
  if (!app) return DefWindowProcW(hwnd, msg, wp, lp);
  if (msg == WM_APP + 1) { app->run(); return 0; }
  if (msg == WM_COMMAND) {
    int id = LOWORD(wp), code = HIWORD(wp);
    if (id == IDC_SCENARIO && code == CBN_SELCHANGE) {
      int idx = (int)SendMessageW(app->hScenario, CB_GETCURSEL, 0, 0);
      app->loadScenario(idx);
    } else if (id == IDC_ADD_MAIN) {
      int s = (int)SendMessageW(app->hMainSet, CB_GETCURSEL, 0, 0);
      int cnt = max(1, app->getInt(app->hMainCount, 1));
      bool found = false;
      for (auto& g : app->mainGoals) if (g.first == s) { g.second = cnt; found = true; break; }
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
    } else if (id == IDC_RUN && code == BN_CLICKED) {
      app->run();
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
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
  RegisterClassW(&wc);
  HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Warframe 虚空遗物 · Prime 重生规划器", WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,
                              40, 40, 1290, 820, nullptr, nullptr, hInst, nullptr);
  ShowWindow(hwnd, SW_SHOW); UpdateWindow(hwnd);
  MSG msg; while (GetMessageW(&msg, nullptr, 0, 0)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
  return 0;
}
