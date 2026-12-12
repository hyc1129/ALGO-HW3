#!/usr/bin/env python3
"""
Generate HW3 report figures from data/results.csv using only stdlib csv + matplotlib.

Usage:
    python scripts/plot_results.py data/results.csv plots
"""

import csv
import math
import os
import sys
from collections import defaultdict

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt


def load_rows(csv_path):
    rows = []
    with open(csv_path, newline="", encoding="utf-8") as f:
        for r in csv.DictReader(f):
            rows.append({
                "exp_name": r["exp_name"],
                "n": int(r["n"]),
                "k": int(r["k"]),
                "pq": r["pq"],
                "graph": r["graph"],
                "metric": r["metric"],
                "mean_value": float(r["mean_value"]),
                "trials": int(r["trials"]),
                "seed_start": int(r["seed_start"]),
                "checksum": int(r["checksum"]),
                "stop_reason": r["stop_reason"],
            })
    return rows


def save_fig(out_dir, name):
    path = os.path.join(out_dir, name)
    plt.tight_layout()
    plt.savefig(path, dpi=180)
    plt.close()
    print(f"[PLOT] Saved {path}")


def plot_exp1_sparse(rows, out_dir):
    sub = [r for r in rows if r["exp_name"] == "exp1_sparse_k5" and r["metric"] == "dijkstra_ms" and r["trials"] > 0]
    if sub:
        series = defaultdict(list)
        for r in sub:
            series[f"{r['graph']}+{r['pq']}"].append((r["n"], r["mean_value"]))

        plt.figure(figsize=(8, 5))
        for label, pts in sorted(series.items()):
            pts.sort()
            xs, ys = zip(*pts)
            plt.loglog(xs, ys, marker="o", label=label)
        plt.xlabel("Number of vertices n (log scale)")
        plt.ylabel("Dijkstra time (ms, log scale)")
        plt.title("Exp 1: Sparse Graph Scaling (k = 5) — All 6 Combinations")
        plt.grid(True, which="both", linestyle="--", alpha=0.4)
        plt.legend()
        save_fig(out_dir, "exp1_sparse_dijkstra_loglog.png")

    bsub = [r for r in rows if r["exp_name"] == "exp1_sparse_k5" and r["metric"] == "build_ms" and r["trials"] > 0]
    if bsub:
        series = defaultdict(list)
        for r in bsub:
            series[f"Build{r['graph']}"].append((r["n"], r["mean_value"]))
        plt.figure(figsize=(8, 5))
        for label, pts in sorted(series.items()):
            pts.sort()
            xs, ys = zip(*pts)
            plt.loglog(xs, ys, marker="s", label=label)
        plt.xlabel("Number of vertices n (log scale)")
        plt.ylabel("Graph build time (ms, log scale)")
        plt.title("Exp 1: BuildList vs. BuildHash on Sparse Graphs (k = 5)")
        plt.grid(True, which="both", linestyle="--", alpha=0.4)
        plt.legend()
        save_fig(out_dir, "exp1_sparse_build_loglog.png")


def plot_exp2_density(rows, out_dir):
    density_exps = sorted({r["exp_name"] for r in rows if r["exp_name"].startswith("exp2_density_")})
    for exp_name in density_exps:
        sub = [r for r in rows if r["exp_name"] == exp_name and r["metric"] == "dijkstra_ms" and r["trials"] > 0]
        if not sub:
            continue
        n_val = sub[0]["n"]
        series = defaultdict(list)
        for r in sub:
            if r["graph"] == "List":
                series[f"List+{r['pq']}"].append((r["k"], r["mean_value"]))
        if series:
            plt.figure(figsize=(8, 5))
            for label, pts in sorted(series.items()):
                pts.sort()
                xs, ys = zip(*pts)
                plt.semilogx(xs, ys, marker="o", label=label)
            plt.xlabel("Out-degree k (log scale)")
            plt.ylabel("Dijkstra time (ms)")
            plt.title(f"Exp 2: Density Sweep at n = {n_val} (List Representation)")
            plt.grid(True, which="both", linestyle="--", alpha=0.4)
            plt.legend()
            save_fig(out_dir, f"{exp_name}_list.png")

    # Q2(c): DecreaseKey / m ratio across density sweeps
    rsub = [r for r in rows if r["exp_name"].startswith("exp2_density_")
            and r["graph"] == "List" and r["metric"] == "decrease_key_ratio" and r["trials"] > 0]
    if rsub:
        series = defaultdict(list)
        for r in rsub:
            series[f"n = {r['n']}"].append((r["k"], r["mean_value"]))
        plt.figure(figsize=(8, 5))
        for label, pts in sorted(series.items()):
            pts.sort()
            xs, ys = zip(*pts)
            plt.loglog(xs, ys, marker="o", label=label)
        plt.xlabel("Out-degree k (log scale)")
        plt.ylabel("DecreaseKey count / m (log scale)")
        plt.title("Exp 2 (Q2c): Fraction of Edges Triggering DecreaseKey vs. Degree k")
        plt.grid(True, which="both", linestyle="--", alpha=0.4)
        plt.legend()
        save_fig(out_dir, "exp2_decrease_key_ratio.png")


def plot_exp3_breakdown(rows, out_dir):
    sub = [r for r in rows if r["exp_name"] == "exp3_breakdown"]
    if not sub:
        return
    cases = sorted({(r["n"], r["k"]) for r in sub})
    labels, uninst, batch_tot, ins_ms = [], [], [], []
    by_key = {(r["n"], r["k"], r["pq"], r["metric"]): r["mean_value"] for r in sub}
    for n, k in cases:
        for pq in ("BHA", "BHT", "LIN"):
            if (n, k, pq, "dijkstra_uninst_ms") in by_key:
                labels.append(f"{pq}\n(n={n},k={k})")
                uninst.append(by_key[(n, k, pq, "dijkstra_uninst_ms")])
                batch_tot.append(by_key.get((n, k, pq, "dijkstra_batch_total_ms"), 0.0))
                ins_ms.append(by_key.get((n, k, pq, "insert_batch_ms"), 0.0))
    if not labels:
        return
    x = list(range(len(labels)))
    w = 0.26
    plt.figure(figsize=(max(8, len(labels) * 1.4), 5))
    plt.bar([i - w for i in x], uninst, width=w, label="Uninstrumented Total")
    plt.bar(x, batch_tot, width=w, label="Batch-Timed Total")
    plt.bar([i + w for i in x], ins_ms, width=w, label="Insert Batch Only")
    plt.xticks(x, labels)
    plt.ylabel("Time (ms)")
    plt.title("Exp 3 (Q2d): Batch-Insert Time & Instrumentation Overhead Check")
    plt.grid(True, axis="y", linestyle="--", alpha=0.4)
    plt.legend()
    save_fig(out_dir, "exp3_insert_breakdown.png")


def plot_exp4_ablation(rows, out_dir):
    sub = [r for r in rows if r["exp_name"] == "exp4_ablation" and r["metric"] == "dijkstra_ms"]
    if not sub:
        return
    cases = sorted({(r["n"], r["k"]) for r in sub})
    order = ["BHA", "BHA_Padded", "BHT_Pool", "BHT_AuxArray", "BHT"]
    by_key = {(r["n"], r["k"], r["pq"]): r["mean_value"] for r in sub}

    fig, axes = plt.subplots(1, len(cases), figsize=(5.5 * len(cases), 4.5), squeeze=False)
    for idx, (n, k) in enumerate(cases):
        ax = axes[0][idx]
        vals = [by_key.get((n, k, p), 0.0) for p in order]
        base = vals[0] if vals[0] > 0 else 1.0
        ratios = [v / base for v in vals]
        bars = ax.bar(order, ratios)
        for bar, r in zip(bars, ratios):
            ax.text(bar.get_x() + bar.get_width() / 2, bar.get_height(),
                    f"{r:.2f}x", ha="center", va="bottom", fontsize=9)
        ax.set_title(f"n={n}, k={k}")
        ax.set_ylabel("Slowdown vs. BHA (x)")
        ax.tick_params(axis="x", rotation=20)
        ax.grid(True, axis="y", linestyle="--", alpha=0.4)
    fig.suptitle("Exp 4 (Q3b): 3-Factor Ablation of BHT vs. BHA")
    save_fig(out_dir, "exp4_bht_ablation.png")


def plot_exp5_weight(rows, out_dir):
    sub = [r for r in rows if r["exp_name"] == "exp5_weight_query" and r["metric"] == "weight_query_ns"]
    if not sub:
        return
    series = defaultdict(list)
    for r in sub:
        series[f"Weight{r['graph']}"].append((r["k"], r["mean_value"]))
    plt.figure(figsize=(8, 5))
    for label, pts in sorted(series.items()):
        pts.sort()
        xs, ys = zip(*pts)
        plt.loglog(xs, ys, marker="o", label=label)
    plt.xlabel("Out-degree k (log scale)")
    plt.ylabel("Average query time (ns/query, log scale)")
    plt.title(f"Exp 5 (Q4e): WeightList vs. WeightHash Query Time (n = {sub[0]['n']})")
    plt.grid(True, which="both", linestyle="--", alpha=0.4)
    plt.legend()
    save_fig(out_dir, "exp5_weight_query.png")


def plot_exp_mem(rows, out_dir):
    sub = [r for r in rows if r["exp_name"] == "exp_mem" and r["metric"] == "bytes_per_edge" and r["trials"] > 0]
    if not sub:
        return
    cases = sorted({(r["n"], r["k"]) for r in sub})
    by_key = {(r["n"], r["k"], r["graph"]): r["mean_value"] for r in sub}
    labels = [f"n={n}\nk={k}" for n, k in cases]
    list_vals = [by_key.get((n, k, "List"), 0.0) for n, k in cases]
    hash_vals = [by_key.get((n, k, "Hash"), 0.0) for n, k in cases]

    x = list(range(len(labels)))
    w = 0.35
    plt.figure(figsize=(max(8, len(labels) * 1.1), 5))
    plt.bar([i - w / 2 for i in x], list_vals, width=w, label="List (bytes/edge)")
    plt.bar([i + w / 2 for i in x], hash_vals, width=w, label="Hash (bytes/edge)")
    plt.xticks(x, labels)
    plt.ylabel("Graph memory per edge (bytes/edge)")
    plt.title("Exp Mem (Q4d): Isolated Graph Memory Footprint per Edge")
    plt.grid(True, axis="y", linestyle="--", alpha=0.4)
    plt.legend()
    save_fig(out_dir, "exp_mem_bytes_per_edge.png")


def plot_q5_selection_chart(rows, out_dir):
    # Aggregate all measured (n, k) timing points from exp1 & exp2 to map the fastest combination
    grouped = defaultdict(list)
    for r in rows:
        if r["metric"] == "dijkstra_ms" and r["trials"] > 0 and (
            r["exp_name"].startswith("exp1_") or r["exp_name"].startswith("exp2_")
        ):
            grouped[(r["n"], r["k"])].append((r["mean_value"], f"{r['graph']}+{r['pq']}"))
    if not grouped:
        return

    winners = defaultdict(list)
    for (n, k), cands in grouped.items():
        best_ms, best_combo = min(cands)
        density = k / max(1, n - 1)
        winners[best_combo].append((n, density))

    plt.figure(figsize=(8.5, 5.5))
    markers = {"List+BHA": "o", "List+LIN": "s", "List+BHT": "^",
               "Hash+BHA": "D", "Hash+LIN": "v", "Hash+BHT": "P"}
    for combo, pts in sorted(winners.items()):
        xs, ys = zip(*pts)
        plt.loglog(xs, ys, linestyle="None", marker=markers.get(combo, "o"),
                   markersize=9, label=f"Fastest: {combo}")

    # Highlight Q5 target scenarios
    plt.scatter([1_000_000], [3 / 999_999], marker="*", s=240, color="red", zorder=5,
                label="Q5 City Road (n=10^6, k=3)")
    plt.scatter([2000], [1.0], marker="*", s=240, color="gold", edgecolors="black", zorder=5,
                label="Q5 Airline Net (n=2000, complete)")

    plt.xlabel("Number of vertices n (log scale)")
    plt.ylabel("Edge density k / (n - 1) (log scale)")
    plt.title("Q5: Fastest (Graph + PQ) Combination Across (n, Density)")
    plt.grid(True, which="both", linestyle="--", alpha=0.4)
    plt.legend(loc="best")
    save_fig(out_dir, "q5_selection_chart.png")


def plot_exp6_adversarial(rows, out_dir):
    comp = [r for r in rows if r["exp_name"] == "exp6_adv_complete" and r["metric"] == "dijkstra_ms"]
    dens = [r for r in rows if r["exp_name"] == "exp6_adv_density" and r["metric"] == "dijkstra_ms"]
    if not comp and not dens:
        return

    fig, axes = plt.subplots(1, 2, figsize=(12, 4.8))
    if comp:
        series = defaultdict(list)
        for r in comp:
            series[r["pq"]].append((r["n"], r["mean_value"]))
        for label, pts in sorted(series.items()):
            pts.sort()
            xs, ys = zip(*pts)
            axes[0].plot(xs, ys, marker="o", label=label)
        axes[0].set_xlabel("Vertices n (complete DAG, 100% DecreaseKey)")
        axes[0].set_ylabel("Dijkstra time (ms)")
        axes[0].set_title("Q6: Adversarial Complete DAG (DecreaseKey = m)")
        axes[0].grid(True, linestyle="--", alpha=0.4)
        axes[0].legend()

    if dens:
        n_val = dens[0]["n"]
        series = defaultdict(list)
        for r in dens:
            series[r["pq"]].append((r["k"], r["mean_value"]))
        for label, pts in sorted(series.items()):
            pts.sort()
            xs, ys = zip(*pts)
            axes[1].semilogx(xs, ys, marker="o", label=label)
        axes[1].set_xlabel("Max out-degree k (log scale)")
        axes[1].set_ylabel("Dijkstra time (ms)")
        axes[1].set_title(f"Q6: Adversarial Density Sweep (n = {n_val}, 100% DecreaseKey)")
        axes[1].grid(True, which="both", linestyle="--", alpha=0.4)
        axes[1].legend()

    save_fig(out_dir, "exp6_adversarial_deckey.png")


def main():
    if len(sys.argv) < 2:
        print("Usage: python scripts/plot_results.py <results.csv> [output_dir]")
        sys.exit(1)
    csv_path = sys.argv[1]
    out_dir = sys.argv[2] if len(sys.argv) >= 3 else "plots"
    os.makedirs(out_dir, exist_ok=True)

    rows = load_rows(csv_path)
    if not rows:
        print(f"No rows found in {csv_path}")
        sys.exit(1)

    plot_exp1_sparse(rows, out_dir)
    plot_exp2_density(rows, out_dir)
    plot_exp3_breakdown(rows, out_dir)
    plot_exp4_ablation(rows, out_dir)
    plot_exp5_weight(rows, out_dir)
    plot_exp_mem(rows, out_dir)
    plot_q5_selection_chart(rows, out_dir)
    plot_exp6_adversarial(rows, out_dir)


if __name__ == "__main__":
    main()
