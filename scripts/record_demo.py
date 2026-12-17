#!/usr/bin/env python3
"""
HashirOS + KernelPulse — Broadcast-Grade Live Demo Recorder (<= 3 minutes)
- Single maximized terminal runs Scenes 1..5 seamlessly with zero window flicker.
- KernelPulse wrapper switches QTabWidget directly via Qt timer for 100% exact tab sync.
- Records exact wall-clock timestamps for every scene & every GUI tab.
"""

import json
import os
import re
import signal
import subprocess
import time

ENV = os.environ.copy()
ENV["DISPLAY"] = ":0"
ENV["XAUTHORITY"] = "/home/hashir/.Xauthority"
ENV["DBUS_SESSION_BUS_ADDRESS"] = "unix:path=/run/user/1000/bus"

PROJECT_DIR = "/home/hashir/os-kernel-project"
RAW_VIDEO = "/tmp/hashiros_demo_raw.mp4"
TIMELINE_JSON = "/tmp/hashiros_demo_timeline.json"
STAGE_SCRIPT = "/tmp/hashiros_all_scenes.sh"
STAGE_LOG = "/tmp/hashiros_stage_events.log"
KP_WRAPPER = "/tmp/kp_demo_wrapper.py"
KP_TAB_FILE = "/tmp/kp_tab_idx"


def run_cmd(cmd, check=False, capture=False):
    return subprocess.run(
        cmd,
        shell=isinstance(cmd, str),
        env=ENV,
        check=check,
        text=True,
        stdout=subprocess.PIPE if capture else None,
        stderr=subprocess.PIPE if capture else None,
    )


def get_screen_size():
    res = run_cmd("xdpyinfo | grep dimensions", capture=True)
    m = re.search(r"(\d+)x(\d+)\s+pixels", res.stdout or "")
    if not m:
        return 1280, 720
    return (int(m.group(1)) // 2) * 2, (int(m.group(2)) // 2) * 2


def ensure_modules_loaded():
    ls = run_cmd("lsmod", capture=True).stdout or ""
    for mod in ("schedinfo", "memstat", "group_dev"):
        if not re.search(rf"^{mod}\s", ls, re.M):
            run_cmd(f"sudo insmod {PROJECT_DIR}/modules/{mod}/{mod}.ko", check=True)


def write_kp_wrapper():
    code = r'''#!/usr/bin/env python3
import os, sys
sys.path.insert(0, "/home/hashir/os-kernel-project/gui")
from PyQt5.QtWidgets import QApplication
from PyQt5.QtCore import QTimer
import kernelpulse as kp

TAB_FILE = "/tmp/kp_tab_idx"

def main():
    app = QApplication(sys.argv)
    app.setStyleSheet(kp.DARK_QSS)
    win = kp.KernelPulseWindow()
    win.showMaximized()

    last_val = [-1]
    def poll_tab():
        try:
            with open(TAB_FILE, "r") as f:
                val = int(f.read().strip())
            if val != last_val[0] and 0 <= val < win.tabs.count():
                win.tabs.setCurrentIndex(val)
                last_val[0] = val
        except Exception:
            pass

    t = QTimer()
    t.timeout.connect(poll_tab)
    t.start(150)
    sys.exit(app.exec_())

if __name__ == "__main__":
    main()
'''
    with open(KP_WRAPPER, "w", encoding="utf-8", newline="\n") as f:
        f.write(code)
    os.chmod(KP_WRAPPER, 0o755)


def write_terminal_script():
    script = r'''#!/usr/bin/env bash
cd /home/hashir/os-kernel-project
STAGE_LOG="/tmp/hashiros_stage_events.log"
: > "$STAGE_LOG"

emit_stage() {
    python3 -c "import time; print(f'{time.monotonic():.3f}|$1')" >> "$STAGE_LOG"
}

# ---------------- SCENE 1: Boot & Modules (~18s) ----------------
emit_stage "SCENE_1"
clear
printf "\033[1;36m==========================================================================\033[0m\n"
printf "\033[1;33m  HashirOS Custom Linux Kernel Demo | M Hashir Hameed | Roll No: 242729\033[0m\n"
printf "\033[1;36m==========================================================================\033[0m\n\n"
printf "\033[1;32m$ uname -a\033[0m\n"
uname -a
sleep 2
printf "\n\033[1;32m$ cat /proc/cmdline\033[0m\n"
cat /proc/cmdline
sleep 2
printf "\n\033[1;32m$ sudo dmesg | grep -E 'Linux version|HashirOS|G242729'\033[0m\n"
sudo dmesg | grep -E 'Linux version|HashirOS|G242729' | head -n 6
sleep 3
printf "\n\033[1;32m$ lsmod | grep -E '^(schedinfo|memstat|group_dev) '\033[0m\n"
lsmod | grep -E '^(schedinfo|memstat|group_dev) '
sleep 9

# ---------------- SCENE 2: Area 1 Syscalls & Timer (~22s) ----------------
emit_stage "SCENE_2"
clear
printf "\033[1;36m=== AREA 1: CUSTOM SYSTEM CALLS (454, 455, 456) & NANOSECOND TIMER ===\033[0m\n\n"
printf "\033[1;32m$ ./tests/syscall_test\033[0m\n"
./tests/syscall_test
sleep 8
printf "\n\033[1;32m$ ./tests/syscall_timer_test\033[0m\n"
./tests/syscall_timer_test | head -n 18
sleep 11

# ---------------- SCENE 3: Area 2 Scheduler (~24s) ----------------
emit_stage "SCENE_3"
clear
printf "\033[1;36m=== AREA 2: PROCESS SCHEDULER (100ms SCHED_RR & /proc/schedinfo_g242729) ===\033[0m\n\n"
printf "\033[1;32m$ cat /proc/sys/kernel/sched_rr_timeslice_ms\033[0m\n"
cat /proc/sys/kernel/sched_rr_timeslice_ms
sleep 1.5
printf "\n\033[1;32m$ head -n 11 /proc/schedinfo_g242729\033[0m\n"
head -n 11 /proc/schedinfo_g242729
sleep 3.5
printf "\n\033[1;32m$ ./tests/schedtest\033[0m\n"
./tests/schedtest
sleep 8

# ---------------- SCENE 4: Area 3 Memory Management (~23s) ----------------
emit_stage "SCENE_4"
clear
printf "\033[1;36m=== AREA 3: MEMORY MANAGEMENT (/proc/memstat_g242729, 96 MB & ALERTS) ===\033[0m\n\n"
printf "\033[1;32m$ ls -l /proc/memstat_g242729\033[0m\n"
ls -l /proc/memstat_g242729
printf "\n\033[1;32m$ ./tests/memtest | tail -n 16\033[0m\n"
./tests/memtest | tail -n 16
sleep 5
printf "\n\033[1;32m$ sudo dmesg | grep memstat | tail -n 3\033[0m\n"
sudo dmesg | grep memstat | tail -n 3
printf "\n\033[1;32m$ tail -n 5 /proc/kernel_alerts\033[0m\n"
tail -n 5 /proc/kernel_alerts
sleep 10

# ---------------- SCENE 5: Area 4 Device Driver & mmap (~22s) ----------------
emit_stage "SCENE_5"
clear
printf "\033[1;36m=== AREA 4: CHARACTER DEVICE (/dev/group242729), IOCTL & ZERO-COPY MMAP ===\033[0m\n\n"
printf "\033[1;32m$ ./tests/devtest\033[0m\n"
./tests/devtest
sleep 6
printf "\n\033[1;32m$ ./tests/dev_mmap_bench\033[0m\n"
./tests/dev_mmap_bench
sleep 11

emit_stage "TERMINAL_DONE"
'''
    with open(STAGE_SCRIPT, "w", encoding="utf-8", newline="\n") as f:
        f.write(script)
    os.chmod(STAGE_SCRIPT, 0o755)


def main():
    os.chdir(PROJECT_DIR)
    ensure_modules_loaded()
    write_kp_wrapper()
    write_terminal_script()

    run_cmd("pkill -9 xfce4-screensaver 2>/dev/null || true")
    run_cmd("xset s off -dpms s noblank 2>/dev/null || true")
    run_cmd("pkill -f 'kernelpulse.py' 2>/dev/null || true")
    run_cmd("pkill -f 'kp_demo_wrapper.py' 2>/dev/null || true")
    run_cmd("pkill -f 'HashirOS_Video_Demo' 2>/dev/null || true")
    run_cmd("pkill -f 'HashirOS_Live_Demo' 2>/dev/null || true")
    time.sleep(1.0)

    # Start KernelPulse wrapper first so it's warm and sits on Tab 0 behind the terminal
    with open(KP_TAB_FILE, "w") as f:
        f.write("0\n")
    kp_proc = subprocess.Popen(
        ["python3", KP_WRAPPER],
        env=ENV,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        start_new_session=True,
    )
    time.sleep(5.5)

    w, h = get_screen_size()
    print(f"[INFO] Starting synchronized live capture at {w}x{h} (15 fps)...")

    # Launch ONE continuous maximized terminal on top of KernelPulse
    term_proc = subprocess.Popen(
        [
            "xfce4-terminal",
            "--maximize",
            "--hide-menubar",
            "--hide-toolbar",
            "--title=HashirOS_Video_Demo",
            "--font=DejaVu Sans Mono 11",
            "-e",
            STAGE_SCRIPT,
        ],
        env=ENV,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    time.sleep(0.5)
    run_cmd('wmctrl -a "HashirOS_Video_Demo" 2>/dev/null || true')

    # Start ffmpeg capture
    rec = subprocess.Popen(
        [
            "ffmpeg", "-y",
            "-f", "x11grab",
            "-video_size", f"{w}x{h}",
            "-framerate", "15",
            "-i", ":0.0",
            "-c:v", "libx264",
            "-preset", "ultrafast",
            "-crf", "20",
            "-pix_fmt", "yuv420p",
            RAW_VIDEO,
        ],
        env=ENV,
        stdin=subprocess.PIPE,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    t0 = time.monotonic()

    scene_meta = {
        "SCENE_1": (
            "[1/6] KERNEL BOOT, RELEASE & LOADED MODULES",
            "Booted Linux 6.6.164-G242729-HashirOS: verifying uname -a, /proc/cmdline, custom dmesg boot banner, and 3 loaded modules.",
        ),
        "SCENE_2": (
            "[2/6] AREA 1: SYSCALLS (454-456) & NS TIMER",
            "Running sys_get_proc_info, sys_get_group_info (live HZ=250, uptime, module mask 0x7), target PID lookup & ktime timer.",
        ),
        "SCENE_3": (
            "[3/6] AREA 2: SCHEDULER (100ms RR & PROCFS)",
            "Verifying custom 100 ms SCHED_RR quantum, live /proc/schedinfo_g242729 process table, and CFS nice vs SCHED_RR benchmark.",
        ),
        "SCENE_4": (
            "[4/6] AREA 3: MEMORY MANAGEMENT & 96 MB ALERT",
            "Non-root PID tracking on /proc/memstat_g242729 (0666), VSZ/RSS/page faults, 96 MB KERN_WARNING & /proc/kernel_alerts.",
        ),
        "SCENE_5": (
            "[5/6] AREA 4: DEVICE DRIVER & ZERO-COPY MMAP",
            "Testing /dev/group242729 (2 KB buffer), IOCTL clear/count, concurrent mutex writers & zero-copy mmap vs read/write benchmark.",
        ),
    }

    tab_meta = [
        (0, 5.5, "[6/6] KERNELPULSE GUI — Tab 1/7: Overview", "Real-time PyQt5 cockpit showing Syscall 455 telemetry: HashirOS 6.6.164, uptime, CPU, RAM, HZ=250 & Module Mask 0x7."),
        (1, 5.0, "[6/6] KERNELPULSE GUI — Tab 2/7: Live RAM", "Continuously updating Matplotlib graph tracking system memory usage alongside live process VSZ and RSS statistics."),
        (2, 5.0, "[6/6] KERNELPULSE GUI — Tab 3/7: Scheduler", "Live /proc/schedinfo_g242729 table displaying PIDs, scheduling policies, nice values, context switches & 100 ms RR slice."),
        (3, 5.0, "[6/6] KERNELPULSE GUI — Tab 4/7: Alerts", "Live security audit stream from /proc/kernel_alerts showing PID, timestamp, category, configured threshold & action."),
        (4, 5.0, "[6/6] KERNELPULSE GUI — Tab 5/7: Device Driver", "Live /dev/group242729 monitor showing 2048-byte buffer usage, open count, total bytes read/written & blocking read status."),
        (5, 5.5, "[6/6] KERNELPULSE GUI — Tab 6/7: mmap Bench", "Visual throughput and latency comparison chart contrasting traditional read/write syscalls against zero-copy mmap."),
        (6, 5.5, "[6/6] KERNELPULSE GUI — Tab 7/7: System Calls", "Live custom syscalls 454, 455, 456 status & nanosecond execution timings — HashirOS + KernelPulse fully verified!"),
    ]

    timeline = []
    try:
        # Wait for terminal script to finish Scenes 1..5
        while True:
            if os.path.exists(STAGE_LOG):
                with open(STAGE_LOG, "r") as f:
                    content = f.read()
                if "TERMINAL_DONE" in content:
                    break
            time.sleep(0.25)

        # Parse exact terminal scene timestamps relative to t0
        events = []
        with open(STAGE_LOG, "r") as f:
            for line in f:
                line = line.strip()
                if "|" in line:
                    ts_s, name = line.split("|", 1)
                    events.append((max(0.0, float(ts_s) - t0), name))

        for i, (ts, name) in enumerate(events):
            if name in scene_meta:
                title, desc = scene_meta[name]
                t_end = events[i + 1][0] if i + 1 < len(events) else (time.monotonic() - t0)
                timeline.append({"start": round(ts, 2), "end": round(t_end, 2), "title": title, "desc": desc})
                print(f"[SCENE] {ts:6.2f}s -> {t_end:6.2f}s | {title}")

        # Now terminal naturally closed — bring KernelPulse to front & cycle all 7 tabs cleanly!
        run_cmd('wmctrl -a "KernelPulse" 2>/dev/null || true')
        run_cmd('wmctrl -r "KernelPulse" -b add,maximized_vert,maximized_horz 2>/dev/null || true')
        time.sleep(0.3)

        for idx, dur, title, desc in tab_meta:
            with open(KP_TAB_FILE, "w") as f:
                f.write(f"{idx}\n")
            time.sleep(0.25)
            t_start = round(time.monotonic() - t0, 2)
            time.sleep(dur)
            t_end = round(time.monotonic() - t0, 2)
            timeline.append({"start": t_start, "end": t_end, "title": title, "desc": desc})
            print(f"[SCENE] {t_start:6.2f}s -> {t_end:6.2f}s | {title}")

    finally:
        try:
            rec.stdin.write(b"q")
            rec.stdin.flush()
            rec.wait(timeout=15)
        except Exception:
            rec.send_signal(signal.SIGINT)
            rec.wait(timeout=10)

    total_dur = round(time.monotonic() - t0, 2)
    # Fix first scene to start at 0.00 cleanly
    if timeline:
        timeline[0]["start"] = 0.0

    with open(TIMELINE_JSON, "w", encoding="utf-8") as f:
        json.dump({"total_duration": total_dur, "scenes": timeline}, f, indent=2)

    print(f"[INFO] Seamless raw capture complete: {RAW_VIDEO} ({total_dur:.2f}s)")


if __name__ == "__main__":
    main()
