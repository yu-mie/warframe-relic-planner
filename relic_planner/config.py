"""配置规范化、默认值、JSON 校验与不可达目标检测。"""

from __future__ import annotations

import copy
import hashlib
import json
import math
from typing import Any

from .probability import DEFAULT_TEAM_BY_RARITY, RARITY_KEYS, TEAM_COMPOSITION_BY_ID, composition_slots, expand_team_field, library_drop_items

SCHEMA_VERSION = "1.0"
REQUIRED_SLOTS = 4

DEFAULT_REFINEMENT_PROFILES: dict[str, dict[str, Any]] = {
    "intact": {"label": "完好", "rarities": {"common": 0.76, "uncommon": 0.22, "rare": 0.02}},
    "exceptional": {"label": "优良", "rarities": {"common": 0.70, "uncommon": 0.26, "rare": 0.04}},
    "flawless": {"label": "无瑕", "rarities": {"common": 0.60, "uncommon": 0.34, "rare": 0.06}},
    "radiant": {"label": "光辉", "rarities": {"common": 0.50, "uncommon": 0.40, "rare": 0.10}},
}

DEFAULT_SIMULATION: dict[str, Any] = {
    "trials": 25000,
    "quantiles": [0.5, 0.9, 0.95, 0.99],
}

DEFAULT_BACKFILL: dict[str, Any] = {
    "enabled": False,
    "max_depth": 1,
    "max_sets_per_set": 10,
    "min_existing_parts": 0,
    "max_missing_parts": 99,
    "max_budget_ratio": 1.0,
    "priorities": {},
    "allow_new_candidates": False,
}

DEFAULT_BUDGET: dict[str, Any] = {"value": 1000}
DEFAULT_PRICING: dict[str, Any] = {"enabled": False, "junk_price": 0.0}


def _is_int(x: Any) -> bool:
    return isinstance(x, int) and not isinstance(x, bool)


def _is_num(x: Any) -> bool:
    return isinstance(x, (int, float)) and not isinstance(x, bool) and math.isfinite(float(x))


def normalize_config(raw: Any) -> dict[str, Any]:
    """补齐可省略的默认值；不改变已有字段，不做合法性判断。"""
    if not isinstance(raw, dict):
        return {}
    cfg = copy.deepcopy(raw)
    cfg.setdefault("schema_version", SCHEMA_VERSION)
    if not isinstance(cfg.get("meta"), dict):
        cfg["meta"] = {}
    cfg["meta"].setdefault("name", "未命名配置")
    cfg["meta"].setdefault("description", "")
    cfg["meta"].setdefault("version", "1.0.0")
    if "refinement_profiles" not in cfg:
        cfg["refinement_profiles"] = copy.deepcopy(DEFAULT_REFINEMENT_PROFILES)
    if not isinstance(cfg.get("items"), list):
        cfg["items"] = []
    if not isinstance(cfg.get("sets"), list):
        cfg["sets"] = []
    if not isinstance(cfg.get("relics"), list):
        cfg["relics"] = []
    if not isinstance(cfg.get("goals"), dict):
        cfg["goals"] = {}
    if not isinstance(cfg.get("side_goals"), list):
        cfg["side_goals"] = []
    if "team" not in cfg:
        cfg["team"] = {r: DEFAULT_TEAM_BY_RARITY[r] for r in RARITY_KEYS}
    else:
        cfg["team"] = expand_team_field(cfg["team"])
    budget = cfg.get("budget") if isinstance(cfg.get("budget"), dict) else {}
    for k, v in DEFAULT_BUDGET.items():
        budget.setdefault(k, v)
    cfg["budget"] = budget
    for name, defaults in (("backfill", DEFAULT_BACKFILL), ("simulation", DEFAULT_SIMULATION), ("pricing", DEFAULT_PRICING)):
        section = cfg.get(name) if isinstance(cfg.get(name), dict) else {}
        for k, v in defaults.items():
            if k not in section:
                section[k] = copy.deepcopy(v)
        cfg[name] = section
    return cfg


def config_hash(cfg: dict[str, Any]) -> str:
    """配置哈希：规范化 JSON 的 SHA-256，用于报告复现。"""
    blob = json.dumps(cfg, ensure_ascii=False, sort_keys=True, separators=(",", ":"))
    return hashlib.sha256(blob.encode("utf-8")).hexdigest()


def rounds_cap(cfg: dict[str, Any]) -> int:
    """预算上限 = 每位玩家希望投入的遗物数量上限。

    每轮 4 名玩家各消耗 1 个遗物（全队 4 个/轮），因此最大开箱轮数 = value（全队合计最多 4×value 个遗物）。
    """
    budget = cfg.get("budget") or {}
    value = budget.get("value", 0)
    if not _is_int(value) or value < 0:
        return 0
    return value


def _err(errors: list[dict[str, str]], path: str, message: str) -> None:
    errors.append({"path": path, "message": message})


def _warn(warnings: list[str], message: str) -> None:
    warnings.append(message)


def validate_config(raw: Any) -> dict[str, Any]:
    """返回 {ok, errors[{path,message}], warnings[str], config}。"""
    errors: list[dict[str, str]] = []
    warnings: list[str] = []
    if not isinstance(raw, dict):
        _err(errors, "$", "配置必须是一个 JSON 对象")
        return {"ok": False, "errors": errors, "warnings": warnings, "config": {}}

    cfg = normalize_config(raw)

    if raw.get("schema_version") not in (None, SCHEMA_VERSION):
        _err(errors, "schema_version", f"不支持的 schema_version：{raw.get('schema_version')!r}（当前支持 {SCHEMA_VERSION}）")

    # ---------- 精炼度概率表 ----------
    profiles = cfg.get("refinement_profiles")
    valid_profiles: dict[str, dict[str, float]] = {}
    if not isinstance(profiles, dict) or not profiles:
        _err(errors, "refinement_profiles", "必须定义至少一个精炼度概率表")
    else:
        for name, prof in profiles.items():
            p_path = f"refinement_profiles.{name}"
            if not isinstance(prof, dict):
                _err(errors, p_path, "精炼度定义必须是对象")
                continue
            rar = prof.get("rarities")
            if not isinstance(rar, dict):
                _err(errors, p_path + ".rarities", "缺少 rarities 概率表")
                continue
            if not isinstance(prof.get("label"), str) or not prof.get("label"):
                prof["label"] = name
            total = 0.0
            ok_row = True
            for k, v in rar.items():
                if k not in RARITY_KEYS:
                    _err(errors, f"{p_path}.rarities.{k}", f"未知稀有度 {k!r}，只允许 common / uncommon / rare")
                    ok_row = False
            for k in RARITY_KEYS:
                p = rar.get(k, 0.0)
                if not _is_num(p) or float(p) < 0.0:
                    _err(errors, f"{p_path}.rarities.{k}", "概率必须是 0~1 之间的数字")
                    ok_row = False
                    continue
                if float(p) > 1.0 + 1e-9:
                    _err(errors, f"{p_path}.rarities.{k}", "概率不能大于 1")
                    ok_row = False
                total += float(p)
            if ok_row and abs(total - 1.0) > 1e-6:
                _err(errors, p_path + ".rarities", f"各稀有度概率之和必须为 1（当前 {total:.6f}）")
                ok_row = False
            if ok_row:
                valid_profiles[name] = {k: float(rar.get(k, 0.0)) for k in RARITY_KEYS}

    # ---------- 物品 ----------
    items = cfg.get("items")
    items_by_id: dict[str, dict[str, Any]] = {}
    if not isinstance(items, list) or not items:
        _err(errors, "items", "items 不能为空，至少需要 1 个物品/部件")
        items = []
    for idx, it in enumerate(items):
        ip = f"items[{idx}]"
        if not isinstance(it, dict):
            _err(errors, ip, "物品必须是对象")
            continue
        iid = it.get("id")
        if not isinstance(iid, str) or not iid:
            _err(errors, ip + ".id", "物品 id 必须是非空字符串")
            continue
        if iid in items_by_id:
            _err(errors, ip + ".id", f"物品 id 重复：{iid}")
            continue
        if not isinstance(it.get("name"), str) or not it.get("name"):
            it["name"] = iid
        if "platinum" in it and (not _is_num(it["platinum"]) or float(it["platinum"]) < 0):
            _err(errors, ip + ".platinum", "价格必须是非负数字（可选，默认 0）")
        if "junk_score" in it and not _is_num(it["junk_score"]):
            _err(errors, ip + ".junk_score", "junk_score 必须是数字（可选，默认 -1；Forma 为 -2）")
        if "junk" in it and not isinstance(it["junk"], bool):
            _err(errors, ip + ".junk", "junk 必须是布尔值（可选，true 表示填充物，不作为副产物目标，也不会在存在其他奖励时被选择）")
        items_by_id[iid] = it

    # ---------- 套装 ----------
    sets = cfg.get("sets")
    sets_by_id: dict[str, dict[str, Any]] = {}
    set_parts_by_id: dict[str, list[tuple[str, int]]] = {}
    if not isinstance(sets, list) or not sets:
        _err(errors, "sets", "sets 不能为空，至少需要 1 个套装")
        sets = []
    for idx, st in enumerate(sets):
        sp = f"sets[{idx}]"
        if not isinstance(st, dict):
            _err(errors, sp, "套装必须是对象")
            continue
        sid = st.get("id")
        if not isinstance(sid, str) or not sid:
            _err(errors, sp + ".id", "套装 id 必须是非空字符串")
            continue
        if sid in sets_by_id:
            _err(errors, sp + ".id", f"套装 id 重复：{sid}")
            continue
        if not isinstance(st.get("name"), str) or not st.get("name"):
            st["name"] = sid
        parts = st.get("parts")
        if not isinstance(parts, list) or not parts:
            _err(errors, sp + ".parts", "套装必须包含至少 1 个部件")
            continue
        seen: set[str] = set()
        norm_parts: list[tuple[str, int]] = []
        for j, part in enumerate(parts):
            pp = f"{sp}.parts[{j}]"
            if not isinstance(part, dict):
                _err(errors, pp, "部件定义必须是对象")
                continue
            item = part.get("item")
            need = part.get("need", 1)
            if not isinstance(item, str) or item not in items_by_id:
                _err(errors, pp + ".item", f"引用了不存在的物品：{item!r}")
                continue
            if not _is_int(need) or need < 1:
                _err(errors, pp + ".need", "需求数量必须是 ≥1 的整数")
                continue
            if item in seen:
                _err(errors, pp + ".item", f"同一套装中部件重复：{item}")
                continue
            seen.add(item)
            norm_parts.append((item, int(need)))
        if norm_parts:
            sets_by_id[sid] = st
            set_parts_by_id[sid] = norm_parts

    used_items: set[str] = set()
    for parts in set_parts_by_id.values():
        for item, _ in parts:
            used_items.add(item)
    for iid in items_by_id:
        if iid not in used_items:
            _warn(warnings, f"物品 {iid} 不属于任何套装，模拟中只会被记为剩余零碎。")

    # ---------- 遗物 ----------
    relics = cfg.get("relics")
    relics_by_id: dict[str, dict[str, Any]] = {}
    if not isinstance(relics, list) or not relics:
        _err(errors, "relics", "relics 不能为空，至少需要 1 个遗物")
        relics = []
    for idx, relic in enumerate(relics):
        rp = f"relics[{idx}]"
        if not isinstance(relic, dict):
            _err(errors, rp, "遗物必须是对象")
            continue
        rid = relic.get("id")
        if not isinstance(rid, str) or not rid:
            _err(errors, rp + ".id", "遗物 id 必须是非空字符串")
            continue
        if rid in relics_by_id:
            _err(errors, rp + ".id", f"遗物 id 重复：{rid}")
            continue
        if not isinstance(relic.get("name"), str) or not relic.get("name"):
            relic["name"] = rid
        drops = relic.get("drops")
        if not isinstance(drops, dict):
            _err(errors, rp + ".drops", "缺少 drops 掉落池")
            continue
        seen_items: set[str] = set()
        drop_ok = True
        for rarity, pool in drops.items():
            if rarity not in RARITY_KEYS:
                _err(errors, f"{rp}.drops.{rarity}", f"未知稀有度 {rarity!r}，只允许 common / uncommon / rare")
                drop_ok = False
                continue
            if not isinstance(pool, list):
                _err(errors, f"{rp}.drops.{rarity}", "掉落池必须是数组")
                drop_ok = False
                continue
            for j, item in enumerate(pool):
                if not isinstance(item, str) or item not in items_by_id:
                    _err(errors, f"{rp}.drops.{rarity}[{j}]", f"引用了不存在的物品：{item!r}")
                    drop_ok = False
                    continue
                if item in seen_items:
                    _err(errors, f"{rp}.drops.{rarity}[{j}]", f"同一遗物中物品重复：{item}")
                    drop_ok = False
                seen_items.add(item)
        if drop_ok and not seen_items:
            _err(errors, rp + ".drops", "遗物必须至少配置 1 个掉落物品")
            drop_ok = False
        if drop_ok:
            for pname, rarities in valid_profiles.items():
                for rarity in RARITY_KEYS:
                    if rarities.get(rarity, 0.0) > 0.0 and not (drops.get(rarity) or []):
                        _err(errors, rp + ".drops", f"遗物 {rid} 在精炼度 {pname} 下 {rarity} 概率为 {rarities[rarity]:g}，但该稀有度掉落池为空")
        relics_by_id[rid] = relic

    # ---------- 主目标 ----------
    goals = cfg.get("goals")
    if not isinstance(goals, dict):
        _err(errors, "goals", "goals 必须是 {套装id: 目标套数} 对象")
        goals = {}
    for sid, target in list(goals.items()):
        if sid not in sets_by_id:
            _err(errors, f"goals.{sid}", f"目标引用了不存在的套装：{sid}")
            continue
        if not _is_int(target) or target < 1:
            _err(errors, f"goals.{sid}", "目标套数必须是 ≥1 的整数")
    if not goals:
        _warn(warnings, "未设置主目标：模拟将直接从 0 轮开始检查副产物补齐。")

    # ---------- 指定副目标（无数量限制；出现时优先选择） ----------
    side_goals = cfg.get("side_goals")
    if not isinstance(side_goals, list):
        _err(errors, "side_goals", "side_goals 必须是套装 id 数组")
    else:
        seen_side: set[str] = set()
        for j, sid in enumerate(side_goals):
            sp = f"side_goals[{j}]"
            if not isinstance(sid, str) or sid not in sets_by_id:
                _err(errors, sp, f"副目标引用了不存在的套装：{sid!r}")
                continue
            if sid in goals:
                _err(errors, sp, f"套装 {sid} 已在主目标中，不能同时作为副目标")
                continue
            if sid in seen_side:
                _err(errors, sp, f"副目标重复：{sid}")
                continue
            seen_side.add(sid)

    # ---------- 组队构成（按目标奖励稀有度分别设置 4 人精炼组合；遗物由引擎按缺口自动选择） ----------
    team = cfg.get("team")
    allowed = "、".join(TEAM_COMPOSITION_BY_ID.keys())
    if not isinstance(team, dict):
        _err(errors, "team", f"组队构成必须为 {{common, uncommon, rare}} 对象，分别设置常见 / 罕见 / 稀有奖励的 4 人精炼组合；可用：{allowed}")
    else:
        for rarity in RARITY_KEYS:
            cid = team.get(rarity)
            if not isinstance(cid, str) or cid not in TEAM_COMPOSITION_BY_ID:
                _err(errors, f"team.{rarity}", f"组队构成无效：{cid!r}。必须为以下之一：{allowed}")
                continue
            for ref, _junk in composition_slots(cid):
                if ref not in valid_profiles:
                    _err(errors, f"team.{rarity}", f"组队构成 {cid} 需要精炼度 {ref!r}，但 refinement_profiles 中缺少该精炼度")

    # ---------- 预算（仅表示用户希望投入的遗物上限） ----------
    budget = cfg.get("budget")
    budget.pop("unit", None)
    bval = budget.get("value")
    if not _is_int(bval) or bval < 0:
        _err(errors, "budget.value", "预算上限必须是非负整数（遗物数量）")
    if _is_int(bval) and bval >= 0:
        cap = rounds_cap(cfg)
        if cap == 0:
            _warn(warnings, "预算上限为 0，模拟将立即停止。")
        elif cap > 100000:
            _err(errors, "budget.value", "预算上限（每人遗物数，即最大开箱轮数）超过 100000，过大")

    # ---------- 副产物补齐（有界递归） ----------
    bf = cfg.get("backfill")
    for key in ("max_depth", "max_sets_per_set", "min_existing_parts", "max_missing_parts"):
        val = bf.get(key)
        if not _is_int(val) or val < 0:
            _err(errors, f"backfill.{key}", "必须是非负整数")
    if _is_int(bf.get("max_depth")) and bf["max_depth"] > 100:
        _err(errors, "backfill.max_depth", "最大递归深度不能超过 100")
    ratio = bf.get("max_budget_ratio")
    if not _is_num(ratio) or float(ratio) < 0:
        _err(errors, "backfill.max_budget_ratio", "预计补齐轮数占剩余预算比例上限必须是非负数字")
    if not isinstance(bf.get("enabled"), bool):
        _err(errors, "backfill.enabled", "enabled 必须是布尔值")
    if not isinstance(bf.get("allow_new_candidates"), bool):
        _err(errors, "backfill.allow_new_candidates", "allow_new_candidates 必须是布尔值")
    priorities = bf.get("priorities")
    if not isinstance(priorities, dict):
        _err(errors, "backfill.priorities", "priorities 必须是 {套装id: 优先级整数} 对象")
    else:
        for sid, pri in priorities.items():
            if sid not in sets_by_id:
                _err(errors, f"backfill.priorities.{sid}", f"优先级引用了不存在的套装：{sid}")
            if not _is_int(pri) or pri < -99 or pri > 99:
                _err(errors, f"backfill.priorities.{sid}", "优先级必须是 -99~99 的整数")

    # ---------- 模拟参数 ----------
    sim = cfg.get("simulation")
    trials = sim.get("trials")
    if not _is_int(trials) or trials < 1 or trials > 1000000:
        _err(errors, "simulation.trials", "模拟次数必须是 1~1,000,000 的整数")
    # 随机种子与并行进程属于内部实现：界面不提供设置；高级调用可通过 run_simulation(seed=..., workers=...) 覆盖。
    sim.pop("mode", None)
    sim.pop("strategy", None)
    sim.pop("seed", None)
    sim.pop("workers", None)
    qs = sim.get("quantiles")
    if not isinstance(qs, list) or not qs or any((not _is_num(q) or q <= 0 or q >= 1) for q in qs):
        _err(errors, "simulation.quantiles", "quantiles 必须是 (0,1) 之间的数字数组")

    # ---------- 价格模块（可选，默认关闭） ----------
    pricing = cfg.get("pricing")
    if not isinstance(pricing.get("enabled"), bool):
        _err(errors, "pricing.enabled", "enabled 必须是布尔值")
    if not _is_num(pricing.get("junk_price", 0)) or float(pricing.get("junk_price", 0)) < 0:
        _err(errors, "pricing.junk_price", "junk_price 必须是非负数字")

    # ---------- 可达性检查 ----------
    structure_ok = not errors
    if structure_ok:
        lib_items = library_drop_items(cfg)
        for sid, target in goals.items():
            parts = set_parts_by_id.get(sid, [])
            for item, _need in parts:
                if item not in lib_items:
                    _err(errors, f"goals.{sid}", f"主目标套装 {sid} 的部件 {item} 不属于任何遗物的掉落池，目标不可达")
        for sid in sets_by_id:
            if sid in goals:
                continue
            for item, _need in set_parts_by_id.get(sid, []):
                if item not in lib_items:
                    _warn(warnings, f"副产物套装 {sid} 的部件 {item} 不在任何遗物掉落池中，补齐候选会被跳过。")

    return {"ok": not errors, "errors": errors, "warnings": warnings, "config": cfg}


def format_validation(result: dict[str, Any]) -> str:
    """把校验结果格式化为人类可读文本。"""
    lines: list[str] = []
    if result.get("ok"):
        lines.append("配置校验通过。")
    else:
        lines.append(f"配置校验失败（{len(result.get('errors', []))} 项错误）：")
    for e in result.get("errors", []):
        lines.append(f"  [错误] {e['path']}: {e['message']}")
    for w in result.get("warnings", []):
        lines.append(f"  [警告] {w}")
    return "\n".join(lines)

