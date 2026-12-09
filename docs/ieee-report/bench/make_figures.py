"""Draw the report figures from results.json. Run: python make_figures.py"""
import json
import pathlib

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

HERE = pathlib.Path(__file__).resolve().parent
OUT = HERE.parent / "figures"
OUT.mkdir(exist_ok=True)
data = json.loads((HERE / "results.json").read_text())

BLUE, ORANGE, AQUA, YELLOW = "#257de0", "#f47230", "#00b894", "#f2a600"
INK, MUTED, GRID = "#191919", "#666666", "#e4e4e4"

plt.rcParams.update({
    "font.family": "serif",
    "font.serif": ["Times New Roman", "Times", "DejaVu Serif"],
    "font.size": 8,
    "axes.edgecolor": MUTED,
    "axes.labelcolor": INK,
    "xtick.color": MUTED,
    "ytick.color": MUTED,
    "axes.spines.top": False,
    "axes.spines.right": False,
    "axes.grid": True,
    "grid.color": GRID,
    "grid.linewidth": 0.6,
    "axes.axisbelow": True,
    "legend.frameon": False,
    "pdf.fonttype": 42,
})
WIDTH = 3.45  # IEEE single column, inches


def save(fig, name):
    fig.tight_layout(pad=0.3)
    fig.savefig(OUT / f"{name}.pdf")
    fig.savefig(OUT / f"{name}.png", dpi=300)
    plt.close(fig)


# Fig: latency CDF
fig, ax = plt.subplots(figsize=(WIDTH, 2.2))
series = [
    ("latency_direct_ms", "Direct to backend", BLUE, "-"),
    ("latency_proxy_api_ms", "Through proxy (/api)", ORANGE, "-"),
    ("failover_latency_ms", "Through proxy, one API server down", AQUA, "--"),
]
for key, label, color, style in series:
    values = np.sort(data[key])
    ax.plot(values, np.arange(1, len(values) + 1) / len(values),
            color=color, linestyle=style, linewidth=1.4, label=label)
ax.set_xlim(0, 20)
ax.set_ylim(0, 1.01)
ax.set_xlabel("Response time (ms)")
ax.set_ylabel("Fraction of requests")
ax.legend(loc="lower right", fontsize=7)
save(fig, "latency_cdf")

# Fig: round robin share
counts = data["round_robin_counts"]
fig, ax = plt.subplots(figsize=(WIDTH, 1.6))
names = sorted(counts)
bars = ax.barh(names, [counts[n] for n in names], color=BLUE, height=0.5)
for bar, name in zip(bars, names):
    ax.text(bar.get_width() - 15, bar.get_y() + bar.get_height() / 2,
            f"{counts[name]} ({counts[name] / 10:.0f}%)", va="center", ha="right",
            color="white", fontsize=7)
ax.set_xlim(0, 1000)
ax.set_xlabel("Requests served out of 1000")
ax.grid(axis="y", visible=False)
ax.invert_yaxis()
save(fig, "round_robin")

# Fig: throughput vs concurrency
levels = data["concurrency_levels"]
fig, ax = plt.subplots(figsize=(WIDTH, 2.0))
ax.plot(levels, data["throughput_direct_rps"], marker="o", markersize=4,
        color=BLUE, linewidth=1.4, label="Direct to backend")
ax.plot(levels, data["throughput_proxy_rps"], marker="s", markersize=4,
        color=ORANGE, linewidth=1.4, label="Through proxy")
ax.set_xscale("log", base=2)
ax.set_xticks(levels)
ax.set_xticklabels([str(level) for level in levels])
ax.set_ylim(0, 1100)
ax.set_xlabel("Concurrent clients")
ax.set_ylabel("Requests per second")
ax.legend(loc="upper right", fontsize=7)
save(fig, "throughput")

# Fig: code size and tests per module (two separate panels, one axis each)
modules = ["backend", "scheduling", "http", "routing", "network", "proxy"]
lines = [58, 43, 52, 39, 123, 120]
tests = [7, 5, 4, 4, 4, 7]  # proxy = 7 live integration cases
fig, (left, right) = plt.subplots(1, 2, figsize=(WIDTH, 1.9), sharey=True)
y = np.arange(len(modules))
left.barh(y, lines, color=BLUE, height=0.55)
left.set_yticks(y)
left.set_yticklabels(modules)
left.invert_yaxis()
left.set_xlabel("Non-blank lines")
left.grid(axis="y", visible=False)
right.barh(y, tests, color=AQUA, height=0.55)
right.set_xlabel("Test cases")
right.set_xticks([0, 2, 4, 6, 8])
right.grid(axis="y", visible=False)
save(fig, "modules")

print("figures written to", OUT)
