import sys
import pandas as pd
import matplotlib.pyplot as plt

def plot_sweep(csv_path: str, out_prefix: str = "results/pagelab"):
    df = pd.read_csv(csv_path)

    plt.figure(figsize=(9, 5))
    for policy, grp in df.groupby("policy"):
        grp = grp.sort_values("frames")
        plt.plot(grp["frames"], grp["page_faults"], marker="o", label=policy)
    plt.title("Page Faults vs. Physical Frame Count")
    plt.xlabel("Number of Physical Frames")
    plt.ylabel("Total Page Faults")
    plt.grid(True, linestyle="--", alpha=0.5)
    plt.legend()
    plt.tight_layout()
    plt.savefig(f"{out_prefix}_faults_vs_frames.png", dpi=150)
    plt.close()

    plt.figure(figsize=(9, 5))
    for policy, grp in df.groupby("policy"):
        grp = grp.sort_values("frames")
        plt.plot(grp["frames"], grp["eat_ns"] / 1e6, marker="s", label=policy)
    plt.title("Effective Access Time (ms) vs. Physical Frames (Thrashing Curve)")
    plt.xlabel("Number of Physical Frames")
    plt.ylabel("Effective Access Time (ms)")
    plt.grid(True, linestyle="--", alpha=0.5)
    plt.legend()
    plt.tight_layout()
    plt.savefig(f"{out_prefix}_eat_thrashing.png", dpi=150)
    plt.close()

    print(f"Saved plots to {out_prefix}_faults_vs_frames.png and {out_prefix}_eat_thrashing.png")

if __name__ == "__main__":
    csv_file = sys.argv[1] if len(sys.argv) > 1 else "results/sweep.csv"
    plot_sweep(csv_file)