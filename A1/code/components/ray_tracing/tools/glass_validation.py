"""Run from A1/code after building CeladonStudy (Release)."""
from pathlib import Path
import argparse, csv, re, subprocess
from statistics import mean, median, stdev
import numpy as np
from PIL import Image

EXE = Path("out/build/release/CeladonStudy.exe").resolve()
OUT = Path("out/glass_validation").resolve()
REFERENCE = Path("../report/figures/reference.png").resolve()
MODES = ["fixed", "qmc", "adaptive"]
SEEDS = range(1, 6)
SPP = (16, 48, 56, 64, 80, 96, 256, 512)
TARGET = 4.2


def trace(name, width, spp, mode, *scene):
    path = OUT / (name + ".ppm")
    args = [EXE, path, width, spp, 10, 16, mode, *scene]
    log = subprocess.check_output(list(map(str,args)), cwd=EXE.parent, text=True)
    with Image.open(path) as im:
        assert im.size == (width, width*3//5)
        im.save(path.with_suffix(".png"))
        pixels = np.asarray(im, dtype=float)
    return pixels, log


def optics():
    # Grayscale longitude bands in a Radiance RGBE panorama. All channels
    # are equal so that a colour fringe can only arise in the renderer.
    hdr = OUT / "bands.hdr"
    with hdr.open("wb") as f:
        f.write(b"#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 512 +X 1024\n")
        channel = bytes([192, 240, 192, 5])*8
        row = bytes([2,2,4,0]) + channel*3 + bytes([192,129])*16
        f.write(row*512)
    for n in (1, 1.33, 1.51, 2.42):
        name = f"index_{round(n*100)}"
        trace(name, 800, 24, "qmc", "optics", "hdr/autumn_crossing.hdr", 20, .49, 0, n)
        print(name, flush=True)
    for v in (0, 60, 30, 15):
        name = f"bands_{v}"
        pixels,_ = trace(name, 800, 24, "qmc", "optics", hdr, 11.25, .52, v, 1.51)
        print(name, np.mean(abs(pixels[:,:,0]-pixels[:,:,2])), flush=True)
    measure()


def save_csv(path, rows):
    with path.open("w", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)



def edge_distance(im):
    """Subpixel red/blue offset at the right edge of the middle white band."""
    def crossing(channel):
        p = im[227:241, 440:469, channel].mean(axis=0)
        idx, = np.flatnonzero((p[:-1]>=120) & (p[1:]<120))
        return 440 + idx + (120-p[idx])/(p[idx+1]-p[idx])
    return crossing(0), crossing(2)


def measure():
    rows = []
    for v in (0,60,30,15):
        pixels = np.asarray(Image.open(OUT/f"bands_{v}.png"), dtype=float)
        r,b = edge_distance(pixels)
        if not v:
            assert np.array_equal(pixels[:,:,0], pixels[:,:,2])
        rows.append(dict(abbe=v,red_x=r,blue_x=b,distance=abs(r-b)))
    assert all(x["distance"]<y["distance"] for x,y in zip(rows,rows[1:]))
    save_csv(OUT/"edges.csv",rows)
    print(rows)


def reference():
    # A code-only checkout can generate the same independent legacy reference.
    for path in (REFERENCE, Path("../data/reference.png"), OUT/"reference.png"):
        if path.exists():
            result = np.asarray(Image.open(path), dtype=float)
            if result.shape != (288, 480, 3):
                raise ValueError("Unexpected reference resolution")
            return result
    return trace("reference",480,4096,"legacy","sampling","hdr/winter_lake_01.hdr",
                 19,1.47,.15,1.51)[0]


def detail64():
    """Reproduce the two 64 SPP measurements in Fig. 4.4 without a full sweep."""
    ref = reference()
    roi = np.s_[193:251, 236:332]  # top-left (236, 193), 96 x 58
    rows = []
    for mode in ("qmc", "adaptive"):
        for seed in SEEDS:
            name = f"detail_{mode}_64_s{seed}"
            pixels, _ = trace(name, 480, 64, mode, "sampling", "hdr/winter_lake_01.hdr",
                              19, 1.47, .15, 1.51, seed)
            squared = (pixels - ref)**2
            local_spp = 64.
            if mode == "adaptive":
                with Image.open(OUT / (name + ".counts.pgm")) as image:
                    counts = np.asarray(image)
                assert counts.shape == ref.shape[:2] and counts.sum() == 480*288*64
                local_spp = counts[roi].mean()
            rows.append(dict(mode=mode, seed=seed, rmse=np.sqrt(squared.mean()),
                             local_rmse=np.sqrt(squared[roi].mean()), local_spp=local_spp))
        print(mode, {key: mean(float(r[key]) for r in rows if r["mode"] == mode)
                     for key in ("rmse", "local_rmse", "local_spp")})
    save_csv(OUT / "detail64.csv", rows)


def check_runs():
    ref = reference()
    with (OUT/"runs.csv").open() as f:
        rows = list(csv.DictReader(f))
    assert len(rows)==len(MODES)*len(SEEDS)*len(SPP)
    for r in rows:
        stem = "{mode}_{spp}_s{seed}".format(**r)
        arr = np.asarray(Image.open(OUT/(stem+".png")),dtype=float)
        assert abs(np.sqrt(np.mean((arr-ref)**2))-float(r["rmse"]))<1.e-8
        if r["mode"]=="adaptive":
            counts = np.asarray(Image.open(OUT/(stem+".counts.pgm")))
            assert counts.sum()==480*288*int(r["spp"])
    summary()
    measure()

def sampling():
    ref = reference()
    assert ref.shape == (288,480,3)
    rows = []
    def run(mode, spp, seed):
        name = f"{mode}_{spp}_s{seed}"
        pixels,log = trace(name,480,spp,mode,"sampling","hdr/winter_lake_01.hdr",19,1.47,.15,1.51,seed)
        sec = float(re.search(r"TraceSeconds (\S+)",log)[1])
        if mode=="adaptive":
            counts = np.asarray(Image.open(OUT/(name+".counts.pgm")))
            assert counts.shape == ref.shape[:2] and counts.sum()==480*288*spp
        err = float(np.sqrt(np.mean((pixels-ref)**2)))
        return dict(mode=mode,spp=spp,seed=seed,rmse=err,seconds=sec)
    for mode in MODES:
        run(mode,16,0)
    for spp in SPP:
        for seed in SEEDS:
            i = (seed+spp)%3
            for mode in MODES[i:]+MODES[:i]:
                rows.append(run(mode,spp,seed))
            save_csv(OUT/"runs.csv",rows)
        print("Completed", spp, flush=True)
    summary()


def summary():
    with (OUT/"runs.csv").open() as f:
        rows = list(csv.DictReader(f))
    stats = []
    for spp in SPP:
        for mode in MODES:
            group = [r for r in rows if int(r["spp"])==spp and r["mode"]==mode]
            assert sorted(int(r["seed"]) for r in group)==list(SEEDS)
            errs = [float(r["rmse"]) for r in group]
            times = [float(r["seconds"]) for r in group]
            stats.append(dict(mode=mode,spp=spp,rmse=mean(errs),sd=stdev(errs),seconds=median(times)))
    save_csv(OUT/"summary.csv",stats)
    for mode in MODES:
        print("First budget at target",TARGET,next(r for r in stats if r["mode"]==mode and r["rmse"]<=TARGET))


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    tasks = {"measure": measure, "check": check_runs, "sampling": sampling,
             "optics": optics, "summary": summary, "detail64": detail64}
    ap.add_argument("task", choices=tasks)
    OUT.mkdir(exist_ok=True, parents=True)
    tasks[ap.parse_args().task]()
