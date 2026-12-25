"""遗物掉落概率计算（配置校验与模拟引擎共用）。"""

from __future__ import annotations

from typing import Any

RARITY_KEYS = ("common", "uncommon", "rare")
RARITY_LABELS = {"common": "常见", "uncommon": "罕见", "rare": "稀有"}

# 默认：常见奖励用 4 完整（常见概率最高），罕见/稀有奖励用 4 光辉（各自概率最高）。
DEFAULT_TEAM_BY_RARITY: dict[str, str] = {"common": "4_intact", "uncommon": "4_radiant", "rare": "4_radiant"}

# 组队构成：每轮 4 名玩家开同一个遗物；玩家只决定精炼度组合（垃圾位按完好概率表结算）。
# 不再由用户逐槽挑选遗物：遗物由模拟器按当前目标缺口自动选择。
TEAM_COMPOSITIONS: list[dict[str, Any]] = [
    {"id": "4_radiant", "name": "4 光辉", "refinements": ["radiant", "radiant", "radiant", "radiant"], "junk": [False, False, False, False]},
    {"id": "2_radiant_2_intact", "name": "2 光辉 2 完整", "refinements": ["radiant", "radiant", "intact", "intact"], "junk": [False, False, False, False]},
    {"id": "2_radiant_2_junk", "name": "2 光辉 2 垃圾", "refinements": ["radiant", "radiant", "intact", "intact"], "junk": [False, False, True, True]},
    {"id": "4_flawless", "name": "4 无瑕", "refinements": ["flawless", "flawless", "flawless", "flawless"], "junk": [False, False, False, False]},
    {"id": "4_intact", "name": "4 完整", "refinements": ["intact", "intact", "intact", "intact"], "junk": [False, False, False, False]},
    {"id": "2_intact_2_junk", "name": "2 完整 2 垃圾", "refinements": ["intact", "intact", "intact", "intact"], "junk": [False, False, True, True]},
]
TEAM_COMPOSITION_BY_ID: dict[str, dict[str, Any]] = {c["id"]: c for c in TEAM_COMPOSITIONS}
DEFAULT_TEAM_COMPOSITION = "4_radiant"


def expand_team_field(team: Any) -> Any:
    """兼容旧的单字符串组队构成：展开为 common/uncommon/rare 三项相同。"""
    if isinstance(team, str) and team in TEAM_COMPOSITION_BY_ID:
        return {rarity: team for rarity in RARITY_KEYS}
    return team


def composition_slots(composition_id: str) -> tuple[tuple[str, bool], ...]:
    """返回 4 个玩家位的 (有效精炼度, 是否垃圾)。垃圾位按 intact 概率表结算。"""
    comp = TEAM_COMPOSITION_BY_ID[composition_id]
    return tuple(("intact" if junk else ref, bool(junk)) for ref, junk in zip(comp["refinements"], comp["junk"]))


def relic_slot_probabilities(relic: dict[str, Any], profile_rarities: dict[str, Any]) -> dict[str, float]:
    """单次抽取时，一个遗物槽位中各物品的掉落概率（同一稀有度内均匀分配）。"""
    out: dict[str, float] = {}
    drops = relic.get("drops") or {}
    for rarity in RARITY_KEYS:
        p = float(profile_rarities.get(rarity, 0.0) or 0.0)
        pool = drops.get(rarity) or []
        if p <= 0.0 or not pool:
            continue
        share = p / len(pool)
        for item in pool:
            out[item] = out.get(item, 0.0) + share
    return out


def library_drop_items(cfg: dict[str, Any]) -> set[str]:
    """所有遗物掉落池中出现过的物品集合。"""
    items: set[str] = set()
    for relic in cfg.get("relics", []) or []:
        for pool in (relic.get("drops") or {}).values():
            if isinstance(pool, list):
                for item in pool:
                    if isinstance(item, str):
                        items.add(item)
    return items

