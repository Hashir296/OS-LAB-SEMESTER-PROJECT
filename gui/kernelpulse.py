#!/usr/bin/env python3
"""
KernelPulse — HashirOS Live Kernel Monitor (PyQt5 + Matplotlib)

Real-time graphical cockpit for HashirOS (Linux 6.6.164-G242729-HashirOS).
Reads exclusively live kernel telemetry from:
  - Syscall 455 (sys_get_group_info via libc syscall)
  - /proc/hashiros_syscall_stats
  - /proc/schedinfo_g242729 & /proc/sys/kernel/sched_rr_timeslice_ms
  - /proc/memstat_g242729 & /proc/memmap_g242729
  - /proc/kernel_alerts & /proc/hashiros_guard
  - /proc/group242729_stats & /dev/group242729
  - docs/mmap_benchmark.json (real read/write vs zero-copy mmap benchmark)

Launch: python3 ~/os-kernel-project/gui/kernelpulse.py
Student: M Hashir Hameed (Roll No: 242729) | Air University Islamabad
"""

import ctypes
import fcntl
import json
import os
import platform
import re
import subprocess
import sys
import time
from collections import deque
from pathlib import Path

import psutil
from PyQt5.QtCore import Qt, QTimer
from PyQt5.QtGui import QColor, QFont
from PyQt5.QtWidgets import (
    QApplication,
    QComboBox,
    QFrame,
    QGridLayout,
    QHBoxLayout,
    QHeaderView,
    QLabel,
    QLineEdit,
    QMainWindow,
    QPlainTextEdit,
    QProgressBar,
    QPushButton,
    QTableWidget,
    QTableWidgetItem,
    QTabWidget,
    QVBoxLayout,
    QWidget,
)

import matplotlib
matplotlib.use("Qt5Agg")
from matplotlib.backends.backend_qt5agg import FigureCanvasQTAgg as FigureCanvas
from matplotlib.figure import Figure

PROJECT_ROOT = Path(__file__).resolve().parent.parent
BENCH_JSON = PROJECT_ROOT / "docs" / "mmap_benchmark.json"

# Syscall 455 ABI struct matching config/group_config.h
class HashirOSGroupInfo(ctypes.Structure):
    _fields_ = [
        ("group_number", ctypes.c_uint32),
        ("roll_number", ctypes.c_uint32),
        ("os_name", ctypes.c_char * 32),
        ("student_name", ctypes.c_char * 64),
        ("sched_rr_timeslice_ms", ctypes.c_uint32),
        ("mem_threshold_mb", ctypes.c_uint32),
        ("dev_buffer_bytes", ctypes.c_uint32),
        ("kernel_hz", ctypes.c_uint32),
        ("uptime_sec", ctypes.c_uint64),
        ("sched_module_loaded", ctypes.c_uint32),
        ("mem_module_loaded", ctypes.c_uint32),
        ("dev_module_loaded", ctypes.c_uint32),
        ("module_status_mask", ctypes.c_uint32),
    ]

LIBC = ctypes.CDLL("libc.so.6", use_errno=True)
NR_GET_GROUP_INFO = 455
GROUP_IOC_CLEAR = 0x4801  # _IO('H', 1)


def call_get_group_info():
    info = HashirOSGroupInfo()
    ret = LIBC.syscall(NR_GET_GROUP_INFO, ctypes.byref(info))
    if ret == 0:
        return info
    return None


def read_text_safe(path):
    try:
        return Path(path).read_text(errors="replace")
    except OSError as exc:
        return None, str(exc)


DARK_QSS = """
QMainWindow, QWidget {
    background-color: #0b1120;
    color: #e2e8f0;
    font-family: "DejaVu Sans", "Ubuntu", sans-serif;
    font-size: 10pt;
}
QTabWidget::pane {
    border: 1px solid #1e293b;
    background-color: #0f172a;
    border-radius: 6px;
}
QTabBar::tab {
    background-color: #131c31;
    color: #94a3b8;
    border: 1px solid #1e293b;
    padding: 7px 10px;
    margin-right: 3px;
    border-top-left-radius: 6px;
    border-top-right-radius: 6px;
    font-size: 9pt;
    font-weight: bold;
}
QTabBar::tab:selected {
    background-color: #172554;
    color: #38bdf8;
    border-bottom: 2px solid #10b981;
}
QTabBar::tab:hover {
    color: #f8fafc;
    background-color: #1e293b;
}
QFrame#Card {
    background-color: #131c31;
    border: 1px solid #1e293b;
    border-radius: 8px;
}
QLabel#CardTitle {
    color: #94a3b8;
    font-size: 9pt;
    font-weight: bold;
}
QLabel#CardValueBlue {
    color: #38bdf8;
    font-size: 15pt;
    font-weight: bold;
}
QLabel#CardValueGreen {
    color: #10b981;
    font-size: 15pt;
    font-weight: bold;
}
QLabel#CardValueGold {
    color: #f59e0b;
    font-size: 15pt;
    font-weight: bold;
}
QLabel#BannerWarn {
    background-color: #451a03;
    color: #fbbf24;
    border: 1px solid #d97706;
    border-radius: 5px;
    padding: 6px 10px;
    font-weight: bold;
}
QPushButton {
    background-color: #1e3a5f;
    color: #e0f2fe;
    border: 1px solid #38bdf8;
    border-radius: 5px;
    padding: 6px 12px;
    font-weight: bold;
}
QPushButton:hover {
    background-color: #0284c7;
    color: #ffffff;
}
QPushButton#GreenBtn {
    background-color: #064e3b;
    color: #a7f3d0;
    border: 1px solid #10b981;
}
QPushButton#GreenBtn:hover {
    background-color: #059669;
    color: #ffffff;
}
QPushButton#GoldBtn {
    background-color: #451a03;
    color: #fde68a;
    border: 1px solid #f59e0b;
}
QPushButton#GoldBtn:hover {
    background-color: #b45309;
    color: #ffffff;
}
QTableWidget {
    background-color: #0f172a;
    alternate-background-color: #131c31;
    color: #e2e8f0;
    gridline-color: #1e293b;
    border: 1px solid #1e293b;
    font-family: "DejaVu Sans Mono", monospace;
    font-size: 9pt;
}
QHeaderView::section {
    background-color: #1e293b;
    color: #38bdf8;
    padding: 5px;
    border: none;
    border-right: 1px solid #334155;
    font-weight: bold;
}
QPlainTextEdit {
    background-color: #090f1c;
    color: #cbd5e1;
    border: 1px solid #1e293b;
    font-family: "DejaVu Sans Mono", monospace;
    font-size: 8.8pt;
}
QProgressBar {
    border: 1px solid #334155;
    border-radius: 5px;
    background-color: #090f1c;
    text-align: center;
    color: #f8fafc;
    font-weight: bold;
}
QProgressBar::chunk {
    background-color: #10b981;
    border-radius: 4px;
}
QLineEdit, QComboBox {
    background-color: #131c31;
    color: #f8fafc;
    border: 1px solid #334155;
    border-radius: 4px;
    padding: 4px 8px;
}
"""


def make_card(title, initial="--", style_id="CardValueBlue"):
    frame = QFrame()
    frame.setObjectName("Card")
    lay = QVBoxLayout(frame)
    lay.setContentsMargins(12, 10, 12, 10)
    t_lbl = QLabel(title)
    t_lbl.setObjectName("CardTitle")
    v_lbl = QLabel(initial)
    v_lbl.setObjectName(style_id)
    v_lbl.setWordWrap(True)
    lay.addWidget(t_lbl)
    lay.addWidget(v_lbl)
    return frame, v_lbl


class KernelPulseWindow(QMainWindow):
    def __init__(self):
        super().__init__()
        self.setWindowTitle("KernelPulse — HashirOS Live Kernel Monitor")
        self.resize(1240, 760)
        self.setStyleSheet(DARK_QSS)

        self.monitoring = True
        self.ram_time = deque(maxlen=60)
        self.ram_used = deque(maxlen=60)
        self.ram_avail = deque(maxlen=60)
        self.sample_idx = 0

        central = QWidget()
        self.setCentralWidget(central)
        root = QVBoxLayout(central)
        root.setContentsMargins(12, 10, 12, 10)
        root.setSpacing(8)

        # --- Top Cockpit Bar ---
        top = QHBoxLayout()
        title_box = QVBoxLayout()
        hdr = QLabel("KERNELPULSE — HashirOS Live Kernel Monitor")
        hdr.setStyleSheet("font-size: 16pt; font-weight: bold; color: #38bdf8;")
        sub = QLabel(f"Kernel: {platform.release()}  |  Group: G=242729  |  Student: M Hashir Hameed (242729)")
        sub.setStyleSheet("font-size: 9.5pt; color: #f59e0b; font-weight: bold;")
        title_box.addWidget(hdr)
        title_box.addWidget(sub)
        top.addLayout(title_box, 1)

        self.lbl_live_state = QLabel("● LIVE MONITORING")
        self.lbl_live_state.setStyleSheet("color: #10b981; font-weight: bold; padding-right: 10px;")
        top.addWidget(self.lbl_live_state)

        self.btn_toggle = QPushButton("Stop Monitoring")
        self.btn_toggle.setObjectName("GoldBtn")
        self.btn_toggle.clicked.connect(self.toggle_monitoring)
        top.addWidget(self.btn_toggle)

        self.btn_refresh = QPushButton("Refresh Now")
        self.btn_refresh.setObjectName("GreenBtn")
        self.btn_refresh.clicked.connect(self.refresh_all)
        top.addWidget(self.btn_refresh)
        root.addLayout(top)

        # --- Main Tab Widget (7 Tabs) ---
        self.tabs = QTabWidget()
        self.tabs.tabBar().setExpanding(True)
        self.tabs.tabBar().setUsesScrollButtons(False)
        root.addWidget(self.tabs, 1)

        self._build_overview_tab()
        self._build_ram_tab()
        self._build_scheduler_tab()
        self._build_alerts_tab()
        self._build_device_tab()
        self._build_mmap_tab()
        self._build_syscalls_tab()

        # Select KernelPulse's own live PID in /proc/memstat_g242729 on launch
        try:
            Path("/proc/memstat_g242729").write_text(f"{os.getpid()}\n")
        except OSError:
            pass

        # Status bar
        self.statusBar().showMessage("KernelPulse ready — reading live HashirOS kernel interfaces")

        # Initial poll + 1500 ms timer
        psutil.cpu_percent(interval=None)
        self.refresh_all()
        self.timer = QTimer(self)
        self.timer.timeout.connect(self.refresh_all)
        self.timer.start(1500)

    # ---------------- TAB A: OVERVIEW ----------------
    def _build_overview_tab(self):
        w = QWidget()
        lay = QVBoxLayout(w)
        grid = QGridLayout()
        grid.setSpacing(10)

        c1, self.ov_os = make_card("OPERATING SYSTEM / KERNEL", platform.release(), "CardValueBlue")
        c2, self.ov_uptime = make_card("LIVE KERNEL UPTIME", "--", "CardValueGreen")
        c3, self.ov_cpu = make_card("REAL-TIME CPU USAGE", "--", "CardValueGold")
        c4, self.ov_hz = make_card("LIVE KERNEL HZ / RR SLICE", "--", "CardValueBlue")
        c5, self.ov_ram_tot = make_card("TOTAL RAM", "--", "CardValueBlue")
        c6, self.ov_ram_used = make_card("USED RAM", "--", "CardValueGold")
        c7, self.ov_ram_free = make_card("AVAILABLE / FREE RAM", "--", "CardValueGreen")
        c8, self.ov_mods = make_card("LIVE MODULE REGISTRY (SYSCALL 455)", "--", "CardValueGreen")

        cards = [c1, c2, c3, c4, c5, c6, c7, c8]
        for idx, card in enumerate(cards):
            grid.addWidget(card, idx // 4, idx % 4)
        lay.addLayout(grid)

        # Memory usage bar
        bar_row = QHBoxLayout()
        bar_row.addWidget(QLabel("System Memory Utilization:"))
        self.ov_mem_bar = QProgressBar()
        self.ov_mem_bar.setRange(0, 100)
        bar_row.addWidget(self.ov_mem_bar, 1)
        lay.addLayout(bar_row)

        # Module status banner / summary box
        self.ov_warn = QLabel("")
        self.ov_warn.setObjectName("BannerWarn")
        self.ov_warn.hide()
        lay.addWidget(self.ov_warn)

        self.ov_details = QPlainTextEdit()
        self.ov_details.setReadOnly(True)
        lay.addWidget(self.ov_details, 1)

        self.tabs.addTab(w, "Overview")

    # ---------------- TAB B: LIVE RAM MONITOR ----------------
    def _build_ram_tab(self):
        w = QWidget()
        lay = QVBoxLayout(w)

        ctrl = QHBoxLayout()
        ctrl.addWidget(QLabel("Inspect PID in /proc/memstat_g242729 & /proc/memmap_g242729:"))
        self.ram_pid_input = QLineEdit(str(os.getpid()))
        self.ram_pid_input.setMaximumWidth(120)
        ctrl.addWidget(self.ram_pid_input)
        btn_pid = QPushButton("Inspect PID")
        btn_pid.clicked.connect(self.apply_memstat_pid)
        ctrl.addWidget(btn_pid)
        self.ram_warn = QLabel("")
        self.ram_warn.setObjectName("BannerWarn")
        self.ram_warn.hide()
        ctrl.addWidget(self.ram_warn, 1)
        ctrl.addStretch()
        lay.addLayout(ctrl)

        # Live Matplotlib RAM graph
        self.ram_fig = Figure(figsize=(8, 3.0), facecolor="#0f172a")
        self.ram_ax = self.ram_fig.add_subplot(111)
        self.ram_canvas = FigureCanvas(self.ram_fig)
        lay.addWidget(self.ram_canvas, 3)

        split = QHBoxLayout()
        self.ram_proc_txt = QPlainTextEdit()
        self.ram_proc_txt.setReadOnly(True)
        self.ram_map_txt = QPlainTextEdit()
        self.ram_map_txt.setReadOnly(True)
        split.addWidget(self.ram_proc_txt, 1)
        split.addWidget(self.ram_map_txt, 1)
        lay.addLayout(split, 2)

        self.tabs.addTab(w, "Live RAM Monitor")

    # ---------------- TAB C: SCHEDULER ----------------
    def _build_scheduler_tab(self):
        w = QWidget()
        lay = QVBoxLayout(w)

        top = QHBoxLayout()
        self.sched_info_lbl = QLabel("SCHED_RR Time Slice: -- ms")
        self.sched_info_lbl.setStyleSheet("color: #10b981; font-weight: bold; font-size: 11pt;")
        top.addWidget(self.sched_info_lbl)
        top.addStretch()
        top.addWidget(QLabel("Filter Policy:"))
        self.sched_filter = QComboBox()
        self.sched_filter.addItems(["ALL", "NORMAL", "FIFO", "RR", "BATCH"])
        self.sched_filter.currentTextChanged.connect(self.refresh_scheduler)
        top.addWidget(self.sched_filter)
        lay.addLayout(top)

        self.sched_warn = QLabel("")
        self.sched_warn.setObjectName("BannerWarn")
        self.sched_warn.hide()
        lay.addWidget(self.sched_warn)

        self.sched_table = QTableWidget(0, 7)
        self.sched_table.setHorizontalHeaderLabels(["PID", "COMM", "NICE", "POLICY", "NVCSW", "NIVCSW", "PRIO"])
        self.sched_table.horizontalHeader().setSectionResizeMode(QHeaderView.Stretch)
        self.sched_table.setAlternatingRowColors(True)
        self.sched_table.setEditTriggers(QTableWidget.NoEditTriggers)
        lay.addWidget(self.sched_table, 1)

        self.sched_summary = QLabel("")
        self.sched_summary.setStyleSheet("color: #f59e0b; font-weight: bold;")
        lay.addWidget(self.sched_summary)

        self.tabs.addTab(w, "Scheduler")

    # ---------------- TAB D: SECURITY ALERTS ----------------
    def _build_alerts_tab(self):
        w = QWidget()
        lay = QVBoxLayout(w)

        hdr = QLabel("Live Kernel Security & Watchdog Alerts (/proc/kernel_alerts)")
        hdr.setStyleSheet("color: #f59e0b; font-weight: bold; font-size: 11pt;")
        lay.addWidget(hdr)

        self.alerts_warn = QLabel("")
        self.alerts_warn.setObjectName("BannerWarn")
        self.alerts_warn.hide()
        lay.addWidget(self.alerts_warn)

        self.alerts_table = QTableWidget(0, 6)
        self.alerts_table.setHorizontalHeaderLabels(
            ["TIMESTAMP (s)", "PID", "CATEGORY", "OBSERVED", "THRESHOLD", "ACTION TAKEN"]
        )
        self.alerts_table.horizontalHeader().setSectionResizeMode(QHeaderView.Stretch)
        self.alerts_table.setAlternatingRowColors(True)
        self.alerts_table.setEditTriggers(QTableWidget.NoEditTriggers)
        lay.addWidget(self.alerts_table, 3)

        hdr2 = QLabel("Registered Syscall Guard & Safe Watchdog Status (/proc/hashiros_guard)")
        hdr2.setStyleSheet("color: #38bdf8; font-weight: bold; font-size: 10.5pt;")
        lay.addWidget(hdr2)

        self.guard_txt = QPlainTextEdit()
        self.guard_txt.setReadOnly(True)
        lay.addWidget(self.guard_txt, 2)

        self.tabs.addTab(w, "Security Alerts")

    # ---------------- TAB E: DEVICE DRIVER ----------------
    def _build_device_tab(self):
        w = QWidget()
        lay = QVBoxLayout(w)

        self.dev_warn = QLabel("")
        self.dev_warn.setObjectName("BannerWarn")
        self.dev_warn.hide()
        lay.addWidget(self.dev_warn)

        grid = QGridLayout()
        c1, self.dev_bytes = make_card("VALID BYTES / CAPACITY", "-- / 2048 B", "CardValueBlue")
        c2, self.dev_opens = make_card("OPEN COUNT", "--", "CardValueGreen")
        c3, self.dev_rw = make_card("TOTAL READ / WRITTEN", "--", "CardValueGold")
        c4, self.dev_blk = make_card("BLOCKING MODE & MMAPS", "--", "CardValueBlue")
        grid.addWidget(c1, 0, 0)
        grid.addWidget(c2, 0, 1)
        grid.addWidget(c3, 0, 2)
        grid.addWidget(c4, 0, 3)
        lay.addLayout(grid)

        brow = QHBoxLayout()
        brow.addWidget(QLabel("/dev/group242729 Buffer Usage:"))
        self.dev_bar = QProgressBar()
        self.dev_bar.setRange(0, 2048)
        brow.addWidget(self.dev_bar, 1)
        lay.addLayout(brow)

        btn_row = QHBoxLayout()
        btn_clr = QPushButton("Clear Buffer (GROUP_IOC_CLEAR)")
        btn_clr.setObjectName("GoldBtn")
        btn_clr.clicked.connect(self.clear_device_buffer)
        btn_row.addWidget(btn_clr)

        btn_blk = QPushButton("Run Blocking Read Test")
        btn_blk.setObjectName("GreenBtn")
        btn_blk.clicked.connect(self.run_blocking_test)
        btn_row.addWidget(btn_blk)
        btn_row.addStretch()
        lay.addLayout(btn_row)

        self.dev_txt = QPlainTextEdit()
        self.dev_txt.setReadOnly(True)
        lay.addWidget(self.dev_txt, 1)

        self.tabs.addTab(w, "Device Driver")

    # ---------------- TAB F: MMAP PERFORMANCE ----------------
    def _build_mmap_tab(self):
        w = QWidget()
        lay = QVBoxLayout(w)

        top = QHBoxLayout()
        lbl = QLabel("Zero-Copy mmap() vs read()/write() Syscall Performance Comparison")
        lbl.setStyleSheet("color: #38bdf8; font-weight: bold; font-size: 11pt;")
        top.addWidget(lbl)
        top.addStretch()
        btn_bench = QPushButton("Run Live Benchmark")
        btn_bench.setObjectName("GreenBtn")
        btn_bench.clicked.connect(self.run_mmap_benchmark)
        top.addWidget(btn_bench)
        lay.addLayout(top)

        grid = QGridLayout()
        c1, self.mm_rw_tp = make_card("READ/WRITE THROUGHPUT", "-- MB/s", "CardValueGold")
        c2, self.mm_mm_tp = make_card("ZERO-COPY MMAP THROUGHPUT", "-- MB/s", "CardValueGreen")
        c3, self.mm_speedup = make_card("MMAP SPEEDUP", "--x", "CardValueBlue")
        c4, self.mm_lat = make_card("AVG LATENCY (RW vs MMAP)", "-- ns", "CardValueBlue")
        grid.addWidget(c1, 0, 0)
        grid.addWidget(c2, 0, 1)
        grid.addWidget(c3, 0, 2)
        grid.addWidget(c4, 0, 3)
        lay.addLayout(grid)

        self.mm_fig = Figure(figsize=(8, 3.6), facecolor="#0f172a")
        self.mm_ax1 = self.mm_fig.add_subplot(121)
        self.mm_ax2 = self.mm_fig.add_subplot(122)
        self.mm_canvas = FigureCanvas(self.mm_fig)
        lay.addWidget(self.mm_canvas, 1)

        note = QLabel(
            "Note: read()/write() performs Ring 3->0 transitions, kernel mutex locking, and copy_to/from_user; "
            "mmap() maps the shared page directly into user VA space with zero per-transfer copies."
        )
        note.setStyleSheet("color: #94a3b8; font-size: 8.8pt;")
        note.setWordWrap(True)
        lay.addWidget(note)

        self.tabs.addTab(w, "mmap Performance")

    # ---------------- TAB G: SYSTEM CALLS ----------------
    def _build_syscalls_tab(self):
        w = QWidget()
        lay = QVBoxLayout(w)

        top = QHBoxLayout()
        lbl = QLabel("Custom System Calls (454, 455, 456) & Live Nanosecond Kernel Timings")
        lbl.setStyleSheet("color: #10b981; font-weight: bold; font-size: 11pt;")
        top.addWidget(lbl)
        top.addStretch()
        btn_sc = QPushButton("Run Syscall & Timer Benchmark")
        btn_sc.setObjectName("GreenBtn")
        btn_sc.clicked.connect(self.run_syscall_timer)
        top.addWidget(btn_sc)
        lay.addLayout(top)

        self.sc_table = QTableWidget(0, 7)
        self.sc_table.setHorizontalHeaderLabels(
            ["NR", "SYSCALL NAME", "CALLS", "LAST (ns)", "MIN (ns)", "AVG (ns)", "MAX (ns)"]
        )
        self.sc_table.horizontalHeader().setSectionResizeMode(QHeaderView.Stretch)
        self.sc_table.setAlternatingRowColors(True)
        self.sc_table.setEditTriggers(QTableWidget.NoEditTriggers)
        lay.addWidget(self.sc_table, 2)

        self.sc_out = QPlainTextEdit()
        self.sc_out.setReadOnly(True)
        lay.addWidget(self.sc_out, 3)

        self.tabs.addTab(w, "System Calls")

    # ---------------- ACTIONS & REFRESH ----------------
    def toggle_monitoring(self):
        self.monitoring = not self.monitoring
        if self.monitoring:
            self.timer.start(1500)
            self.btn_toggle.setText("Stop Monitoring")
            self.lbl_live_state.setText("● LIVE MONITORING")
            self.lbl_live_state.setStyleSheet("color: #10b981; font-weight: bold; padding-right: 10px;")
        else:
            self.timer.stop()
            self.btn_toggle.setText("Start Monitoring")
            self.lbl_live_state.setText("● PAUSED")
            self.lbl_live_state.setStyleSheet("color: #f59e0b; font-weight: bold; padding-right: 10px;")

    def apply_memstat_pid(self):
        pid_str = self.ram_pid_input.text().strip()
        try:
            Path("/proc/memstat_g242729").write_text(pid_str + "\n")
            self.statusBar().showMessage(f"Selected PID {pid_str} in /proc/memstat_g242729")
            self.refresh_ram()
        except OSError as exc:
            self.ram_warn.setText(f"Cannot write PID to /proc/memstat_g242729: {exc}")
            self.ram_warn.show()

    def clear_device_buffer(self):
        try:
            fd = os.open("/dev/group242729", os.O_RDWR)
            fcntl.ioctl(fd, GROUP_IOC_CLEAR)
            os.close(fd)
            self.statusBar().showMessage("Executed GROUP_IOC_CLEAR on /dev/group242729")
            self.refresh_device()
        except OSError as exc:
            self.dev_warn.setText(f"IOCTL clear failed: {exc}")
            self.dev_warn.show()

    def run_blocking_test(self):
        self.statusBar().showMessage("Running dev_blocking_test...")
        QApplication.processEvents()
        res = subprocess.run([str(PROJECT_ROOT / "tests" / "dev_blocking_test")], capture_output=True, text=True)
        self.dev_txt.setPlainText(res.stdout + res.stderr)
        self.refresh_device()
        self.statusBar().showMessage(f"dev_blocking_test exited with code {res.returncode}")

    def run_mmap_benchmark(self):
        self.statusBar().showMessage("Running read/write vs zero-copy mmap benchmark (50,000 ops)...")
        QApplication.processEvents()
        res = subprocess.run([str(PROJECT_ROOT / "tests" / "dev_mmap_bench")], capture_output=True, text=True)
        self.refresh_mmap()
        self.statusBar().showMessage(f"Benchmark completed (exit={res.returncode})")

    def run_syscall_timer(self):
        self.statusBar().showMessage("Running syscall_timer_test (2,000 iterations/syscall)...")
        QApplication.processEvents()
        res = subprocess.run([str(PROJECT_ROOT / "tests" / "syscall_timer_test")], capture_output=True, text=True)
        self.sc_out.setPlainText(res.stdout + res.stderr)
        self.refresh_syscalls()
        self.statusBar().showMessage(f"syscall_timer_test completed (exit={res.returncode})")

    def refresh_all(self):
        self.refresh_overview()
        self.refresh_ram()
        self.refresh_scheduler()
        self.refresh_alerts()
        self.refresh_device()
        self.refresh_mmap()
        self.refresh_syscalls()
        self.statusBar().showMessage(f"Last live refresh: {time.strftime('%H:%M:%S')} | Kernel {platform.release()}")

    def refresh_overview(self):
        ginfo = call_get_group_info()
        vm = psutil.virtual_memory()
        cpu = psutil.cpu_percent(interval=None)
        tot_mb = vm.total / (1024 * 1024)
        used_mb = vm.used / (1024 * 1024)
        avail_mb = vm.available / (1024 * 1024)

        self.ov_os.setText(f"HashirOS\n{platform.release()}")
        self.ov_cpu.setText(f"{cpu:.1f}%")
        self.ov_ram_tot.setText(f"{tot_mb:.0f} MB")
        self.ov_ram_used.setText(f"{used_mb:.0f} MB ({vm.percent:.1f}%)")
        self.ov_ram_free.setText(f"{avail_mb:.0f} MB")
        self.ov_mem_bar.setValue(int(vm.percent))

        if ginfo:
            hrs = ginfo.uptime_sec // 3600
            mins = (ginfo.uptime_sec % 3600) // 60
            secs = ginfo.uptime_sec % 60
            self.ov_uptime.setText(f"{ginfo.uptime_sec}s ({hrs:02d}:{mins:02d}:{secs:02d})")
            self.ov_hz.setText(f"HZ={ginfo.kernel_hz} | RR={ginfo.sched_rr_timeslice_ms} ms")
            loaded = []
            missing = []
            for name, flag in [
                ("schedinfo", ginfo.sched_module_loaded),
                ("memstat", ginfo.mem_module_loaded),
                ("group_dev", ginfo.dev_module_loaded),
            ]:
                (loaded if flag else missing).append(name)
            self.ov_mods.setText(f"Mask 0x{ginfo.module_status_mask:x} ({len(loaded)}/3 loaded)")
            if missing:
                self.ov_warn.setText(f"Module(s) not loaded: {', '.join(missing)}. Run 'sudo make load' to enable.")
                self.ov_warn.show()
            else:
                self.ov_warn.hide()

            details = (
                f"HashirOS Live Kernel Telemetry (via Syscall 455: sys_get_group_info)\n"
                f"--------------------------------------------------------------------\n"
                f"  OS Name               : {ginfo.os_name.decode()}\n"
                f"  Student               : {ginfo.student_name.decode()} (Roll No: {ginfo.roll_number})\n"
                f"  Group Number (G)      : {ginfo.group_number}\n"
                f"  Kernel Release        : {platform.release()}\n"
                f"  Live Kernel HZ        : {ginfo.kernel_hz}\n"
                f"  Live Uptime           : {ginfo.uptime_sec} seconds\n"
                f"  SCHED_RR Time Slice   : {ginfo.sched_rr_timeslice_ms} ms\n"
                f"  Group Memory Limit    : {ginfo.mem_threshold_mb} MB\n"
                f"  Device Buffer Size    : {ginfo.dev_buffer_bytes} bytes (/dev/group242729)\n"
                f"  Module Registry Mask  : 0x{ginfo.module_status_mask:x} "
                f"[schedinfo={'ON' if ginfo.sched_module_loaded else 'OFF'}, "
                f"memstat={'ON' if ginfo.mem_module_loaded else 'OFF'}, "
                f"group_dev={'ON' if ginfo.dev_module_loaded else 'OFF'}]\n"
            )
            self.ov_details.setPlainText(details)
        else:
            self.ov_uptime.setText(f"{int(time.time() - psutil.boot_time())}s")
            self.ov_warn.setText("Syscall 455 (sys_get_group_info) unavailable on current kernel.")
            self.ov_warn.show()

    def refresh_ram(self):
        vm = psutil.virtual_memory()
        self.sample_idx += 1
        self.ram_time.append(self.sample_idx)
        self.ram_used.append(vm.used / (1024 * 1024))
        self.ram_avail.append(vm.available / (1024 * 1024))

        self.ram_ax.clear()
        self.ram_ax.set_facecolor("#090f1c")
        self.ram_ax.plot(list(self.ram_time), list(self.ram_used), color="#f59e0b", linewidth=2, label="Used RAM (MB)")
        self.ram_ax.plot(list(self.ram_time), list(self.ram_avail), color="#10b981", linewidth=2, label="Available RAM (MB)")
        self.ram_ax.fill_between(list(self.ram_time), list(self.ram_used), color="#f59e0b", alpha=0.12)
        self.ram_ax.set_title("Live System RAM — Used vs Available (MB)", color="#38bdf8", fontsize=10, fontweight="bold")
        self.ram_ax.set_xlabel("Live Sample Tick", color="#94a3b8", fontsize=8.5)
        self.ram_ax.set_ylabel("MB", color="#94a3b8", fontsize=8.5)
        self.ram_ax.tick_params(colors="#94a3b8", labelsize=8)
        self.ram_ax.grid(color="#1e293b", linestyle="--", linewidth=0.5)
        self.ram_ax.legend(facecolor="#131c31", edgecolor="#334155", labelcolor="#e2e8f0", fontsize=8.5)
        for sp in self.ram_ax.spines.values():
            sp.set_color("#334155")
        self.ram_fig.tight_layout()
        self.ram_canvas.draw_idle()

        mem_txt = read_text_safe("/proc/memstat_g242729")
        if isinstance(mem_txt, tuple):
            self.ram_warn.setText("memstat.ko not loaded (/proc/memstat_g242729 missing)")
            self.ram_warn.show()
            self.ram_proc_txt.setPlainText(f"Unavailable: {mem_txt[1]}")
        else:
            self.ram_warn.hide()
            self.ram_proc_txt.setPlainText(mem_txt)

        map_txt = read_text_safe("/proc/memmap_g242729")
        if isinstance(map_txt, tuple):
            self.ram_map_txt.setPlainText(f"Memory Map (/proc/memmap_g242729) note: {map_txt[1]}")
        else:
            self.ram_map_txt.setPlainText("\n".join(map_txt.splitlines()[:45]))

    def refresh_scheduler(self):
        rr_txt = read_text_safe("/proc/sys/kernel/sched_rr_timeslice_ms")
        rr_val = rr_txt.strip() if isinstance(rr_txt, str) else "?"
        self.sched_info_lbl.setText(f"Live Kernel SCHED_RR Time Slice: {rr_val} ms  (Group Formula: ((242729 % 4) + 1) * 50 = 100 ms)")

        raw = read_text_safe("/proc/schedinfo_g242729")
        if isinstance(raw, tuple):
            self.sched_warn.setText("schedinfo.ko not loaded (/proc/schedinfo_g242729 missing)")
            self.sched_warn.show()
            return
        self.sched_warn.hide()

        want_pol = self.sched_filter.currentText()
        rows = []
        summary = ""
        for line in raw.splitlines():
            if line.startswith("Summary:"):
                summary = line
            parts = line.split()
            if len(parts) >= 7 and parts[0].isdigit():
                pol = parts[3]
                if want_pol != "ALL" and pol != want_pol:
                    continue
                rows.append(parts[:7])

        self.sched_table.setRowCount(min(len(rows), 80))
        for r, cols in enumerate(rows[:80]):
            for c, val in enumerate(cols):
                item = QTableWidgetItem(val)
                if c == 3:
                    if val in ("RR", "FIFO"):
                        item.setForeground(QColor("#f59e0b"))
                    else:
                        item.setForeground(QColor("#10b981"))
                self.sched_table.setItem(r, c, item)
        self.sched_summary.setText(f"{summary}  |  Displaying {min(len(rows), 80)} of {len(rows)} matching tasks")

    def refresh_alerts(self):
        raw = read_text_safe("/proc/kernel_alerts")
        if isinstance(raw, tuple):
            self.alerts_warn.setText("/proc/kernel_alerts unavailable on current kernel")
            self.alerts_warn.show()
        else:
            self.alerts_warn.hide()
            entries = []
            for line in raw.splitlines():
                m = re.match(r"^\s*(\d+\.\d+)\s+(\d+)\s+(\S+)\s+(.+?)\s{2,}(.+?)\s{2,}(.+?)\s*$", line)
                if m:
                    entries.append(m.groups())
            self.alerts_table.setRowCount(len(entries))
            for r, cols in enumerate(reversed(entries)):
                for c, val in enumerate(cols):
                    item = QTableWidgetItem(val.strip())
                    if "TERMINATED" in cols[5] or "BREACH" in cols[2]:
                        item.setForeground(QColor("#f87171"))
                    elif "BLOCKED" in cols[5] or "PAUSED" in cols[5] or "WARNING" in cols[5]:
                        item.setForeground(QColor("#fbbf24"))
                    else:
                        item.setForeground(QColor("#34d399"))
                    self.alerts_table.setItem(r, c, item)

        graw = read_text_safe("/proc/hashiros_guard")
        if isinstance(graw, tuple):
            self.guard_txt.setPlainText(f"/proc/hashiros_guard unavailable: {graw[1]}")
        else:
            self.guard_txt.setPlainText(graw)

    def refresh_device(self):
        raw = read_text_safe("/proc/group242729_stats")
        if isinstance(raw, tuple):
            self.dev_warn.setText("group_dev.ko not loaded (/proc/group242729_stats missing)")
            self.dev_warn.show()
            return
        self.dev_warn.hide()

        def extract(label):
            m = re.search(rf"{re.escape(label)}\s*:\s*(.+)", raw)
            return m.group(1).strip() if m else "--"

        valid_str = extract("Current Valid Bytes")
        m_num = re.search(r"(\d+)", valid_str)
        vbytes = int(m_num.group(1)) if m_num else 0
        self.dev_bytes.setText(f"{vbytes} / 2048 B")
        self.dev_bar.setValue(min(vbytes, 2048))
        self.dev_opens.setText(extract("Open Count"))
        self.dev_rw.setText(f"R: {extract('Total Bytes Read')} B\nW: {extract('Total Bytes Written')} B")
        self.dev_blk.setText(
            f"Block: {extract('Blocking Read Mode')}\n"
            f"Waiters: {extract('Active Waiters')} | mmaps: {extract('Active / Total mmaps')}"
        )
        if not self.dev_txt.toPlainText().startswith("==="):
            self.dev_txt.setPlainText(raw)
        elif "HashirOS Character Device Stats" in self.dev_txt.toPlainText():
            self.dev_txt.setPlainText(raw)

    def refresh_mmap(self):
        if not BENCH_JSON.exists():
            self.mm_rw_tp.setText("Run Benchmark")
            return
        try:
            d = json.loads(BENCH_JSON.read_text())
        except Exception:
            return

        rw_tp = d.get("rw_throughput_mbps", 0)
        mm_tp = d.get("mmap_throughput_mbps", 0)
        rw_lat = d.get("rw_avg_latency_ns", 0)
        mm_lat = d.get("mmap_avg_latency_ns", 0)
        spd = d.get("speedup", 0)

        self.mm_rw_tp.setText(f"{rw_tp:,.1f} MB/s")
        self.mm_mm_tp.setText(f"{mm_tp:,.1f} MB/s")
        self.mm_speedup.setText(f"{spd:.2f}x Faster")
        self.mm_lat.setText(f"RW: {rw_lat:.0f} ns\nmmap: {mm_lat:.0f} ns")

        self.mm_ax1.clear()
        self.mm_ax2.clear()
        for ax in (self.mm_ax1, self.mm_ax2):
            ax.set_facecolor("#090f1c")
            ax.tick_params(colors="#cbd5e1", labelsize=9)
            ax.grid(axis="y", color="#1e293b", linestyle="--", linewidth=0.5)
            for sp in ax.spines.values():
                sp.set_color("#334155")

        bars1 = self.mm_ax1.bar(["read()/write()", "Zero-Copy mmap()"], [rw_tp, mm_tp], color=["#f59e0b", "#10b981"], width=0.5)
        self.mm_ax1.set_title("Throughput Comparison (MB/s — Higher is Better)", color="#38bdf8", fontsize=9.5, fontweight="bold")
        self.mm_ax1.set_ylabel("MB/s", color="#94a3b8")
        for b in bars1:
            h = b.get_height()
            self.mm_ax1.text(b.get_x() + b.get_width() / 2, h * 1.02, f"{h:,.0f}", ha="center", color="#f8fafc", fontsize=8.5, fontweight="bold")

        bars2 = self.mm_ax2.bar(["read()/write()", "Zero-Copy mmap()"], [rw_lat, mm_lat], color=["#f59e0b", "#38bdf8"], width=0.5)
        self.mm_ax2.set_title("Average Latency (ns/op — Lower is Better)", color="#38bdf8", fontsize=9.5, fontweight="bold")
        self.mm_ax2.set_ylabel("Nanoseconds / op", color="#94a3b8")
        for b in bars2:
            h = b.get_height()
            self.mm_ax2.text(b.get_x() + b.get_width() / 2, h * 1.02, f"{h:,.0f} ns", ha="center", color="#f8fafc", fontsize=8.5, fontweight="bold")

        self.mm_fig.tight_layout()
        self.mm_canvas.draw_idle()

    def refresh_syscalls(self):
        raw = read_text_safe("/proc/hashiros_syscall_stats")
        if isinstance(raw, tuple):
            self.sc_out.setPlainText(f"/proc/hashiros_syscall_stats unavailable: {raw[1]}")
            return
        rows = []
        for line in raw.splitlines():
            parts = line.split()
            if len(parts) == 7 and parts[0].isdigit():
                rows.append(parts)
        self.sc_table.setRowCount(len(rows))
        for r, cols in enumerate(rows):
            for c, val in enumerate(cols):
                item = QTableWidgetItem(val)
                if c == 1:
                    item.setForeground(QColor("#38bdf8"))
                elif c in (3, 5):
                    item.setForeground(QColor("#10b981"))
                self.sc_table.setItem(r, c, item)
        if not self.sc_out.toPlainText().strip():
            self.sc_out.setPlainText(raw)


def main():
    app = QApplication(sys.argv)
    app.setApplicationName("KernelPulse")
    win = KernelPulseWindow()
    win.showMaximized()

    # Optional genuine GUI screenshot tour: renders each live tab and captures with scrot,
    # then stays open running live on Overview tab.
    if "--capture-dir" in sys.argv:
        out_dir = Path(sys.argv[sys.argv.index("--capture-dir") + 1])
        out_dir.mkdir(parents=True, exist_ok=True)
        tab_files = [
            (0, "kp_01_overview.png"),
            (1, "kp_02_live_ram.png"),
            (2, "kp_03_scheduler.png"),
            (3, "kp_04_security_alerts.png"),
            (4, "kp_05_device_driver.png"),
            (5, "kp_06_mmap_performance.png"),
            (6, "kp_07_system_calls.png"),
        ]
        state = {"step": 0}

        def do_step():
            idx = state["step"]
            if idx < len(tab_files):
                tab_i, fname = tab_files[idx]
                win.tabs.setCurrentIndex(tab_i)
                win.refresh_all()
                QApplication.processEvents()
                # Wait 900ms for Qt + Matplotlib canvas repaint, then capture with scrot
                def snap(path=out_dir / fname):
                    subprocess.run(["scrot", "-z", str(path)], check=False)
                    state["step"] += 1
                    QTimer.singleShot(1200, do_step)
                QTimer.singleShot(900, snap)
            else:
                win.tabs.setCurrentIndex(0)
                (out_dir / ".capture_done").write_text("ok\n")

        # Let Live RAM collect 4 real samples (~4.5s) before starting tour
        QTimer.singleShot(4500, do_step)

    sys.exit(app.exec_())


if __name__ == "__main__":
    main()
