"""直方图统计、分位数与报告组装。"""

from __future__ import annotations

import hashlib
import json
import math
from datetime import datetime, timezone
from typing import Any

from . import ENGINE_VERSION, SCHEMA_VERSION
from .config import config_hash
from .probability import RARITY_KEYS, RARITY_LABELS, TEAM_COMPOSITION_BY_ID, composition_slots
from .texts import EXPLANATION_ORDER, EXPLANATIONS, STOP_REASONS

DEFAULT_QUANTILES = (0.5, 0.9, 0.95, 0.99)


def _pairs(hist: Any) -> list[tuple[int, int]]:
    if isinstance(hist, dict):
        return sorted((int(k), int(v)) for k, v in hist.items() if v)
    return [(i, int(c)) for i, c in enumerate(hist) if c]


def hist_total(hist: Any) -> int:
    return sum(c for _, c in _pairs(hist))


def hist_mean(hist: Any) -> float | None:
    """内部辅助（可选价格模块使用）；报告主体不展示平均。"""
    pairs = _pairs(hist)
    n = sum(c for _, c in pairs)
    if n == 0:
        return None
    return sum(v * c for v, c in pairs) / n


def hist_quantile(hist: Any, q: float) -> int | None:
    """最近秩法（nearest-rank）：返回最小的 x，使 P(X ≤ x) ≥ q。"""
    pairs = _pairs(hist)
    n = sum(c for _, c in pairs)
    if n == 0:
        return None
    rank = math.ceil(q * n - 1e-9)
    if rank < 1:
        rank = 1
    acc = 0
    for value, c in pairs:
        acc += c
        if acc >= rank:
            return value
    return pairs[-1][0]


def _qkey(q: float) -> str:
    s = f"{q * 100:.4f}".rstrip("0").rstrip(".")
    return "p" + s


def dist_stats(hist: Any, qs: tuple[float, ...] | list[float] = DEFAULT_QUANTILES) -> dict[str, Any]:
    """返回各分位数（P50 / P90 / P95 / P99 等）；空样本返回全 None。"""
    pairs = _pairs(hist)
    n = sum(c for _, c in pairs)
    out: dict[str, Any] = {_qkey(q): None for q in qs}
    if n == 0:
        return out
    for q in qs:
        out[_qkey(q)] = hist_quantile(hist, q)
    return out


def _scaled_stats(hist: Any, factor: int, qs: list[float]) -> dict[str, Any]:
    st = dist_stats(hist, qs)
    for k, v in list(st.items()):
        if v is not None:
            st[k] = v * factor
    return st


def _composition_mix_label(comp_id: Any, profiles: dict[str, Any]) -> str:
    if comp_id not in TEAM_COMPOSITION_BY_ID:
        return str(comp_id)
    counts: dict[tuple[str, bool], int] = {}
    order: list[tuple[str, bool]] = []
    for ref, junk in composition_slots(comp_id):
        key = (ref, junk)
        if key not in counts:
            counts[key] = 0
            order.append(key)
        counts[key] += 1
    parts = []
    for ref, junk in order:
        label = str(profiles.get(ref, {}).get("label", ref))
        if junk:
            label += "（垃圾）"
        parts.append(f"{label} ×{counts[(ref, junk)]}")
    return " + ".join(parts)


def _curve(succ_hist: list[int], n: int) -> list[float]:
    out: list[float] = []
    cum = 0
    for c in succ_hist:
        cum += c
        out.append(cum / n if n else 0.0)
    return out


def _completion_block(success_count: int, uncond_hist: list[int], cond_hist: list[int], n: int, B: int, qs: list[float]) -> dict[str, Any]:
    return {
        "success_count": success_count,
        "success_rate": success_count / n if n else 0.0,
        "fail_count": n - success_count,
        "unconditional": {
            "rule": "未完成 trial 记为 预算上限折算轮数+1（删失），不丢弃",
            "censored_value": B + 1,
            "censored_count": n - success_count,
            **dist_stats(uncond_hist, qs),
        },
        "conditional": {
            "rule": "仅统计成功完成的 trial",
            "sample_size": success_count,
            **dist_stats(cond_hist, qs),
        },
    }


def build_report(cfg: dict[str, Any], agg: Any, *, elapsed_seconds: float, workers_used: int, warnings: list[str], seed: int) -> dict[str, Any]:
    """把聚合直方图转换为完整的 JSON 报告（仅 P50 / P90 / P95 / P99，不含平均）。"""
    n = agg.n
    B = agg.B
    budget_relics = int((cfg.get("budget") or {}).get("value", 0))
    budget_relics_total = budget_relics * 4
    qs = sorted(set(DEFAULT_QUANTILES) | {float(q) for q in cfg["simulation"].get("quantiles", [])})
    main_success = agg.main_success
    full_success = agg.full_success
    main_rate = main_success / n if n else 0.0
    full_rate = full_success / n if n else 0.0

    main_curve = _curve(agg.main_time_succ_hist, n)
    full_curve = _curve(agg.full_time_succ_hist, n)

    completion = {
        "main": _completion_block(main_success, agg.main_time_hist, agg.main_time_succ_hist, n, B, qs),
        "full": _completion_block(full_success, agg.full_time_hist, agg.full_time_succ_hist, n, B, qs),
    }

    rounds_stats = dist_stats(agg.rounds_hist, qs)

    key_budgets: set[int] = {0, B}
    for block in (completion["main"]["conditional"], completion["full"]["conditional"]):
        for key, val in block.items():
            if key.startswith("p") and isinstance(val, int):
                if 0 <= val <= B:
                    key_budgets.add(val)
    key_points = [
        {"budget": b, "main_success_rate": main_curve[b], "full_success_rate": full_curve[b]}
        for b in sorted(key_budgets)
    ]

    summary = {
        "trials": n,
        "budget_relics": budget_relics,
        "budget_relics_total": budget_relics_total,
        "budget_rounds": B,
        "main_success_rate": main_rate,
        "full_success_rate": full_rate,
        "main_success_count": main_success,
        "full_success_count": full_success,
        "success_at_budget": {"budget_relics": budget_relics, "budget_relics_total": budget_relics_total, "budget_rounds": B, "main": main_rate, "full": full_rate},
        "rounds_stats": rounds_stats,
    }

    budget_curve = {"budgets": list(range(B + 1)), "main_success_rate": main_curve, "full_success_rate": full_curve, "key_points": key_points}

    stop_counts = agg.stop_counts
    stop_reasons = [
        {"code": code, "label": label, "count": int(stop_counts.get(code, 0)), "share": (stop_counts.get(code, 0) / n if n else 0.0)}
        for code, label in STOP_REASONS
    ]

    relics_by_id = {r["id"]: r for r in cfg["relics"]}
    profiles = cfg["refinement_profiles"]
    team_map = cfg.get("team") if isinstance(cfg.get("team"), dict) else {}
    mix_by_rarity = {
        rarity: _composition_mix_label(team_map.get(rarity), profiles)
        for rarity in RARITY_KEYS
    }
    target_slots_by_rarity = {}
    for rarity in RARITY_KEYS:
        cid = team_map.get(rarity)
        if cid in TEAM_COMPOSITION_BY_ID:
            target_slots_by_rarity[rarity] = sum(1 for _ref, junk in composition_slots(cid) if not junk)
        else:
            target_slots_by_rarity[rarity] = 4
    item_name_by_id = {it["id"]: it.get("name", it["id"]) for it in cfg["items"]}
    goal_set_ids = set(cfg.get("goals", {}).keys())
    side_goal_set_ids = set(cfg.get("side_goals", []) or [])
    target_set_ids = goal_set_ids | side_goal_set_ids
    goal_item_ids = {part["item"] for st in cfg["sets"] if st["id"] in target_set_ids for part in st["parts"]}
    junk_item_ids = {it["id"] for it in cfg["items"] if it.get("junk")}
    usage_rows = []
    for ri, relic in enumerate(cfg["relics"]):
        rid = relic["id"]
        for ri_rarity, rarity in enumerate(RARITY_KEYS):
            action_idx = ri * len(RARITY_KEYS) + ri_rarity
            hist = agg.action_open_hists[action_idx]
            if not hist:
                continue
            pool_ids = (relic.get("drops") or {}).get(rarity) or []
            target_ids = [iid for iid in pool_ids if iid in goal_item_ids]
            if not target_ids:
                target_ids = [iid for iid in pool_ids if iid not in junk_item_ids]
            target_items = [item_name_by_id.get(iid, iid) for iid in target_ids]
            usage_rows.append({
                "key": f"{rid}|{rarity}",
                "relic_id": rid,
                "relic_name": relic.get("name", rid),
                "target_rarity": rarity,
                "target_rarity_label": RARITY_LABELS.get(rarity, rarity),
                "target_items": target_items,
                "composition": team_map.get(rarity),
                "mix_label": mix_by_rarity.get(rarity, ""),
                "opens": dist_stats(hist, qs),
                "per_trial": _scaled_stats(hist, int(target_slots_by_rarity.get(rarity, 4)), qs),
            })
    junk_by_rarity = {}
    for rarity in RARITY_KEYS:
        cid = team_map.get(rarity)
        if cid in TEAM_COMPOSITION_BY_ID:
            junk_by_rarity[rarity] = sum(1 for _ref, junk in composition_slots(cid) if junk)
        else:
            junk_by_rarity[rarity] = 0
    relic_usage = {
        "rows": usage_rows,
        "composition": team_map,
        "mix_by_rarity": mix_by_rarity,
        "total": {"per_trial": dist_stats(agg.target_relic_hist, qs), "slots_per_round": 4, "target_slots_by_rarity": target_slots_by_rarity, "junk_slots_by_rarity": junk_by_rarity},
        "note": "每轮 4 名玩家开同一个遗物（遗物由软件按当前目标缺口自动选择），并按本轮目标奖励稀有度采用对应组队构成；使用量 = 该遗物被选择开箱轮数 × 该构成中的非垃圾位数。2 光辉 2 垃圾 / 2 完整 2 垃圾 的 2 个垃圾位不计入目标遗物消耗；合计行的 per_trial 是只计算目标遗物的总消耗。",
    }

    goals = cfg.get("goals", {})
    items = cfg["items"]
    items_by_id = {it["id"]: it for it in items}
    set_parts_by_id = {st["id"]: [(p["item"], int(p.get("need", 1))) for p in st["parts"]] for st in cfg["sets"]}
    set_rows = []
    for s, st in enumerate(cfg["sets"]):
        sid = st["id"]
        h = agg.set_final_hists[s]
        target = goals.get(sid)
        row: dict[str, Any] = {
            "id": sid,
            "name": st.get("name", sid),
            "is_main": sid in goals,
            "is_side_goal": sid in side_goal_set_ids,
            "target": target,
            "parts": [{"item_id": items_by_id[iid]["id"], "name": items_by_id[iid].get("name", iid), "need": int(need)} for iid, need in set_parts_by_id[sid]],
            "final_sets": dist_stats(h, qs),
            "distribution": [{"count": v, "trials": int(c), "share": c / n if n else 0.0} for v, c in sorted(h.items())],
        }
        if sid in goals:
            row["target_reached_rate"] = sum(c for v, c in h.items() if v >= target) / n if n else 0.0
        set_rows.append(row)

    side_ids = [st["id"] for st in cfg["sets"] if st["id"] not in goals]
    side_rows = []
    for pos, sid in enumerate(side_ids):
        trig_trials = agg.side_triggered_trials[pos]
        trig_layers = agg.side_triggered_total[pos]
        comp_layers = agg.side_completed_total[pos]
        side_rows.append({
            "set_id": sid,
            "set_name": next((st.get("name", sid) for st in cfg["sets"] if st["id"] == sid), sid),
            "trigger_rate": trig_trials / n if n else 0.0,
            "triggered_layers_total": int(trig_layers),
            "completed_layers_total": int(comp_layers),
            "layer_completion_rate": (comp_layers / trig_layers) if trig_layers else None,
            "main_plus_set_success_rate": agg.side_main_plus_success[pos] / n if n else 0.0,
        })

    triggered_trials = n - (agg.trigger_hist[0] if agg.trigger_hist else n)
    depth_distribution = [
        {"depth": d, "trials": int(c), "share": c / n if n else 0.0}
        for d, c in enumerate(agg.depth_hist) if c
    ]
    backfill = {
        "enabled": bool(cfg["backfill"].get("enabled", True)),
        "max_depth": int(cfg["backfill"].get("max_depth", 0)),
        "max_sets_per_set": int(cfg["backfill"].get("max_sets_per_set", 0)),
        "allow_new_candidates": bool(cfg["backfill"].get("allow_new_candidates", False)),
        "triggered_trials_rate": triggered_trials / n if n else 0.0,
        "trigger_stats": dist_stats(agg.trigger_hist, qs),
        "depth_distribution": depth_distribution,
        "side_sets": side_rows,
    }

    items = cfg["items"]
    inventory_items = []
    for i, it in enumerate(items):
        inventory_items.append({"item_id": it["id"], "name": it.get("name", it["id"]), **dist_stats(agg.item_inv_hists[i], qs)})
    leftover_items = []
    for i, it in enumerate(items):
        st = dist_stats(agg.leftover_hists[i], qs)
        leftover_items.append({"item_id": it["id"], "name": it.get("name", it["id"]), **st})
    leftover_total = dist_stats(agg.leftover_total_hist, qs)
    leftover = {
        "items": leftover_items,
        "total": leftover_total,
        "note": "剩余零碎 = 物品库存 − 各套装完成套数占用的最大部件数；共享部件按各套装占用较多者计算。",
    }

    pricing_cfg = cfg.get("pricing", {})
    pricing: dict[str, Any] = {"enabled": bool(pricing_cfg.get("enabled", False))}
    if pricing_cfg.get("enabled"):
        junk_price = float(pricing_cfg.get("junk_price", 0.0) or 0.0)
        total_avg_cost = 0.0
        for ri, relic in enumerate(cfg["relics"]):
            relic_price = float(relic.get("platinum", 0.0) or 0.0)
            for ri_rarity, rarity in enumerate(RARITY_KEYS):
                action_idx = ri * len(RARITY_KEYS) + ri_rarity
                avg_opens = hist_mean(agg.action_open_hists[action_idx]) or 0.0
                if avg_opens <= 0.0:
                    continue
                cid = team_map.get(rarity)
                per_open = 0.0
                if cid in TEAM_COMPOSITION_BY_ID:
                    for _ref, junk in composition_slots(cid):
                        per_open += junk_price if junk else relic_price
                total_avg_cost += avg_opens * per_open
        avg_rounds = hist_mean(agg.rounds_hist) or 0.0
        per_round_cost = total_avg_cost / avg_rounds if avg_rounds else 0.0
        avg_cost = total_avg_cost
        avg_value = 0.0
        for i, it in enumerate(items):
            avg_value += float(it.get("platinum", 0.0) or 0.0) * (hist_mean(agg.item_inv_hists[i]) or 0.0)
        pricing.update({
            "per_round_cost": per_round_cost,
            "avg_cost": avg_cost,
            "avg_item_value": avg_value,
            "avg_net": avg_value - avg_cost,
            "note": "价格/利润模块默认关闭；启用后仅基于期望值估算，垃圾遗物价格视为 0；遗物成本按自动选遗物/目标稀有度分布加权。",
        })

    meta = {
        "engine_version": ENGINE_VERSION,
        "schema_version": SCHEMA_VERSION,
        "generated_at": datetime.now(timezone.utc).isoformat(timespec="seconds"),
        "elapsed_seconds": round(float(elapsed_seconds), 3),
        "workers": int(workers_used),
        "trials": n,
        "seed": int(seed),
        "budget_relics": budget_relics,
        "budget_relics_total": budget_relics_total,
        "budget_rounds": B,
        "budget_input": cfg.get("budget", {}),
        "config_name": cfg.get("meta", {}).get("name", "未命名配置"),
        "config_hash": config_hash(cfg),
        "stats_hash": "",
        "warnings": list(warnings),
    }

    report: dict[str, Any] = {
        "ok": True,
        "meta": meta,
        "summary": summary,
        "completion": completion,
        "budget_curve": budget_curve,
        "stop_reasons": stop_reasons,
        "relic_usage": relic_usage,
        "sets": set_rows,
        "inventory": {"items": inventory_items},
        "backfill": backfill,
        "leftover": leftover,
        "pricing": pricing,
        "explanations": dict(EXPLANATIONS),
        "explanation_order": [list(x) for x in EXPLANATION_ORDER],
    }

    core_blob = json.dumps({k: v for k, v in report.items() if k != "meta"}, ensure_ascii=False, sort_keys=True, separators=(",", ":"))
    report["meta"]["stats_hash"] = hashlib.sha256(core_blob.encode("utf-8")).hexdigest()
    return report

