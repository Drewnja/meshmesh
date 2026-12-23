"""PNG, a contact sheet and a GIF of the frames saved by main.cpp: frames.py SHOTS OUTDIR"""
import sys
from pathlib import Path
from PIL import Image

shots, out = Path(sys.argv[1]), Path(sys.argv[2])
for name in ("first", "middle", "last"):
    Image.open(shots / f"{name}.ppm").save(out / f"{name}.png")
times = [int(v) for v in (shots / "times.txt").read_text().split()]
frames = [Image.open(shots / f"frame-{i:03}.ppm") for i in range(len(times))]
# Only the first start-up: the later ones are pixel checks.
count = next((i for i in range(1, len(times)) if times[i] - times[i - 1] > 800), len(times)) - 1
frames, times = frames[:count], times[:count]
picked = [frames[round(i * (count - 1) / 11)] for i in range(12)]
sheet = Image.new("RGB", (4 * 324 + 4, 3 * 244 + 4), (60, 66, 74))
for i, frame in enumerate(picked):
    sheet.paste(frame, (4 + i % 4 * 324, 4 + i // 4 * 244))
sheet.save(out / "sheet.png")
delays = [max(20, b - a) for a, b in zip(times, times[1:])] + [900]
big = [f.resize((640, 480), Image.NEAREST) for f in frames]
big[0].save(out / "splash.gif", save_all=True, append_images=big[1:], duration=delays, loop=0)
print(f"{count} frames in {times[-1] - times[0]} ms")
