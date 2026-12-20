#!/usr/bin/env python3
"""GIFs and contact sheets of the interface motions recorded by the preview.

  MM_MOTION=DIR tools/ui_preview/build.sh m9 OUT     # frames: DIR/<name>-NN.ppm, DIR/<name>.txt (ms per frame)
  python3 tools/ui_preview/motion_gif.py DIR [SCALE]

Writes DIR/<name>.gif (frame times as the device would show them: the SPI time of each frame, see
tools/ui_preview/scenario_motion.inc) and DIR/<name>-sheet.png (every frame side by side). Needs Pillow.
"""
import pathlib
import sys

from PIL import Image


def main():
    root = pathlib.Path(sys.argv[1])
    scale = int(sys.argv[2]) if len(sys.argv) > 2 else 2
    for manifest in sorted(root.glob("*.txt")):
        name = manifest.stem
        times = [int(v) for v in manifest.read_text().split()]
        frames = [Image.open(root / f"{name}-{i + 1:02d}.ppm").convert("RGB") for i in range(len(times))]
        if not frames:
            continue
        # The screen before the key: the first frame held a moment, the last one held longer.
        big = [f.resize((f.width * scale, f.height * scale), Image.NEAREST) for f in frames]
        durations = [400] + times[1:] + [900] if len(big) > 1 else [900]
        big = [big[0]] + big[1:] + [big[-1]] if len(big) > 1 else big
        big[0].save(root / f"{name}.gif", save_all=True, append_images=big[1:], duration=durations[: len(big)], loop=0, disposal=1)
        cols = min(len(frames), 6)
        rows = (len(frames) + cols - 1) // cols
        sheet = Image.new("RGB", (cols * 322, rows * 242), (40, 40, 40))
        for i, f in enumerate(frames):
            sheet.paste(f, ((i % cols) * 322 + 1, (i // cols) * 242 + 1))
        sheet.save(root / f"{name}-sheet.png")
        print(f"{name}: {len(frames)} frames, {sum(times)} ms")


if __name__ == "__main__":
    main()
