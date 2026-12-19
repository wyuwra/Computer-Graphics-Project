"""Generate plots and an offline viewer for glass_benchmark.py."""
import csv
import json
from pathlib import Path
import sys
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.ticker import ScalarFormatter
from matplotlib.colors import LinearSegmentedColormap
from PIL import Image
import numpy as np
from glass_benchmark import MODES, BUDGETS


def draw(out):
    with (out/"metrics.csv").open() as f:
        rows = list(csv.DictReader(f))
    if len(rows)!=12 or "run3" not in rows[0]:
        raise ValueError("Wait for all three measurement rounds")
    plt.rcParams.update({"font.size":10, "text.color":"#1c3248", "axes.labelcolor":"#1c3248",
                         "axes.spines.top":False, "axes.spines.right":False,
                         "axes.edgecolor":"#bac7ce", "axes.titleweight":"bold"})
    fig, axes = plt.subplots(1,2,figsize=(11,4.6))
    for (mode,label), color, mark in zip(MODES.items(), ["#b45a30","#197bab","#00947c"],"os^"):
        subset = [r for r in rows if r["mode"]==mode]
        for ax, x, y in zip(axes, ["spp","median_seconds"], ["rmse_rgb8","psnr_db"]):
            ax.plot([float(r[x]) for r in subset], [float(r[y]) for r in subset],
                    color=color, marker=mark, lw=2, markersize=6, label=label)
    for ax in axes:
        ax.grid(axis="y", color="#dae2e7", alpha=.8)
        ax.set_axisbelow(True)
        ax.margins(x=.08,y=.12)
    axes[0].set(xlabel="Mean samples per pixel", ylabel="RMSE (8-bit RGB)", xscale="log")
    axes[0].set_xticks(BUDGETS, labels=list(map(str,BUDGETS)))
    axes[0].minorticks_off()
    axes[1].set(xlabel="Median trace time (s)", ylabel="PSNR (dB)", xscale="log")
    axes[1].set_xticks(sorted(set(float(f'{float(r["median_seconds"]):.1g}') for r in rows if r['mode']=='fixed')))
    axes[1].xaxis.set_major_formatter(ScalarFormatter())
    axes[1].minorticks_off()
    fig.legend(*axes[0].get_legend_handles_labels(),loc="upper center",ncol=3,frameon=False)
    fig.tight_layout(rect=(0,0,1,.90),w_pad=3)
    fig.savefig(out/"curves.png",dpi=200)
    fig.savefig(out/"curves.pdf")
    plt.close(fig)
    fig, axes = plt.subplots(3,4,figsize=(14,7.2),layout="constrained")
    for i,(mode,label) in enumerate(MODES.items()):
        for j,spp in enumerate(BUDGETS):
            ax=axes[i,j]
            ax.imshow(np.asarray(Image.open(out/f"{mode}_{spp}.png")),interpolation="nearest")
            ax.set(xticks=[],yticks=[])
            if j==0: ax.set_ylabel(label,weight="bold",labelpad=9)
            if i==0: ax.set_title(f"{spp} SPP",pad=8)
            for spine in ax.spines.values(): spine.set_visible(False)
    fig.savefig(out/"matrix.png",dpi=155)
    plt.close(fig)
    ramp=LinearSegmentedColormap.from_list("heat",["#18326a","#3388b1","#f9dc78","#f4973f","#b51d2d"])
    for spp in BUDGETS:
        f=out/f"adaptive_{spp}.counts.pgm"
        counts=np.array(Image.open(f))
        fig, ax=plt.subplots(figsize=(7.3,4),layout="constrained")
        hm=ax.imshow(counts,interpolation="nearest",cmap=ramp)
        ax.axis("off")
        cb=fig.colorbar(hm,ax=ax,shrink=.93,aspect=22,pad=.03)
        cb.set_label("Samples per pixel (including pilot)")
        fig.savefig(out/f"heat_{spp}.png",dpi=150)
        plt.close(fig)
    template=Path(__file__).with_name("glass_view.html").read_text(encoding="utf-8-sig")
    (out/"index.html").write_text(template.replace("/*DATA*/",json.dumps(rows)),encoding="utf-8")


if __name__=="__main__":
    draw(Path(sys.argv[1] if len(sys.argv)>1 else "out/glass_sampling"))
