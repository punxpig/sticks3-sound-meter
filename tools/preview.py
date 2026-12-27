"""从固件渲染结果生成屏幕预览。输出 .gif 可查看声波动画。"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
WIDTH, HEIGHT, GAP = 135, 240, 8


def preview(value, out):
    count = 2 if value else 4
    frames = 80 if out.suffix.lower() == ".gif" else 1
    with tempfile.TemporaryDirectory() as tmp:
        binary = Path(tmp) / "preview"
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O2", "-Isrc",
                        "tools/preview.cpp", "src/screen.cpp", "src/wave.cpp", "src/level_meter.cpp",
                        "-o", binary], check=True, cwd=ROOT)
        raw = subprocess.check_output([binary, str(value or 0), str(frames)])
    size = (WIDTH * count + GAP * (count + 1), HEIGHT + 2 * GAP)
    stride = WIDTH * HEIGHT * 3
    if len(raw) != frames * count * stride:
        raise RuntimeError("incomplete frame")
    images = []
    for n in range(frames):
        canvas = Image.new("RGB", size, "#16181c")
        for i in range(count):
            offset = (n * count + i) * stride
            frame = Image.frombytes("RGB", (WIDTH, HEIGHT), raw[offset:offset + stride])
            canvas.paste(frame, (GAP + i * (WIDTH + GAP), GAP))
        if frames == 1:
            canvas.resize((2 * size[0], 2 * size[1]), Image.Resampling.NEAREST).save(out)
            return
        if not images:
            images.append(canvas.quantize(256, dither=Image.Dither.NONE))
        else:
            images.append(canvas.quantize(palette=images[0], dither=Image.Dither.NONE))
    images[0].save(out, save_all=True, append_images=images[1:], duration=50, loop=0)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--db", type=int, help="compare day and night at a fixed reading")
    parser.add_argument("--output", type=Path, default=ROOT / "docs/display.png")
    args = parser.parse_args()
    if args.db is not None and not 1 <= args.db <= 120:
        parser.error("expected 1..120 dB")
    preview(args.db, args.output)
