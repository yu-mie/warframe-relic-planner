"""本地 Web 服务：零第三方依赖的 ThreadingHTTPServer + 静态前端 + JSON API。"""

from __future__ import annotations

import json
import os
import threading
import traceback
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import Any
from urllib.parse import parse_qs, urlparse

from . import ENGINE_VERSION
from .config import format_validation, validate_config
from .engine import ConfigValidationError, run_simulation
from .presets import TEAM_PRESETS, default_config, example_configs
from .resurgence import build_scenario_config, public_payload, verify_live
from .texts import EXPLANATION_ORDER, EXPLANATIONS, STOP_REASONS

ROOT_DIR = Path(__file__).resolve().parent.parent
WEB_DIR = ROOT_DIR / "web"
SCHEMA_PATH = ROOT_DIR / "schema" / "config.schema.json"
MAX_BODY = 4 * 1024 * 1024

CONTENT_TYPES = {
    ".html": "text/html; charset=utf-8",
    ".js": "application/javascript; charset=utf-8",
    ".css": "text/css; charset=utf-8",
    ".json": "application/json; charset=utf-8",
    ".svg": "image/svg+xml",
    ".ico": "image/x-icon",
}


def _json_bytes(obj: Any) -> bytes:
    return json.dumps(obj, ensure_ascii=False).encode("utf-8")


def bootstrap_payload() -> dict[str, Any]:
    return {
        "ok": True,
        "version": ENGINE_VERSION,
        "default_config": build_scenario_config(),
        "resurgence": public_payload(),
        "presets": TEAM_PRESETS,
        "stop_reasons": [{"code": c, "label": l} for c, l in STOP_REASONS],
        "explanations": EXPLANATIONS,
        "explanation_order": [list(x) for x in EXPLANATION_ORDER],
        "limits": {"trials_max": 1000000, "trials_default": 25000},
    }

class PlannerHandler(BaseHTTPRequestHandler):
    server_version = "RelicPlanner/1.0"

    def log_message(self, fmt: str, *args: Any) -> None:  # noqa: A003
        return

    # ---------- helpers ----------
    def _send_json(self, obj: Any, status: int = 200) -> None:
        body = _json_bytes(obj)
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        try:
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def _send_file(self, rel_path: str) -> None:
        target = (WEB_DIR / rel_path).resolve()
        try:
            target.relative_to(WEB_DIR.resolve())
        except ValueError:
            self._send_json({"ok": False, "error": "forbidden"}, 403)
            return
        if not target.is_file():
            self._send_json({"ok": False, "error": "not found"}, 404)
            return
        data = target.read_bytes()
        ctype = CONTENT_TYPES.get(target.suffix.lower(), "application/octet-stream")
        self.send_response(200)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-cache")
        self.end_headers()
        try:
            self.wfile.write(data)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def _read_json(self) -> tuple[Any, str | None]:
        try:
            length = int(self.headers.get("Content-Length", "0"))
        except ValueError:
            return None, "Content-Length 无效"
        if length <= 0:
            return None, "请求体为空"
        if length > MAX_BODY:
            return None, "请求体过大"
        raw = self.rfile.read(length)
        try:
            return json.loads(raw.decode("utf-8")), None
        except Exception as exc:
            return None, f"JSON 解析失败：{exc}"

    # ---------- GET ----------
    def do_GET(self) -> None:  # noqa: N802
        path = urlparse(self.path).path
        if path in ("/", "/index.html"):
            self._send_file("index.html")
        elif path.startswith("/static/"):
            self._send_file(path[len("/static/"):])
        elif path == "/api/health":
            self._send_json({"ok": True, "version": ENGINE_VERSION})
        elif path == "/api/bootstrap":
            self._send_json(bootstrap_payload())
        elif path == "/api/resurgence":
            self._send_json(public_payload())
        elif path == "/api/resurgence/config":
            qs = parse_qs(urlparse(self.path).query)
            sid = (qs.get("scenario") or [None])[0]
            try:
                cfg = build_scenario_config(sid)
                self._send_json(cfg)
            except KeyError as exc:
                self._send_json({"ok": False, "error": str(exc)}, 404)
        elif path == "/api/schema":
            if SCHEMA_PATH.is_file():
                data = SCHEMA_PATH.read_bytes()
                self.send_response(200)
                self.send_header("Content-Type", "application/json; charset=utf-8")
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)
            else:
                self._send_json({"ok": False, "error": "schema not found"}, 404)
        elif path == "/favicon.ico":
            self.send_response(204)
            self.end_headers()
        else:
            self._send_json({"ok": False, "error": "not found"}, 404)

    # ---------- POST ----------
    def do_POST(self) -> None:  # noqa: N802
        path = urlparse(self.path).path
        body, err = self._read_json()
        if err is not None:
            self._send_json({"ok": False, "errors": [{"path": "$", "message": err}], "warnings": []}, 400)
            return
        if path == "/api/validate":
            result = validate_config(body)
            self._send_json(result, 200 if result["ok"] else 200)
            return
        if path == "/api/simulate":
            self._handle_simulate(body)
            return
        if path == "/api/markdown":
            self._handle_markdown(body)
            return
        if path == "/api/resurgence/verify":
            try:
                self._send_json(verify_live())
            except Exception as exc:
                self._send_json({"ok": False, "error": f"核对失败：{exc}"}, 500)
            return
        self._send_json({"ok": False, "error": "not found"}, 404)

    def _handle_markdown(self, body: Any) -> None:
        if not isinstance(body, dict) or body.get("ok") is not True or "meta" not in body:
            self._send_json({"ok": False, "error": "请求体必须是一份报告 JSON"}, 400)
            return
        from .report import to_markdown
        try:
            text = to_markdown(body)
        except Exception as exc:
            self._send_json({"ok": False, "error": f"渲染 Markdown 失败：{exc}"}, 400)
            return
        data = text.encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", "text/markdown; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        try:
            self.wfile.write(data)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def _handle_simulate(self, body: Any) -> None:
        if not isinstance(body, dict):
            self._send_json({"ok": False, "errors": [{"path": "$", "message": "请求体必须是 JSON 对象"}], "warnings": []}, 400)
            return
        cfg = body.get("config", body)
        overrides: dict[str, Any] = {}
        for key in ("trials", "seed", "workers"):
            if key in body and body[key] is not None:
                overrides[key] = body[key]
        try:
            t = overrides.get("trials", cfg.get("simulation", {}).get("trials") if isinstance(cfg, dict) else None)
            if isinstance(t, int) and t > 1000000:
                self._send_json({"ok": False, "errors": [{"path": "simulation.trials", "message": "模拟次数不能超过 1,000,000"}], "warnings": []}, 400)
                return
            report = run_simulation(cfg, trials=overrides.get("trials"), seed=overrides.get("seed"), workers=overrides.get("workers"))
            self._send_json(report, 200)
        except ConfigValidationError as exc:
            self._send_json({"ok": False, "errors": exc.errors, "warnings": []}, 400)
        except Exception as exc:  # pragma: no cover - 防御性
            traceback.print_exc()
            self._send_json({"ok": False, "errors": [{"path": "$", "message": f"服务器内部错误：{type(exc).__name__}: {exc}"}], "warnings": []}, 500)


def make_server(host: str = "127.0.0.1", port: int = 8765) -> ThreadingHTTPServer:
    httpd = ThreadingHTTPServer((host, port), PlannerHandler)
    httpd.daemon_threads = True
    return httpd


def run_server(host: str = "127.0.0.1", port: int = 8765, open_browser: bool = True) -> int:
    httpd = make_server(host, port)
    actual_port = httpd.server_address[1]
    url = f"http://{host}:{actual_port}/"
    print("=" * 62)
    print("  Warframe 虚空遗物 · 有界递归蒙特卡洛规划器")
    print(f"  界面地址: {url}")
    print("  按 Ctrl+C 停止服务")
    print("=" * 62)
    if open_browser:
        threading.Timer(0.6, lambda: webbrowser.open(url)).start()
    try:
        httpd.serve_forever()
    except KeyboardInterrupt:
        print("\n正在停止服务…")
    finally:
        httpd.shutdown()
        httpd.server_close()
    return 0

