#!/usr/bin/env python
# -*- coding: utf-8 -*-
"""
ATK-BLE04 Win11 BLE dashboard.

STM32 sends newline-delimited JSON to ATK-BLE04 UART.
ATK-BLE04 exposes it through BLE service FFF0:
  - FFF1 Notify: module -> PC
  - FFF2 Write:  PC -> module
"""

from __future__ import annotations

import asyncio
import datetime as _dt
from collections import Counter, deque
import json
import math
import queue
import re
import threading
import time
import tkinter as tk
from tkinter import messagebox
from typing import Any, Dict, List, Optional, Tuple

try:  # Optional but strongly recommended for the dashboard charts.
    import matplotlib

    matplotlib.use("TkAgg")
    from matplotlib.backends.backend_tkagg import FigureCanvasTkAgg
    from matplotlib.figure import Figure
except Exception:  # pragma: no cover - GUI fallback only
    FigureCanvasTkAgg = None
    Figure = None

try:
    from bleak import BleakClient, BleakScanner
except ImportError:  # pragma: no cover - handled at runtime
    BleakClient = None
    BleakScanner = None


SERVICE_UUID = "0000fff0-0000-1000-8000-00805f9b34fb"
NOTIFY_UUID = "0000fff1-0000-1000-8000-00805f9b34fb"
WRITE_UUID = "0000fff2-0000-1000-8000-00805f9b34fb"
DEFAULT_NAME_FILTER = "ATK-BLE04"

DASH_BG = "#07111f"
DASH_HEADER = "#0a1424"
DASH_PANEL = "#0f1a2d"
DASH_PANEL_2 = "#15233b"
DASH_PANEL_3 = "#101827"
DASH_BORDER = "#25344f"
DASH_TEXT = "#e6eefc"
DASH_MUTED = "#8ba1c7"
DASH_ACCENT = "#35c2ff"
DASH_ACCENT_2 = "#8b5cf6"
DASH_GOOD = "#22c55e"
DASH_WARN = "#f59e0b"
DASH_BAD = "#ef4444"
DASH_CYAN = "#06b6d4"
DASH_PINK = "#ec4899"
DASH_GREEN = "#10b981"
DASH_ORANGE = "#f97316"
DASH_BLUE = "#3b82f6"
DASH_GRAY = "#475569"
CHART_PALETTE = [DASH_CYAN, DASH_PINK, DASH_GREEN, DASH_ORANGE, DASH_ACCENT_2, DASH_BLUE, "#94a3b8"]
PRESSURE_ROWS = 8
PRESSURE_COLS = 12
PRESSURE_POINTS = PRESSURE_ROWS * PRESSURE_COLS
PRESSURE_DISPLAY_ROWS = PRESSURE_ROWS
PRESSURE_DISPLAY_COLS = PRESSURE_COLS
UI_QUEUE_BUDGET_PER_TICK = 80
POLL_INTERVAL_MS = 30
BUSY_POLL_INTERVAL_MS = 5
CHART_REDRAW_PERIOD_SEC = 0.16
ECG_ADC_CENTER = 2048
ECG_DISPLAY_TARGET = 360
ECG_DISPLAY_PEAK_LIMIT = 560
ECG_DISPLAY_RAW_LIMIT = 1100
ECG_DISPLAY_ENVELOPE_INIT = 56.0
ECG_DISPLAY_ENVELOPE_MIN = 34.0
ECG_DISPLAY_Y_MIN = 1400
ECG_DISPLAY_Y_MAX = 2700
VITALS_SAMPLE_RATE_HZ = 100.0
RESP_HISTORY_SECONDS = 30
RESP_MIN_SECONDS = 12
HEAT_IDLE = "#182533"
HEAT_LOW = "#123A7A"
HEAT_MID = "#F1F5F9"
HEAT_HIGH = "#8B1020"

FONT_FAMILY = "Microsoft YaHei UI"
FONT_TITLE = (FONT_FAMILY, 20, "bold")
FONT_SUBTITLE = (FONT_FAMILY, 10)
FONT_BODY = (FONT_FAMILY, 10)
FONT_BODY_BOLD = (FONT_FAMILY, 10, "bold")
FONT_PANEL_TITLE = (FONT_FAMILY, 11, "bold")
FONT_CARD_TITLE = (FONT_FAMILY, 9)
FONT_CARD_VALUE = ("Segoe UI", 22, "bold")
FONT_MED_TITLE = (FONT_FAMILY, 10, "bold")
FONT_MED_VALUE = ("Segoe UI", 30, "bold")
FONT_MED_SUB = (FONT_FAMILY, 9)
FONT_DIAG_VALUE = (FONT_FAMILY, 12, "bold")
FONT_CHIP = (FONT_FAMILY, 9, "bold")
FONT_LOG = ("Consolas", 10)

if Figure is not None:
    try:
        matplotlib.rcParams.update(
            {
                "font.sans-serif": ["Microsoft YaHei UI", "Microsoft YaHei", "SimHei", "DejaVu Sans"],
                "axes.unicode_minus": False,
                "figure.facecolor": DASH_PANEL,
                "axes.facecolor": DASH_PANEL,
                "savefig.facecolor": DASH_PANEL,
                "text.color": DASH_TEXT,
                "axes.labelcolor": DASH_TEXT,
                "xtick.color": DASH_MUTED,
                "ytick.color": DASH_MUTED,
            }
        )
    except Exception:
        pass


def _to_int(value: Any, default: int = 0) -> int:
    try:
        return int(round(float(value)))
    except (TypeError, ValueError):
        return default


def _to_bool(value: Any) -> bool:
    if isinstance(value, bool):
        return value
    if isinstance(value, (int, float)):
        return value != 0
    if isinstance(value, str):
        return value.strip().lower() not in {"0", "false", "off", "no", "none", "null", "关闭"}
    return bool(value)


def _clamp(value: int, low: int, high: int) -> int:
    return max(low, min(high, value))


def _shorten(text: str, limit: int = 150) -> str:
    text = text.replace("\r", "\\r").replace("\n", "\\n")
    if len(text) <= limit:
        return text
    return text[: limit - 1] + "…"


class BleWorker:
    def __init__(self, ui_queue: "queue.Queue[Tuple[str, object]]") -> None:
        self.ui_queue = ui_queue
        self.loop = asyncio.new_event_loop()
        self.ready = threading.Event()
        self.client: Optional[BleakClient] = None
        self.thread = threading.Thread(target=self._thread_main, name="ble-loop", daemon=True)
        self.thread.start()
        self.ready.wait(timeout=3.0)

    def _thread_main(self) -> None:
        asyncio.set_event_loop(self.loop)
        self.ready.set()
        self.loop.run_forever()

    def submit(self, coro: Any) -> None:
        asyncio.run_coroutine_threadsafe(coro, self.loop)

    def log(self, text: str, level: str = "info") -> None:
        self.ui_queue.put(("log", (level, text)))

    async def scan(self, name_filter: str) -> None:
        if BleakScanner is None:
            self.log("当前 Python 环境未安装 bleak，请执行：python -m pip install bleak", "error")
            self.ui_queue.put(("scan_done", []))
            return

        self.log("开始扫描 BLE 设备，约 5 秒...", "info")
        try:
            devices = await BleakScanner.discover(timeout=5.0, service_uuids=[SERVICE_UUID])
            if not devices:
                devices = await BleakScanner.discover(timeout=5.0)
        except TypeError:
            devices = await BleakScanner.discover(timeout=5.0)
        except Exception as exc:
            self.log(f"扫描失败：{exc!r}", "error")
            self.ui_queue.put(("scan_done", []))
            return

        filtered = []
        for dev in devices:
            name = dev.name or ""
            if (not name_filter) or (name_filter.lower() in name.lower()):
                filtered.append({"name": name or "(unknown)", "address": dev.address})

        self.log(f"扫描完成：找到 {len(filtered)} 个匹配设备", "success")
        self.ui_queue.put(("scan_done", filtered))

    async def connect(self, address: str) -> None:
        if BleakClient is None:
            self.log("当前 Python 环境未安装 bleak，请执行：python -m pip install bleak", "error")
            return

        try:
            if self.client is not None and self.client.is_connected:
                await self.client.disconnect()

            self.log(f"连接中：{address}", "info")
            self.client = BleakClient(address, disconnected_callback=self._on_disconnected)
            await self.client.connect(timeout=12.0)
            await self.client.start_notify(NOTIFY_UUID, self._on_notify)
            try:
                await self.client.write_gatt_char(WRITE_UUID, b"pc_ready\n", response=False)
                self.log("PC -> STM32: pc_ready", "tx")
            except Exception as exc:
                self.log(f"BLE ready handshake failed: {exc!r}", "warn")
            self.ui_queue.put(("state", "connected"))
            self.log("连接成功，已订阅 FFF1 Notify，等待开发板数据...", "success")
            self.log("如果没有回包，请确认开发板“系统设置”里的蓝牙连接开关已打开。", "warn")
        except Exception as exc:
            self.ui_queue.put(("state", "disconnected"))
            self.log(f"连接失败：{exc!r}", "error")

    async def disconnect(self) -> None:
        try:
            if self.client is not None and self.client.is_connected:
                await self.client.disconnect()
        except Exception as exc:
            self.log(f"断开失败：{exc!r}", "error")
        finally:
            self.client = None
            self.ui_queue.put(("state", "disconnected"))

    async def write_text(self, text: str) -> None:
        text = text.strip()
        if not text:
            self.log("发送内容为空，已忽略。", "warn")
            return
        if self.client is None or not self.client.is_connected:
            self.log("尚未连接到 ATK-BLE04，消息未发送。", "warn")
            return

        payload = (text + "\n").encode("utf-8")
        try:
            await self.client.write_gatt_char(WRITE_UUID, payload, response=False)
            self.log(f"PC -> STM32：{text}", "tx")
        except Exception as exc:
            self.log(f"写入失败：{exc!r}", "error")

    def _on_notify(self, _sender: object, data: bytearray) -> None:
        text = bytes(data).decode("utf-8", errors="replace")
        self.ui_queue.put(("rx", text))

    def _on_disconnected(self, _client: BleakClient) -> None:
        self.client = None
        self.ui_queue.put(("state", "disconnected"))
        self.log("BLE 已断开连接。", "warn")

    def close(self) -> None:
        if not self.loop.is_running():
            return
        try:
            future = asyncio.run_coroutine_threadsafe(self.disconnect(), self.loop)
            future.result(timeout=1.5)
        except Exception:
            pass
        self.loop.call_soon_threadsafe(self.loop.stop)
        self.thread.join(timeout=2.0)
        try:
            self.loop.close()
        except Exception:
            pass


class ModernBleGui(tk.Tk):
    def __init__(self) -> None:
        super().__init__()
        self.title("ATK-BLE04 蓝牙数据大屏")
        self.geometry("1440x900")
        self.minsize(1280, 820)
        self.configure(bg=DASH_BG)
        try:
            self.tk.call("tk", "scaling", 1.12)
        except tk.TclError:
            pass

        self.ui_queue: "queue.Queue[Tuple[str, object]]" = queue.Queue()
        self.worker = BleWorker(self.ui_queue)

        self.devices: List[Dict[str, str]] = []
        self.rx_buffer = ""
        self.connected = False
        self.total_packets = 0
        self.diagnosis_stream_active = False
        self.vitals_stream_active = False
        self.latest_prob: Optional[int] = None
        self.latest_gate: Optional[bool] = None
        self.latest_seq = "--"
        self.latest_size_text = "--"
        self.latest_depth_text = "--"
        self.latest_category = "等待"
        self.latest_ecg: Optional[int] = None
        self.latest_ecg_quality = 0
        self.latest_ecg_lead_off = True
        self.latest_ppg: Optional[int] = None
        self.latest_ppg_quality = 0
        self.latest_finger_present = False
        self.latest_ir: Optional[int] = None
        self.latest_red: Optional[int] = None
        self.latest_ir_ac: Optional[int] = None
        self.latest_ir_dc: Optional[int] = None
        self.latest_perf_index_direct: Optional[float] = None
        self.latest_heart_rate: Optional[int] = None
        self.latest_heart_source = "等待"
        self.latest_ecg_heart_rate: Optional[int] = None
        self.latest_ppg_heart_rate: Optional[int] = None
        self.latest_spo2: Optional[int] = None
        self.latest_vitals_alarm = False
        self.latest_vitals_state = "等待生命体征报文"
        self.latest_resp_rate: Optional[int] = None
        self.latest_resp_source = "--"
        self.latest_resp_rate_direct: Optional[int] = None
        self.latest_resp_source_direct = "--"
        self.latest_perf_index: Optional[float] = None
        self.latest_sensor_ok: Optional[bool] = None
        self.latest_audio_ok: Optional[bool] = None
        self.latest_model_ok: Optional[bool] = None
        self.latest_sensor_frames = 0
        self.latest_sensor_errors = 0
        self.latest_inference_count = 0
        self.latest_audio_status = 0
        self.pressure_grid: List[int] = [0] * PRESSURE_POINTS
        self.pressure_max = 0
        self.pressure_active = 0
        self.pressure_marker: Optional[Tuple[int, int]] = None
        self.message_history: "deque[str]" = deque(maxlen=120)
        self.prob_history: "deque[int]" = deque(maxlen=60)
        self.size_history: "deque[Optional[int]]" = deque(maxlen=60)
        self.depth_history: "deque[Optional[int]]" = deque(maxlen=60)
        self.gate_history: "deque[int]" = deque(maxlen=60)
        self.ecg_history: "deque[int]" = deque(maxlen=600)
        self.ecg_quality_history: "deque[int]" = deque(maxlen=600)
        self.ppg_history: "deque[int]" = deque(maxlen=600)
        self.ecg_resp_history: "deque[int]" = deque(maxlen=int(VITALS_SAMPLE_RATE_HZ * RESP_HISTORY_SECONDS))
        self.ppg_resp_history: "deque[int]" = deque(maxlen=int(VITALS_SAMPLE_RATE_HZ * RESP_HISTORY_SECONDS))
        self.ir_history: "deque[int]" = deque(maxlen=600)
        self.red_history: "deque[int]" = deque(maxlen=600)
        self.heart_history: "deque[Optional[int]]" = deque(maxlen=240)
        self.spo2_history: "deque[Optional[int]]" = deque(maxlen=240)

        self.name_filter = tk.StringVar(value=DEFAULT_NAME_FILTER)
        self.send_text = tk.StringVar(value="ping from win11")
        self.summary_var = tk.StringVar(value="等待开发板 BLE 报文...")
        self.system_var = tk.StringVar(value="系统状态 | 触觉传感器 -- | 音频模块 -- | AI模型 --")
        self.card_vars: Dict[str, Dict[str, tk.StringVar]] = {}
        self.med_vars: Dict[str, Dict[str, Any]] = {}
        self.dashboard_dirty = False
        self.chart_dirty = False
        self.pressure_dirty = True
        self.last_chart_draw = 0.0
        self.last_diag_log_time = 0.0

        self.prob_chart: Dict[str, Any] = {}
        self.type_chart: Dict[str, Any] = {}
        self.trend_chart: Dict[str, Any] = {}
        self.ecg_chart: Dict[str, Any] = {}
        self.ppg_chart: Dict[str, Any] = {}
        self.vitals_chart: Dict[str, Any] = {}
        self.diag_vars: Dict[str, tk.StringVar] = {}
        self.pressure_canvas: Optional[tk.Canvas] = None

        self._build_ui()
        self._refresh_dashboard()
        self._refresh_charts()
        self.after(POLL_INTERVAL_MS, self._poll_events)
        self.after(1000, self._tick_clock)
        self.protocol("WM_DELETE_WINDOW", self._on_close)

        if BleakClient is None:
            messagebox.showwarning(
                "缺少依赖",
                "当前 Python 环境未安装 bleak。\n\n"
                r"D:\Anaconda3\envs\monai_5070\python.exe -m pip install bleak",
            )

    def _build_ui(self) -> None:
        self.grid_columnconfigure(0, weight=1)
        self.grid_rowconfigure(1, weight=1)

        self._build_header()
        self._build_body()

    def _build_header(self) -> None:
        header = tk.Frame(self, bg=DASH_HEADER, height=86)
        header.grid(row=0, column=0, sticky="ew")
        header.grid_propagate(False)
        header.grid_columnconfigure(0, weight=1)

        accent = tk.Frame(header, bg=DASH_ACCENT, height=3)
        accent.grid(row=0, column=0, columnspan=2, sticky="ew")

        brand = tk.Frame(header, bg=DASH_HEADER)
        brand.grid(row=1, column=0, sticky="w", padx=22, pady=(12, 10))

        tk.Label(
            brand,
            text="ATK-BLE04 蓝牙数据大屏",
            bg=DASH_HEADER,
            fg=DASH_TEXT,
            font=FONT_TITLE,
        ).pack(anchor="w")
        tk.Label(
            brand,
            text="Win11 BLE 连接验证 · STM32 实时生命体征 · 心电/脉搏波监测",
            bg=DASH_HEADER,
            fg=DASH_MUTED,
            font=FONT_SUBTITLE,
        ).pack(anchor="w", pady=(3, 0))

        chips = tk.Frame(header, bg=DASH_HEADER)
        chips.grid(row=1, column=1, sticky="e", padx=22, pady=(14, 10))

        self.clock_chip = self._make_chip(chips, "时间 --:--:--", DASH_PANEL_2)
        self.clock_chip.pack(side=tk.LEFT, padx=(0, 10))

        self.conn_chip = self._make_chip(chips, "状态：未连接", DASH_BAD)
        self.conn_chip.pack(side=tk.LEFT, padx=(0, 10))

        self.last_chip = self._make_chip(chips, "最新：等待", DASH_GRAY)
        self.last_chip.pack(side=tk.LEFT)

    def _build_body(self) -> None:
        body = tk.Frame(self, bg=DASH_BG)
        body.grid(row=1, column=0, sticky="nsew", padx=18, pady=(14, 12))
        body.grid_columnconfigure(0, weight=0)
        body.grid_columnconfigure(1, weight=1)
        body.grid_rowconfigure(0, weight=1)

        self._build_sidebar(body)
        self._build_dashboard(body)

    def _build_sidebar(self, parent: tk.Frame) -> None:
        sidebar = tk.Frame(parent, bg=DASH_PANEL, width=350, highlightbackground=DASH_BORDER, highlightthickness=1)
        sidebar.grid(row=0, column=0, sticky="nsw", padx=(0, 14))
        sidebar.grid_propagate(False)
        sidebar.grid_rowconfigure(1, weight=3)
        sidebar.grid_rowconfigure(2, weight=2)
        sidebar.grid_columnconfigure(0, weight=1)

        controls = tk.Frame(sidebar, bg=DASH_PANEL, padx=16, pady=14)
        controls.grid(row=0, column=0, sticky="ew")
        controls.grid_columnconfigure(0, weight=1)
        controls.grid_columnconfigure(1, weight=1)

        tk.Label(controls, text="设备名称过滤", bg=DASH_PANEL, fg=DASH_MUTED, font=FONT_CARD_TITLE).grid(
            row=0, column=0, columnspan=2, sticky="w"
        )
        name_entry = tk.Entry(
            controls,
            textvariable=self.name_filter,
            bg=DASH_PANEL_3,
            fg=DASH_TEXT,
            insertbackground=DASH_TEXT,
            relief="flat",
            highlightthickness=1,
            highlightbackground=DASH_BORDER,
            highlightcolor=DASH_ACCENT,
            font=FONT_BODY,
        )
        name_entry.grid(row=1, column=0, columnspan=2, sticky="ew", pady=(7, 12), ipady=7)

        self._make_button(controls, "扫描设备", self.scan, DASH_BLUE, "#60a5fa").grid(
            row=2, column=0, sticky="ew", padx=(0, 6), pady=(0, 8)
        )
        self._make_button(controls, "连接选中", self.connect_selected, DASH_GREEN, "#34d399").grid(
            row=2, column=1, sticky="ew", padx=(6, 0), pady=(0, 8)
        )
        self._make_button(controls, "断开连接", self.disconnect, DASH_BAD, "#f87171").grid(
            row=3, column=0, sticky="ew", padx=(0, 6)
        )
        self._make_button(controls, "清空日志", self.clear_log, DASH_GRAY, "#64748b").grid(
            row=3, column=1, sticky="ew", padx=(6, 0)
        )

        device_panel = tk.Frame(sidebar, bg=DASH_PANEL, padx=16, pady=8)
        device_panel.grid(row=1, column=0, sticky="nsew")
        device_panel.grid_columnconfigure(0, weight=1)
        device_panel.grid_rowconfigure(1, weight=1)

        tk.Label(device_panel, text="BLE 设备列表", bg=DASH_PANEL, fg=DASH_TEXT, font=FONT_PANEL_TITLE).grid(
            row=0, column=0, sticky="w", pady=(0, 8)
        )

        list_box = tk.Frame(device_panel, bg=DASH_PANEL_3, highlightbackground=DASH_BORDER, highlightthickness=1)
        list_box.grid(row=1, column=0, sticky="nsew")
        list_box.grid_columnconfigure(0, weight=1)
        list_box.grid_rowconfigure(0, weight=1)

        self.device_list = tk.Listbox(
            list_box,
            bg=DASH_PANEL_3,
            fg=DASH_TEXT,
            selectbackground=DASH_ACCENT_2,
            selectforeground="#ffffff",
            activestyle="none",
            relief="flat",
            borderwidth=0,
            highlightthickness=0,
            font=FONT_BODY,
            exportselection=False,
        )
        self.device_list.grid(row=0, column=0, sticky="nsew", padx=(8, 0), pady=8)
        self.device_list.bind("<Double-Button-1>", lambda _event: self.connect_selected())

        device_scroll = tk.Scrollbar(list_box, command=self.device_list.yview)
        device_scroll.grid(row=0, column=1, sticky="ns")
        self.device_list.configure(yscrollcommand=device_scroll.set)

        tk.Label(
            device_panel,
            text="提示：扫描后可双击 ATK-BLE04 直接连接。",
            bg=DASH_PANEL,
            fg=DASH_MUTED,
            font=FONT_CARD_TITLE,
        ).grid(row=2, column=0, sticky="w", pady=(8, 0))

        self._build_log_panel(sidebar).grid(row=2, column=0, sticky="nsew", padx=16, pady=(8, 14))

    def _build_dashboard(self, parent: tk.Frame) -> None:
        dash = tk.Frame(parent, bg=DASH_BG)
        dash.grid(row=0, column=1, sticky="nsew")
        dash.grid_columnconfigure(0, weight=1)
        dash.grid_rowconfigure(0, weight=1)

        cards = tk.Frame(dash, bg=DASH_BG)
        cards.grid(row=0, column=0, sticky="ew")
        for col in range(4):
            cards.grid_columnconfigure(col, weight=1, uniform="cards")

        self._make_metric_card(cards, "state", "连接状态", DASH_GREEN, "未连接", "等待 BLE 连接").grid(
            row=0, column=0, sticky="ew", padx=(0, 8)
        )
        self._make_metric_card(cards, "finger", "手指状态", DASH_CYAN, "--", "等待 MAX30102 数据").grid(
            row=0, column=1, sticky="ew", padx=8
        )
        self._make_metric_card(cards, "heart", "心率", DASH_BAD, "--", "等待 MAX30102 数据").grid(
            row=0, column=2, sticky="ew", padx=8
        )
        self._make_metric_card(cards, "spo2", "血氧", DASH_BLUE, "--", "等待 MAX30102 数据").grid(
            row=0, column=3, sticky="ew", padx=(8, 0)
        )
        self._make_metric_card(cards, "ecg", "心电质量", DASH_GREEN, "--", "等待 AD8232 数据").grid(
            row=1, column=0, sticky="ew", padx=(0, 8), pady=(12, 0)
        )
        self._make_metric_card(cards, "ppg", "脉搏波质量", DASH_ORANGE, "--", "等待 PPG 波形").grid(
            row=1, column=1, sticky="ew", padx=8, pady=(12, 0)
        )
        self._make_metric_card(cards, "prob", "诊断概率", DASH_PINK, "--", "等待 diagnosis 报文").grid(
            row=1, column=2, sticky="ew", padx=8, pady=(12, 0)
        )
        self._make_metric_card(cards, "packets", "报文总数", DASH_ORANGE, "0", "最近 120 条用于饼图").grid(
            row=1, column=3, sticky="ew", padx=(8, 0), pady=(12, 0)
        )

        cards.grid_remove()

        content = tk.Frame(dash, bg=DASH_BG)
        content.grid(row=0, column=0, sticky="nsew")
        content.grid_rowconfigure(0, weight=3, uniform="dashboard_rows")
        content.grid_rowconfigure(1, weight=2, uniform="dashboard_rows")
        content.grid_columnconfigure(0, weight=7, uniform="dashboard_cols")
        content.grid_columnconfigure(1, weight=4, uniform="dashboard_cols")

        self.ecg_chart = self._make_chart_panel(content, "AD8232 实时心电波形", DASH_GREEN)
        self.ecg_chart["frame"].grid(row=0, column=0, sticky="nsew", padx=(0, 12), pady=(0, 12))

        self.ppg_chart = self._make_chart_panel(content, "MAX30102 PPG 脉搏波", DASH_CYAN)
        self.ppg_chart["frame"].grid(row=1, column=0, sticky="nsew", padx=(0, 12))

        right_stack = tk.Frame(content, bg=DASH_BG)
        right_stack.grid(row=0, column=1, rowspan=2, sticky="nsew")
        right_stack.grid_columnconfigure(0, weight=1)
        right_stack.grid_rowconfigure(0, weight=4, uniform="right_stack")
        right_stack.grid_rowconfigure(1, weight=5, uniform="right_stack")

        self._build_medical_panel(right_stack).grid(row=0, column=0, sticky="nsew", pady=(0, 12))
        self._build_diagnosis_panel(right_stack).grid(row=1, column=0, sticky="nsew")

    def _build_medical_panel(self, parent: tk.Widget) -> tk.Frame:
        outer = tk.Frame(parent, bg=DASH_BLUE, padx=1, pady=1)
        inner = tk.Frame(outer, bg=DASH_PANEL)
        inner.pack(fill=tk.BOTH, expand=True)
        inner.grid_columnconfigure(0, weight=1)
        inner.grid_rowconfigure(1, weight=1)

        title_row = tk.Frame(inner, bg=DASH_PANEL, padx=14, pady=10)
        title_row.grid(row=0, column=0, sticky="ew")
        tk.Label(title_row, text="实时医学指标", bg=DASH_PANEL, fg=DASH_TEXT, font=FONT_PANEL_TITLE).pack(side=tk.LEFT)
        tk.Label(title_row, text="实时", bg=DASH_BLUE, fg="#ffffff", font=FONT_CHIP, padx=8, pady=3).pack(side=tk.RIGHT)

        grid = tk.Frame(inner, bg=DASH_PANEL, padx=10, pady=2)
        grid.grid(row=1, column=0, sticky="nsew")
        for col in range(2):
            grid.grid_columnconfigure(col, weight=1, uniform="medical_cols")
        for row in range(3):
            grid.grid_rowconfigure(row, weight=1, uniform="medical_rows")

        self._make_med_value(grid, "heart", "心率", "BPM", DASH_BAD, 0, 0)
        self._make_med_value(grid, "spo2", "血氧饱和度", "%", DASH_BLUE, 0, 1)
        self._make_med_value(grid, "pi", "外周灌注指数", "%", DASH_ORANGE, 1, 0)
        self._make_med_value(grid, "resp", "呼吸频率", "次/分", DASH_GREEN, 1, 1)
        self._make_med_value(grid, "ecgq", "ECG质量", "%", DASH_GREEN, 2, 0)
        self._make_med_value(grid, "ppgq", "PPG质量", "%", DASH_CYAN, 2, 1)
        return outer

    def _make_med_value(
        self,
        parent: tk.Widget,
        key: str,
        title: str,
        unit: str,
        accent: str,
        row: int,
        col: int,
    ) -> None:
        value_var = tk.StringVar(value="--")
        sub_var = tk.StringVar(value="等待数据")
        box = tk.Frame(parent, bg=DASH_PANEL_2, highlightbackground=DASH_BORDER, highlightthickness=1, padx=10, pady=6)
        box.grid(row=row, column=col, sticky="nsew", padx=(0, 6) if col == 0 else (6, 0), pady=5)
        tk.Frame(box, bg=accent, height=3).pack(fill=tk.X, pady=(0, 5))
        tk.Label(box, text=title, bg=DASH_PANEL_2, fg=DASH_MUTED, font=FONT_MED_TITLE).pack(anchor="w")
        value_row = tk.Frame(box, bg=DASH_PANEL_2)
        value_row.pack(anchor="w", pady=(1, 0), fill=tk.X)
        value_label = tk.Label(value_row, textvariable=value_var, bg=DASH_PANEL_2, fg=accent, font=FONT_MED_VALUE)
        value_label.pack(side=tk.LEFT)
        if unit:
            tk.Label(value_row, text=unit, bg=DASH_PANEL_2, fg=DASH_MUTED, font=FONT_MED_SUB).pack(
                side=tk.LEFT, padx=(6, 0), pady=(8, 0)
            )
        tk.Label(
            box,
            textvariable=sub_var,
            bg=DASH_PANEL_2,
            fg=DASH_MUTED,
            font=FONT_MED_SUB,
            anchor="w",
            justify=tk.LEFT,
            wraplength=210,
        ).pack(anchor="w", fill=tk.X, pady=(2, 0))
        self.med_vars[key] = {"value": value_var, "sub": sub_var, "label": value_label, "accent": accent}

    def _build_diagnosis_panel(self, parent: tk.Widget) -> tk.Frame:
        outer = tk.Frame(parent, bg=DASH_PINK, padx=1, pady=1)
        inner = tk.Frame(outer, bg=DASH_PANEL)
        inner.pack(fill=tk.BOTH, expand=True)
        inner.grid_columnconfigure(0, weight=1)
        inner.grid_rowconfigure(1, weight=1)

        title_row = tk.Frame(inner, bg=DASH_PANEL, padx=12, pady=9)
        title_row.grid(row=0, column=0, sticky="ew")
        tk.Label(title_row, text="肺结节触觉压力诊断阵列", bg=DASH_PANEL, fg=DASH_TEXT, font=FONT_PANEL_TITLE).pack(side=tk.LEFT)
        tk.Label(title_row, text="AI", bg=DASH_PINK, fg="#ffffff", font=FONT_CHIP, padx=8, pady=3).pack(side=tk.RIGHT)

        heatmap_box = tk.Frame(inner, bg=DASH_PANEL_3, highlightbackground=DASH_BORDER, highlightthickness=1)
        heatmap_box.grid(row=1, column=0, sticky="nsew", padx=10, pady=(0, 8))
        heatmap_box.grid_columnconfigure(0, weight=1)
        heatmap_box.grid_rowconfigure(0, weight=1)

        self.pressure_canvas = tk.Canvas(heatmap_box, bg=DASH_PANEL_3, highlightthickness=0)
        self.pressure_canvas.grid(row=0, column=0, sticky="nsew", padx=6, pady=6)
        self.pressure_canvas.bind("<Configure>", lambda _event: self._draw_pressure_heatmap())

        metrics = tk.Frame(inner, bg=DASH_PANEL)
        metrics.grid(row=2, column=0, sticky="ew", padx=10, pady=(0, 8))
        metrics.grid_columnconfigure(0, weight=1, uniform="diag_metrics")
        metrics.grid_columnconfigure(1, weight=1, uniform="diag_metrics")

        self._make_diag_value(metrics, "肺结节概率", "diag_prob", DASH_PINK, 0, 0)
        self._make_diag_value(metrics, "尺寸估计值", "diag_size", DASH_CYAN, 0, 1)
        self._make_diag_value(metrics, "深度分类", "diag_depth", DASH_ORANGE, 1, 0)
        self._make_diag_value(metrics, "可疑位置", "diag_marker", DASH_BAD, 1, 1)
        return outer

    def _make_diag_value(self, parent: tk.Widget, title: str, key: str, accent: str, row: int, col: int) -> None:
        value_var = tk.StringVar(value="--")
        self.diag_vars[key] = value_var

        box = tk.Frame(parent, bg=DASH_PANEL_2, highlightbackground=DASH_BORDER, highlightthickness=1, padx=9, pady=6)
        box.grid(row=row, column=col, sticky="ew", padx=(0, 5) if col == 0 else (5, 0), pady=(0, 6))
        tk.Label(box, text=title, bg=DASH_PANEL_2, fg=DASH_MUTED, font=FONT_CARD_TITLE).pack(anchor="w")
        tk.Label(box, textvariable=value_var, bg=DASH_PANEL_2, fg=accent, font=FONT_DIAG_VALUE).pack(anchor="w", pady=(2, 0))

    def _build_log_panel(self, parent: tk.Widget) -> tk.Frame:
        log_panel = tk.Frame(parent, bg=DASH_PANEL, highlightbackground=DASH_BORDER, highlightthickness=1)
        log_panel.grid_columnconfigure(0, weight=1)
        log_panel.grid_rowconfigure(1, weight=1)

        title_bar = tk.Frame(log_panel, bg=DASH_PANEL)
        title_bar.grid(row=0, column=0, columnspan=2, sticky="ew", padx=10, pady=(8, 4))
        tk.Label(
            title_bar,
            text="接收日志 / 调试时间线",
            bg=DASH_PANEL,
            fg=DASH_TEXT,
            font=FONT_PANEL_TITLE,
        ).pack(side=tk.LEFT)

        self.log_text = tk.Text(
            log_panel,
            bg="#050b14",
            fg=DASH_TEXT,
            insertbackground=DASH_TEXT,
            relief="flat",
            borderwidth=0,
            highlightthickness=0,
            wrap=tk.WORD,
            font=FONT_LOG,
            state=tk.DISABLED,
        )
        self.log_text.grid(row=1, column=0, sticky="nsew", padx=(10, 0), pady=(0, 10))
        log_scroll = tk.Scrollbar(log_panel, command=self.log_text.yview)
        log_scroll.grid(row=1, column=1, sticky="ns", padx=(0, 10), pady=(0, 10))
        self.log_text.configure(yscrollcommand=log_scroll.set)

        self.log_text.tag_configure("info", foreground="#cbd5e1")
        self.log_text.tag_configure("success", foreground=DASH_GOOD)
        self.log_text.tag_configure("warn", foreground=DASH_WARN)
        self.log_text.tag_configure("error", foreground=DASH_BAD)
        self.log_text.tag_configure("rx", foreground=DASH_CYAN)
        self.log_text.tag_configure("tx", foreground=DASH_ACCENT_2)

        self._append_log("操作顺序：扫描设备 -> 选中 ATK-BLE04 -> 连接 -> 打开开发板蓝牙连接开关。", "info")
        self._append_log("当前看板以 ECG/PPG 实时波形和大字号医学指标为主，同时兼容 diagnosis / pc_rx / link / ble / telemetry 报文。", "info")
        if FigureCanvasTkAgg is None or Figure is None:
            self._append_log("未检测到 matplotlib，图表区域将以文字占位显示。建议安装：python -m pip install matplotlib", "warn")
        return log_panel

    def _make_chip(self, parent: tk.Widget, text: str, bg: str) -> tk.Label:
        return tk.Label(
            parent,
            text=text,
            bg=bg,
            fg="#ffffff",
            font=FONT_CHIP,
            padx=12,
            pady=7,
        )

    def _make_button(self, parent: tk.Widget, text: str, command: Any, bg: str, hover: str) -> tk.Button:
        button = tk.Button(
            parent,
            text=text,
            command=command,
            bg=bg,
            fg="#ffffff",
            activebackground=hover,
            activeforeground="#ffffff",
            relief="flat",
            borderwidth=0,
            padx=12,
            pady=8,
            font=FONT_BODY_BOLD,
            cursor="hand2",
        )
        button.bind("<Enter>", lambda _event: button.configure(bg=hover))
        button.bind("<Leave>", lambda _event: button.configure(bg=bg))
        return button

    def _make_metric_card(
        self,
        parent: tk.Widget,
        key: str,
        title: str,
        accent: str,
        value: str,
        subtitle: str,
    ) -> tk.Frame:
        outer = tk.Frame(parent, bg=accent, padx=1, pady=1)
        inner = tk.Frame(outer, bg=DASH_PANEL_2, padx=14, pady=11)
        inner.pack(fill=tk.BOTH, expand=True)
        tk.Frame(inner, bg=accent, height=3).pack(fill=tk.X, pady=(0, 9))

        value_var = tk.StringVar(value=value)
        sub_var = tk.StringVar(value=subtitle)
        self.card_vars[key] = {"value": value_var, "sub": sub_var}

        tk.Label(inner, text=title, bg=DASH_PANEL_2, fg=DASH_MUTED, font=FONT_CARD_TITLE).pack(anchor="w")
        tk.Label(
            inner,
            textvariable=value_var,
            bg=DASH_PANEL_2,
            fg=DASH_TEXT,
            font=FONT_CARD_VALUE,
            justify=tk.LEFT,
            wraplength=220,
        ).pack(anchor="w", pady=(3, 0))
        tk.Label(inner, textvariable=sub_var, bg=DASH_PANEL_2, fg=accent, font=FONT_CARD_TITLE).pack(
            anchor="w", pady=(2, 0)
        )
        return outer

    def _make_chart_panel(self, parent: tk.Widget, title: str, accent: str) -> Dict[str, Any]:
        outer = tk.Frame(parent, bg=accent, padx=1, pady=1)
        inner = tk.Frame(outer, bg=DASH_PANEL)
        inner.pack(fill=tk.BOTH, expand=True)

        title_row = tk.Frame(inner, bg=DASH_PANEL, padx=12, pady=10)
        title_row.pack(fill=tk.X)
        tk.Label(title_row, text=title, bg=DASH_PANEL, fg=DASH_TEXT, font=FONT_PANEL_TITLE).pack(side=tk.LEFT)
        tk.Label(title_row, text="实时", bg=accent, fg="#ffffff", font=FONT_CHIP, padx=8, pady=3).pack(side=tk.RIGHT)

        body = tk.Frame(inner, bg=DASH_PANEL)
        body.pack(fill=tk.BOTH, expand=True, padx=8, pady=(0, 8))

        if FigureCanvasTkAgg is None or Figure is None:
            tk.Label(
                body,
                text="图表模块未启用\n请安装 matplotlib",
                bg=DASH_PANEL,
                fg=DASH_MUTED,
                font=FONT_BODY_BOLD,
                justify=tk.CENTER,
            ).pack(fill=tk.BOTH, expand=True)
            return {"frame": outer, "ax": None, "canvas": None}

        fig = Figure(figsize=(8.8, 3.2), dpi=100, facecolor=DASH_PANEL)
        fig.subplots_adjust(left=0.055, right=0.985, top=0.94, bottom=0.16)
        ax = fig.add_subplot(111)
        ax.set_facecolor(DASH_PANEL)
        canvas = FigureCanvasTkAgg(fig, master=body)
        widget = canvas.get_tk_widget()
        widget.configure(bg=DASH_PANEL, highlightthickness=0)
        widget.pack(fill=tk.BOTH, expand=True)
        return {"frame": outer, "fig": fig, "ax": ax, "canvas": canvas}

    def scan(self) -> None:
        self.devices.clear()
        self.device_list.delete(0, tk.END)
        self._refresh_dashboard()
        self.worker.submit(self.worker.scan(self.name_filter.get().strip()))

    def connect_selected(self) -> None:
        index = self.device_list.curselection()
        if not index:
            messagebox.showinfo("选择设备", "请先扫描并选中 ATK-BLE04。")
            return

        address = self.devices[index[0]]["address"]
        self.worker.submit(self.worker.connect(address))

    def disconnect(self) -> None:
        self.worker.submit(self.worker.disconnect())

    def send_to_board(self) -> None:
        self.worker.submit(self.worker.write_text(self.send_text.get()))

    def clear_log(self) -> None:
        self.log_text.configure(state=tk.NORMAL)
        self.log_text.delete("1.0", tk.END)
        self.log_text.configure(state=tk.DISABLED)

    def _poll_events(self) -> None:
        processed = 0
        try:
            while processed < UI_QUEUE_BUDGET_PER_TICK:
                kind, payload = self.ui_queue.get_nowait()
                processed += 1
                if kind == "log":
                    level, text = payload  # type: ignore[misc]
                    self._append_log(str(text), str(level))
                elif kind == "rx":
                    self._handle_rx(str(payload))
                elif kind == "scan_done":
                    self._show_devices(payload)  # type: ignore[arg-type]
                elif kind == "state":
                    self._set_state(str(payload))
        except queue.Empty:
            pass
        if self.dashboard_dirty:
            self._refresh_dashboard()
            self.dashboard_dirty = False
        if self.chart_dirty:
            now = time.monotonic()
            if (now - self.last_chart_draw) >= CHART_REDRAW_PERIOD_SEC:
                self._refresh_charts()
                self.chart_dirty = False
                self.last_chart_draw = now
        delay = BUSY_POLL_INTERVAL_MS if not self.ui_queue.empty() else POLL_INTERVAL_MS
        self.after(delay, self._poll_events)

    def _mark_dirty(self, charts: bool = True) -> None:
        self.dashboard_dirty = True
        if charts:
            self.chart_dirty = True

    def _tick_clock(self) -> None:
        now = _dt.datetime.now().strftime("%H:%M:%S")
        self.clock_chip.configure(text=f"时间 {now}")
        self.after(1000, self._tick_clock)

    def _show_devices(self, devices: List[Dict[str, str]]) -> None:
        self.devices = devices
        self.device_list.delete(0, tk.END)
        for dev in devices:
            self.device_list.insert(tk.END, f"{dev['name']}  |  {dev['address']}")
        if len(devices) == 1:
            self.device_list.selection_set(0)
        self._refresh_dashboard()

    def _handle_rx(self, text: str) -> None:
        self.rx_buffer += text
        while True:
            start = self.rx_buffer.find("{")
            if start < 0:
                if len(self.rx_buffer) > 512:
                    self.rx_buffer = self.rx_buffer[-128:]
                return
            if start > 0:
                self.rx_buffer = self.rx_buffer[start:]

            depth = 0
            in_string = False
            escaped = False
            end = -1
            for index, char in enumerate(self.rx_buffer):
                if escaped:
                    escaped = False
                    continue
                if char == "\\":
                    escaped = in_string
                    continue
                if char == '"':
                    in_string = not in_string
                    continue
                if in_string:
                    continue
                if char == "{":
                    depth += 1
                elif char == "}":
                    depth -= 1
                    if depth == 0:
                        end = index + 1
                        break

            if end < 0:
                if len(self.rx_buffer) > 4096:
                    self.rx_buffer = self.rx_buffer[-1024:]
                return

            line = self.rx_buffer[:end].strip()
            self.rx_buffer = self.rx_buffer[end:].lstrip("\r\n\t ")
            if line:
                self._handle_line(line)

    def _handle_line(self, line: str) -> None:
        self.total_packets += 1

        try:
            obj = json.loads(line)
        except json.JSONDecodeError:
            self._append_log(f"STM32 -> PC：{line}", "rx")
            self.message_history.append("其他")
            self.latest_category = "其他"
            self.last_chip.configure(text="最新：其他", bg=self._category_color("其他"))
            self.summary_var.set(f"非 JSON 报文 | {_shorten(line)}")
            self._mark_dirty()
            return

        msg_type = str(obj.get("type", obj.get("t", "other")))
        if msg_type == "v":
            msg_type = "vitals"
        elif msg_type == "d":
            msg_type = "diagnosis"
        if msg_type in {"w", "wv", "m"}:
            category = self._message_category("vitals")
        elif msg_type in {"dc", "vc"}:
            category = self._message_category("sys")
        else:
            category = self._message_category(msg_type)

        if msg_type not in {"vitals", "w", "wv", "m", "diagnosis", "sys", "dc", "vc"}:
            self._append_log(f"STM32 -> PC：{line}", "rx")
        elif msg_type == "diagnosis" and self.total_packets % 20 == 0:
            self._append_log(f"STM32 -> PC：diagnosis seq={obj.get('seq', obj.get('s', '--'))}", "rx")
        elif msg_type == "sys" and self.total_packets % 40 == 0:
            self._append_log(f"STM32 -> PC：sys seq={obj.get('s', '--')}", "rx")
        elif self.total_packets % 100 == 0:
            self._append_log(f"STM32 -> PC：vitals seq={obj.get('seq', obj.get('s', '--'))}", "rx")
        self.latest_category = category
        self.message_history.append(category)
        self.last_chip.configure(text=f"最新：{category}", bg=self._category_color(category))

        if msg_type == "diagnosis":
            self._handle_diagnosis(obj)
        elif msg_type == "vitals":
            self._handle_vitals(obj)
        elif msg_type == "w":
            self._handle_vitals_wave(obj)
        elif msg_type == "wv":
            self._handle_vitals_wave_batch(obj)
        elif msg_type == "m":
            self._handle_vitals_metric(obj)
        elif msg_type == "dc":
            self._handle_diagnosis_control(obj)
        elif msg_type == "vc":
            self._handle_vitals_control(obj)
        elif msg_type == "sys":
            self._handle_system_status(obj)
        elif msg_type == "pc_rx":
            text_value = str(obj.get("text", ""))
            self.summary_var.set(f"PC 回传 | {_shorten(text_value, 120)}")
            self._append_log(f"开发板已回传 PC 消息：{text_value}", "success")
        elif msg_type == "link":
            connected = _to_bool(obj.get("connected")) if "connected" in obj else _to_bool(obj.get("sta"))
            if self.connected and not connected:
                link_text = "GATT已连接 / STA未置位"
            else:
                link_text = "已连接" if connected else "未连接"
            self.summary_var.set(f"蓝牙链路状态 | {link_text}")
        elif msg_type == "ble":
            enabled = _to_bool(obj.get("enabled"))
            self.summary_var.set(f"开发板蓝牙功能 | {'已开启' if enabled else '已关闭'}")
        elif msg_type == "telemetry":
            sensor_ok = obj.get("sensor_ok")
            sensor_text = "未知" if sensor_ok is None else ("正常" if _to_bool(sensor_ok) else "异常")
            self.summary_var.set(f"遥测 | 传感器：{sensor_text} | {_shorten(line, 100)}")
        else:
            self.summary_var.set(f"{category} | {_shorten(line, 120)}")

        self._mark_dirty(charts=msg_type in {"vitals", "w", "wv", "m", "vc"})

    def _clear_diagnosis_data(self, state_text: str) -> None:
        self.latest_prob = None
        self.latest_gate = None
        self.latest_seq = "--"
        self.latest_size_text = "--"
        self.latest_depth_text = "--"
        self.pressure_grid = [0] * PRESSURE_POINTS
        self.pressure_max = 0
        self.pressure_active = 0
        self.pressure_marker = None
        self.prob_history.clear()
        self.size_history.clear()
        self.depth_history.clear()
        self.gate_history.clear()
        self.pressure_dirty = True
        self.summary_var.set(state_text)

    def _clear_vitals_data(self, state_text: str) -> None:
        self.latest_ecg = None
        self.latest_ecg_quality = 0
        self.latest_ecg_lead_off = True
        self.latest_ppg = None
        self.latest_ppg_quality = 0
        self.latest_finger_present = False
        self.latest_ir = None
        self.latest_red = None
        self.latest_ir_ac = None
        self.latest_ir_dc = None
        self.latest_perf_index_direct = None
        self.latest_perf_index = None
        self.latest_heart_rate = None
        self.latest_heart_source = "等待"
        self.latest_ecg_heart_rate = None
        self.latest_ppg_heart_rate = None
        self.latest_spo2 = None
        self.latest_vitals_alarm = False
        self.latest_vitals_state = state_text
        self.latest_resp_rate = None
        self.latest_resp_source = "--"
        self.latest_resp_rate_direct = None
        self.latest_resp_source_direct = "--"
        self.ecg_history.clear()
        self.ecg_quality_history.clear()
        self.ppg_history.clear()
        self.ecg_resp_history.clear()
        self.ppg_resp_history.clear()
        self.ir_history.clear()
        self.red_history.clear()
        self.heart_history.clear()
        self.spo2_history.clear()
        self.summary_var.set(f"生命体征 | {state_text}")

    def _handle_diagnosis_control(self, obj: Dict[str, Any]) -> None:
        enabled = _to_bool(obj.get("en", obj.get("enabled", 0)))
        self.diagnosis_stream_active = enabled
        self._clear_diagnosis_data("肺结节触觉诊断 | 检测中，等待压力点阵" if enabled else "肺结节触觉诊断 | 检测已停止")
        self._append_log("肺结节触觉诊断开始，已清空上一轮结果。" if enabled else "肺结节触觉诊断完成，已清空点阵和指标。", "info")

    def _handle_vitals_control(self, obj: Dict[str, Any]) -> None:
        enabled = _to_bool(obj.get("en", obj.get("enabled", 0)))
        self.vitals_stream_active = enabled
        self._clear_vitals_data("检测中，等待ECG/PPG数据" if enabled else "检测已停止")
        self._append_log("生命体征检测开始，已清空上一轮波形和指标。" if enabled else "生命体征检测完成，已清空波形和指标。", "info")

    def _decode_pressure_grid(self, obj: Dict[str, Any]) -> Optional[List[int]]:
        hex_value = obj.get("h", obj.get("heat", obj.get("pressure_hex")))
        if isinstance(hex_value, str):
            compact = re.sub(r"[^0-9A-Fa-f]", "", hex_value)
            if len(compact) >= PRESSURE_POINTS * 2:
                try:
                    return [int(compact[i : i + 2], 16) for i in range(0, PRESSURE_POINTS * 2, 2)]
                except ValueError:
                    pass

        raw_grid = obj.get("grid", obj.get("pressure", obj.get("data")))
        if isinstance(raw_grid, list):
            values = [_clamp(_to_int(value), 0, 255) for value in raw_grid[:PRESSURE_POINTS]]
            if len(values) < PRESSURE_POINTS:
                values.extend([0] * (PRESSURE_POINTS - len(values)))
            return values
        return None

    def _handle_diagnosis(self, obj: Dict[str, Any]) -> None:
        self.diagnosis_stream_active = True
        prob_key, prob_value = self._first_metric(
            obj,
            ("pr", "prob", "prob_pct", "mapped_prob", "p_det", "probability", "rx"),
        )
        prob_number = self._number_from_value(prob_value)
        if prob_number is not None and prob_key in {"p_det", "probability"} and 0.0 <= prob_number <= 1.0:
            prob = _clamp(int(round(prob_number * 100.0)), 0, 100)
        elif prob_number is not None and prob_key == "rx":
            prob = _clamp(int(round(prob_number / 10.0)), 0, 100)
        else:
            prob = _clamp(_to_int(prob_number if prob_number is not None else 0), 0, 100)
        gate = _to_bool(obj.get("g", obj.get("gate"))) if ("g" in obj or "gate" in obj) else prob >= 70
        size_text, size_norm = self._extract_size_metric(obj)
        depth_text, depth_norm = self._extract_depth_metric(obj)
        grid = self._decode_pressure_grid(obj)
        if grid is not None:
            self.pressure_grid = grid
            self.pressure_max = _clamp(_to_int(obj.get("mx", max(grid) if grid else 0)), 0, 255)
            self.pressure_active = max(0, _to_int(obj.get("ap", sum(1 for value in grid if value > 0)), 0))
            marker_row = _to_int(obj.get("mr", -1), -1)
            marker_col = _to_int(obj.get("mc", -1), -1)
            if 0 <= marker_row < PRESSURE_ROWS and 0 <= marker_col < PRESSURE_COLS:
                self.pressure_marker = (marker_row, marker_col)
            else:
                self.pressure_marker = None
            self.pressure_dirty = True

        self.latest_prob = prob
        self.latest_gate = gate
        self.latest_seq = str(obj.get("seq", obj.get("s", "--")))
        self.latest_size_text = size_text
        self.latest_depth_text = depth_text
        self.prob_history.append(prob)
        self.size_history.append(size_norm)
        self.depth_history.append(depth_norm)
        self.gate_history.append(100 if gate else 0)

        pieces = [f"诊断 | 序号 {self.latest_seq}"]
        pieces.append(f"尺寸 {self.latest_size_text}")
        pieces.append(f"深度 {self.latest_depth_text}")
        pieces.append(f"概率 {prob}%")
        pieces.append(f"门控 {'开启' if gate else '关闭'}")
        self.summary_var.set(" | ".join(pieces))

        now = time.monotonic()
        if (now - self.last_diag_log_time) >= 2.0:
            self.last_diag_log_time = now
            self._append_log(
                f"诊断更新：概率 {prob}% ，尺寸 {self.latest_size_text} ，深度 {self.latest_depth_text} ，门控 {'开启' if gate else '关闭'}",
                "success" if gate else "info",
            )

    def _decode_vitals_status(self, obj: Dict[str, Any]) -> Tuple[bool, bool, bool, bool, bool]:
        status = _to_int(obj.get("st", obj.get("status", 0)), 0)
        ad_ok = _to_bool(obj.get("ad", obj.get("ad8232_ok", status & 0x01)))
        max_ok = _to_bool(obj.get("max", obj.get("mx", obj.get("max30102_ok", status & 0x02))))
        finger_present = _to_bool(obj.get("finger", obj.get("fp", obj.get("present", status & 0x04))))
        lead_off = _to_bool(obj.get("lo", obj.get("lead_off", status & 0x08)))
        alarm = _to_bool(obj.get("alarm", obj.get("al", status & 0x10)))
        return ad_ok, max_ok, finger_present, lead_off, alarm

    def _update_vitals_state(self, ad_ok: bool, max_ok: bool, finger_present: bool, lead_off: bool, alarm: bool) -> None:
        if not ad_ok and not max_ok:
            self.latest_vitals_state = "生命体征模块未就绪"
        elif max_ok and not finger_present:
            self.latest_vitals_state = "请放置手指并贴好心电电极" if lead_off else "请放置手指"
        elif lead_off:
            self.latest_vitals_state = "请贴好心电电极"
        elif finger_present and self.latest_ppg_quality < 25:
            self.latest_vitals_state = "手指已放置，等待稳定脉搏波"
        elif alarm:
            self.latest_vitals_state = "生命体征异常报警"
        else:
            self.latest_vitals_state = "生命体征正常"

        hr_text = f"{self.latest_heart_rate} BPM" if self.latest_heart_rate is not None else "-- BPM"
        spo2_text = f"{self.latest_spo2}%" if self.latest_spo2 is not None else "--%"
        self.summary_var.set(
            f"生命体征 | 心率 {hr_text} | 血氧 {spo2_text} | ECG质量 {self.latest_ecg_quality}% | "
            f"PPG质量 {self.latest_ppg_quality}% | {self.latest_vitals_state}"
        )

    def _handle_vitals_wave(self, obj: Dict[str, Any]) -> None:
        self.vitals_stream_active = True
        ad_ok, max_ok, finger_present, lead_off, alarm = self._decode_vitals_status(obj)
        ecg_source = obj.get("e", obj.get("ecg", obj.get("f", obj.get("ecgf", 2048))))
        ecg_raw = _clamp(_to_int(ecg_source, 2048), 0, 4095)
        ppg = _to_int(obj.get("p", obj.get("ppg", 0)), 0)
        ppg_quality = _clamp(_to_int(obj.get("q", obj.get("pq", self.latest_ppg_quality)), 0), 0, 100)

        self.latest_ecg = ecg_raw
        self.latest_ecg_lead_off = lead_off
        self.latest_ppg = ppg
        self.latest_ppg_quality = ppg_quality
        self.latest_finger_present = finger_present
        if not finger_present:
            self.latest_spo2 = None
            self.latest_perf_index_direct = None
            self.latest_ppg_heart_rate = None
        self.latest_vitals_alarm = alarm
        self.ecg_history.append(ecg_raw)
        self.ppg_history.append(ppg if finger_present else 0)
        if not lead_off:
            self.ecg_resp_history.append(ecg_raw)
        if finger_present:
            self.ppg_resp_history.append(ppg)
        self._update_vitals_state(ad_ok, max_ok, finger_present, lead_off, alarm)

    def _handle_vitals_wave_batch(self, obj: Dict[str, Any]) -> None:
        self.vitals_stream_active = True
        ad_ok, max_ok, finger_present, lead_off, alarm = self._decode_vitals_status(obj)
        ecg_values = obj.get("e", obj.get("ecg", obj.get("f", obj.get("ecgf", []))))
        ppg_values = obj.get("p", [])
        if not isinstance(ecg_values, list):
            return
        if not isinstance(ppg_values, list):
            ppg_values = []

        sample_count = _to_int(obj.get("n", len(ecg_values)), len(ecg_values))
        sample_count = max(0, min(sample_count, len(ecg_values)))
        if sample_count == 0:
            return

        ppg_quality = _clamp(_to_int(obj.get("q", obj.get("pq", self.latest_ppg_quality)), 0), 0, 100)
        last_ecg = self.latest_ecg if self.latest_ecg is not None else 2048
        last_ppg = self.latest_ppg if self.latest_ppg is not None else 0
        for index in range(sample_count):
            ecg = _clamp(_to_int(ecg_values[index], 2048), 0, 4095)
            ppg = _to_int(ppg_values[index], 0) if index < len(ppg_values) else 0
            self.ecg_history.append(ecg)
            self.ppg_history.append(ppg if finger_present else 0)
            if not lead_off:
                self.ecg_resp_history.append(ecg)
            if finger_present:
                self.ppg_resp_history.append(ppg)
            last_ecg = ecg
            last_ppg = ppg

        self.latest_ecg = last_ecg
        self.latest_ecg_lead_off = lead_off
        self.latest_ppg = last_ppg
        self.latest_ppg_quality = ppg_quality
        self.latest_finger_present = finger_present
        if not finger_present:
            self.latest_spo2 = None
            self.latest_perf_index_direct = None
            self.latest_ppg_heart_rate = None
        self.latest_vitals_alarm = alarm
        self._update_vitals_state(ad_ok, max_ok, finger_present, lead_off, alarm)

    def _decode_perf_index(self, obj: Dict[str, Any], ir_ac: int, ir_dc: int) -> Optional[float]:
        pix = _to_int(obj.get("pix", obj.get("pi_x100", 0)), 0)
        if pix > 0:
            value = float(pix) / 100.0
            return value if 0.01 <= value <= 25.0 else None

        raw_pi = obj.get("pi", obj.get("perf_index", None))
        if raw_pi is not None:
            try:
                value = float(raw_pi)
                return value if 0.01 <= value <= 25.0 else None
            except (TypeError, ValueError):
                pass

        if ir_ac > 0 and ir_dc > 0:
            value = float(ir_ac) / float(ir_dc) * 100.0
            return value if 0.01 <= value <= 25.0 else None
        return None

    def _heart_source_text(self, source: int) -> str:
        return {
            1: "ECG QRS心率",
            2: "PPG脉搏心率",
            3: "ECG/PPG融合心率",
        }.get(source, "等待有效心率")

    def _handle_vitals_metric(self, obj: Dict[str, Any]) -> None:
        self.vitals_stream_active = True
        ad_ok, max_ok, finger_present, lead_off, alarm = self._decode_vitals_status(obj)
        heart_valid = _to_bool(obj.get("hv", obj.get("hrv", obj.get("heart_rate_valid", 0))))
        spo2_valid = _to_bool(obj.get("sv", obj.get("spo2v", obj.get("spo2_valid", 0))))
        heart = _to_int(obj.get("hr", obj.get("heart_rate", 0)), 0)
        spo2 = _to_int(obj.get("so", obj.get("spo2", obj.get("blood_oxygen", 0))), 0)
        heart_source = _to_int(obj.get("hs", obj.get("heart_source", 0)), 0)
        ecg_hr_valid = _to_bool(obj.get("ehv", obj.get("ecg_hr_valid", 0)))
        ppg_hr_valid = _to_bool(obj.get("phv", obj.get("ppg_hr_valid", 0)))
        ecg_hr = _to_int(obj.get("ehr", obj.get("ecg_hr", 0)), 0)
        ppg_hr = _to_int(obj.get("phr", obj.get("ppg_hr", 0)), 0)
        resp_valid = _to_bool(obj.get("rv", obj.get("resp_valid", 0)))
        resp_rate = _to_int(obj.get("rr", obj.get("resp_rate", 0)), 0)
        resp_source_raw = _to_int(obj.get("rs", obj.get("resp_source", 0)), 0)
        ir_value = _to_int(obj.get("ir", obj.get("ir_raw", 0)), 0)
        red_value = _to_int(obj.get("red", obj.get("r", obj.get("red_raw", 0))), 0)
        ir_ac = _to_int(obj.get("ia", obj.get("ir_ac", 0)), 0)
        ir_dc = _to_int(obj.get("id", obj.get("ir_dc", 0)), 0)

        self.latest_ecg_quality = _clamp(_to_int(obj.get("eq", obj.get("ecgq", self.latest_ecg_quality)), 0), 0, 100)
        self.latest_ppg_quality = _clamp(_to_int(obj.get("pq", obj.get("q", self.latest_ppg_quality)), 0), 0, 100)
        if ir_value > 0:
            self.latest_ir = ir_value
            self.ir_history.append(ir_value)
        if red_value > 0:
            self.latest_red = red_value
            self.red_history.append(red_value)
        self.latest_ir_ac = ir_ac if ir_ac > 0 else None
        self.latest_ir_dc = ir_dc if ir_dc > 0 else None
        self.latest_finger_present = finger_present
        self.latest_perf_index_direct = self._decode_perf_index(obj, ir_ac, ir_dc) if finger_present else None
        self.latest_resp_rate_direct = resp_rate if (resp_valid and 6 <= resp_rate <= 36) else None
        if self.latest_resp_rate_direct is None:
            self.latest_resp_source_direct = "--"
        elif resp_source_raw == 2:
            self.latest_resp_source_direct = "STM32 PPG包络估算"
        elif resp_source_raw == 1:
            self.latest_resp_source_direct = "STM32 ECG幅度估算"
        else:
            self.latest_resp_source_direct = "STM32估算"
        self.latest_ecg_lead_off = lead_off
        self.latest_ecg_heart_rate = ecg_hr if ecg_hr_valid else None
        self.latest_ppg_heart_rate = ppg_hr if ppg_hr_valid else None
        if heart_valid:
            self.latest_heart_rate = heart
            self.latest_heart_source = self._heart_source_text(heart_source)
        elif finger_present and ppg_hr_valid and 40 <= ppg_hr <= 180:
            self.latest_heart_rate = ppg_hr
            self.latest_heart_source = self._heart_source_text(2)
        else:
            self.latest_heart_rate = None
            self.latest_heart_source = self._heart_source_text(0)
        self.latest_spo2 = spo2 if (finger_present and spo2_valid) else None
        self.latest_vitals_alarm = alarm
        self.heart_history.append(self.latest_heart_rate)
        self.spo2_history.append(self.latest_spo2)
        self._update_vitals_state(ad_ok, max_ok, finger_present, lead_off, alarm)

    def _handle_vitals(self, obj: Dict[str, Any]) -> None:
        self.vitals_stream_active = True
        ok_bits = _to_int(obj.get("ok", 0), 0)
        ecg_source = obj.get("ecg", obj.get("e", obj.get("ecgf", obj.get("f", 2048))))
        ecg_raw = _clamp(_to_int(ecg_source, 2048), 0, 4095)
        ecg_quality = _clamp(_to_int(obj.get("ecgq", obj.get("eq", obj.get("ecg_quality", 0))), 0), 0, 100)
        lead_off = _to_bool(obj.get("lo", obj.get("lead_off", ecg_quality < 20)))
        ppg = _to_int(obj.get("ppg", obj.get("p", obj.get("pulse", 0))), 0)
        ppg_quality = _clamp(_to_int(obj.get("q", obj.get("pq", obj.get("ppg_quality", 0))), 0), 0, 100)
        ir_value = _to_int(obj.get("ir", obj.get("ir_raw", 0)), 0)
        red_value = _to_int(obj.get("red", obj.get("r", obj.get("red_raw", 0))), 0)
        ir_ac = _to_int(obj.get("ia", obj.get("ir_ac", 0)), 0)
        ir_dc = _to_int(obj.get("id", obj.get("ir_dc", 0)), 0)
        heart_valid = _to_bool(obj.get("hrv", obj.get("hv", obj.get("heart_rate_valid", 0))))
        spo2_valid = _to_bool(obj.get("spo2v", obj.get("sv", obj.get("spo2_valid", 0))))
        heart = _to_int(obj.get("hr", obj.get("heart_rate", 0)), 0)
        spo2 = _to_int(obj.get("spo2", obj.get("so", obj.get("blood_oxygen", 0))), 0)
        heart_source = _to_int(obj.get("hs", obj.get("heart_source", 0)), 0)
        ecg_hr_valid = _to_bool(obj.get("ehv", obj.get("ecg_hr_valid", 0)))
        ppg_hr_valid = _to_bool(obj.get("phv", obj.get("ppg_hr_valid", 0)))
        ecg_hr = _to_int(obj.get("ehr", obj.get("ecg_hr", 0)), 0)
        ppg_hr = _to_int(obj.get("phr", obj.get("ppg_hr", 0)), 0)
        finger_present = _to_bool(obj.get("finger", obj.get("fp", obj.get("present", 0))))
        ad_ok = _to_bool(obj.get("ad", obj.get("ad8232_ok", ok_bits & 0x01)))
        max_ok = _to_bool(obj.get("max", obj.get("mx", obj.get("max30102_ok", ok_bits & 0x02))))
        alarm = _to_bool(obj.get("alarm", obj.get("al", 0)))

        self.latest_ecg = ecg_raw
        self.latest_ecg_quality = ecg_quality
        self.latest_ecg_lead_off = lead_off
        self.latest_ppg = ppg
        self.latest_ppg_quality = ppg_quality
        self.latest_finger_present = finger_present
        self.latest_ir = ir_value if ir_value > 0 else None
        self.latest_red = red_value if red_value > 0 else None
        self.latest_ir_ac = ir_ac if ir_ac > 0 else None
        self.latest_ir_dc = ir_dc if ir_dc > 0 else None
        self.latest_perf_index_direct = self._decode_perf_index(obj, ir_ac, ir_dc) if finger_present else None
        self.latest_ecg_heart_rate = ecg_hr if ecg_hr_valid else None
        self.latest_ppg_heart_rate = ppg_hr if ppg_hr_valid else None
        if heart_valid:
            self.latest_heart_rate = heart
            self.latest_heart_source = self._heart_source_text(heart_source)
        elif finger_present and ppg_hr_valid and 40 <= ppg_hr <= 180:
            self.latest_heart_rate = ppg_hr
            self.latest_heart_source = self._heart_source_text(2)
        else:
            self.latest_heart_rate = None
            self.latest_heart_source = self._heart_source_text(0)
        self.latest_spo2 = spo2 if (finger_present and spo2_valid) else None
        self.latest_vitals_alarm = alarm
        self.ecg_history.append(ecg_raw)
        self.ecg_quality_history.append(ecg_quality)
        self.ppg_history.append(ppg if finger_present else 0)
        if not lead_off:
            self.ecg_resp_history.append(ecg_raw)
        if finger_present:
            self.ppg_resp_history.append(ppg)
        if ir_value > 0:
            self.ir_history.append(ir_value)
        if red_value > 0:
            self.red_history.append(red_value)
        self.heart_history.append(self.latest_heart_rate)
        self.spo2_history.append(self.latest_spo2)

        if not ad_ok and not max_ok:
            self.latest_vitals_state = "生命体征模块未就绪"
        elif max_ok and not finger_present:
            self.latest_vitals_state = "请放置手指并贴好心电电极" if lead_off else "请放置手指"
        elif lead_off:
            self.latest_vitals_state = "请贴好心电电极"
        elif finger_present and ppg_quality < 25:
            self.latest_vitals_state = "手指已放置，等待稳定脉搏波"
        elif alarm:
            self.latest_vitals_state = "生命体征异常报警"
        else:
            self.latest_vitals_state = "生命体征正常"

        hr_text = f"{heart} BPM" if heart_valid else "-- BPM"
        spo2_text = f"{spo2}%" if (finger_present and spo2_valid) else "--%"
        self.summary_var.set(
            f"生命体征 | 心率 {hr_text} | 血氧 {spo2_text} | ECG质量 {ecg_quality}% | PPG质量 {ppg_quality}% | {self.latest_vitals_state}"
        )

        if alarm or (len(self.ecg_history) % 100 == 0):
            self._append_log(
                f"生命体征更新：心率 {hr_text}，血氧 {spo2_text}，ECG质量 {ecg_quality}% ，PPG质量 {ppg_quality}% ，状态 {self.latest_vitals_state}",
                "warn" if alarm else "info",
            )

    def _handle_system_status(self, obj: Dict[str, Any]) -> None:
        self.latest_sensor_ok = _to_bool(obj.get("sensor", obj.get("sensor_ok", 0)))
        self.latest_audio_ok = _to_bool(obj.get("audio", obj.get("speech", obj.get("audio_ok", 0))))
        self.latest_model_ok = _to_bool(obj.get("model", obj.get("model_ok", 0)))
        self.latest_sensor_frames = _to_int(obj.get("sf", obj.get("sensor_frames", 0)), 0)
        self.latest_sensor_errors = _to_int(obj.get("se", obj.get("sensor_errors", 0)), 0)
        self.latest_inference_count = _to_int(obj.get("inf", obj.get("inference", 0)), 0)
        self.latest_audio_status = _to_int(obj.get("ss", obj.get("speech_status", 0)), 0)

        sensor_text = "正常" if self.latest_sensor_ok else "异常"
        audio_text = "正常" if self.latest_audio_ok else "异常"
        model_text = "已加载" if self.latest_model_ok else "未加载"
        self.system_var.set(
            f"系统状态 | 触觉传感器：{sensor_text} | 音频模块：{audio_text} | "
            f"AI模型：{model_text} | 传感器帧 {self.latest_sensor_frames} | "
            f"失败 {self.latest_sensor_errors} | 推理 {self.latest_inference_count}"
        )

    def _set_state(self, state: str) -> None:
        self.connected = state == "connected"
        self._refresh_dashboard()

    def _message_category(self, msg_type: str) -> str:
        return {
            "diagnosis": "诊断",
            "vitals": "生命体征",
            "pc_rx": "回传",
            "link": "链路",
            "ble": "蓝牙状态",
            "hb": "心跳",
            "telemetry": "遥测",
            "sys": "系统状态",
        }.get(msg_type, "其他")

    def _category_color(self, category: str) -> str:
        return {
            "诊断": DASH_PINK,
            "生命体征": DASH_GREEN,
            "回传": DASH_CYAN,
            "链路": DASH_GREEN,
            "蓝牙状态": DASH_ACCENT_2,
            "心跳": DASH_ORANGE,
            "遥测": DASH_BLUE,
            "系统状态": DASH_ACCENT_2,
        }.get(category, DASH_GRAY)

    def _first_metric(self, obj: Dict[str, Any], keys: Tuple[str, ...]) -> Tuple[Optional[str], Any]:
        for key in keys:
            value = obj.get(key)
            if value is not None and value != "":
                return key, value
        return None, None

    def _number_from_value(self, value: Any) -> Optional[float]:
        if isinstance(value, bool):
            return None
        if isinstance(value, (int, float)):
            return float(value)
        if isinstance(value, str):
            match = re.search(r"-?\d+(?:\.\d+)?", value)
            if match:
                try:
                    return float(match.group(0))
                except ValueError:
                    return None
        return None

    def _compact_number(self, value: float) -> str:
        return f"{value:.1f}".rstrip("0").rstrip(".")

    def _normalize_percent(self, value: Optional[float], max_value: float) -> Optional[int]:
        if value is None or max_value <= 0:
            return None
        return _clamp(int(round(value / max_value * 100.0)), 0, 100)

    def _percentile(self, values: List[float], ratio: float) -> Optional[float]:
        if not values:
            return None
        ordered = sorted(values)
        if len(ordered) == 1:
            return ordered[0]
        pos = _clamp(int(round((len(ordered) - 1) * ratio)), 0, len(ordered) - 1)
        return ordered[pos]

    def _estimate_ppg_heart_rate_from_wave(self) -> Optional[int]:
        if (not self.latest_finger_present) or self.latest_ppg_quality < 18:
            return None

        rate = float(VITALS_SAMPLE_RATE_HZ)
        recent_count = int(rate * 8.0)
        min_count = int(rate * 3.0)
        values = [float(value) for value in list(self.ppg_history)[-recent_count:] if value != 0]
        if len(values) < min_count:
            return None

        mean = sum(values) / float(len(values))
        centered = [value - mean for value in values]
        smoothed: List[float] = []
        for index in range(len(centered)):
            left = max(0, index - 2)
            right = min(len(centered), index + 3)
            window = centered[left:right]
            smoothed.append(sum(window) / float(len(window)))

        abs_values = sorted(abs(value) for value in smoothed)
        if not abs_values:
            return None
        amp = abs_values[int(float(len(abs_values) - 1) * 0.90)]
        threshold = max(amp * 0.35, 3.0)
        min_interval = max(1, int(round(rate * 60.0 / 180.0)))
        max_interval = int(round(rate * 60.0 / 40.0))

        def estimate_with_polarity(positive: bool) -> Tuple[Optional[int], float]:
            peaks: List[int] = []
            prev = smoothed[0]
            prev_slope = 0.0
            refractory = 0
            for index in range(1, len(smoothed)):
                value = smoothed[index]
                slope = value - prev
                if refractory > 0:
                    refractory -= 1
                candidate = False
                if positive:
                    candidate = prev_slope > 0.0 and slope <= 0.0 and prev > threshold
                else:
                    candidate = prev_slope < 0.0 and slope >= 0.0 and prev < -threshold
                if candidate and refractory == 0:
                    peaks.append(index - 1)
                    refractory = min_interval
                prev_slope = slope
                prev = value

            intervals = [
                peaks[index] - peaks[index - 1]
                for index in range(1, len(peaks))
                if min_interval <= (peaks[index] - peaks[index - 1]) <= max_interval
            ]
            if len(intervals) < 2:
                return None, 0.0
            intervals.sort()
            median = float(intervals[len(intervals) // 2])
            spread = float(max(intervals) - min(intervals))
            if median <= 0.0 or spread > median * 0.55:
                return None, 0.0
            bpm = int(round(60.0 * rate / median))
            if bpm < 40 or bpm > 180:
                return None, 0.0
            score = float(len(intervals)) - spread / max(1.0, median)
            return bpm, score

        pos_bpm, pos_score = estimate_with_polarity(True)
        neg_bpm, neg_score = estimate_with_polarity(False)
        if pos_bpm is None and neg_bpm is None:
            return None
        if neg_bpm is not None and (pos_bpm is None or neg_score > pos_score):
            return neg_bpm
        return pos_bpm

    def _estimate_resp_from_wave(self, values: List[int], source: str) -> Optional[int]:
        chunk = max(1, int(VITALS_SAMPLE_RATE_HZ / 4.0))
        min_samples = int(VITALS_SAMPLE_RATE_HZ * RESP_MIN_SECONDS)
        if len(values) < min_samples:
            return None

        recent = values[-int(VITALS_SAMPLE_RATE_HZ * RESP_HISTORY_SECONDS):]
        envelope: List[float] = []
        for start in range(0, len(recent) - chunk + 1, chunk):
            part = recent[start : start + chunk]
            if source == "ECG":
                envelope.append(float(max(part) - min(part)))
            else:
                envelope.append(sum(abs(float(value)) for value in part) / float(len(part)))

        if len(envelope) < int(RESP_MIN_SECONDS * 4):
            return None

        smoothed: List[float] = []
        for index in range(len(envelope)):
            left = max(0, index - 2)
            right = min(len(envelope), index + 3)
            window = envelope[left:right]
            smoothed.append(sum(window) / float(len(window)))

        mean = sum(smoothed) / float(len(smoothed))
        centered = [value - mean for value in smoothed]
        variance = sum(value * value for value in centered) / float(len(centered))
        if variance < 1.0:
            return None

        ds_rate = VITALS_SAMPLE_RATE_HZ / float(chunk)
        best_bpm = 0
        best_power = 0.0
        total_power = 0.0
        n = len(centered)
        for bpm in range(6, 36):
            freq = float(bpm) / 60.0
            omega = 2.0 * math.pi * freq / ds_rate
            real = 0.0
            imag = 0.0
            for index, value in enumerate(centered):
                window = 0.54 - 0.46 * math.cos(2.0 * math.pi * float(index) / float(max(1, n - 1)))
                sample = value * window
                phase = omega * float(index)
                real += sample * math.cos(phase)
                imag -= sample * math.sin(phase)
            power = real * real + imag * imag
            total_power += power
            if power > best_power:
                best_power = power
                best_bpm = bpm

        if best_bpm <= 0 or total_power <= 0.0 or best_power < total_power * 0.12:
            return None
        return best_bpm

    def _estimate_resp_rate(self) -> Tuple[Optional[int], str]:
        if self.latest_resp_rate_direct is not None:
            return self.latest_resp_rate_direct, self.latest_resp_source_direct
        if self.latest_finger_present and self.latest_ppg_quality >= 20:
            ppg_resp = self._estimate_resp_from_wave(list(self.ppg_resp_history), "PPG")
            if ppg_resp is not None:
                return ppg_resp, "PPG包络估算"
        if (not self.latest_ecg_lead_off) and self.latest_ecg_quality >= 45:
            ecg_resp = self._estimate_resp_from_wave(list(self.ecg_resp_history), "ECG")
            if ecg_resp is not None:
                return ecg_resp, "ECG幅度估算"
        return None, "等待稳定波形"

    def _estimate_perf_index(self) -> Optional[float]:
        if (not self.latest_finger_present) or self.latest_ir is None or self.latest_ir <= 0:
            return None
        if self.latest_perf_index_direct is not None:
            return self.latest_perf_index_direct
        if self.latest_ir_ac is not None and self.latest_ir_dc is not None and self.latest_ir_dc > 0:
            pi = float(self.latest_ir_ac) / float(self.latest_ir_dc) * 100.0
            if 0.01 <= pi <= 25.0:
                return pi
        values = [float(value) for value in list(self.ppg_resp_history)[-300:] if value != 0]
        if len(values) < 120:
            return None
        low = self._percentile(values, 0.05)
        high = self._percentile(values, 0.95)
        if low is None or high is None:
            return None
        ac_pp = abs(high - low)
        if ac_pp < 3.0:
            return None
        pi = ac_pp / float(self.latest_ir) * 100.0
        if 0.01 <= pi <= 25.0:
            return pi
        return None

    def _set_med_value(self, key: str, value: str, subtitle: str, color: Optional[str] = None) -> None:
        entry = self.med_vars.get(key)
        if not entry:
            return
        entry["value"].set(value)
        entry["sub"].set(subtitle)
        entry["label"].configure(fg=color or entry["accent"])

    def _refresh_medical_panel(self) -> None:
        if not self.med_vars:
            return

        resp, resp_source = self._estimate_resp_rate()
        self.latest_resp_rate = resp
        self.latest_resp_source = resp_source
        self.latest_perf_index = self._estimate_perf_index()
        if self.latest_heart_rate is None:
            ppg_wave_hr = self._estimate_ppg_heart_rate_from_wave()
            if ppg_wave_hr is not None:
                self.latest_heart_rate = ppg_wave_hr
                self.latest_ppg_heart_rate = ppg_wave_hr
                self.latest_heart_source = "PC端PPG估算"

        if self.latest_heart_rate is None:
            self._set_med_value("heart", "--", self.latest_vitals_state, DASH_MUTED)
        else:
            heart_color = DASH_BAD if self.latest_vitals_alarm else DASH_BAD
            self._set_med_value("heart", str(self.latest_heart_rate), self.latest_heart_source, heart_color)

        if self.latest_spo2 is not None:
            spo2_color = DASH_BAD if self.latest_spo2 < 92 else DASH_BLUE
            self._set_med_value("spo2", str(self.latest_spo2), "MAX30102稳定窗口", spo2_color)
        else:
            subtitle = "需先确认手指放置" if not self.latest_finger_present else "等待稳定红光/红外窗口"
            self._set_med_value("spo2", "--", subtitle, DASH_MUTED)

        if resp is None:
            self._set_med_value("resp", "--", resp_source, DASH_MUTED)
        else:
            resp_color = DASH_WARN if resp < 10 or resp > 24 else DASH_GREEN
            self._set_med_value("resp", str(resp), resp_source, resp_color)

        if self.latest_perf_index is None:
            subtitle = "需先确认手指放置" if not self.latest_finger_present else "需稳定PPG AC/DC"
            self._set_med_value("pi", "--", subtitle, DASH_MUTED)
        else:
            self._set_med_value("pi", f"{self.latest_perf_index:.2f}", "PPG AC/DC估算", DASH_ORANGE)

        ecg_color = DASH_WARN if self.latest_ecg_lead_off or self.latest_ecg_quality < 45 else DASH_GREEN
        self._set_med_value("ecgq", str(self.latest_ecg_quality), "导联脱落" if self.latest_ecg_lead_off else "AD8232质量", ecg_color)

        ppg_color = DASH_WARN if (not self.latest_finger_present) or self.latest_ppg_quality < 25 else DASH_CYAN
        self._set_med_value("ppgq", str(self.latest_ppg_quality), "等待稳定脉搏波" if self.latest_ppg_quality < 25 else "MAX30102质量", ppg_color)

    def _extract_size_metric(self, obj: Dict[str, Any]) -> Tuple[str, Optional[int]]:
        key, value = self._first_metric(
            obj,
            (
                "size_label",
                "size_mm_x10",
                "size_cm_x10",
                "sz",
                "size_mm",
                "size_cm",
                "size_reg_cm",
                "size_reg",
                "size_est",
                "size_cls",
                "size_class",
                "sc",
                "size",
            ),
        )
        if key is None:
            return "--", None

        label = obj.get("size_label")
        number = self._number_from_value(value)
        text = str(value)
        norm: Optional[int] = None

        if key == "size_mm_x10" and number is not None:
            mm = number / 10.0
            text = f"{self._compact_number(mm)} mm"
            norm = self._normalize_percent(mm, 30.0)
        elif key in {"size_cm_x10", "sz"} and number is not None:
            cm = number / 10.0
            text = f"{self._compact_number(cm)} cm"
            norm = self._normalize_percent(cm, 3.0)
        elif key == "size_mm" and number is not None:
            text = f"{self._compact_number(number)} mm"
            norm = self._normalize_percent(number, 30.0)
        elif key in {"size_cm", "size_reg_cm"} and number is not None:
            text = f"{self._compact_number(number)} cm"
            norm = self._normalize_percent(number, 3.0)
        elif key in {"size_cls", "size_class", "sc"} and number is not None:
            text = str(label) if label is not None else f"类别 {int(number)}"
            norm = self._normalize_percent(number, 2.0)
        elif isinstance(value, str):
            lower = value.lower()
            if number is not None and "mm" in lower:
                norm = self._normalize_percent(number, 30.0)
            elif number is not None and ("cm" in lower or "厘米" in value):
                norm = self._normalize_percent(number, 3.0)
        elif number is not None:
            if 0 <= number <= 5:
                text = f"{self._compact_number(number)} cm"
                norm = self._normalize_percent(number, 3.0)
            else:
                text = f"{self._compact_number(number)} mm"
                norm = self._normalize_percent(number, 30.0)

        return text, norm

    def _extract_depth_metric(self, obj: Dict[str, Any]) -> Tuple[str, Optional[int]]:
        key, value = self._first_metric(
            obj,
            (
                "depth_label",
                "depth_mm_x10",
                "depth_cm_x10",
                "depth_mm",
                "depth_cm",
                "depth_cls",
                "depth_class",
                "dc",
                "depth",
            ),
        )
        if key is None:
            return "--", None

        label = obj.get("depth_label")
        number = self._number_from_value(value)
        text = str(value)
        norm: Optional[int] = None

        if key == "depth_mm_x10" and number is not None:
            mm = number / 10.0
            text = f"{self._compact_number(mm)} mm"
            norm = self._normalize_percent(mm, 20.0)
        elif key == "depth_cm_x10" and number is not None:
            cm = number / 10.0
            text = f"{self._compact_number(cm)} cm"
            norm = self._normalize_percent(cm, 2.0)
        elif key == "depth_mm" and number is not None:
            text = f"{self._compact_number(number)} mm"
            norm = self._normalize_percent(number, 20.0)
        elif key == "depth_cm" and number is not None:
            text = f"{self._compact_number(number)} cm"
            norm = self._normalize_percent(number, 2.0)
        elif key in {"depth_cls", "depth_class", "dc"} and number is not None:
            depth_label = {0: "浅层", 1: "中层", 2: "深层"}.get(int(number), f"类别 {int(number)}")
            text = str(label) if label is not None else depth_label
            norm = self._normalize_percent(number, 2.0)
        elif isinstance(value, str):
            lower = value.lower()
            if "浅" in value:
                norm = 25
            elif "中" in value:
                norm = 55
            elif "深" in value:
                norm = 85
            elif number is not None and "mm" in lower:
                norm = self._normalize_percent(number, 20.0)
            elif number is not None and ("cm" in lower or "厘米" in value):
                norm = self._normalize_percent(number, 2.0)
        elif number is not None:
            if 0 <= number <= 5:
                text = f"{self._compact_number(number)} cm"
                norm = self._normalize_percent(number, 2.0)
            else:
                text = f"{self._compact_number(number)} mm"
                norm = self._normalize_percent(number, 20.0)

        return text, norm

    def _refresh_diagnosis_panel(self) -> None:
        if not self.diag_vars:
            return

        self.diag_vars["diag_prob"].set("--" if self.latest_prob is None else f"{self.latest_prob}%")
        self.diag_vars["diag_size"].set(self.latest_size_text)
        self.diag_vars["diag_depth"].set(self.latest_depth_text)
        if self.pressure_marker is None:
            self.diag_vars["diag_marker"].set("--")
        else:
            row, col = self.pressure_marker
            self.diag_vars["diag_marker"].set(f"第 {row + 1} 行 / 第 {col + 1} 列")
        if self.pressure_dirty:
            self._draw_pressure_heatmap()
            self.pressure_dirty = False

    def _mix_hex(self, color_from: str, color_to: str, t: int, span: int) -> str:
        if span <= 0:
            return color_to
        t = _clamp(t, 0, span)
        r0, g0, b0 = int(color_from[1:3], 16), int(color_from[3:5], 16), int(color_from[5:7], 16)
        r1, g1, b1 = int(color_to[1:3], 16), int(color_to[3:5], 16), int(color_to[5:7], 16)
        r = r0 + ((r1 - r0) * t) // span
        g = g0 + ((g1 - g0) * t) // span
        b = b0 + ((b1 - b0) * t) // span
        return f"#{r:02x}{g:02x}{b:02x}"

    def _heat_color(self, value: int) -> str:
        value = _clamp(value, 0, 255)
        if value == 0:
            return HEAT_IDLE
        if value < 128:
            return self._mix_hex(HEAT_LOW, HEAT_MID, value, 127)
        return self._mix_hex(HEAT_MID, HEAT_HIGH, value - 128, 127)

    def _draw_marker_dot(self, canvas: tk.Canvas, cx: float, cy: float, radius: float) -> None:
        canvas.create_oval(
            cx - radius,
            cy - radius,
            cx + radius,
            cy + radius,
            fill="#e11d48",
            outline="#fff7ed",
            width=3,
        )

    def _draw_pressure_heatmap(self) -> None:
        canvas = self.pressure_canvas
        if canvas is None:
            return

        canvas.delete("all")
        width = max(canvas.winfo_width(), 240)
        height = max(canvas.winfo_height(), 180)
        pad = 8
        gap = 3
        cell_w = (width - 2 * pad - (PRESSURE_DISPLAY_COLS - 1) * gap) / PRESSURE_DISPLAY_COLS
        cell_h = (height - 2 * pad - (PRESSURE_DISPLAY_ROWS - 1) * gap) / PRESSURE_DISPLAY_ROWS
        cell = max(6.0, min(cell_w, cell_h))
        grid_w = PRESSURE_DISPLAY_COLS * cell + (PRESSURE_DISPLAY_COLS - 1) * gap
        grid_h = PRESSURE_DISPLAY_ROWS * cell + (PRESSURE_DISPLAY_ROWS - 1) * gap
        x0 = (width - grid_w) / 2.0
        y0 = (height - grid_h) / 2.0
        max_value = max(max(self.pressure_grid), self.pressure_max)

        for display_row in range(PRESSURE_DISPLAY_ROWS):
            for display_col in range(PRESSURE_DISPLAY_COLS):
                source_row = display_row
                source_col = display_col
                index = source_row * PRESSURE_COLS + source_col
                raw_value = self.pressure_grid[index] if index < len(self.pressure_grid) else 0
                norm = int(raw_value * 255 / max_value) if max_value > 0 else 0
                x1 = x0 + display_col * (cell + gap)
                y1 = y0 + display_row * (cell + gap)
                canvas.create_rectangle(
                    x1,
                    y1,
                    x1 + cell,
                    y1 + cell,
                    fill=self._heat_color(norm),
                    outline="#0f172a",
                    width=1,
                )

        if max_value <= 0:
            canvas.create_text(width / 2, height / 2, text="等待压力点阵", fill=DASH_MUTED, font=FONT_BODY_BOLD)
            return

        if self.pressure_marker is not None:
            row, col = self.pressure_marker
            if 0 <= row < PRESSURE_ROWS and 0 <= col < PRESSURE_COLS:
                cx = x0 + col * (cell + gap) + cell / 2.0
                cy = y0 + row * (cell + gap) + cell / 2.0
                self._draw_marker_dot(canvas, cx, cy, max(9.0, cell * 0.45))

    def _refresh_dashboard(self) -> None:
        state_text = "已连接" if self.connected else "未连接"
        state_color = DASH_GOOD if self.connected else DASH_BAD
        self.conn_chip.configure(text=f"状态：{state_text}", bg=state_color)
        if hasattr(self, "system_label"):
            system_values = (self.latest_sensor_ok, self.latest_audio_ok, self.latest_model_ok)
            if any(value is False for value in system_values):
                self.system_label.configure(fg=DASH_BAD)
            elif all(value is True for value in system_values):
                self.system_label.configure(fg=DASH_GOOD)
            else:
                self.system_label.configure(fg=DASH_MUTED)

        self.card_vars["state"]["value"].set(state_text)
        if self.connected:
            self.card_vars["state"]["sub"].set("Notify 已订阅")
        else:
            self.card_vars["state"]["sub"].set(f"发现设备：{len(self.devices)}")

        if self.latest_prob is None:
            self.card_vars["prob"]["value"].set("--")
            self.card_vars["prob"]["sub"].set("等待 diagnosis 报文")
        else:
            self.card_vars["prob"]["value"].set(f"{self.latest_prob}%")
            gate_text = "门控开启" if self.latest_gate else "门控关闭"
            self.card_vars["prob"]["sub"].set(gate_text)

        self.card_vars["packets"]["value"].set(str(self.total_packets))
        self.card_vars["packets"]["sub"].set(f"最新：{self.latest_category}")

        if self.latest_finger_present:
            self.card_vars["finger"]["value"].set("已放置")
            ir_text = f"IR {self.latest_ir}" if self.latest_ir is not None else "等待 IR"
            self.card_vars["finger"]["sub"].set(ir_text)
        else:
            self.card_vars["finger"]["value"].set("--")
            self.card_vars["finger"]["sub"].set("请将手指稳定覆盖 MAX30102")

        if self.latest_heart_rate is None:
            self.card_vars["heart"]["value"].set("--")
            self.card_vars["heart"]["sub"].set(self.latest_vitals_state)
        else:
            self.card_vars["heart"]["value"].set(f"{self.latest_heart_rate} BPM")
            self.card_vars["heart"]["sub"].set("异常报警" if self.latest_vitals_alarm else self.latest_heart_source)

        if self.latest_spo2 is None:
            self.card_vars["spo2"]["value"].set("--")
            self.card_vars["spo2"]["sub"].set(self.latest_vitals_state)
        else:
            self.card_vars["spo2"]["value"].set(f"{self.latest_spo2}%")
            self.card_vars["spo2"]["sub"].set("异常报警" if self.latest_vitals_alarm else "实时监测中")

        if self.latest_ecg is None:
            self.card_vars["ecg"]["value"].set("--")
            self.card_vars["ecg"]["sub"].set("等待 AD8232 数据")
        else:
            self.card_vars["ecg"]["value"].set(f"{self.latest_ecg_quality}%")
            self.card_vars["ecg"]["sub"].set("疑似导联脱落" if self.latest_ecg_lead_off else f"ADC {self.latest_ecg}")

        if self.latest_ppg is None:
            self.card_vars["ppg"]["value"].set("--")
            self.card_vars["ppg"]["sub"].set("等待 PPG 波形")
        else:
            self.card_vars["ppg"]["value"].set(f"{self.latest_ppg_quality}%")
            self.card_vars["ppg"]["sub"].set("等待稳定脉搏波" if self.latest_ppg_quality < 25 else f"PPG {self.latest_ppg}")
        self._refresh_medical_panel()
        self._refresh_diagnosis_panel()

    def _refresh_charts(self) -> None:
        if FigureCanvasTkAgg is None or Figure is None:
            return
        self._draw_ecg_chart()
        self._draw_ppg_chart()

    def _draw_probability_chart(self) -> None:
        ax = self.prob_chart.get("ax")
        canvas = self.prob_chart.get("canvas")
        if ax is None or canvas is None:
            return

        ax.clear()
        ax.set_facecolor(DASH_PANEL)
        ax.axis("equal")
        ax.set_xticks([])
        ax.set_yticks([])

        if self.latest_prob is None:
            ax.pie(
                [1],
                startangle=90,
                colors=["#22314a"],
                wedgeprops={"width": 0.28, "edgecolor": DASH_BG, "linewidth": 1.5},
            )
            ax.text(0, 0.07, "--", ha="center", va="center", fontsize=25, fontweight="bold", color=DASH_TEXT)
            ax.text(0, -0.22, "等待诊断数据", ha="center", va="center", fontsize=10, color=DASH_MUTED)
        else:
            prob = _clamp(self.latest_prob, 0, 100)
            remain = max(0, 100 - prob)
            values = [max(prob, 0.5), max(remain, 0.5)]
            main_color = DASH_GOOD if self.latest_gate else DASH_PINK
            ax.pie(
                values,
                startangle=90,
                colors=[main_color, "#22314a"],
                wedgeprops={"width": 0.28, "edgecolor": DASH_BG, "linewidth": 1.5},
            )
            ax.text(0, 0.07, f"{prob}%", ha="center", va="center", fontsize=25, fontweight="bold", color=DASH_TEXT)
            ax.text(
                0,
                -0.22,
                f"门控：{'开启' if self.latest_gate else '关闭'}",
                ha="center",
                va="center",
                fontsize=10,
                color=main_color,
            )
            ax.text(
                0,
                -0.47,
                f"尺寸 {self.latest_size_text}  |  深度 {self.latest_depth_text}",
                ha="center",
                va="center",
                fontsize=8.5,
                color=DASH_MUTED,
            )
        canvas.draw_idle()

    def _draw_type_chart(self) -> None:
        ax = self.type_chart.get("ax")
        canvas = self.type_chart.get("canvas")
        if ax is None or canvas is None:
            return

        ax.clear()
        ax.set_facecolor(DASH_PANEL)
        ax.axis("equal")
        ax.set_xticks([])
        ax.set_yticks([])

        counter = Counter(self.message_history)
        if not counter:
            labels = ["等待"]
            sizes = [1]
            colors = ["#22314a"]
        else:
            labels = list(counter.keys())
            sizes = [counter[label] for label in labels]
            colors = [self._category_color(label) for label in labels]

        wedges, _texts, autotexts = ax.pie(
            sizes,
            startangle=110,
            colors=colors,
            autopct=lambda pct: f"{pct:.0f}%" if pct >= 11 else "",
            pctdistance=0.72,
            wedgeprops={"edgecolor": DASH_BG, "linewidth": 1.2},
        )
        for autotext in autotexts:
            autotext.set_color("#ffffff")
            autotext.set_fontsize(9)
            autotext.set_fontweight("bold")

        legend_labels = [f"{label} ({size})" for label, size in zip(labels, sizes)]
        ax.legend(
            wedges,
            legend_labels,
            loc="lower center",
            bbox_to_anchor=(0.5, -0.12),
            ncol=2,
            frameon=False,
            fontsize=8.5,
            labelcolor=DASH_TEXT,
        )
        canvas.draw_idle()

    def _draw_trend_chart(self) -> None:
        ax = self.trend_chart.get("ax")
        canvas = self.trend_chart.get("canvas")
        if ax is None or canvas is None:
            return

        ax.clear()
        ax.set_facecolor(DASH_PANEL)
        prob_values = list(self.prob_history)
        size_values = [float("nan") if value is None else value for value in self.size_history]
        depth_values = [float("nan") if value is None else value for value in self.depth_history]
        gate_values = list(self.gate_history)

        if not prob_values:
            ax.text(0.5, 0.55, "等待诊断趋势", transform=ax.transAxes, ha="center", color=DASH_MUTED, fontsize=11)
            ax.set_xlim(0, 10)
            ax.set_ylim(0, 100)
        else:
            x_values = list(range(1, len(prob_values) + 1))
            ax.plot(
                x_values,
                prob_values,
                color=DASH_PINK,
                linewidth=2.6,
                marker="o",
                markersize=3.2,
                label="疑似概率",
            )
            ax.fill_between(x_values, prob_values, 0, color=DASH_PINK, alpha=0.13)

            if any(value is not None for value in self.size_history):
                ax.plot(
                    x_values,
                    size_values,
                    color=DASH_CYAN,
                    linewidth=2.0,
                    marker="s",
                    markersize=2.8,
                    label="尺寸估计",
                )

            if any(value is not None for value in self.depth_history):
                ax.plot(
                    x_values,
                    depth_values,
                    color=DASH_ORANGE,
                    linewidth=2.0,
                    marker="^",
                    markersize=3.0,
                    label="深度分类",
                )

            if any(gate_values):
                gate_x = [x for x, gate in zip(x_values, gate_values) if gate]
                gate_y = [100 for gate in gate_values if gate]
                ax.scatter(gate_x, gate_y, color=DASH_GOOD, s=32, marker="*", label="门控开启", zorder=4)

            ax.axhline(70, color=DASH_WARN, linestyle="--", linewidth=1.2, alpha=0.8)
            ax.text(
                0.98,
                0.72,
                "参考阈值 70%",
                transform=ax.transAxes,
                ha="right",
                color=DASH_WARN,
                fontsize=8.5,
            )
            ax.legend(loc="upper left", frameon=False, fontsize=8, labelcolor=DASH_TEXT)
            ax.set_xlim(1, max(10, len(prob_values)))
            ax.set_ylim(0, 100)

        ax.grid(True, color="#263653", alpha=0.45, linestyle="--", linewidth=0.6)
        ax.tick_params(axis="both", labelsize=8, colors=DASH_MUTED)
        for spine in ax.spines.values():
            spine.set_color("#263653")
        ax.set_ylabel("归一化 %", color=DASH_MUTED, fontsize=9)
        canvas.draw_idle()

    def _filter_ecg_series_for_display(self, values: List[int]) -> List[int]:
        samples = [_clamp(_to_int(raw, ECG_ADC_CENTER), 0, 4095) for raw in values]
        if not samples:
            return []

        if len(samples) >= 3:
            filtered_samples = [samples[0]]
            for index in range(1, len(samples) - 1):
                filtered_samples.append(sorted((samples[index - 1], samples[index], samples[index + 1]))[1])
            filtered_samples.append(samples[-1])
            samples = filtered_samples

        fast = float(samples[0])
        baseline = fast
        prev_delta = 0.0
        deltas: List[int] = []
        for sample in samples:
            fast += (float(sample) - fast) * 0.42
            baseline += (fast - baseline) * 0.032
            delta = fast - baseline
            deriv = _clamp(int(round(delta - prev_delta)), -260, 260)
            prev_delta = delta
            shaped = delta + (float(deriv) * 0.18)
            deltas.append(_clamp(int(round(shaped)), -ECG_DISPLAY_RAW_LIMIT, ECG_DISPLAY_RAW_LIMIT))

        recent = deltas[-300:] if len(deltas) > 300 else deltas
        abs_recent = sorted(abs(delta) for delta in recent if abs(delta) > 2)
        if abs_recent:
            scale_index = int((len(abs_recent) - 1) * 0.90)
            scale = float(abs_recent[scale_index])
        else:
            scale = ECG_DISPLAY_ENVELOPE_INIT
        scale = float(_clamp(int(round(scale)), int(ECG_DISPLAY_ENVELOPE_MIN), ECG_DISPLAY_RAW_LIMIT))

        display_values: List[int] = []
        for delta in deltas:
            display_delta = int(round(float(delta) * float(ECG_DISPLAY_TARGET) / scale))
            display_delta = _clamp(display_delta, -ECG_DISPLAY_PEAK_LIMIT, ECG_DISPLAY_PEAK_LIMIT)
            display_values.append(_clamp(ECG_ADC_CENTER + display_delta, 0, 4095))

        return display_values

    def _draw_ecg_chart(self) -> None:
        ax = self.ecg_chart.get("ax")
        canvas = self.ecg_chart.get("canvas")
        if ax is None or canvas is None:
            return

        ax.clear()
        ax.set_facecolor("#08111f")
        ecg_values = list(self.ecg_history)
        display_values = self._filter_ecg_series_for_display(ecg_values)

        if not ecg_values:
            ax.text(0.5, 0.56, "等待 AD8232 ECG 数据", transform=ax.transAxes, ha="center", color=DASH_MUTED, fontsize=11)
            ax.set_xlim(0, 180)
            ax.set_ylim(ECG_DISPLAY_Y_MIN, ECG_DISPLAY_Y_MAX)
        else:
            x_values = list(range(len(display_values)))
            ax.plot(
                x_values,
                display_values,
                color="#22c55e",
                linewidth=1.55,
                solid_capstyle="butt",
                solid_joinstyle="miter",
            )
            ax.fill_between(x_values, display_values, ECG_ADC_CENTER, color="#22c55e", alpha=0.07)
            ax.scatter([x_values[-1]], [display_values[-1]], s=32, color=DASH_ACCENT, zorder=4)
            recent = display_values[-160:]
            span = max(recent) - min(recent)
            if self.latest_ecg_lead_off or span < 24:
                y_min, y_max = ECG_DISPLAY_Y_MIN, ECG_DISPLAY_Y_MAX
                ax.text(
                    0.5,
                    0.52,
                    "等待稳定 ECG / 请检查电极",
                    transform=ax.transAxes,
                    ha="center",
                    color=DASH_WARN,
                    fontsize=11,
                    fontweight="bold",
                )
            else:
                center = (max(recent) + min(recent)) / 2.0
                half = max(180.0, float(span) * 0.68)
                y_min = int(max(0.0, center - half))
                y_max = int(min(4095.0, center + half))
            x_max = max(240, len(display_values))
            ax.set_xlim(0, x_max)
            ax.set_ylim(y_min, y_max)
            ax.text(
                0.98,
                0.88,
                f"ECG 原始值 {ecg_values[-1]}  显示值 {display_values[-1]}  质量 {self.latest_ecg_quality}%",
                transform=ax.transAxes,
                ha="right",
                color=DASH_WARN if self.latest_ecg_lead_off else DASH_GREEN,
                fontsize=10,
                fontweight="bold",
            )

        x_max = max(240, len(display_values) if display_values else 240)
        ax.set_xticks(range(0, x_max + 1, max(20, x_max // 10)))
        ax.grid(True, which="major", color="#1f3a2e", alpha=0.85, linestyle="-", linewidth=0.65)
        ax.minorticks_on()
        ax.grid(True, which="minor", color="#123021", alpha=0.35, linestyle="-", linewidth=0.45)
        ax.tick_params(axis="both", labelsize=8, colors=DASH_MUTED)
        for spine in ax.spines.values():
            spine.set_color("#1f3a2e")
        ax.set_ylabel("ADC", color=DASH_MUTED, fontsize=9)
        canvas.draw_idle()

    def _draw_ppg_chart(self) -> None:
        ax = self.ppg_chart.get("ax")
        canvas = self.ppg_chart.get("canvas")
        if ax is None or canvas is None:
            return

        ax.clear()
        ax.set_facecolor("#07131a")
        ppg_values = list(self.ppg_history)

        if not ppg_values:
            ax.text(0.5, 0.56, "等待 MAX30102 PPG 数据", transform=ax.transAxes, ha="center", color=DASH_MUTED, fontsize=11)
            ax.set_xlim(0, 180)
            ax.set_ylim(-200, 200)
        else:
            x_values = list(range(len(ppg_values)))
            ax.plot(x_values, ppg_values, color=DASH_CYAN, linewidth=2.1)
            ax.fill_between(x_values, ppg_values, 0, color=DASH_CYAN, alpha=0.09)
            ax.scatter([x_values[-1]], [ppg_values[-1]], s=30, color=DASH_BLUE, zorder=4)
            recent = ppg_values[-160:]
            span = max(recent) - min(recent)
            if (not self.latest_finger_present) or self.latest_ppg_quality < 20 or span < 20:
                y_min, y_max = -200, 200
                prompt = "请稳定放置手指" if not self.latest_finger_present else "等待稳定脉搏波"
                ax.text(0.5, 0.52, prompt, transform=ax.transAxes, ha="center", color=DASH_WARN, fontsize=11, fontweight="bold")
            else:
                center = int((max(recent) + min(recent)) / 2)
                half = max(80, int(span * 0.75))
                y_min, y_max = center - half, center + half
            x_max = max(240, len(ppg_values))
            ax.set_xlim(0, x_max)
            ax.set_ylim(y_min, y_max)
            ax.text(
                0.98,
                0.88,
                f"PPG Q {self.latest_ppg_quality}%",
                transform=ax.transAxes,
                ha="right",
                color=DASH_CYAN if self.latest_ppg_quality >= 25 else DASH_WARN,
                fontsize=10,
                fontweight="bold",
            )

        ax.grid(True, color="#164e63", alpha=0.55, linestyle="-", linewidth=0.65)
        ax.minorticks_on()
        ax.grid(True, which="minor", color="#123344", alpha=0.26, linestyle="-", linewidth=0.4)
        x_max = max(240, len(ppg_values) if ppg_values else 240)
        ax.set_xticks(range(0, x_max + 1, max(20, x_max // 10)))
        ax.tick_params(axis="both", labelsize=8, colors=DASH_MUTED)
        for spine in ax.spines.values():
            spine.set_color("#164e63")
        ax.set_ylabel("IR AC", color=DASH_MUTED, fontsize=9)
        canvas.draw_idle()

    def _draw_vitals_chart(self) -> None:
        ax = self.vitals_chart.get("ax")
        canvas = self.vitals_chart.get("canvas")
        if ax is None or canvas is None:
            return

        ax.clear()
        ax.set_facecolor(DASH_PANEL)
        heart_values = [float("nan") if value is None else value for value in self.heart_history]
        spo2_values = [float("nan") if value is None else value for value in self.spo2_history]

        if not self.heart_history and not self.spo2_history:
            ax.text(0.5, 0.58, "等待心率 / 血氧数据", transform=ax.transAxes, ha="center", color=DASH_MUTED, fontsize=11)
            ax.set_xlim(0, 60)
            ax.set_ylim(0, 140)
        else:
            x_values = list(range(1, max(len(heart_values), len(spo2_values)) + 1))
            if any(value is not None for value in self.heart_history):
                ax.plot(x_values, heart_values, color=DASH_BAD, linewidth=2.2, marker="o", markersize=2.8, label="心率 BPM")
            if any(value is not None for value in self.spo2_history):
                ax.plot(x_values, spo2_values, color=DASH_BLUE, linewidth=2.2, marker="s", markersize=2.8, label="血氧 %")

            ax.axhspan(60, 100, color=DASH_GREEN, alpha=0.08)
            ax.axhline(90, color=DASH_WARN, linestyle="--", linewidth=1.0, alpha=0.75)
            ax.text(
                0.03,
                0.08,
                self.latest_vitals_state,
                transform=ax.transAxes,
                color=DASH_BAD if self.latest_vitals_alarm else DASH_MUTED,
                fontsize=9,
                fontweight="bold" if self.latest_vitals_alarm else "normal",
            )
            ax.legend(loc="upper left", frameon=False, fontsize=8, labelcolor=DASH_TEXT)
            ax.set_xlim(1, max(60, len(x_values)))
            ax.set_ylim(40, 140)

        ax.grid(True, color="#263653", alpha=0.45, linestyle="--", linewidth=0.6)
        ax.tick_params(axis="both", labelsize=8, colors=DASH_MUTED)
        for spine in ax.spines.values():
            spine.set_color("#263653")
        ax.set_ylabel("BPM / %", color=DASH_MUTED, fontsize=9)
        canvas.draw_idle()

    def _append_log(self, text: str, level: str = "info") -> None:
        now = _dt.datetime.now().strftime("%H:%M:%S")
        self.log_text.configure(state=tk.NORMAL)
        self.log_text.insert(tk.END, f"[{now}] {text}\n", level if level in {"info", "success", "warn", "error", "rx", "tx"} else "info")
        self.log_text.see(tk.END)
        self.log_text.configure(state=tk.DISABLED)

    def _on_close(self) -> None:
        try:
            self.worker.close()
        finally:
            self.destroy()


BleGui = ModernBleGui


def main() -> None:
    app = ModernBleGui()
    app.mainloop()


if __name__ == "__main__":
    main()
