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

struct SimResult {
  int trials = 0;
  int mainSuccess = 0;
  int fullSuccess = 0;
  double mainRate = 0.0;
  double fullRate = 0.0;
  int mainP50 = -1, mainP90 = -1, mainP95 = -1, mainP99 = -1;
  int fullP50 = -1, fullP90 = -1, fullP95 = -1, fullP99 = -1;
  int roundsP50 = -1, roundsP90 = -1, roundsP95 = -1, roundsP99 = -1;
  int relicsP50 = -1, relicsP90 = -1, relicsP95 = -1, relicsP99 = -1;
  std::vector<std::pair<std::string,double>> stops;
  std::vector<long long> mainHist, fullHist, roundsHist, relicHist;
  bool backfillEnabled = false;
  int maxDepth = 0;
  int maxSets = 0;
  std::string summaryText;
};

std::vector<PeriodData> buildPeriods();
std::vector<ScenarioData> buildScenarios(const std::vector<PeriodData>& periods);
SimResult runSimulation(const PeriodData& period, const SimConfig& cfg);