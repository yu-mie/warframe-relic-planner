
#include "engine.hpp"
#include <algorithm>
#include <cfloat>
#include <chrono>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <mutex>
#include <random>
#include <numeric>
#include <sstream>
#include <thread>

using namespace std;

static const double PROFILES[4][3] = {
  {0.76, 0.22, 0.02},
  {0.70, 0.26, 0.04},
  {0.60, 0.34, 0.06},
  {0.50, 0.40, 0.10},
};

struct CompDef { int ref[4]; bool junk[4]; int targetSlots; };
static const CompDef COMPS[6] = {
  {{3,3,3,3}, {false,false,false,false}, 4}, // 4_radiant
  {{3,3,0,0}, {false,false,false,false}, 4}, // 2_radiant_2_intact
  {{3,3,0,0}, {false,false,true,true},   2}, // 2_radiant_2_junk
  {{2,2,2,2}, {false,false,false,false}, 4}, // 4_flawless
  {{0,0,0,0}, {false,false,false,false}, 4}, // 4_intact
  {{0,0,0,0}, {false,false,true,true},   2}, // 2_intact_2_junk
};

static inline uint64_t mix64(uint64_t z) {
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
  return z ^ (z >> 31);
}
static inline uint64_t deriveSeed(uint64_t base, uint64_t index) {
  uint64_t z = (base ^ ((index + 1) * 0x9E3779B97F4A7C15ULL));
  return mix64(z);
}

struct Prepared {
  const PeriodData* pd = nullptr;
  int nItems = 0, nSets = 0, nRelics = 0, nActions = 0;
  vector<int> mainIndices, sideIndices, sideGoalIndices;
  vector<char> sideGoalSet;
  vector<int> mainTargets;
  vector<vector<int>> itemSets;
  vector<vector<pair<int,int>>> itemSideSets;
  vector<int> sidePriority;
  vector<char> junkItems, junkSets, sideGoalItems;
  vector<double> junkScores;
  vector<int> mainReq, mainRequired;
  vector<double> pItem;
  vector<int> actionRelic, actionRarity, actionTargetSlots;
  vector<vector<vector<pair<int,double>>>> actionSlots;
  vector<vector<pair<int,double>>> actionItemPairs;
  vector<vector<int>> itemActions;
  vector<char> isMainSet;
  int maxDepth = 0, maxSets = 0, minExisting = 0, maxMissing = 0;
  double maxBudgetRatio = 0.8;
  bool backfillEnabled = false, allowNew = false;
};

static Prepared prepare(const PeriodData& pd, const SimConfig& cfg) {
  Prepared p; p.pd = &pd;
  p.nItems = (int)pd.items.size(); p.nSets = (int)pd.sets.size(); p.nRelics = (int)pd.relics.size();
  p.nActions = p.nRelics * 3;
  p.maxDepth = max(0, cfg.maxDepth); p.maxSets = max(0, cfg.maxSets);
  p.minExisting = cfg.minExisting; p.maxMissing = cfg.maxMissing;
  p.maxBudgetRatio = cfg.maxBudgetRatio; p.backfillEnabled = cfg.backfillEnabled; p.allowNew = cfg.allowNewCandidates;

  p.junkItems.assign(p.nItems, 0); p.junkScores.assign(p.nItems, -1.0);
  for (int i = 0; i < p.nItems; ++i) { p.junkItems[i] = pd.items[i].junk; p.junkScores[i] = pd.items[i].junkScore; }
  p.sideGoalSet.assign(p.nSets, 0);
  p.isMainSet.assign(p.nSets, 0);
  p.mainTargets.assign(p.nSets, 0);
  for (auto& g : cfg.goals) { if (g.first >= 0 && g.first < p.nSets && g.second > 0) { p.mainTargets[g.first] = g.second; p.isMainSet[g.first] = 1; } }
  for (int s = 0; s < p.nSets; ++s) {
    if (p.isMainSet[s]) p.mainIndices.push_back(s); else p.sideIndices.push_back(s);
  }
  p.sideGoalIndices.clear();
  for (int s : cfg.sideGoals) if (s >= 0 && s < p.nSets && !p.isMainSet[s]) { p.sideGoalIndices.push_back(s); p.sideGoalSet[s] = 1; }
  p.sidePriority.assign(p.nSets, 0);
  for (int s : pd.featured) if (s >= 0 && s < p.nSets && !p.isMainSet[s]) p.sidePriority[s] = 5;
  for (int s : p.sideGoalIndices) p.sidePriority[s] = 1000;

  p.itemSets.assign(p.nItems, {}); p.itemSideSets.assign(p.nItems, {});
  for (int s = 0; s < p.nSets; ++s) {
    bool isSide = !p.isMainSet[s];
    for (auto& part : pd.sets[s].parts) {
      p.itemSets[part.item].push_back(s);
      if (isSide) p.itemSideSets[part.item].push_back({s, part.need});
    }
  }
  p.junkSets.assign(p.nSets, 1);
  for (int s = 0; s < p.nSets; ++s) {
    bool all = !pd.sets[s].parts.empty(); bool any = false;
    for (auto& part : pd.sets[s].parts) { any = true; if (!p.junkItems[part.item]) all = false; }
    p.junkSets[s] = all && any;
  }
  p.sideGoalItems.assign(p.nItems, 0);
  for (int i = 0; i < p.nItems; ++i) {
    bool sg = false;
    for (auto& x : p.itemSideSets[i]) if (p.sideGoalSet[x.first]) { sg = true; break; }
    p.sideGoalItems[i] = sg;
  }
  p.mainReq.assign(p.nItems, 0);
  for (int s : p.mainIndices) {
    int t = p.mainTargets[s];
    for (auto& part : pd.sets[s].parts) {
      int req = t * part.need;
      if (req > p.mainReq[part.item]) p.mainReq[part.item] = req;
    }
  }
  for (int i = 0; i < p.nItems; ++i) if (p.mainReq[i] > 0) p.mainRequired.push_back(i);

  p.pItem.assign(p.nItems, 0.0);
  p.actionRelic.resize(p.nActions); p.actionRarity.resize(p.nActions);
  p.actionTargetSlots.resize(p.nActions);
  p.actionSlots.resize(p.nActions);
  p.actionItemPairs.resize(p.nActions);
  p.itemActions.assign(p.nItems, {});
  for (int ri = 0; ri < p.nRelics; ++ri) {
    const RelicData& relic = pd.relics[ri];
    int pool[3] = {(int)relic.drops[0].size(), (int)relic.drops[1].size(), (int)relic.drops[2].size()};
    // item rarity for this relic
    vector<int> rarityOf(p.nItems, -1);
    for (int r = 0; r < 3; ++r) for (int it : relic.drops[r]) if (it >= 0 && it < p.nItems) rarityOf[it] = r;
    for (int tr = 0; tr < 3; ++tr) {
      int a = ri * 3 + tr;
      p.actionRelic[a] = ri; p.actionRarity[a] = tr;
      int compId = cfg.team[tr]; if (compId < 0 || compId > 5) compId = 0;
      const CompDef& cd = COMPS[compId];
      p.actionTargetSlots[a] = cd.targetSlots;
      p.actionSlots[a].resize(4);
      for (int sl = 0; sl < 4; ++sl) {
        int ref = cd.junk[sl] ? 0 : cd.ref[sl];
        vector<pair<int,double>> pairs;
        for (int r = 0; r < 3; ++r) {
          if (pool[r] <= 0) continue;
          double share = PROFILES[ref][r] / (double)pool[r];
          for (int it : relic.drops[r]) if (it >= 0 && it < p.nItems) pairs.push_back({it, share});
        }
        sort(pairs.begin(), pairs.end(), [](auto& x, auto& y){ return x.first < y.first; });
        p.actionSlots[a][sl] = std::move(pairs);
      }
      // per item at-least-once probability and action pairs
      vector<pair<int,double>> ap;
      for (auto& kv : rarityOf) {
        int it = (int)(&kv - &rarityOf[0]);
        int r = kv; if (r < 0 || pool[r] <= 0) continue;
        double fail = 1.0;
        for (int sl = 0; sl < 4; ++sl) {
          int ref = cd.junk[sl] ? 0 : cd.ref[sl];
          double ps = PROFILES[ref][r] / (double)pool[r];
          fail *= (1.0 - ps);
        }
        double atLeast = 1.0 - fail;
        if (atLeast > 0.0) {
          ap.push_back({it, atLeast});
          if (r == tr) {
            p.itemActions[it].push_back(a);
            if (atLeast > p.pItem[it]) p.pItem[it] = atLeast;
          }
        }
      }
      p.actionItemPairs[a] = std::move(ap);
    }
  }
  return p;
}

static vector<int> computeSideMissing(const Prepared& p, const vector<int>& inv, const vector<int>& setCounts) {
  vector<int> arr(p.nSets, 0);
  for (int s : p.sideIndices) {
    int tgt = setCounts[s] + 1; int tot = 0;
    for (auto& part : p.pd->sets[s].parts) {
      int miss = tgt * part.need - inv[part.item];
      if (miss > 0) tot += miss;
    }
    arr[s] = tot;
  }
  return arr;
}

static int chooseAction(const Prepared& p, const vector<int>& inv, const vector<int>& req, const vector<int>& reqItems) {
  vector<int> cand; vector<char> seen(p.nActions, 0);
  for (int ii : reqItems) if (inv[ii] < req[ii]) {
    for (int a : p.itemActions[ii]) if (!seen[a]) { seen[a] = 1; cand.push_back(a); }
  }
  if (cand.empty()) return -1;
  int bestA = -1; double bestEv = -1.0;
  for (int a : cand) {
    double ev = 0.0;
    for (auto& pr : p.actionItemPairs[a]) {
      int d = req[pr.first] - inv[pr.first];
      if (d > 0) ev += pr.second * d;
    }
    if (ev > bestEv) { bestEv = ev; bestA = a; }
  }
  return bestA;
}

static double scoreItem(const Prepared& p, const vector<int>& inv, const vector<int>& setCounts,
                        const vector<int>& req, const vector<int>& sideMissing, int i) {
  int r = req[i];
  if (r > 0 && inv[i] < r) return 3000000.0 + (r - inv[i]) * 1000.0;
  if (p.junkItems[i]) return p.junkScores[i];
  double best = 0.0;
  for (auto& sn : p.itemSideSets[i]) {
    int s = sn.first, need = sn.second;
    if (inv[i] < (setCounts[s] + 1) * need) {
      int missing = sideMissing[s]; if (missing > 400) missing = 400;
      double val = 1000000.0 + p.sidePriority[s] * 1000.0 + (400 - missing);
      if (val > best) best = val;
    }
  }
  if (best == 0.0 && p.sideGoalItems[i]) return -0.5;
  return best;
}

static bool applyItem(const Prepared& p, vector<int>& inv, vector<int>& setCounts, int i) {
  inv[i]++;
  bool changed = false;
  for (int s : p.itemSets[i]) {
    int cval = INT_MAX;
    for (auto& part : p.pd->sets[s].parts) {
      int q = inv[part.item] / part.need;
      if (q < cval) cval = q;
    }
    if (cval != setCounts[s]) { setCounts[s] = cval; changed = true; }
  }
  return changed;
}

struct Candidate { int pri; int missing; int set; int target; };
static bool candidateLess(const Candidate& a, const Candidate& b) {
  if (a.pri != b.pri) return a.pri > b.pri;
  if (a.missing != b.missing) return a.missing < b.missing;
  return a.set < b.set;
}

static vector<Candidate> scanCandidates(const Prepared& p, const vector<int>& inv, const vector<int>& setCounts,
                                        int roundsLeft, const vector<int>& completed, vector<char>& queued,
                                        int onlySet = -1, bool* cappedOut = nullptr) {
  vector<Candidate> cands; bool capped = false;
  for (int s : p.sideIndices) {
    if (onlySet >= 0 && s != onlySet) continue;
    if (queued[s] || p.junkSets[s]) continue;
    int S = setCounts[s], target = S + 1;
    int existing = 0, missing = 0; double est = 0.0; bool feasible = true;
    for (auto& part : p.pd->sets[s].parts) {
      int extra = inv[part.item] - S * part.need;
      if (extra > 0) existing += (extra >= part.need ? part.need : extra);
      int miss = target * part.need - inv[part.item];
      if (miss > 0) {
        missing += miss;
        double prob = p.pItem[part.item];
        if (prob <= 1e-12) { feasible = false; break; }
        est += miss / prob;
      }
    }
    if (!feasible || missing <= 0) continue;
    if (existing < p.minExisting || missing > p.maxMissing) continue;
    if (est > roundsLeft + 1e-9 || est > p.maxBudgetRatio * roundsLeft + 1e-9) continue;
    if (completed[s] >= p.maxSets) { capped = true; continue; }
    int pri = p.sidePriority[s];
    if (p.sideGoalSet[s]) {
      pri += max(0, 1000 - min(S, 1000));
      pri += min(2000, (int)llround(est * 10.0));
    }
    cands.push_back({pri, missing, s, target});
  }
  sort(cands.begin(), cands.end(), candidateLess);
  if (cappedOut) *cappedOut = capped;
  return cands;
}

struct TrialRec {
  int rounds; bool mainOk; bool fullOk; int mainRound; int fullRound; int stop; int targetRelics;
  // 分位明细采集：每个 trial 的 action 开箱轮数、最终套装数、最终部件库存（仅采集，不改动仿真算法与随机数）。
  vector<int> actionOpens, setCounts, inv;
};

static int STOP_GOAL_COMPLETE = 0, STOP_BUDGET = 1, STOP_DEPTH = 2, STOP_BACKFILL = 3, STOP_NO_FEASIBLE = 4;

static TrialRec simulateTrial(const Prepared& p, uint64_t seed, int B) {
  int nItems = p.nItems, nSets = p.nSets, nActions = p.nActions;
  std::mt19937_64 rng(seed);
  auto rand01 = [&]() -> double { return (double)(rng() >> 11) * (1.0 / 9007199254740992.0); };
  vector<int> inv(nItems, 0), setCounts(nSets, 0), actionOpens(nActions, 0);

  bool mainPossible = true;
  for (int i : p.mainRequired) if (p.pItem[i] <= 1e-12) { mainPossible = false; break; }
  if (!mainPossible) return {0, false, false, -1, -1, STOP_NO_FEASIBLE, 0, std::move(actionOpens), std::move(setCounts), std::move(inv)};

  auto sampleSlot = [&](int a, int sl) -> int {
    double r = rand01();
    auto& pairs = p.actionSlots[a][sl];
    double acc = 0.0; int last = pairs.empty() ? 0 : pairs.back().first;
    for (auto& pr : pairs) { acc += pr.second; if (r <= acc) return pr.first; last = pr.first; }
    return last;
  };
  auto chooseAndApply = [&](const array<int,4>& opts, const vector<int>& req, vector<int>& sideMissing) {
    int best = 0; double bestSc = -1e300;
    for (int k = 0; k < 4; ++k) {
      double sc = scoreItem(p, inv, setCounts, req, sideMissing, opts[k]);
      if (sc > bestSc) { bestSc = sc; best = k; }
    }
    int i = opts[best];
    bool changed = applyItem(p, inv, setCounts, i);
    if (changed) sideMissing = computeSideMissing(p, inv, setCounts);
    return i;
  };
  auto drawRound = [&](int a) {
    actionOpens[a]++;
    array<int,4> opts = {sampleSlot(a,0), sampleSlot(a,1), sampleSlot(a,2), sampleSlot(a,3)};
    return opts;
  };

  int rounds = 0;
  bool mainDone = true;
  for (int s : p.mainIndices) if (p.mainTargets[s] > 0) { mainDone = false; break; }
  int mainRound = mainDone ? 0 : -1;
  vector<int> sideMissing = computeSideMissing(p, inv, setCounts);

  bool noFeasible = false;
  while (!mainDone && rounds < B) {
    int a = chooseAction(p, inv, p.mainReq, p.mainRequired);
    if (a < 0) { noFeasible = true; break; }
    rounds++;
    auto opts = drawRound(a);
    chooseAndApply(opts, p.mainReq, sideMissing);
    bool md = true;
    for (int s : p.mainIndices) if (setCounts[s] < p.mainTargets[s]) { md = false; break; }
    if (md) { mainDone = true; mainRound = rounds; }
  }
  if (!mainDone) {
    int targetRelics = 0;
    for (int a = 0; a < nActions; ++a) targetRelics += actionOpens[a] * p.actionTargetSlots[a];
    return {rounds, false, false, -1, -1, noFeasible ? STOP_NO_FEASIBLE : STOP_BUDGET, targetRelics, std::move(actionOpens), std::move(setCounts), std::move(inv)};
  }

  vector<int> sideTrig(nSets, 0), sideComp(nSets, 0);
  int depth = 0, triggers = 0, stop = STOP_GOAL_COMPLETE;
  bool fullOk = true;
  bool canBackfill = p.backfillEnabled && p.maxDepth > 0 && p.maxSets > 0 && !p.sideIndices.empty();
  if (canBackfill) {
    vector<Candidate> queue; vector<char> queued(nSets, 0); bool cappedSeen = false;
    bool capped = false;
    auto cands = scanCandidates(p, inv, setCounts, B - rounds, sideComp, queued, -1, &capped);
    for (auto& c : cands) { queue.push_back(c); queued[c.set] = 1; }
    if (capped) cappedSeen = true;
    bool budgetStop = false;
    while (!queue.empty() && depth < p.maxDepth && rounds < B) {
      Candidate c = queue.front(); queue.erase(queue.begin());
      queued[c.set] = 0;
      depth++; triggers++; sideTrig[c.set]++;
      vector<int> req(nItems, 0), reqItems;
      for (auto& part : p.pd->sets[c.set].parts) { req[part.item] = c.target * part.need; reqItems.push_back(part.item); }
      bool reached = setCounts[c.set] >= c.target;
      while (!reached && rounds < B) {
        int a = chooseAction(p, inv, req, reqItems);
        if (a < 0) break;
        rounds++;
        auto opts = drawRound(a);
        chooseAndApply(opts, req, sideMissing);
        if (setCounts[c.set] >= c.target) reached = true;
      }
      if (!reached) { budgetStop = true; break; }
      sideComp[c.set]++;
      if (depth < p.maxDepth) {
        vector<Candidate> nc; bool cap2 = false;
        if (p.allowNew) nc = scanCandidates(p, inv, setCounts, B - rounds, sideComp, queued, -1, &cap2);
        else if (sideComp[c.set] < p.maxSets) nc = scanCandidates(p, inv, setCounts, B - rounds, sideComp, queued, c.set, &cap2);
        for (auto& x : nc) { queue.push_back(x); queued[x.set] = 1; }
        if (!nc.empty()) sort(queue.begin(), queue.end(), candidateLess);
        if (cap2) cappedSeen = true;
      }
    }
    if (budgetStop) { stop = STOP_BUDGET; fullOk = false; }
    else if (!queue.empty()) { stop = (depth >= p.maxDepth) ? STOP_DEPTH : STOP_BUDGET; fullOk = false; }
    else { stop = cappedSeen ? STOP_BACKFILL : STOP_GOAL_COMPLETE; fullOk = true; }
  }
  int targetRelics = 0;
  for (int a = 0; a < nActions; ++a) targetRelics += actionOpens[a] * p.actionTargetSlots[a];
  return {rounds, true, fullOk, mainRound, fullOk ? rounds : -1, stop, targetRelics, std::move(actionOpens), std::move(setCounts), std::move(inv)};
}

static int quantileFromHist(const vector<long long>& hist, double q) {
  long long n = 0; for (auto c : hist) n += c; if (n == 0) return -1;
  long long rank = (long long)ceil(q * (double)n - 1e-9); if (rank < 1) rank = 1;
  long long acc = 0;
  for (size_t i = 0; i < hist.size(); ++i) { acc += hist[i]; if (acc >= rank) return (int)i; }
  return (int)hist.size() - 1;
}

struct Agg {
  int B = 0;
  int nItems = 0, nSets = 0, nActions = 0;
  int S = 0; // 明细直方图行宽 = B+2
  long long trialCount = 0;
  long long mainSucc = 0, fullSucc = 0;
  vector<long long> mainHist, fullHist, roundsHist, relicHist;
  vector<long long> mainAllHist, fullAllHist;
  vector<long long> mainRelicSum, fullRelicSum; // size B+2: 成功 trial 的 targetRelics 总和（按完成轮数分桶）
  long long stops[5] = {0,0,0,0,0};
  // 分位明细直方图（扁平 row-major，行宽 S；只累加 >0 的值，0 的计数由 trialCount 推导）：
  //   actionOpenH[a*S+v] = 使用过动作 a 且开箱 v 轮的 trial 数（v=0 不计，与 Python action_open_hists 一致）
  //   setFinalH[s*S+v]   = 最终获得 v 套的 trial 数（v>0；0 套 = trialCount - Σ）
  //   itemInvH[i*S+v]    = 部件 i 最终库存 v 的 trial 数（v>0；0 = trialCount - Σ）
  vector<int> actionOpenH, setFinalH, itemInvH;
  Agg(int budget, int items_ = 0, int sets_ = 0, int actions_ = 0)
    : B(budget), nItems(items_), nSets(sets_), nActions(actions_), S(budget + 2),
      mainHist(budget+1,0), fullHist(budget+1,0), roundsHist(budget+1,0), relicHist(4*budget+2,0),
      mainAllHist(budget+2,0), fullAllHist(budget+2,0),
      mainRelicSum(budget+2,0), fullRelicSum(budget+2,0),
      actionOpenH((size_t)actions_ * (budget + 2), 0),
      setFinalH((size_t)sets_ * (budget + 2), 0),
      itemInvH((size_t)items_ * (budget + 2), 0) {}
  void add(const TrialRec& r) {
    trialCount++;
    if (r.mainOk) {
      mainSucc++;
      if (r.mainRound >= 0 && r.mainRound < (int)mainHist.size()) mainHist[r.mainRound]++;
      if (r.mainRound >= 0 && r.mainRound < (int)mainAllHist.size()) mainAllHist[r.mainRound]++;
      if (r.mainRound >= 0 && r.mainRound < (int)mainRelicSum.size()) mainRelicSum[r.mainRound] += r.targetRelics;
    } else {
      mainAllHist[B+1]++; // censored: failed trial recorded at budget+1
    }
    if (r.fullOk) {
      fullSucc++;
      if (r.fullRound >= 0 && r.fullRound < (int)fullHist.size()) fullHist[r.fullRound]++;
      if (r.fullRound >= 0 && r.fullRound < (int)fullAllHist.size()) fullAllHist[r.fullRound]++;
      if (r.fullRound >= 0 && r.fullRound < (int)fullRelicSum.size()) fullRelicSum[r.fullRound] += r.targetRelics;
    } else {
      fullAllHist[B+1]++; // censored: failed trial recorded at budget+1
    }
    if (r.rounds >= 0 && r.rounds < (int)roundsHist.size()) roundsHist[r.rounds]++;
    if (r.targetRelics >= 0 && r.targetRelics < (int)relicHist.size()) relicHist[r.targetRelics]++;
    if (r.stop >= 0 && r.stop < 5) stops[r.stop]++;
    // 分位明细：按 action / set / item 的边际直方图（只写 >0 的桶，避免 0 桶的无效写入）
    const int stride = S;
    for (int a = 0, m = min(nActions, (int)r.actionOpens.size()); a < m; ++a) {
      int v = r.actionOpens[a];
      if (v > 0 && v < stride) actionOpenH[(size_t)a * stride + v]++;
    }
    for (int s = 0, m = min(nSets, (int)r.setCounts.size()); s < m; ++s) {
      int v = r.setCounts[s];
      if (v > 0 && v < stride) setFinalH[(size_t)s * stride + v]++;
    }
    for (int i = 0, m = min(nItems, (int)r.inv.size()); i < m; ++i) {
      int v = r.inv[i];
      if (v > 0 && v < stride) itemInvH[(size_t)i * stride + v]++;
    }
  }
  void merge(const Agg& o) {
    trialCount += o.trialCount;
    mainSucc += o.mainSucc; fullSucc += o.fullSucc;
    for (size_t i=0;i<mainHist.size();++i) mainHist[i]+=o.mainHist[i];
    for (size_t i=0;i<fullHist.size();++i) fullHist[i]+=o.fullHist[i];
    for (size_t i=0;i<roundsHist.size();++i) roundsHist[i]+=o.roundsHist[i];
    for (size_t i=0;i<relicHist.size();++i) relicHist[i]+=o.relicHist[i];
    for (size_t i=0;i<mainAllHist.size();++i) mainAllHist[i]+=o.mainAllHist[i];
    for (size_t i=0;i<fullAllHist.size();++i) fullAllHist[i]+=o.fullAllHist[i];
    for (size_t i=0;i<mainRelicSum.size() && i<o.mainRelicSum.size();++i) mainRelicSum[i]+=o.mainRelicSum[i];
    for (size_t i=0;i<fullRelicSum.size() && i<o.fullRelicSum.size();++i) fullRelicSum[i]+=o.fullRelicSum[i];
    for (int i=0;i<5;++i) stops[i]+=o.stops[i];
    for (size_t i=0;i<actionOpenH.size() && i<o.actionOpenH.size();++i) actionOpenH[i]+=o.actionOpenH[i];
    for (size_t i=0;i<setFinalH.size() && i<o.setFinalH.size();++i) setFinalH[i]+=o.setFinalH[i];
    for (size_t i=0;i<itemInvH.size() && i<o.itemInvH.size();++i) itemInvH[i]+=o.itemInvH[i];
  }
};

SimResult runSimulation(const PeriodData& period, const SimConfig& cfg) {
  Prepared prep = prepare(period, cfg);
  auto startedAt = std::chrono::steady_clock::now();
  int B = max(0, cfg.budget);
  int trials = max(1, cfg.trials);
  unsigned hw = std::thread::hardware_concurrency();
  int workers = (int)max(1u, min(hw ? hw : 1u, 16u));
  if (trials < workers * 16) workers = max(1, trials / 16);
  vector<Agg> locals; locals.reserve(workers); for (int i=0;i<workers;++i) locals.emplace_back(B, prep.nItems, prep.nSets, prep.nActions);
  atomic<int> next{0};
  vector<thread> ths;
  for (int w=0; w<workers; ++w) {
    ths.emplace_back([&, w]() {
      Agg& agg = locals[w];
      while (true) {
        int i = next.fetch_add(1);
        if (i >= trials) break;
        uint64_t seed = deriveSeed(20261223ULL, (uint64_t)i);
        agg.add(simulateTrial(prep, seed, B));
      }
    });
  }
  for (auto& t : ths) t.join();
  Agg agg(B, prep.nItems, prep.nSets, prep.nActions);
  for (auto& a : locals) agg.merge(a);
  SimResult r; r.trials = trials; r.budget = B;
  r.mainSuccess = (int)agg.mainSucc; r.fullSuccess = (int)agg.fullSucc;
  r.mainRate = (double)agg.mainSucc / trials; r.fullRate = (double)agg.fullSucc / trials;
  r.mainP50 = quantileFromHist(agg.mainHist, .50); r.mainP90 = quantileFromHist(agg.mainHist, .90); r.mainP95 = quantileFromHist(agg.mainHist, .95); r.mainP99 = quantileFromHist(agg.mainHist, .99);
  r.fullP50 = quantileFromHist(agg.fullHist, .50); r.fullP90 = quantileFromHist(agg.fullHist, .90); r.fullP95 = quantileFromHist(agg.fullHist, .95); r.fullP99 = quantileFromHist(agg.fullHist, .99);
  // Unconditional quantiles: censored/failed trials stay at budget+1 (never dropped).
  r.mainUncondP50 = quantileFromHist(agg.mainAllHist, .50); r.mainUncondP90 = quantileFromHist(agg.mainAllHist, .90); r.mainUncondP95 = quantileFromHist(agg.mainAllHist, .95); r.mainUncondP99 = quantileFromHist(agg.mainAllHist, .99);
  r.fullUncondP50 = quantileFromHist(agg.fullAllHist, .50); r.fullUncondP90 = quantileFromHist(agg.fullAllHist, .90); r.fullUncondP95 = quantileFromHist(agg.fullAllHist, .95); r.fullUncondP99 = quantileFromHist(agg.fullAllHist, .99);
  r.roundsP50 = quantileFromHist(agg.roundsHist, .50); r.roundsP90 = quantileFromHist(agg.roundsHist, .90); r.roundsP95 = quantileFromHist(agg.roundsHist, .95); r.roundsP99 = quantileFromHist(agg.roundsHist, .99);
  r.relicsP50 = quantileFromHist(agg.relicHist, .50); r.relicsP90 = quantileFromHist(agg.relicHist, .90); r.relicsP95 = quantileFromHist(agg.relicHist, .95); r.relicsP99 = quantileFromHist(agg.relicHist, .99);
  const char* labels[5] = {"目标完成", "预算耗尽", "达到最大递归深度", "达到每套装补齐上限", "无可行遗物"};
  r.stops.clear(); r.stopCounts.assign(5, 0);
  for (int i=0;i<5;++i) {
    r.stopCounts[i] = agg.stops[i];
    r.stops.push_back({labels[i], (double)agg.stops[i] / trials});
  }
  r.backfillEnabled = cfg.backfillEnabled; r.maxDepth = cfg.maxDepth; r.maxSets = cfg.maxSets;
  r.mainHist = agg.mainHist; r.fullHist = agg.fullHist; r.roundsHist = agg.roundsHist; r.relicHist = agg.relicHist;
  r.mainAllHist = agg.mainAllHist; r.fullAllHist = agg.fullAllHist;
  // 预算-遗物消耗曲线：b=0..B，累计成功 trial（完成轮数<=b）的 targetRelics 平均；无成功为 0。
  r.mainRelicAvgCurve.assign(B + 1, 0.0); r.fullRelicAvgCurve.assign(B + 1, 0.0);
  {
    long long mainSum = 0, mainCnt = 0, fullSum = 0, fullCnt = 0;
    for (int b = 0; b <= B; ++b) {
      mainSum += agg.mainRelicSum[b]; mainCnt += agg.mainAllHist[b];
      fullSum += agg.fullRelicSum[b]; fullCnt += agg.fullAllHist[b];
      r.mainRelicAvgCurve[b] = mainCnt > 0 ? (double)mainSum / (double)mainCnt : 0.0;
      r.fullRelicAvgCurve[b] = fullCnt > 0 ? (double)fullSum / (double)fullCnt : 0.0;
    }
  }
  r.elapsedSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - startedAt).count();

  // ---- 分位明细（最近秩法；q[0..3] = P50/P90/P95/P99）----
  {
    static const char* RARITY_LABELS[3] = {"常见", "罕见", "稀有"};
    // 6 种组队构成：MIX_LABELS 与原 Web 报告明细的 mix_label 文案一致（光辉/完好/无瑕 + ×数量，垃圾位标「（垃圾）」）；
    // TEAM_LABELS 为原 UI 下拉的 6 种组队文案。
    static const char* MIX_LABELS[6] = {"光辉 ×4", "光辉 ×2 + 完好 ×2", "光辉 ×2 + 完好（垃圾） ×2", "无瑕 ×4", "完好 ×4", "完好 ×2 + 完好（垃圾） ×2"};
    static const char* TEAM_LABELS[6] = {"4 光辉", "2 光辉 2 完整", "2 光辉 2 垃圾", "4 无瑕", "4 完整", "2 完整 2 垃圾"};
    const double dqs[4] = {0.50, 0.90, 0.95, 0.99};
    const int S = agg.S;
    // 行内 >0 桶之和（0 桶计数另行给出）
    auto sumRow = [&](const int* row) -> long long { long long t = 0; for (int v = 1; v < S; ++v) t += row[v]; return t; };
    // 最近秩法分位：total = zeroCount + Σ(row[1..])；total==0 输出 -1
    auto fillQ4 = [&](const int* row, long long zeroCount, int* out) {
      long long total = zeroCount + sumRow(row);
      if (total <= 0) { out[0] = out[1] = out[2] = out[3] = -1; return; }
      for (int k = 0; k < 4; ++k) {
        long long rank = (long long)ceil(dqs[k] * (double)total - 1e-9); if (rank < 1) rank = 1;
        if (zeroCount >= rank) { out[k] = 0; continue; }
        long long acc = zeroCount; int res = S - 1;
        for (int v = 1; v < S; ++v) { acc += row[v]; if (acc >= rank) { res = v; break; } }
        out[k] = res;
      }
    };

    // 目标部件集合 = 主目标部件 ∪ 副目标套装部件（对应 Python report 的 goal_item_ids）
    vector<char> goalItem(prep.nItems, 0);
    for (int i : prep.mainRequired) if (i >= 0 && i < prep.nItems) goalItem[i] = 1;
    for (int i = 0; i < prep.nItems; ++i) if (prep.sideGoalItems[i]) goalItem[i] = 1;

    // 1) 遗物使用：每条 (遗物, 目标稀有度) 一行；仅输出被使用过的行（与 Python 报告 rows 一致）
    r.relicUsage.clear();
    for (int ri = 0; ri < prep.nRelics; ++ri) {
      const RelicData& rel = period.relics[ri];
      for (int tr = 0; tr < 3; ++tr) {
        int a = ri * 3 + tr;
        int opens[4]; fillQ4(&agg.actionOpenH[(size_t)a * S], 0, opens); // action 行不记 0
        if (opens[0] < 0) continue; // 该 action 从未被使用：无记录
        RelicUsageQ rq;
        rq.action = a; rq.relic = ri; rq.targetRarity = tr;
        rq.relicName = rel.name;
        rq.targetRarityLabel = RARITY_LABELS[tr];
        int compId = cfg.team[tr]; if (compId < 0 || compId > 5) compId = 0;
        rq.mixLabel = MIX_LABELS[compId];
        rq.teamLabel = TEAM_LABELS[compId];
        // 该稀有度掉落池中属于目标/副目标套装的部件；若没有则退化到非垃圾部件（与 Python report 一致）
        for (int it : rel.drops[tr]) if (it >= 0 && it < prep.nItems && goalItem[it]) rq.targetItemNames.push_back(period.items[it].name);
        if (rq.targetItemNames.empty()) for (int it : rel.drops[tr]) if (it >= 0 && it < prep.nItems && !prep.junkItems[it]) rq.targetItemNames.push_back(period.items[it].name);
        int slots = prep.actionTargetSlots[a];
        for (int k = 0; k < 4; ++k) {
          rq.opens[k] = opens[k];
          rq.targetRelics[k] = opens[k] >= 0 ? opens[k] * slots : -1;
        }
        r.relicUsage.push_back(std::move(rq));
      }
    }

    // 2) 套装 / 部件（全部套装，含未获得的套装；0 桶计数 = trialCount - Σ）
    r.setDetails.clear();
    for (int s = 0; s < prep.nSets; ++s) {
      SetQ sq;
      sq.set = s; sq.name = period.sets[s].name;
      sq.isMain = prep.isMainSet[s] != 0;
      sq.isSideGoal = prep.sideGoalSet[s] != 0;
      sq.target = sq.isMain ? prep.mainTargets[s] : 0;
      { const int* row = &agg.setFinalH[(size_t)s * S]; fillQ4(row, agg.trialCount - sumRow(row), sq.finalSets); }
      for (const auto& part : period.sets[s].parts) {
        PartQ pq; pq.item = part.item;
        if (part.item >= 0 && part.item < prep.nItems) {
          pq.itemName = period.items[part.item].name;
          const int* row = &agg.itemInvH[(size_t)part.item * S];
          fillQ4(row, agg.trialCount - sumRow(row), pq.q);
        }
        sq.parts.push_back(std::move(pq));
      }
      r.setDetails.push_back(std::move(sq));
    }

    // 3) 全部物品库存分位（供“部件库存合计”/“副产物部件合计”使用）
    r.itemInventory.clear(); r.itemInventory.reserve(prep.nItems);
    for (int i = 0; i < prep.nItems; ++i) {
      PartQ pq; pq.item = i; pq.itemName = period.items[i].name;
      const int* row = &agg.itemInvH[(size_t)i * S];
      fillQ4(row, agg.trialCount - sumRow(row), pq.q);
      r.itemInventory.push_back(std::move(pq));
    }
  }

  ostringstream os;
  os.setf(ios::fixed); os << setprecision(1);
  os << "主目标成功率: " << (r.mainRate*100.0) << "%\n";
  os << "主目标 + 补齐成功率: " << (r.fullRate*100.0) << "%\n";
  os << "主目标完成轮数(条件): P50 " << r.mainP50 << " | P90 " << r.mainP90 << " | P95 " << r.mainP95 << " | P99 " << r.mainP99 << "\n";
  os << "总开箱轮数: P50 " << r.roundsP50 << " | P90 " << r.roundsP90 << " | P95 " << r.roundsP95 << " | P99 " << r.roundsP99 << "\n";
  os << "目标遗物消耗(全队): P50 " << r.relicsP50 << " | P90 " << r.relicsP90 << " | P95 " << r.relicsP95 << " | P99 " << r.relicsP99 << "\n";
  os << "停止原因: ";
  for (size_t i=0;i<r.stops.size();++i) { if (i) os << " | "; os << r.stops[i].first << " " << setprecision(1) << (r.stops[i].second*100.0) << "%"; }
  os << "\n";
  r.summaryText = os.str();
  return r;
}

std::vector<PeriodData> buildPeriods() { return makePeriods(); }
std::vector<ScenarioData> buildScenarios(const std::vector<PeriodData>&) { return makeScenarios({}); }
