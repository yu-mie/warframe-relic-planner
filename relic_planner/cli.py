"""命令行入口：validate / simulate / serve / examples。"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Any

from . import ENGINE_VERSION
from .config import format_validation, validate_config
from .engine import ConfigValidationError, run_simulation
from .presets import TEAM_PRESETS, apply_team_preset, default_config, example_configs
from .report import to_markdown, to_text


def _reconfigure_stdio() -> None:
    for stream in (sys.stdout, sys.stderr):
        try:
            stream.reconfigure(encoding="utf-8", errors="replace")  # type: ignore[attr-defined]
        except Exception:
            pass


def _load_json_file(path: str) -> Any:
    with open(path, "r", encoding="utf-8-sig") as f:
        return json.load(f)


def cmd_validate(args: argparse.Namespace) -> int:
    try:
        cfg = _load_json_file(args.config)
    except Exception as exc:
        print(f"读取配置失败：{exc}")
        return 2
    result = validate_config(cfg)
    print(format_validation(result))
    return 0 if result["ok"] else 1


def cmd_simulate(args: argparse.Namespace) -> int:
    try:
        cfg = _load_json_file(args.config)
    except Exception as exc:
        print(f"读取配置失败：{exc}")
        return 2
    val = validate_config(cfg)
    if not val["ok"]:
        print(format_validation(val))
        return 1
    try:
        report = run_simulation(cfg, trials=args.trials, seed=args.seed, workers=args.workers)
    except ConfigValidationError as exc:
        for e in exc.errors:
            print(f"[错误] {e['path']}: {e['message']}")
        return 1
    if args.out:
        out_path = Path(args.out)
        out_path.parent.mkdir(parents=True, exist_ok=True)
        out_path.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    if args.md:
        md_path = Path(args.md)
        md_path.parent.mkdir(parents=True, exist_ok=True)
        md_path.write_text(to_markdown(report), encoding="utf-8")
    if args.format == "json":
        print(json.dumps(report, ensure_ascii=False, indent=2))
    elif args.format == "md":
        print(to_markdown(report))
    else:
        print(to_text(report))
    if args.out:
        print(f"\n[已保存] JSON 报告：{args.out}")
    if args.md:
        print(f"[已保存] Markdown 报告：{args.md}")
    return 0


def cmd_serve(args: argparse.Namespace) -> int:
    from .server import run_server
    return run_server(host=args.host, port=args.port, open_browser=not args.no_open)


def cmd_resurgence(args: argparse.Namespace) -> int:
    from .resurgence import build_scenario_config, list_scenarios, verify_live
    if args.verify:
        print("正在核对官方来源（worldState.php / 官方新闻页 / 官方掉落表）…")
        print(json.dumps(verify_live(), ensure_ascii=False, indent=2))
        return 0
    if args.export:
        try:
            cfg = build_scenario_config(args.export)
        except KeyError as exc:
            print(f"未知重生方案：{args.export}")
            return 2
        out = Path(args.out or (args.export.replace(":", "_") + ".json"))
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(json.dumps(cfg, ensure_ascii=False, indent=2), encoding="utf-8")
        print(f"已导出重生方案配置：{out}")
        return 0
    for sc in list_scenarios():
        print(f"{sc['id']}  |  {sc['label']}")
    return 0

def cmd_examples(args: argparse.Namespace) -> int:
    out_dir = Path(args.out)
    out_dir.mkdir(parents=True, exist_ok=True)
    (out_dir / "demo.json").write_text(json.dumps(default_config(), ensure_ascii=False, indent=2), encoding="utf-8")
    for eid, cfg in example_configs().items():
        (out_dir / f"example_{eid}.json").write_text(json.dumps(cfg, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"已写入 {len(example_configs()) + 1} 个示例配置到 {out_dir}")
    return 0


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(prog="relic-planner", description="Warframe 虚空遗物 · 有界递归蒙特卡洛规划器")
    parser.add_argument("--version", action="version", version=f"relic-planner {ENGINE_VERSION}")
    sub = parser.add_subparsers(dest="command")

    p_val = sub.add_parser("validate", help="校验一个 JSON 配置")
    p_val.add_argument("config", help="配置文件路径")
    p_val.set_defaults(func=cmd_validate)

    p_sim = sub.add_parser("simulate", help="运行蒙特卡洛模拟并输出报告")
    p_sim.add_argument("config", help="配置文件路径")
    p_sim.add_argument("--trials", type=int, default=None, help="覆盖模拟次数")
    p_sim.add_argument("--seed", type=int, default=None, help="覆盖随机种子")
    p_sim.add_argument("--workers", type=int, default=None, help="覆盖并行进程数（0=自动）")
    p_sim.add_argument("--out", default=None, help="保存完整 JSON 报告的路径")
    p_sim.add_argument("--md", default=None, help="保存 Markdown 报告的路径")
    p_sim.add_argument("--format", choices=["text", "md", "json"], default="text", help="标准输出格式")
    p_sim.set_defaults(func=cmd_simulate)

    p_srv = sub.add_parser("serve", help="启动本地 Web 界面")
    p_srv.add_argument("--host", default="127.0.0.1", help="监听地址（默认仅本机）")
    p_srv.add_argument("--port", type=int, default=8765, help="端口（默认 8765；0=随机）")
    p_srv.add_argument("--no-open", action="store_true", help="不自动打开浏览器")
    p_srv.set_defaults(func=cmd_serve)

    p_ex = sub.add_parser("examples", help="导出内置示例配置")
    p_ex.add_argument("--out", default="configs", help="输出目录")
    p_ex.set_defaults(func=cmd_examples)

    p_res = sub.add_parser("resurgence", help="查看 / 导出 / 核对 Prime 重生方案")
    p_res.add_argument("--verify", action="store_true", help="在线核对官方来源")
    p_res.add_argument("--export", default=None, help="导出指定重生方案为配置 JSON，例如 next:limbo_prime")
    p_res.add_argument("--out", default=None, help="导出路径")
    p_res.set_defaults(func=cmd_resurgence)
    return parser


def main(argv: list[str] | None = None) -> int:
    _reconfigure_stdio()
    parser = build_parser()
    args = parser.parse_args(argv)
    if not getattr(args, "command", None):
        parser.print_help()
        return 0
    return int(args.func(args))

