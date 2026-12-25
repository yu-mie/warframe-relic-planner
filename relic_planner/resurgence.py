"""Prime 重生数据：内置快照、场景配置生成与官方来源在线核对。"""

from __future__ import annotations

import copy
import json
import re
import shutil
import ssl
import subprocess
import time
import urllib.request
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

from .config import DEFAULT_REFINEMENT_PROFILES
from .probability import RARITY_LABELS

DATA_PATH = Path(__file__).resolve().parent / "resurgence_data.json"
DEFAULT_SCENARIO = "current:sevagoth_prime"
DEFAULT_BUDGET_RELICS = 1000
DEFAULT_TRIALS = 25000


def load_data() -> dict[str, Any]:
    with open(DATA_PATH, "r", encoding="utf-8") as f:
        return json.load(f)


def _scenario(data: dict[str, Any], scenario_id: str | None) -> dict[str, Any]:
    sid = scenario_id or data.get("default_scenario") or DEFAULT_SCENARIO
    for sc in data["scenarios"]:
        if sc["id"] == sid:
            return sc
    raise KeyError(f"未知的重生方案：{sid}")


def public_payload() -> dict[str, Any]:
    """给前端的「Prime 重生」摘要（不含完整配置，避免首屏过大）。"""
    data = load_data()
    periods = []
    for pid in ("current", "next"):
        pd = data["periods"][pid]
        set_names = {s["id"]: s["name"] for s in pd["sets"]}
        item_names = {it["id"]: it.get("name", it["id"]) for it in pd["items"]}
        default_sc = next((sc["id"] for sc in data["scenarios"] if sc["period"] == pid), "")
        relic_payload = []
        for r in pd["relics"]:
            drops = r.get("drops") or {}
            drop_rows = []
            for rarity in ("common", "uncommon", "rare"):
                ids = drops.get(rarity) or []
                if not ids:
                    continue
                drop_rows.append({
                    "rarity": rarity,
                    "label": RARITY_LABELS.get(rarity, rarity),
                    "items": [{"id": iid, "name": item_names.get(iid, iid)} for iid in ids],
                })
            relic_payload.append({"id": r["id"], "name": r["name"], "base": r.get("base", ""), "drops": drop_rows})
        periods.append({
            "id": pid, "badge": pd["badge"], "title": pd["title"], "subtitle": pd["subtitle"],
            "start_local": pd["start_local"], "end_local": pd["end_local"],
            "source": pd["source"], "notes": pd["notes"],
            "featured_frames": pd["featured_frames"],
            "featured_set_ids": pd["featured_set_ids"],
            "featured_sets": [{"id": sid, "name": set_names.get(sid, sid)} for sid in pd["featured_set_ids"]],
            "relic_count": len(pd["relics"]),
            "default_scenario": default_sc,
            "relics": relic_payload,
        })
    return {
        "ok": True,
        "generated_at": data.get("generated_at", ""),
        "sources": data["sources"],
        "default_scenario": data.get("default_scenario", DEFAULT_SCENARIO),
        "periods": periods,
        "scenarios": [
            {"id": sc["id"], "period": sc["period"], "label": sc["label"], "target_label": sc["target_label"], "pair": bool(sc.get("pair", False))}
            for sc in data["scenarios"]
        ],
    }


def list_scenarios() -> list[dict[str, Any]]:
    return [
        {"id": sc["id"], "period": sc["period"], "label": sc["label"], "target_label": sc["target_label"], "pair": bool(sc.get("pair", False))}
        for sc in load_data()["scenarios"]
    ]


def build_scenario_config(scenario_id: str | None = None, *, trials: int = DEFAULT_TRIALS, budget_relics: int | None = None) -> dict[str, Any]:
    """把指定的真实重生方案转换为通用规划器配置。"""
    data = load_data()
    sc = _scenario(data, scenario_id)
    pd = data["periods"][sc["period"]]
    team = {"common": "4_intact", "uncommon": "4_radiant", "rare": "4_radiant"}  # 按目标奖励稀有度分别设置精炼构成；遗物自动选择
    goals = {sid: int(n) for sid, n in sc["goals"].items()}
    featured = [sid for sid in pd["featured_set_ids"] if sid not in goals]
    priorities = {sid: 5 for sid in featured}
    budget = DEFAULT_BUDGET_RELICS if budget_relics is None else int(budget_relics)
    desc = f"{pd['title']}｜{pd['start_local']} 至 {pd['end_local']}｜{pd['source']}"
    return {
        "schema_version": "1.0",
        "meta": {"name": sc["label"], "description": desc, "version": "1.0.0"},
        "refinement_profiles": copy.deepcopy(DEFAULT_REFINEMENT_PROFILES),
        "items": copy.deepcopy(pd["items"]),
        "sets": copy.deepcopy(pd["sets"]),
        "relics": copy.deepcopy(pd["relics"]),
        "goals": goals,
        "side_goals": [],
        "team": team,
        "budget": {"value": budget},
        "backfill": {
            "enabled": False,
            "max_depth": 2,
            "max_sets_per_set": 10,
            "min_existing_parts": 2,
            "max_missing_parts": 2,
            "max_budget_ratio": 0.8,
            "priorities": priorities,
            "allow_new_candidates": False,
        },
        "simulation": {"trials": int(trials), "quantiles": [0.5, 0.9, 0.95, 0.99]},
        "pricing": {"enabled": False, "junk_price": 0.0},
    }


# ---------------- live verification ----------------
def _http_get(url: str, timeout: float = 12.0) -> str:
    """获取官方页面；优先使用系统 curl（对 chunked 响应更稳），失败则回退 urllib 重试。"""
    curl = shutil.which("curl")
    if curl:
        try:
            out = subprocess.run(
                [curl, "-sSL", "--max-time", str(max(1, int(timeout))), "-A", "Mozilla/5.0 (WarframeRelicPlanner/1.0)", url],
                capture_output=True, timeout=timeout + 3,
            )
            if out.returncode == 0 and out.stdout:
                return out.stdout.decode("utf-8", errors="replace")
        except Exception:
            pass
    req = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0 (WarframeRelicPlanner/1.0)", "Accept-Encoding": "identity", "Connection": "close"})
    last: Exception | None = None
    for attempt in range(6):
        try:
            try:
                with urllib.request.urlopen(req, timeout=timeout) as resp:
                    data = resp.read()
            except ssl.SSLError:
                ctx = ssl._create_unverified_context()
                with urllib.request.urlopen(req, timeout=timeout, context=ctx) as resp:
                    data = resp.read()
            return data.decode("utf-8", errors="replace")
        except Exception as exc:
            last = exc
            time.sleep(0.4)
    raise last if last is not None else RuntimeError("http get failed")

def _iso_ms(ms: int) -> str:
    return datetime.fromtimestamp(ms / 1000.0, tz=timezone.utc).isoformat(timespec="seconds")


def verify_live(timeout: float = 12.0) -> dict[str, Any]:
    """按用户指定的官方来源进行在线核对：worldState.php、官方新闻页、官方掉落表。"""
    data = load_data()
    out: dict[str, Any] = {"checked_at": datetime.now(timezone.utc).isoformat(timespec="seconds"), "ok": False}
    cur = data["periods"]["current"]
    nxt = data["periods"]["next"]
    # 1) worldState.php
    try:
        ws = json.loads(_http_get(data["sources"]["world_state"]["url"], timeout=timeout))
        now_ms = int(time.time() * 1000)
        traders = ws.get("PrimeVaultTraders") or []
        active = None
        for tr in traders:
            try:
                act = int(tr["Activation"]["$date"]["$numberLong"])
                exp = int(tr["Expiry"]["$date"]["$numberLong"])
            except Exception:
                continue
            if act <= now_ms < exp:
                active = tr
                break
        trader = active or (traders[0] if traders else None)
        manifest = [str(m.get("ItemType", "")) for m in (trader or {}).get("Manifest", [])]
        joined = " ".join(manifest)
        frame_markers = ["SevagothPrime", "HydroidPrime"]
        marker_ok = all(m in joined for m in frame_markers)
        proj = [m.split("/")[-1] for m in manifest if "VoidProjection" in m]
        act_iso = exp_iso = ""
        if trader is not None:
            act_iso = _iso_ms(int(trader["Activation"]["$date"]["$numberLong"]))
            exp_iso = _iso_ms(int(trader["Expiry"]["$date"]["$numberLong"]))
        out["world_state"] = {
            "ok": bool(marker_ok and (active is not None)),
            "matched": bool(marker_ok),
            "active": active is not None,
            "activation": act_iso, "expiry": exp_iso,
            "projection_count": len(proj), "projections": proj,
            "message": "已通过 worldState.php 核对当期 Prime 重生内容" if marker_ok else "worldState.php 中的当期内容与内置快照不一致",
        }
    except Exception as exc:
        out["world_state"] = {"ok": False, "error": f"worldState.php 获取失败：{exc}"}
    # 2) official news page
    try:
        html = _http_get(data["sources"]["news_zh"]["url"], timeout=timeout)
        frames = [f["en"] for f in nxt["featured_frames"]]
        missing = [f for f in frames if f not in html]
        out["news"] = {
            "ok": len(missing) == 0,
            "matched": len(frames) - len(missing),
            "total": len(frames),
            "missing": missing,
            "message": "已通过官方新闻页确认下一期 Prime 重生战甲" if not missing else "官方新闻页未包含全部下一期战甲",
        }
    except Exception as exc:
        out["news"] = {"ok": False, "error": f"官方新闻页获取失败：{exc}"}
    # 3) official drop tables
    try:
        html = _http_get(data["sources"]["drop_tables"]["url"], timeout=max(timeout, 25.0))
        need = [r.get("base", "") for r in nxt["relics"]]
        missing = [b for b in need if f"{b} Relic (Intact)" not in html]
        out["drop_tables"] = {
            "ok": len(missing) == 0,
            "matched": len(need) - len(missing),
            "total": len(need),
            "missing": missing,
            "message": "已通过官方掉落表核对下一期反推遗物" if not missing else "官方掉落表中缺少部分反推遗物",
        }
    except Exception as exc:
        out["drop_tables"] = {"ok": False, "error": f"官方掉落表获取失败：{exc}"}
    out["ok"] = bool(out.get("world_state", {}).get("ok") and out.get("news", {}).get("ok") and out.get("drop_tables", {}).get("ok"))
    return out

