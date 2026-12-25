"""内置示例配置与组队预设（数据为虚构演示，概率表使用 Warframe 常见精炼分布）。"""

from __future__ import annotations

import copy
from typing import Any

from .config import DEFAULT_REFINEMENT_PROFILES
from .probability import DEFAULT_TEAM_BY_RARITY, TEAM_COMPOSITIONS

# 组队构成预设（只选择 4 名玩家的精炼度组合；遗物由模拟器按缺口自动选择）
TEAM_PRESETS: list[dict[str, Any]] = TEAM_COMPOSITIONS


def default_config() -> dict[str, Any]:
    """默认示例配置：主目标 A≥2、B≥1；副产物 C 可按规则补齐；组队构成 2 光辉 2 完整（遗物自动选择）。"""
    return {
        "schema_version": "1.0",
        "meta": {
            "name": "示例：A≥2 / B≥1 + 副产物 C 补齐",
            "description": "虚构示例数据；精炼度概率分布参考 Warframe 常见数值，可自由改为自己的遗物与套装。",
            "version": "1.0.0",
        },
        "refinement_profiles": copy.deepcopy(DEFAULT_REFINEMENT_PROFILES),
        "items": [
            {"id": "a1", "name": "曙光·枪机"},
            {"id": "a2", "name": "曙光·枪托"},
            {"id": "a3", "name": "曙光·枪管"},
            {"id": "b1", "name": "夜枭·头部"},
            {"id": "b2", "name": "夜枭·机体"},
            {"id": "b3", "name": "夜枭·系统"},
            {"id": "c1", "name": "星屑·蓝图"},
            {"id": "c2", "name": "星屑·握把"},
            {"id": "c3", "name": "星屑·核心"},
        ],
        "sets": [
            {"id": "A", "name": "A · 曙光圣装", "parts": [{"item": "a1", "need": 1}, {"item": "a2", "need": 1}, {"item": "a3", "need": 1}]},
            {"id": "B", "name": "B · 夜枭圣装", "parts": [{"item": "b1", "need": 1}, {"item": "b2", "need": 1}, {"item": "b3", "need": 1}]},
            {"id": "C", "name": "C · 星屑圣装", "parts": [{"item": "c1", "need": 1}, {"item": "c2", "need": 1}, {"item": "c3", "need": 1}]},
        ],
        "relics": [
            {"id": "R1", "name": "后纪 A1 遗物", "drops": {"common": ["a1", "b1", "c1"], "uncommon": ["a2", "c2"], "rare": ["a3"]}},
            {"id": "R2", "name": "前纪 B2 遗物", "drops": {"common": ["a2", "b2", "c2"], "uncommon": ["a3", "b3"], "rare": ["c3"]}},
            {"id": "R3", "name": "中纪 C3 遗物", "drops": {"common": ["a3", "b3", "c3"], "uncommon": ["a1", "b1"], "rare": ["b2"]}},
            {"id": "R4", "name": "古纪 D4 遗物", "drops": {"common": ["a1", "a2", "c1"], "uncommon": ["b1", "c2"], "rare": ["b3"]}},
            {"id": "R5", "name": "后纪 E5 遗物", "drops": {"common": ["a2", "a3", "b1"], "uncommon": ["b2", "c2"], "rare": ["c3"]}},
            {"id": "R6", "name": "中纪 F6 遗物", "drops": {"common": ["a3", "b2", "c3"], "uncommon": ["a1", "b3"], "rare": ["a2"]}},
        ],
        "goals": {"A": 2, "B": 1},
        "side_goals": [],
        "team": dict(DEFAULT_TEAM_BY_RARITY),
        "budget": {"value": 1000},
        "backfill": {
            "enabled": False,
            "max_depth": 2,
            "max_sets_per_set": 10,
            "min_existing_parts": 1,
            "max_missing_parts": 4,
            "max_budget_ratio": 0.9,
            "priorities": {"C": 5},
            "allow_new_candidates": True,
        },
        "simulation": {
            "trials": 25000,
            "quantiles": [0.5, 0.9, 0.95, 0.99],
        },
        "pricing": {"enabled": False, "junk_price": 0.0},
    }


def apply_team_preset(cfg: dict[str, Any], preset_id: str) -> dict[str, Any]:
    """设置组队构成（4 名玩家精炼度组合）；遗物由引擎按目标缺口自动选择。"""
    out = copy.deepcopy(cfg)
    preset = next((p for p in TEAM_PRESETS if p["id"] == preset_id), None)
    if preset is None:
        raise KeyError(f"未知预设：{preset_id}")
    out["team"] = {rarity: preset_id for rarity in ("common", "uncommon", "rare")}
    return out


def example_configs() -> dict[str, dict[str, Any]]:
    """返回 {id: 配置}，覆盖六种组队构成：4 光辉 / 2 光辉 2 完整 / 2 光辉 2 垃圾 / 4 无瑕 / 4 完整 / 2 完整 2 垃圾。"""
    base = default_config()
    names = {
        "4_radiant": "示例 · 4 光辉",
        "2_radiant_2_intact": "示例 · 2 光辉 2 完整",
        "2_radiant_2_junk": "示例 · 2 光辉 2 垃圾",
        "4_flawless": "示例 · 4 无瑕",
        "4_intact": "示例 · 4 完整",
        "2_intact_2_junk": "示例 · 2 完整 2 垃圾",
    }
    out: dict[str, dict[str, Any]] = {}
    for p in TEAM_PRESETS:
        cfg = apply_team_preset(base, p["id"])
        cfg["meta"]["name"] = names[p["id"]]
        cfg["meta"]["description"] = f"组队预设：{p['name']}。数据为虚构示例。",
        out[p["id"]] = cfg
    return out

