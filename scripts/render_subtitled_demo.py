#!/usr/bin/env python3
"""
Renders the final 1280x720 HD HashirOS Demo MP4 with a dedicated lower-third
explanation bar synced to the exact timestamps recorded during the live demo.
"""

import json
import os
import subprocess
import sys

RAW_VIDEO = "/tmp/hashiros_demo_raw.mp4"
FINAL_VIDEO = "/tmp/HashirOS_G242729_Demo.mp4"
TIMELINE_JSON = "/tmp/hashiros_demo_timeline.json"
FILTER_SCRIPT = "/tmp/hashiros_filter.txt"
FONT_BOLD = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
FONT_REG = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"


def esc(text):
    """Escape characters for ffmpeg drawtext filter."""
    return (
        text.replace("\\", "\\\\")
        .replace(":", "\\:")
        .replace("'", "\\'")
        .replace("%", "\\%")
        .replace(",", "\\,")
    )


def main():
    with open(TIMELINE_JSON, "r", encoding="utf-8") as f:
        data = json.load(f)

    scenes = data["scenes"]
    total = data["total_duration"]
    print(f"[INFO] Rendering {len(scenes)} timed caption segments (total {total:.2f}s)...")

    # Top video region: 1280x628 (clean fit keeping aspect ratio inside 1280x628, centered)
    # Bottom dedicated caption bar: y=628..720 (92px tall, dark navy #0B1220, gold divider at y=628)
    filters = [
        "scale=1280:628:force_original_aspect_ratio=decrease",
        "pad=1280:720:(1280-iw)/2:(628-ih)/2:color=#0B1220",
        "drawbox=x=0:y=628:w=1280:h=92:color=#0B1220@1.0:t=fill",
        "drawbox=x=0:y=628:w=1280:h=3:color=#F59E0B@1.0:t=fill",
        (
            f"drawtext=fontfile={FONT_BOLD}:text='{esc('HashirOS | G=242729 | M Hashir Hameed')}':"
            "fontcolor=#38BDF8:fontsize=14:x=w-tw-18:y=642"
        ),
    ]

    for i, sc in enumerate(scenes):
        t0 = max(0.0, float(sc["start"]))
        # Extend each segment seamlessly to next segment start (or end of video)
        if i + 1 < len(scenes):
            t1 = float(scenes[i + 1]["start"])
        else:
            t1 = total + 5.0

        title = esc(sc["title"])
        desc = esc(sc["desc"])
        en = f"between(t,{t0:.2f},{t1:.2f})"

        filters.append(
            f"drawtext=fontfile={FONT_BOLD}:text='{title}':"
            f"fontcolor=#FBBF24:fontsize=18:x=20:y=640:enable='{en}'"
        )
        filters.append(
            f"drawtext=fontfile={FONT_REG}:text='{desc}':"
            f"fontcolor=#F1F5F9:fontsize=14:x=20:y=674:enable='{en}'"
        )

    filter_graph = ",\n".join(filters)
    with open(FILTER_SCRIPT, "w", encoding="utf-8") as f:
        f.write(filter_graph)

    cmd = [
        "ffmpeg",
        "-y",
        "-i", RAW_VIDEO,
        "-filter_script:v", FILTER_SCRIPT,
        "-t", "178",
        "-c:v", "libx264",
        "-preset", "medium",
        "-crf", "22",
        "-pix_fmt", "yuv420p",
        "-movflags", "+faststart",
        FINAL_VIDEO,
    ]
    subprocess.run(cmd, check=True)

    # Probe resulting duration & size
    probe = subprocess.run(
        [
            "ffprobe",
            "-v", "error",
            "-show_entries", "format=duration,size",
            "-of", "default=noprint_wrappers=1",
            FINAL_VIDEO,
        ],
        capture_output=True,
        text=True,
        check=True,
    )
    print("=== FINAL VIDEO PROBE ===")
    print(probe.stdout.strip())

    # Extract 4 verification frames across terminal scenes & different KernelPulse tabs
    for idx, ts in enumerate(["00:00:10", "00:01:22", "00:02:02", "00:02:24"], start=1):
        subprocess.run(
            ["ffmpeg", "-y", "-ss", ts, "-i", FINAL_VIDEO, "-frames:v", "1", f"/tmp/demo_frame_{idx}.png"],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
    print("[OK] Final subtitled demo video ready:", FINAL_VIDEO)


if __name__ == "__main__":
    main()
