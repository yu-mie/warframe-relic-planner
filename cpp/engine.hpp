#pragma once

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "resurgence_data.inc"

struct SimConfig {
  int scenarioIndex = 0;
  std::vector<std::pair<int,int>> goals; // set index, target count
  std::vector<int> sideGoals;
  int trials = 25000;
  int budget = 1000;
  std::array<int,3> team = {4, 0, 0}; // common, uncommon, rare composition index
  bool backfillEnabled = false;
  int maxDepth = 2;
  int maxSets = 10;
  int minExisting = 2;
  int maxMissing = 2;
  double maxBudgetRatio = 0.8;
  bool allowNewCandidates = false;
};

// ---- 分位明细（供 UI 点击 P50/P90/P95/P99 卡片时展示；不参与仿真算法） ----
// q[0..3] 依次对应 P50 / P90 / P95 / P99，采用与既有分位一致的最近秩法（nearest-rank）。
// 空样本（例如该 (遗物, 目标稀有度) 从未被选中过）时为 -1，UI 可据此跳过。
struct RelicUsageQ {
  int action = 0;       // relic * 3 + targetRarity
  int relic = 0;
  int targetRarity = 0; // 0=常见 1=罕见 2=稀有
  std::string relicName;
  std::string targetRarityLabel; // 常见 / 罕见 / 稀有
  std::string mixLabel;          // 该稀有度组队构成（原 Web 报告明细的 mix_label 文案，如「光辉 ×4」「光辉 ×2 + 完好（垃圾） ×2」）
  std::string teamLabel;         // 同一构成的 6 种下拉文案之一（如「4 光辉」「2 光辉 2 垃圾」）
  std::vector<std::string> targetItemNames; // 该稀有度掉落池中的目标部件名（空则退化到非垃圾部件名）
  int opens[4] = {-1, -1, -1, -1};        // 开箱轮数分位（仅统计使用过该 action 的 trial）
  int targetRelics[4] = {-1, -1, -1, -1}; // = opens * actionTargetSlots（垃圾位不计）
};

struct PartQ {
  int item = 0;
  std::string itemName;
  int q[4] = {-1, -1, -1, -1}; // 最终库存数量的 P50/P90/P95/P99
};

struct SetQ {
  int set = 0;
  std::string name;
  bool isMain = false;
  bool isSideGoal = false;
  int target = 0;                      // 主目标所需套数；非主目标为 0
  int finalSets[4] = {-1, -1, -1, -1}; // 最终获得套数的 P50/P90/P95/P99
  std::vector<PartQ> parts;            // 该套装各部件及库存分位
};

struct SimResult {
  int trials = 0;
  int budget = 0;
  int mainSuccess = 0;
  int fullSuccess = 0;
  double mainRate = 0.0;
  double fullRate = 0.0;
  int mainP50 = -1, mainP90 = -1, mainP95 = -1, mainP99 = -1;
  int fullP50 = -1, fullP90 = -1, fullP95 = -1, fullP99 = -1;
  int mainUncondP50 = -1, mainUncondP90 = -1, mainUncondP95 = -1, mainUncondP99 = -1;
  int fullUncondP50 = -1, fullUncondP90 = -1, fullUncondP95 = -1, fullUncondP99 = -1;
  int roundsP50 = -1, roundsP90 = -1, roundsP95 = -1, roundsP99 = -1;
  int relicsP50 = -1, relicsP90 = -1, relicsP95 = -1, relicsP99 = -1;
  std::vector<std::pair<std::string,double>> stops;
  std::vector<long long> stopCounts;
  std::vector<long long> mainHist, fullHist, roundsHist, relicHist;
  std::vector<long long> mainAllHist, fullAllHist;
  // 图表 hover 用：b=0..budget，主目标/主目标+补齐 在预算 b 内成功 trial 的平均目标遗物消耗；
  // 顺序为累计 (mainOk && mainRound<=b)，无成功 trial 时为 0.0。
  std::vector<double> mainRelicAvgCurve, fullRelicAvgCurve;
  // 分位明细：每 (遗物, 目标稀有度) 一行（仅含被使用过的行）/ 每个套装一行 / 每个物品一行。
  std::vector<RelicUsageQ> relicUsage;
  std::vector<SetQ> setDetails;
  std::vector<PartQ> itemInventory;
  bool backfillEnabled = false;
  int maxDepth = 0;
  int maxSets = 0;
  std::string summaryText;
  double elapsedSeconds = 0.0;
};

std::vector<PeriodData> buildPeriods();
std::vector<ScenarioData> buildScenarios(const std::vector<PeriodData>& periods);
SimResult runSimulation(const PeriodData& period, const SimConfig& cfg);