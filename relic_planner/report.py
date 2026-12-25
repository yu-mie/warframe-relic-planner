"""把报告字典渲染为 Markdown / 纯文本。"""

from __future__ import annotations

from typing import Any

QUANTILE_KEYS = ("p50", "p90", "p95", "p99")


def _pct(x: Any, digits: int = 1) -> str:
    if x is None:
        return "—"
    return f"{float(x) * 100:.{digits}f}%"


def _q(value: Any, censored_value: int | None = None) -> str:
    if value is None:
        return "—"
    if censored_value is not None and isinstance(value, int) and value >= censored_value:
        return f">{censored_value - 1}（预算内未达）"
    return str(value)


def _qrow(block: dict[str, Any], censored_value: int | None = None) -> str:
    cells = " | ".join(_q(block.get(k), censored_value) for k in QUANTILE_KEYS)
    return f"{cells}"


def to_markdown(report: dict[str, Any]) -> str:
    """生成完整的中文 Markdown 报告（P50 / P90 / P95 / P99 与成功率解释）。"""
    meta = report["meta"]
    s = report["summary"]
    comp = report["completion"]
    B = s["budget_rounds"]
    cv = B + 1
    lines: list[str] = []
    lines.append("# 虚空遗物 · 蒙特卡洛规划报告")
    lines.append("")
    lines.append(f"- 配置：**{meta.get('config_name', '未命名')}**")
    lines.append(f"- 模拟次数：{meta['trials']:,} 次 trial　·　预算上限：{s['budget_relics']} 遗物/人（最多 {s['budget_rounds']} 轮）")
    lines.append(f"- 用时：{meta['elapsed_seconds']:.2f}s　·　引擎版本：{meta['engine_version']}")
    lines.append(f"- 配置哈希：`{str(meta['config_hash'])[:16]}`　·　统计哈希：`{str(meta['stats_hash'])[:16]}`")
    for wmsg in meta.get("warnings", []):
        lines.append(f"- ⚠ 警告：{wmsg}")
    lines.append("")
    lines.append("## 一眼看懂")
    lines.append("")
    lines.append(f"- 在预算上限 **{s['budget_relics']} 遗物/人**内，**主目标成功率 = {_pct(s['main_success_rate'])}**（{s['main_success_count']:,} / {s['trials']:,} 次 trial）。")
    lines.append(f"- **主目标 + 被允许的副产物补齐成功率 = {_pct(s['full_success_rate'])}**（{s['full_success_count']:,} / {s['trials']:,} 次 trial）。")
    lines.append(f"- 主目标完成轮数（条件）：P50 **{_q(comp['main']['conditional']['p50'])}**　·　P90 **{_q(comp['main']['conditional']['p90'])}**　·　P95 **{_q(comp['main']['conditional']['p95'])}**　·　P99 **{_q(comp['main']['conditional']['p99'])}**。")
    lines.append("- P50 约一半情况够用；P90 约九成情况够用；P95 约九成五情况够用；**P99 为高置信档位**（约 99% 情况够用，仍有约 1% 长尾）。")
    lines.append("")
    lines.append("> 蒙特卡洛不是告诉你“一定需要多少”，而是告诉你“在不同把握下需要多少”。")
    lines.append("")
    lines.append("## 完成轮数：P50 / P90 / P95 / P99")
    lines.append("")
    lines.append("| 口径 | P50 | P90 | P95 | P99 | 样本数 |")
    lines.append("|---|---:|---:|---:|---:|---:|")
    mc = comp["main"]["conditional"]
    mu = comp["main"]["unconditional"]
    fc = comp["full"]["conditional"]
    fu = comp["full"]["unconditional"]
    lines.append(f"| 主目标 · 无条件（未完成按 {cv} 轮计） | {_qrow(mu, cv)} | {s['trials']:,} |")
    lines.append(f"| 主目标 · 条件（仅成功 trial） | {_qrow(mc)} | {mc['sample_size']:,} |")
    lines.append(f"| 主目标+补齐 · 无条件（未完成按 {cv} 轮计） | {_qrow(fu, cv)} | {s['trials']:,} |")
    lines.append(f"| 主目标+补齐 · 条件（仅成功 trial） | {_qrow(fc)} | {fc['sample_size']:,} |")
    rs = s["rounds_stats"]
    lines.append(f"| 总轮数 · 全部 trial 实际消耗 | {_qrow(rs)} | {s['trials']:,} |")
    lines.append("")
    lines.append(f"- 无条件口径：未完成的 {mu['censored_count']:,} 次主目标 trial 没有被丢弃，而是记为 **{cv} 轮**（预算上限（最大轮数）+ 1，视为无穷大 / 删失）。")
    lines.append(f"- 条件口径：只统计成功的 trial，会更乐观；必须结合成功率一起看（当前主目标成功率 {_pct(s['main_success_rate'])}）。")
    lines.append("")
    lines.append("## 开箱轮数—成功率曲线（关键点）")
    lines.append("")
    lines.append("| 开箱轮数 | 主目标成功率 | 主目标+补齐成功率 |")
    lines.append("|---:|---:|---:|")
    for kp in report["budget_curve"]["key_points"]:
        lines.append(f"| {kp['budget']} | {_pct(kp['main_success_rate'])} | {_pct(kp['full_success_rate'])} |")
    lines.append("")
    lines.append("> 开箱轮数—成功率曲线是在当前触发规则与策略下，按“在 b 轮内完成”的累计比例计算。")
    lines.append("")
    lines.append("## 停止原因")
    lines.append("")
    lines.append("| 停止原因 | trial 数 | 占比 |")
    lines.append("|---|---:|---:|")
    for sr in report["stop_reasons"]:
        lines.append(f"| {sr['label']} | {sr['count']:,} | {_pct(sr['share'])} |")
    lines.append("")
    lines.append("## 各遗物使用量（每 trial）")
    lines.append("")
    ru = report["relic_usage"]
    lines.append("| 遗物 | 目标稀有度 | 目标产出物 | 队伍精炼构成 | P50 | P90 | P95 | P99 |")
    lines.append("|---|---|---|---|---:|---:|---:|---:|")
    for row in ru["rows"]:
        pt = row["per_trial"]
        lines.append(f"| {row['relic_name']} | {row.get('target_rarity_label', '—')} | {' / '.join(row.get('target_items', [])) or '—'} | {row.get('mix_label', '—')} | {_q(pt.get('p50'))} | {_q(pt.get('p90'))} | {_q(pt.get('p95'))} | {_q(pt.get('p99'))} |")
    tt = ru["total"]["per_trial"]
    lines.append(f"| **合计（目标遗物，不含垃圾位）** | — | — | — | {_q(tt.get('p50'))} | {_q(tt.get('p90'))} | {_q(tt.get('p95'))} | {_q(tt.get('p99'))} |")
    lines.append("")
    lines.append(f"> {ru['note']}")
    lines.append("")
    lines.append("## 各套装最终完成套数")
    lines.append("")
    lines.append("| 套装 | 类型 | 目标 | P50 | P90 | P95 | P99 | 达标率 |")
    lines.append("|---|---|---:|---:|---:|---:|---:|---:|")
    for row in report["sets"]:
        kind = "主目标" if row["is_main"] else "副产物"
        target = row.get("target")
        target_s = str(target) if target is not None else "—"
        rate = _pct(row.get("target_reached_rate")) if row["is_main"] else "—"
        fs = row["final_sets"]
        lines.append(f"| {row['name']} | {kind} | {target_s} | {_q(fs.get('p50'))} | {_q(fs.get('p90'))} | {_q(fs.get('p95'))} | {_q(fs.get('p99'))} | {rate} |")
    lines.append("")
    bf = report["backfill"]
    lines.append("## 副产物补齐 · 有界递归")
    lines.append("")
    ts = bf.get("trigger_stats", {})
    lines.append(f"- 触发补齐的 trial 占比：{_pct(bf['triggered_trials_rate'])}；触发次数 P50 {_q(ts.get('p50'))} / P90 {_q(ts.get('p90'))} / P95 {_q(ts.get('p95'))} / P99 {_q(ts.get('p99'))}；最大深度 {bf['max_depth']}；每套装补齐上限 {bf['max_sets_per_set']}；允许新候选：{'是' if bf['allow_new_candidates'] else '否'}。")
    depth_txt = "、".join(f"深度 {d['depth']}：{_pct(d['share'])}" for d in bf["depth_distribution"]) or "无"
    lines.append(f"- 递归深度分布：{depth_txt}。")
    if bf["side_sets"]:
        lines.append("")
        lines.append("| 副产物套装 | 触发率 | 触发层数 | 完成层数 | 触发后层完成率 | 主目标+该套装成功率 |")
        lines.append("|---|---:|---:|---:|---:|---:|")
        for row in bf["side_sets"]:
            lcr = _pct(row["layer_completion_rate"]) if row["layer_completion_rate"] is not None else "—"
            lines.append(f"| {row['set_name']} | {_pct(row['trigger_rate'])} | {row['triggered_layers_total']:,} | {row['completed_layers_total']:,} | {lcr} | {_pct(row['main_plus_set_success_rate'])} |")
    lines.append("")
    lines.append("## 剩余零碎")
    lines.append("")
    lo = report["leftover"]
    lt = lo["total"]
    lines.append(f"- 剩余零碎总数：P50 {_q(lt.get('p50'))}，P90 {_q(lt.get('p90'))}，P95 {_q(lt.get('p95'))}，P99 {_q(lt.get('p99'))}。")
    lines.append("")
    lines.append("| 部件 | P50 | P90 | P95 | P99 |")
    lines.append("|---|---:|---:|---:|---:|")
    for it in lo["items"]:
        lines.append(f"| {it['name']} | {_q(it.get('p50'))} | {_q(it.get('p90'))} | {_q(it.get('p95'))} | {_q(it.get('p99'))} |")
    lines.append("")
    lines.append(f"> {lo['note']}")
    lines.append("")
    if report.get("pricing", {}).get("enabled"):
        pr = report["pricing"]
        lines.append("## 价格 / 利润估算（可选模块）")
        lines.append("")
        lines.append(f"- 每轮遗物成本 {pr.get('per_round_cost', 0):.2f}；期望成本 {pr.get('avg_cost', 0):.2f}；期望部件价值 {pr.get('avg_item_value', 0):.2f}；期望净值 {pr.get('avg_net', 0):.2f}。")
        lines.append(f"- {pr.get('note', '')}")
        lines.append("")
    lines.append("## 指标解释")
    lines.append("")
    for key, label in report.get("explanation_order", []):
        lines.append(f"- **{label}**：{report['explanations'][key]}")
    lines.append("")
    lines.append("---")
    lines.append("")
    lines.append("由 Warframe Relic Planner 生成。")
    return "\n".join(lines)


def to_text(report: dict[str, Any]) -> str:
    """终端友好的简洁纯文本摘要。"""
    s = report["summary"]
    comp = report["completion"]
    mc = comp["main"]["conditional"]
    lines = [
        f"配置: {report['meta']['config_name']} | trials={s['trials']} | 预算上限={s['budget_relics']} 遗物/人",
        f"主目标成功率: {_pct(s['main_success_rate'])} | 主目标+补齐成功率: {_pct(s['full_success_rate'])}",
        f"主目标完成轮数(条件): P50 {mc.get('p50')} | P90 {mc.get('p90')} | P95 {mc.get('p95')} | P99 {mc.get('p99')}",
        "停止原因: " + " | ".join(f"{x['label']} {_pct(x['share'])}" for x in report["stop_reasons"] if x["count"]),
        "",
        "指标解释:",
    ]
    for key, label in report.get("explanation_order", []):
        lines.append(f"  {label}: {report['explanations'][key]}")
    return "\n".join(lines)

