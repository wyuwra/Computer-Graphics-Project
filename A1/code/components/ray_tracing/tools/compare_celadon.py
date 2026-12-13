"""Compare binary PPM files produced by CeladonStudy, in 8-bit display space."""
import csv
import math
from pathlib import Path
import sys


def read(path):
    with Path(path).open("rb") as stream:
        if stream.readline().strip() != b"P6":
            raise ValueError(f"Expected P6 PPM: {path}")
        size = tuple(map(int, stream.readline().split()))
        if stream.readline().strip() != b"255":
            raise ValueError("Expected 8-bit channels")
        data = stream.read()
        if len(data) != math.prod(size) * 3:
            raise ValueError(f"Incomplete image: {path}")
        return size, data


if __name__ == "__main__":
    if len(sys.argv) < 3:
        raise SystemExit("Usage: compare_celadon.py reference.ppm candidate.ppm [...]")
    size, ref = read(sys.argv[1])
    writer = csv.writer(sys.stdout, lineterminator="\n")
    writer.writerow(["image", "rmse_rgb8", "mae_rgb8", "psnr_db"])
    for name in sys.argv[2:]:
        shape, values = read(name)
        if shape != size:
            raise ValueError(f"Resolution mismatch: {name}")
        errors = [abs(a-b) for a,b in zip(values, ref)]
        rmse = math.sqrt(sum(d*d for d in errors) / len(errors))
        psnr = 20*math.log10(255/rmse) if rmse else math.inf
        writer.writerow([Path(name).name, f"{rmse:.5f}", f"{sum(errors)/len(errors):.5f}", f"{psnr:.3f}"])
