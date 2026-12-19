"""Run from A1/code. Dependencies: numpy, Pillow, matplotlib (for the plots)."""
from pathlib import Path
from statistics import median
import argparse
import csv
import re
import subprocess
import numpy as np
from PIL import Image

MODES = {"fixed": "Random", "qmc": "Halton", "adaptive": "Adaptive Halton"}
BUDGETS = (16, 64, 256, 512)
WIDTH = 480
HEIGHT = WIDTH * 3 // 5


def render(exe, out, mode, spp, stem):
    cmd = [str(exe), str(out / (stem + ".ppm")), str(WIDTH), str(spp),
           "10", "16", mode, "sampling", "hdr/winter_lake_01.hdr", "19", "1.47", ".15", "1.51"]
    log = subprocess.check_output(cmd, cwd=exe.parent, text=True)
    elapsed = float(re.search(r"TraceSeconds (\S+)", log)[1])
    im = Image.open(out / (stem + ".ppm"))
    if im.size != (WIDTH, HEIGHT):
        raise ValueError(im.size)
    im.save(out / (stem + ".png"))
    print(stem, elapsed, flush=True)
    return np.array(im, dtype=np.float64), elapsed


def run(exe, out):
    out.mkdir(parents=True, exist_ok=True)
    # The legacy stream uses sample IDs starting at 0. Measured passes start
    # at 100000 and pilot passes at 200000. No denoising or film grain.
    ref, _ = render(exe, out, "legacy", 4096, "reference")
    rows = {}
    times = {}
    modes = list(MODES)
    for trial in range(3):
        for spp in BUDGETS:
            for mode in modes[trial:] + modes[:trial]:
                stem = f"{mode}_{spp}"
                im, seconds = render(exe, out, mode, spp, stem)
                times.setdefault(stem, []).append(seconds)
                diff = im - ref
                rmse = float(np.sqrt((diff**2).mean()))
                psnr = float(20 * np.log10(255 / rmse))
                lo = hi = spp
                if mode == "adaptive":
                    counts = np.array(Image.open(out / (stem + ".counts.pgm")))
                    if counts.shape != (HEIGHT, WIDTH) or counts.sum() != WIDTH * HEIGHT * spp:
                        raise ValueError("Invalid sample budget")
                    lo, hi = int(counts.min()), int(counts.max())
                row = [mode, spp, WIDTH*HEIGHT*spp, lo, hi, rmse, psnr]
                if rows.setdefault(stem, row) != row:
                    raise RuntimeError("Nonrepeatable result: " + stem)
        with (out / "metrics.csv").open("w", newline="") as f:
            w = csv.writer(f)
            w.writerow(["mode", "spp", "paths", "min_spp", "max_spp", "rmse_rgb8", "psnr_db",
                        "median_seconds"] + [f"run{i+1}" for i in range(trial+1)])
            for stem, row in rows.items():
                w.writerow(row + [median(times[stem])] + times[stem])


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", type=Path, default=Path("out/build/release/CeladonStudy.exe"))
    ap.add_argument("--out", type=Path, default=Path("out/glass_sampling"))
    args = ap.parse_args()
    run(args.exe.resolve(), args.out.resolve())
