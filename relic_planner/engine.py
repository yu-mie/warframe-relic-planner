"""核心模拟引擎：有界递归的蒙特卡洛 trial、聚合与多进程调度。"""

from __future__ import annotations

import bisect
import math
import multiprocessing
import os
import random
import time
from typing import Any

from .config import config_hash, normalize_config, rounds_cap, validate_config
from .probability import RARITY_KEYS, composition_slots, relic_slot_probabilities
from .texts import STOP_REASONS

MASK64 = (1 << 64) - 1


class ConfigValidationError(ValueError):
    """配置校验失败时抛出，携带结构化错误列表。"""

    def __init__(self, errors: list[dict[str, str]]):
        self.errors = errors
        super().__init__("; ".join(f"{e.get('path', '')}: {e.get('message', '')}" for e in errors))


class Prepared:
    """校验后的不可变模拟准备数据（可被 pickle 传到子进程）。"""


def prepare_config(cfg: dict[str, Any]) -> Prepared:
    """把校验后的配置转换为高效的可执行形式。"""
    items = cfg["items"]
    item_ids = [it["id"] for it in items]
    item_names = [it.get("name", it["id"]) for it in items]
    junk_items = tuple(bool(it.get("junk")) for it in items)
    junk_scores = tuple(float(it.get("junk_score", -1)) if junk_items[i] else 0.0 for i, it in enumerate(items))
    item_index = {iid: i for i, iid in enumerate(item_ids)}
    n_items = len(item_ids)

    sets = cfg["sets"]
    set_ids = [st["id"] for st in sets]
    set_names = [st.get("name", st["id"]) for st in sets]
    set_index = {sid: i for i, sid in enumerate(set_ids)}
    n_sets = len(set_ids)

    goals = cfg.get("goals", {})
    main_indices = tuple(i for i, sid in enumerate(set_ids) if sid in goals)
    side_indices = tuple(i for i, sid in enumerate(set_ids) if sid not in goals)
    main_targets = [int(goals.get(sid, 0)) for sid in set_ids]
    side_priority: dict[int, int] = {}
    for sid, pri in (cfg["backfill"].get("priorities") or {}).items():
        if sid in set_index and sid not in goals:
            side_priority[set_index[sid]] = int(pri)
    # 指定副目标：无数量限制；出现时优先选择，候选排序也优先。
    side_goal_indices = tuple(set_index[sid] for sid in (cfg.get("side_goals") or []) if sid in set_index and sid not in goals)
    for si in side_goal_indices:
        side_priority[si] = max(side_priority.get(si, 0), 1000)

    set_parts: list[tuple[tuple[int, int], ...]] = []
    for st in sets:
        set_parts.append(tuple((item_index[p["item"]], int(p["need"])) for p in st["parts"]))
    junk_sets = tuple(bool(parts) and all(junk_items[ii] for ii, _need in parts) for parts in set_parts)

    item_sets_tmp: list[list[int]] = [[] for _ in range(n_items)]
    item_side_tmp: list[list[tuple[int, int]]] = [[] for _ in range(n_items)]
    side_set = set(side_indices)
    for si, parts in enumerate(set_parts):
        for ii, need in parts:
            item_sets_tmp[ii].append(si)
            if si in side_set:
                item_side_tmp[ii].append((si, need))
    item_sets = tuple(tuple(x) for x in item_sets_tmp)
    item_side_sets = tuple(tuple(x) for x in item_side_tmp)
    side_goal_set = frozenset(side_goal_indices)
    side_goal_items = tuple(any(si in side_goal_set for si, _need in item_side_sets[ii]) for ii in range(n_items))

    main_req = [0] * n_items
    for si in main_indices:
        t = main_targets[si]
        for ii, need in set_parts[si]:
            req = t * need
            if req > main_req[ii]:
                main_req[ii] = req
    main_required_items = tuple(i for i, v in enumerate(main_req) if v > 0)

    relics = cfg["relics"]
    n_relics = len(relics)
    n_actions = n_relics * len(RARITY_KEYS)
    rarity_index = {r: i for i, r in enumerate(RARITY_KEYS)}
    relic_ids = [r["id"] for r in relics]
    relic_names = [r.get("name", r["id"]) for r in relics]
    profiles = cfg["refinement_profiles"]
    team_map = cfg["team"]
    comp_slots_by_rarity = {rar: composition_slots(team_map[rar]) for rar in RARITY_KEYS}
    target_slots_by_rarity = {rar: sum(1 for _ref, junk in comp_slots_by_rarity[rar] if not junk) for rar in RARITY_KEYS}
    action_relic: list[int] = []
    action_rarity: list[str] = []
    action_slot_cdfs: list[tuple[tuple[float, ...], ...]] = []
    action_slot_items: list[tuple[tuple[int, ...], ...]] = []
    action_item_pairs: list[tuple[tuple[int, float], ...]] = []
    action_target_slots: list[int] = []
    item_actions_tmp: list[list[int]] = [[] for _ in range(n_items)]
    p_item_max = [0.0] * n_items
    for ri, relic in enumerate(relics):
        rarity_of_item: dict[int, str] = {}
        drops = relic.get("drops") or {}
        for rarity in RARITY_KEYS:
            for item_id in drops.get(rarity) or []:
                ii = item_index.get(item_id)
                if ii is not None:
                    rarity_of_item[ii] = rarity
        for target_rarity in RARITY_KEYS:
            action_idx = ri * len(RARITY_KEYS) + rarity_index[target_rarity]
            action_relic.append(ri)
            action_rarity.append(target_rarity)
            cdfs: list[tuple[float, ...]] = []
            its: list[tuple[int, ...]] = []
            fail = [1.0] * n_items
            for ref, _junk in comp_slots_by_rarity[target_rarity]:
                prof = profiles[ref]["rarities"]
                dist = relic_slot_probabilities(relic, prof)
                pairs = sorted((item_index[k], float(p)) for k, p in dist.items() if p > 0.0)
                cdf: list[float] = []
                arr: list[int] = []
                acc = 0.0
                for ii, p in pairs:
                    acc += p
                    cdf.append(acc)
                    arr.append(ii)
                    fail[ii] *= (1.0 - p)
                if cdf:
                    cdf[-1] = 1.0
                cdfs.append(tuple(cdf))
                its.append(tuple(arr))
            pairs_out: list[tuple[int, float]] = []
            for ii in range(n_items):
                if fail[ii] < 1.0:
                    pairs_out.append((ii, 1.0 - fail[ii]))
            action_item_pairs.append(tuple(pairs_out))
            action_target_slots.append(int(target_slots_by_rarity[target_rarity]))
            action_slot_cdfs.append(tuple(cdfs))
            action_slot_items.append(tuple(its))
            for ii, own_rarity in rarity_of_item.items():
                if own_rarity == target_rarity:
                    p = 1.0 - fail[ii]
                    if p > 0.0:
                        item_actions_tmp[ii].append(action_idx)
                        if p > p_item_max[ii]:
                            p_item_max[ii] = p
    p_item = tuple(p_item_max)
    item_actions = tuple(tuple(x) for x in item_actions_tmp)
    bf = cfg["backfill"]
    sim = cfg["simulation"]
    prep = Prepared()
    prep.n_items = n_items
    prep.n_sets = n_sets
    prep.item_ids = item_ids
    prep.item_names = item_names
    prep.junk_items = junk_items
    prep.junk_scores = junk_scores
    prep.junk_sets = junk_sets
    prep.set_ids = set_ids
    prep.set_names = set_names
    prep.set_parts = tuple(set_parts)
    prep.item_sets = item_sets
    prep.item_side_sets = item_side_sets
    prep.main_indices = main_indices
    prep.side_indices = side_indices
    prep.main_targets = tuple(main_targets)
    prep.side_priority = side_priority
    prep.side_goal_indices = side_goal_indices
    prep.side_goal_set = side_goal_set
    prep.side_goal_items = side_goal_items
    prep.main_req = tuple(main_req)
    prep.main_required_items = main_required_items
    prep.p_item = p_item
    prep.n_relics = n_relics
    prep.n_actions = n_actions
    prep.relic_ids = relic_ids
    prep.relic_names = relic_names
    prep.action_relic = tuple(action_relic)
    prep.action_rarity = tuple(action_rarity)
    prep.action_slot_cdfs = tuple(action_slot_cdfs)
    prep.action_slot_items = tuple(action_slot_items)
    prep.action_item_pairs = tuple(action_item_pairs)
    prep.action_target_slots = tuple(action_target_slots)
    prep.target_slots_by_rarity = target_slots_by_rarity
    prep.item_actions = item_actions
    prep.budget_rounds = rounds_cap(cfg)
    prep.backfill_enabled = bool(bf.get("enabled", True))
    prep.max_depth = int(bf.get("max_depth", 0))
    prep.max_sets_per_set = int(bf.get("max_sets_per_set", 0))
    prep.min_existing_parts = int(bf.get("min_existing_parts", 0))
    prep.max_missing_parts = int(bf.get("max_missing_parts", 99))
    prep.max_budget_ratio = float(bf.get("max_budget_ratio", 1.0))
    prep.allow_new_candidates = bool(bf.get("allow_new_candidates", False))
    prep.trials = int(sim.get("trials", 20000))
    return prep


def derive_trial_seed(base_seed: int, index: int) -> int:
    """由基础种子和 trial 序号派生独立子种子（splitmix64，跨进程可复现）。"""
    z = ((int(base_seed) & MASK64) ^ (((int(index) + 1) * 0x9E3779B97F4A7C15) & MASK64)) & MASK64
    z = ((z ^ (z >> 30)) * 0xBF58476D1CE4E5B9) & MASK64
    z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & MASK64
    return (z ^ (z >> 31)) & MASK64


def _compute_side_missing(prep: Prepared, inv: list[int], set_counts: list[int]) -> list[int]:
    arr = [0] * prep.n_sets
    parts_all = prep.set_parts
    for s in prep.side_indices:
        tgt = set_counts[s] + 1
        tot = 0
        for p, need in parts_all[s]:
            miss = tgt * need - inv[p]
            if miss > 0:
                tot += miss
        arr[s] = tot
    return arr


def _choose_action(prep: Prepared, inv: list[int], req: list[int] | tuple[int, ...], req_items: tuple[int, ...]) -> int:
    """按当前缺口为本轮自动选择 (遗物, 目标稀有度) 动作。

    动作使用用户为“目标稀有度”配置的组队构成（common/uncommon/rare 各自的 4 人精炼组合）。
    只看至少包含一个当前所需部件、且目标稀有度等于该部件在该遗物中稀有度的动作；
    用 Σ 出现概率 × 剩余缺口 作为期望进度评分，平局取配置顺序。返回动作索引；无候选时返回 -1。
    """
    cand: list[int] = []
    seen: set[int] = set()
    for ii in req_items:
        if inv[ii] < req[ii]:
            for a in prep.item_actions[ii]:
                if a not in seen:
                    seen.add(a)
                    cand.append(a)
    if not cand:
        return -1
    best_a = -1
    best_ev = -1.0
    pairs_all = prep.action_item_pairs
    for a in cand:
        ev = 0.0
        for ii, p in pairs_all[a]:
            d = req[ii] - inv[ii]
            if d > 0:
                ev += p * d
        if ev > best_ev:
            best_ev = ev
            best_a = a
    return best_a

def _score_item(prep: Prepared, inv: list[int], set_counts: list[int], req: list[int] | tuple[int, ...], side_missing: list[int], i: int) -> float:
    """单个奖励的贪心评分：激活目标所需 > 可补齐副产物缺口 > 接近成套 > 其他。"""
    r = req[i]
    if r > 0 and inv[i] < r:
        return 3000000 + (r - inv[i]) * 1000
    if prep.junk_items[i]:
        # 填充物（永久出库物品 -1；Forma 蓝图 -2）：只要还有其它奖励，就绝不选择
        return prep.junk_scores[i]
    best = 0
    for s, need in prep.item_side_sets[i]:
        if inv[i] < (set_counts[s] + 1) * need:
            missing = side_missing[s]
            if missing > 400:
                missing = 400
            val = 1000000 + prep.side_priority.get(s, 0) * 1000 + (400 - missing)
            if val > best:
                best = val
    if best == 0 and prep.side_goal_items[i]:
        # 指定副目标已经拥有足够下一套的部件：不要再把它当普通垃圾奖励顺手捡，避免越堆越多。
        # 仍高于 junk(-1)，所以只有全是 junk 时才优先于 Forma 蓝图。
        return -0.5
    return best


def _apply_item(prep: Prepared, inv: list[int], set_counts: list[int], i: int) -> bool:
    """把 1 个物品加入库存并更新相关套装的当前成套数；返回是否有套装计数变化。"""
    inv[i] += 1
    changed = False
    parts_all = prep.set_parts
    for s in prep.item_sets[i]:
        cval = 1 << 30
        for p, need in parts_all[s]:
            q = inv[p] // need
            if q < cval:
                cval = q
        if cval != set_counts[s]:
            set_counts[s] = cval
            changed = True
    return changed


def choose_and_apply(prep: Prepared, inv: list[int], set_counts: list[int], opts: tuple[int, int, int, int], req: list[int] | tuple[int, int, int, int] | tuple[int, ...], side_missing: list[int]):
    """从 4 份奖励中选择 1 份进入库存并应用（每人只能从 4 份奖励中选 1 份）。

    返回 (picked_items, new_side_missing)；picked_items 恒为 1 元组。
    """
    best = 0
    best_sc = -1e300
    for k in range(4):
        sc = _score_item(prep, inv, set_counts, req, side_missing, opts[k])
        if sc > best_sc:
            best_sc = sc
            best = k
    i = opts[best]
    changed = _apply_item(prep, inv, set_counts, i)
    if changed:
        side_missing = _compute_side_missing(prep, inv, set_counts)
    return (i,), side_missing

def scan_candidates(prep: Prepared, inv: list[int], set_counts: list[int], rounds_left: int, completed_by_set: list[int], queued_sets: set[int], only_set: int | None = None):
    """扫描副产物套装，返回 (候选队列, 是否因补齐上限被拦截)。候选元素为 (-priority, missing, set_idx, target)。"""
    cands: list[tuple[int, int, int, int]] = []
    capped = False
    parts_all = prep.set_parts
    p_item = prep.p_item
    for s in prep.side_indices:
        if only_set is not None and s != only_set:
            continue
        if s in queued_sets or prep.junk_sets[s]:
            continue
        S = set_counts[s]
        target = S + 1
        existing = 0
        missing_total = 0
        est = 0.0
        feasible = True
        for p, need in parts_all[s]:
            extra = inv[p] - S * need
            if extra > 0:
                existing += need if extra >= need else extra
            miss = target * need - inv[p]
            if miss > 0:
                missing_total += miss
                prob = p_item[p]
                if prob <= 0.0:
                    feasible = False
                    break
                est += miss / prob
        if not feasible or missing_total <= 0:
            continue
        if existing < prep.min_existing_parts or missing_total > prep.max_missing_parts:
            continue
        if est > rounds_left or est > prep.max_budget_ratio * rounds_left:
            continue
        if completed_by_set[s] >= prep.max_sets_per_set:
            capped = True
            continue
        pri = prep.side_priority.get(s, 0)
        if s in prep.side_goal_set:
            # 副目标之间：优先当前已完成套数最少（最落后、最不平衡）的；再按缺口数。
            pri += max(0, 1000 - min(S, 1000))
            # 同一完成度下，优先最难/最稀缺的瓶颈（est 越大越靠前）
            pri += min(2000, int(round(est * 10)))
        cands.append((-pri, missing_total, s, target))
    cands.sort()
    return cands, capped


def simulate_trial(prep: Prepared, seed: int):
    """完整跑一次有界递归 trial，返回紧凑的结果元组。

    元组字段：rounds, main_ok, full_ok, main_round, full_round, stop, triggers, depth,
             final_set_counts, final_inv, side_trig, side_comp, leftover, leftover_total, action_opens。
    action_opens[i] 表示该 trial 中第 i 个遗物被选择开箱的轮数（每轮 4 名玩家各消耗 1 个）。
    """
    B = prep.budget_rounds
    n_items = prep.n_items
    n_sets = prep.n_sets
    n_actions = prep.n_actions
    rng = random.Random(seed)
    inv = [0] * n_items
    set_counts = [0] * n_sets
    rounds = 0
    action_opens = [0] * n_actions

    # 主目标是否在概率上可达（配置层面不可达时立即停止，0 轮）
    main_possible = True
    for i in prep.main_required_items:
        if prep.p_item[i] <= 0.0:
            main_possible = False
            break
    zero_sets = tuple(0 for _ in range(n_sets))
    zero_items = tuple(0 for _ in range(n_items))
    zero_actions = tuple(0 for _ in range(n_actions))
    if not main_possible:
        return (0, False, False, -1, -1, "no_feasible_relic", 0, 0, zero_sets, zero_items, zero_sets, zero_sets, zero_items, 0, zero_actions)

    _br = bisect.bisect_right
    _rand = rng.random
    main_req = prep.main_req
    set_parts = prep.set_parts
    main_indices = prep.main_indices
    main_targets = prep.main_targets
    main_required_items = prep.main_required_items
    action_slot_cdfs = prep.action_slot_cdfs
    action_slot_items = prep.action_slot_items

    main_done = True
    for s in main_indices:
        if main_targets[s] > 0:
            main_done = False
            break
    main_round = 0 if main_done else -1
    side_missing = _compute_side_missing(prep, inv, set_counts)

    # ---------- 深度 0：主目标阶段 ----------
    no_feasible = False
    while not main_done and rounds < B:
        a = _choose_action(prep, inv, main_req, main_required_items)
        if a < 0:
            no_feasible = True
            break
        rounds += 1
        action_opens[a] += 1
        cdfs = action_slot_cdfs[a]
        its = action_slot_items[a]
        rc = _rand(); o0 = its[0][_br(cdfs[0], rc)]
        rc = _rand(); o1 = its[1][_br(cdfs[1], rc)]
        rc = _rand(); o2 = its[2][_br(cdfs[2], rc)]
        rc = _rand(); o3 = its[3][_br(cdfs[3], rc)]
        picked, side_missing = choose_and_apply(prep, inv, set_counts, (o0, o1, o2, o3), main_req, side_missing)
        md = True
        for s in main_indices:
            if set_counts[s] < main_targets[s]:
                md = False
                break
        if md:
            main_done = True
            main_round = rounds

    if not main_done:
        used = [0] * n_items
        for s in range(n_sets):
            c = set_counts[s]
            if c:
                for p, need in set_parts[s]:
                    u = c * need
                    if u > used[p]:
                        used[p] = u
        leftover = tuple(inv[i] - used[i] for i in range(n_items))
        stop_code = "no_feasible_relic" if no_feasible else "budget_exhausted"
        return (rounds, False, False, -1, -1, stop_code, 0, 0, tuple(set_counts), tuple(inv), zero_sets, zero_sets, leftover, sum(leftover), tuple(action_opens))

    side_trig = [0] * n_sets
    side_comp = [0] * n_sets
    depth = 0
    triggers = 0
    stop = "goal_complete"
    full_ok = True

    # ---------- 副产物补齐阶段（有界递归） ----------
    can_backfill = (
        prep.backfill_enabled
        and prep.max_depth > 0
        and prep.max_sets_per_set > 0
        and len(prep.side_indices) > 0
    )
    if can_backfill:
        queue: list[tuple[int, int, int, int]] = []
        queued_sets: set[int] = set()
        capped_seen = False
        cands, capped = scan_candidates(prep, inv, set_counts, B - rounds, side_comp, queued_sets)
        if cands:
            queue.extend(cands)
            for c in cands:
                queued_sets.add(c[2])
        if capped:
            capped_seen = True

        budget_stop = False
        while queue and depth < prep.max_depth and rounds < B:
            neg_pri, miss, s, target = queue.pop(0)
            queued_sets.discard(s)
            depth += 1
            triggers += 1
            side_trig[s] += 1
            req = [0] * n_items
            req_items_list = []
            for p, need in set_parts[s]:
                req[p] = target * need
                req_items_list.append(p)
            req_items = tuple(req_items_list)
            reached = set_counts[s] >= target
            while not reached and rounds < B:
                a = _choose_action(prep, inv, req, req_items)
                if a < 0:
                    break
                rounds += 1
                action_opens[a] += 1
                cdfs = action_slot_cdfs[a]
                its = action_slot_items[a]
                rr = _rand(); o0 = its[0][_br(cdfs[0], rr)]
                rr = _rand(); o1 = its[1][_br(cdfs[1], rr)]
                rr = _rand(); o2 = its[2][_br(cdfs[2], rr)]
                rr = _rand(); o3 = its[3][_br(cdfs[3], rr)]
                picked, side_missing = choose_and_apply(prep, inv, set_counts, (o0, o1, o2, o3), req, side_missing)
                if set_counts[s] >= target:
                    reached = True
            if not reached:
                budget_stop = True
                break
            side_comp[s] += 1
            if depth < prep.max_depth:
                if prep.allow_new_candidates:
                    new_cands, capped = scan_candidates(prep, inv, set_counts, B - rounds, side_comp, queued_sets)
                elif side_comp[s] < prep.max_sets_per_set:
                    # 每套装补齐上限：即使不允许“新候选”，同一套装仍可继续追下一套（直到达到上限）。
                    new_cands, capped = scan_candidates(prep, inv, set_counts, B - rounds, side_comp, queued_sets, only_set=s)
                else:
                    new_cands, capped = [], False
                if new_cands:
                    queue.extend(new_cands)
                    queue.sort()
                    for c in new_cands:
                        queued_sets.add(c[2])
                if capped:
                    capped_seen = True

        if budget_stop:
            stop = "budget_exhausted"
            full_ok = False
        elif queue:
            if depth >= prep.max_depth:
                stop = "depth_limit"
            else:
                stop = "budget_exhausted"
            full_ok = False
        else:
            if capped_seen:
                stop = "backfill_limit"
            else:
                stop = "goal_complete"
            full_ok = True

    full_round = rounds if full_ok else -1

    # 剩余零碎：物品库存减去被各套装完成套数占用的最大数量
    used = [0] * n_items
    for s in range(n_sets):
        c = set_counts[s]
        if c:
            for p, need in set_parts[s]:
                u = c * need
                if u > used[p]:
                    used[p] = u
    leftover = tuple(inv[i] - used[i] for i in range(n_items))
    return (rounds, True, full_ok, main_round, full_round, stop, triggers, depth, tuple(set_counts), tuple(inv), tuple(side_trig), tuple(side_comp), leftover, sum(leftover), tuple(action_opens))

class Aggregator:
    """trial 结果直方图聚合器：可合并、可 pickle，不保存 10 万条原始记录。"""

    def __init__(self, prep: Prepared):
        self.B = int(prep.budget_rounds)
        self.max_depth = int(prep.max_depth)
        self.n_sets = int(prep.n_sets)
        self.n_items = int(prep.n_items)
        self.n_actions = int(prep.n_actions)
        self.side_indices = tuple(prep.side_indices)
        self.n_side = len(self.side_indices)
        self.n = 0
        self.main_success = 0
        self.full_success = 0
        B = self.B
        self.main_time_hist = [0] * (B + 2)
        self.main_time_succ_hist = [0] * (B + 1)
        self.full_time_hist = [0] * (B + 2)
        self.full_time_succ_hist = [0] * (B + 1)
        self.rounds_hist = [0] * (B + 1)
        self.stop_counts: dict[str, int] = {}
        self.trigger_hist = [0] * (self.max_depth + 1)
        self.depth_hist = [0] * (self.max_depth + 1)
        self.set_final_hists: list[dict[int, int]] = [{} for _ in range(self.n_sets)]
        self.item_inv_hists: list[dict[int, int]] = [{} for _ in range(self.n_items)]
        self.leftover_hists: list[dict[int, int]] = [{} for _ in range(self.n_items)]
        self.leftover_total_hist: dict[int, int] = {}
        self.side_triggered_total = [0] * self.n_side
        self.side_completed_total = [0] * self.n_side
        self.side_triggered_trials = [0] * self.n_side
        self.side_main_plus_success = [0] * self.n_side
        self.action_open_hists: list[dict[int, int]] = [{} for _ in range(self.n_actions)]
        self.action_target_slots = tuple(prep.action_target_slots)
        self.target_relic_hist = [0] * (4 * B + 2)

    def add(self, rec) -> None:
        (rounds, main_ok, full_ok, main_round, full_round, stop, triggers, depth,
         final_sets, inv, strig, scomp, leftover, leftover_total, action_opens) = rec
        self.n += 1
        B = self.B
        if main_ok:
            self.main_success += 1
            self.main_time_succ_hist[main_round] += 1
            self.main_time_hist[main_round] += 1
        else:
            self.main_time_hist[B + 1] += 1
        if full_ok:
            self.full_success += 1
            self.full_time_succ_hist[full_round] += 1
            self.full_time_hist[full_round] += 1
        else:
            self.full_time_hist[B + 1] += 1
        self.rounds_hist[rounds] += 1
        self.stop_counts[stop] = self.stop_counts.get(stop, 0) + 1
        self.trigger_hist[triggers] += 1
        self.depth_hist[depth] += 1
        for s in range(self.n_sets):
            v = final_sets[s]
            h = self.set_final_hists[s]
            h[v] = h.get(v, 0) + 1
        for i in range(self.n_items):
            v = inv[i]
            h = self.item_inv_hists[i]
            h[v] = h.get(v, 0) + 1
            lv = leftover[i]
            lh = self.leftover_hists[i]
            lh[lv] = lh.get(lv, 0) + 1
        self.leftover_total_hist[leftover_total] = self.leftover_total_hist.get(leftover_total, 0) + 1
        target_relics = 0
        for a in range(self.n_actions):
            v = action_opens[a]
            if v:
                h = self.action_open_hists[a]
                h[v] = h.get(v, 0) + 1
                target_relics += v * self.action_target_slots[a]
        self.target_relic_hist[target_relics] += 1
        for pos, s in enumerate(self.side_indices):
            st = strig[s]
            sc = scomp[s]
            if st:
                self.side_triggered_total[pos] += st
                self.side_triggered_trials[pos] += 1
            if sc:
                self.side_completed_total[pos] += sc
            # 必须真的触发过该套装（st > 0）才算“主目标 + 该套装成功”；
            # 未触发时 st == sc == 0 不能算成功，否则未触发的套装会错误显示 100%。
            if main_ok and st > 0 and st == sc:
                self.side_main_plus_success[pos] += 1

    def merge(self, other: "Aggregator") -> None:
        self.n += other.n
        self.main_success += other.main_success
        self.full_success += other.full_success
        for dst, src in (
            (self.main_time_hist, other.main_time_hist),
            (self.main_time_succ_hist, other.main_time_succ_hist),
            (self.full_time_hist, other.full_time_hist),
            (self.full_time_succ_hist, other.full_time_succ_hist),
            (self.rounds_hist, other.rounds_hist),
            (self.target_relic_hist, other.target_relic_hist),
            (self.trigger_hist, other.trigger_hist),
            (self.depth_hist, other.depth_hist),
            (self.side_triggered_total, other.side_triggered_total),
            (self.side_completed_total, other.side_completed_total),
            (self.side_triggered_trials, other.side_triggered_trials),
            (self.side_main_plus_success, other.side_main_plus_success),
        ):
            for i, c in enumerate(src):
                if c:
                    dst[i] += c
        for k, c in other.stop_counts.items():
            self.stop_counts[k] = self.stop_counts.get(k, 0) + c
        self._merge_dict_list(self.set_final_hists, other.set_final_hists)
        self._merge_dict_list(self.item_inv_hists, other.item_inv_hists)
        self._merge_dict_list(self.leftover_hists, other.leftover_hists)
        self._merge_dict_list(self.action_open_hists, other.action_open_hists)
        for k, c in other.leftover_total_hist.items():
            self.leftover_total_hist[k] = self.leftover_total_hist.get(k, 0) + c

    @staticmethod
    def _merge_dict_list(dst_list: list[dict[int, int]], src_list: list[dict[int, int]]) -> None:
        for dst, src in zip(dst_list, src_list):
            for k, c in src.items():
                dst[k] = dst.get(k, 0) + c


_WORKER_STATE: tuple[Prepared, int] | None = None


def _init_worker(prep: Prepared, base_seed: int) -> None:
    global _WORKER_STATE
    _WORKER_STATE = (prep, base_seed)


def _run_sequential(prep: Prepared, base_seed: int, start: int, count: int) -> Aggregator:
    agg = Aggregator(prep)
    for idx in range(start, start + count):
        agg.add(simulate_trial(prep, derive_trial_seed(base_seed, idx)))
    return agg


def _worker_run_chunk(chunk: tuple[int, int]) -> Aggregator:
    assert _WORKER_STATE is not None
    prep, base_seed = _WORKER_STATE
    start, count = chunk
    return _run_sequential(prep, base_seed, start, count)


DEFAULT_SEED = 20261223


def _resolve_workers(cfg: dict[str, Any], override: int | None = None) -> int:
    trials = int(cfg["simulation"]["trials"])
    if override is None:
        requested = os.cpu_count() or 1
    else:
        requested = int(override)
        if requested <= 0:
            requested = os.cpu_count() or 1
    if trials < 1000:
        return 1
    # 默认不设固定上限：使用本机全部逻辑核心，只受 trial 数约束。
    return max(1, min(requested, trials))


def run_simulation(config: dict[str, Any], trials: int | None = None, seed: int | None = None, workers: int | None = None) -> dict[str, Any]:
    """校验配置 → 并行/串行跑 trial → 生成完整报告字典。

    seed 与 workers 不再属于用户配置项：默认使用固定种子保证可复现、并行度按 CPU 自动；
    仅测试 / 高级调用可通过参数覆盖。
    """
    import copy as _copy
    raw = _copy.deepcopy(config) if isinstance(config, dict) else config
    if trials is not None and isinstance(raw, dict):
        if isinstance(raw.get("simulation"), dict):
            raw["simulation"]["trials"] = trials
        else:
            raw["simulation"] = {"trials": trials}
    val = validate_config(raw)
    if not val["ok"]:
        raise ConfigValidationError(val["errors"])
    cfg = val["config"]
    warnings = list(val.get("warnings", []))
    prep = prepare_config(cfg)
    base_seed = int(DEFAULT_SEED if seed is None else seed)
    sim_trials = int(cfg["simulation"]["trials"])
    worker_count = _resolve_workers(cfg, workers)

    t0 = time.perf_counter()
    if worker_count <= 1:
        agg = _run_sequential(prep, base_seed, 0, sim_trials)
    else:
        target_chunks = max(worker_count, min(worker_count * 8, sim_trials))
        size = max(1, math.ceil(sim_trials / target_chunks))
        chunks = [(i, min(size, sim_trials - i)) for i in range(0, sim_trials, size)]
        agg = Aggregator(prep)
        ctx = multiprocessing.get_context("spawn")
        with ctx.Pool(processes=worker_count, initializer=_init_worker, initargs=(prep, base_seed)) as pool:
            for part in pool.imap_unordered(_worker_run_chunk, chunks, chunksize=1):
                agg.merge(part)
    elapsed = time.perf_counter() - t0

    from .stats import build_report
    report = build_report(cfg, agg, elapsed_seconds=elapsed, workers_used=worker_count, warnings=warnings, seed=base_seed)
    return report

def run_trials_collect(config: dict[str, Any], trials: int, seed: int = 12345) -> list[tuple]:
    """测试辅助：串行跑指定次数并返回每个 trial 的原始结果元组。"""
    val = validate_config(config)
    if not val["ok"]:
        raise ConfigValidationError(val["errors"])
    cfg = val["config"]
    prep = prepare_config(cfg)
    out: list[tuple] = []
    for idx in range(trials):
        out.append(simulate_trial(prep, derive_trial_seed(seed, idx)))
    return out

