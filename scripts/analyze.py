#!/usr/bin/env python3
"""Turn the benchmark CSVs in results/ into results/summary.md and the figures in docs/."""
import os

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import pandas as pd

R, D = "results", "docs"
os.makedirs(D, exist_ok=True)
NAMES = {"avl": "AVL tree", "hash_chained": "hash map (chaining)", "trie": "trie",
         "std_map": "std::map (red-black)", "std_unordered_map": "std::unordered_map"}
ALGOS = {"naive": "naive", "rabin_karp": "Rabin-Karp", "kmp": "KMP", "z": "Z-algorithm",
         "std_find": "std::string_view::find", "std_bmh": "std Boyer-Moore-Horspool"}
COLORS = {"avl": "#2563EB", "hash_chained": "#DC2626", "trie": "#059669", "std_map": "#93C5FD",
          "std_unordered_map": "#FCA5A5", "naive": "#6B7280", "rabin_karp": "#D97706", "kmp": "#2563EB",
          "z": "#059669", "std_find": "#A78BFA", "std_bmh": "#DB2777"}


def summary():
    d = pd.read_csv(f"{R}/dict_bench.csv")
    st = pd.read_csv(f"{R}/structure_stats.csv")
    stat = {(r.structure, r.stat): r.value for r in st.itertuples()}
    m = pd.read_csv(f"{R}/match_bench.csv")
    adv = pd.read_csv(f"{R}/match_adversarial.csv")
    rk = pd.read_csv(f"{R}/rk_modulus.csv")
    n_text = 5121396
    L = ["# Benchmark summary", "",
         f"Corpus: 41 works, {n_text:,} bytes, {int(stat[('corpus', 'tokens')]):,} tokens, "
         f"{int(stat[('corpus', 'distinct_words')]):,} distinct words. Median of 5 runs; single thread.", "",
         "## Dictionaries (build = insert or increment every token; hit = look up every token; "
         "miss = 25,927 absent words; prefix = all 676 two-letter prefixes)", "",
         "| structure | build (ms) | hit (ns/lookup) | miss (ns/lookup) | 676 prefix queries (ms) | heap (MB) |",
         "|---|---:|---:|---:|---:|---:|"]
    for r in d.itertuples():
        L.append(f"| {NAMES[r.structure]} | {r.build_ms:.1f} | {r.hit_ns:.1f} | {r.miss_ns:.1f} | "
                 f"{r.prefix_676_ms:.2f} | {r.heap_bytes / 1048576:.2f} |")
    L += ["", "Structure statistics:", "",
          f"* AVL height {int(stat[('avl', 'height')])} for 25,927 keys (bound 1.44 log2 n = 21.1); "
          f"{stat[('avl', 'mean_comparisons_per_hit')]:.1f} string comparisons per successful lookup; "
          f"{int(stat[('avl', 'rotations')]):,} rotations while building.",
          f"* Same words inserted in sorted order: AVL height {int(stat[('avl', 'height_sorted_insert')])}, "
          f"plain BST height {int(stat[('plain_bst', 'height_sorted')]):,} (a linked list). Plain BST in "
          f"first-seen order: {int(stat[('plain_bst', 'height_corpus_order')])}; shuffled: "
          f"{int(stat[('plain_bst', 'height_shuffled')])}.",
          f"* Hash map: {int(stat[('hash_chained', 'buckets')]):,} buckets, load factor "
          f"{stat[('hash_chained', 'load_factor')]:.2f}, longest chain {int(stat[('hash_chained', 'max_chain')])}, "
          f"{stat[('hash_chained', 'mean_probes_per_hit')]:.2f} nodes inspected per successful lookup, "
          f"{int(stat[('hash_chained', 'rehashes')])} doublings.",
          f"* Trie: {int(stat[('trie', 'nodes')]):,} nodes x 112 bytes; mean token length "
          f"{stat[('trie', 'mean_token_length')]:.2f} characters (so a hit follows about 4 links).", ""]
    L += ["## Pattern matching on the full text (5.1 MB)", "",
          "Median over 10 random patterns per length, best of 3 runs. Comparisons are per text character.", "",
          "| m | " + " | ".join(ALGOS[a] + " ms" for a in ALGOS) + " | naive cmp/char | KMP cmp/char |",
          "|---:|" + "---:|" * (len(ALGOS) + 2)]
    for mm, g in m.groupby("m"):
        med = g.groupby("algo").ms.median()
        cpc = g.groupby("algo").comparisons.median() / n_text
        L.append(f"| {mm} | " + " | ".join(f"{med[a]:.2f}" for a in ALGOS) +
                 f" | {cpc['naive']:.3f} | {cpc['kmp']:.3f} |")
    L += ["", "## Adversarial input: text a^1,000,000, pattern a^(m-1)b", "",
          "| m | " + " | ".join(ALGOS[a] + " ms" for a in ALGOS) + " | naive comparisons | KMP comparisons |",
          "|---:|" + "---:|" * (len(ALGOS) + 2)]
    plain = adv[~adv.algo.str.startswith("allmatch")]
    for mm, g in plain.groupby("m"):
        g = g.set_index("algo")
        L.append(f"| {mm} | " + " | ".join(f"{g.ms[a]:.2f}" for a in ALGOS) +
                 f" | {int(g.comparisons['naive']):,} | {int(g.comparisons['kmp']):,} |")
    allm = adv[adv.algo.str.startswith("allmatch")].copy()
    allm["algo"] = allm.algo.str.replace("allmatch_", "")
    L += ["", "Every window matches (text a^1,000,000, pattern a^m):", "",
          "| m | " + " | ".join(ALGOS[a] + " ms" for a in ALGOS) + " |", "|---:|" + "---:|" * len(ALGOS)]
    for mm, g in allm.groupby("m"):
        g = g.set_index("algo")
        L.append(f"| {mm} | " + " | ".join(f"{g.ms[a]:.2f}" for a in ALGOS) + " |")
    L += ["", "## Rabin-Karp modulus (base 256, 10 patterns of length 8)", "",
          "| modulus q | hash hits | spurious hits | true matches | expected spurious ~ 10 n / q |",
          "|---:|---:|---:|---:|---:|"]
    for r in rk.itertuples():
        L.append(f"| {r.modulus:,} | {r.hash_hits:,} | {r.spurious:,} | {r.true_matches:,} | "
                 f"{10 * n_text / r.modulus:,.1f} |")
    open(f"{R}/summary.md", "w").write("\n".join(L) + "\n")
    print("\n".join(L))


def plot_dicts():
    d = pd.read_csv(f"{R}/dict_bench.csv").set_index("structure")
    fig, axes = plt.subplots(1, 4, figsize=(15, 3.6))
    cols = [("hit_ns", "lookup, word present (ns)"), ("miss_ns", "lookup, word absent (ns)"),
            ("build_ms", "build from 932,681 tokens (ms)"), ("heap_bytes", "heap memory (MB)")]
    for ax, (c, title) in zip(axes, cols):
        vals = d[c] / (1048576 if c == "heap_bytes" else 1)
        ax.barh([NAMES[i] for i in d.index], vals, color=[COLORS[i] for i in d.index])
        ax.set_title(title, fontsize=10)
        ax.invert_yaxis()
        ax.grid(axis="x", alpha=0.3)
        if ax is not axes[0]:
            ax.set_yticklabels([])
    fig.tight_layout()
    fig.savefig(f"{D}/dictionaries.png", dpi=150)

    s = pd.read_csv(f"{R}/dict_scaling.csv")
    fig, ax = plt.subplots(figsize=(6, 4))
    for c, k in (("avl_ns", "avl"), ("hash_ns", "hash_chained"), ("trie_ns", "trie")):
        ax.plot(s.n, s[c], "o-", color=COLORS[k], label=NAMES[k])
    ax.set_xscale("log")
    ax.set_xlabel("distinct words stored (log scale)")
    ax.set_ylabel("ns per successful lookup")
    ax.set_title("Lookup cost as the dictionary grows")
    ax.grid(alpha=0.3)
    ax.legend()
    fig.tight_layout()
    fig.savefig(f"{D}/dictionary_scaling.png", dpi=150)


def plot_matching():
    m = pd.read_csv(f"{R}/match_bench.csv")
    adv = pd.read_csv(f"{R}/match_adversarial.csv")
    adv = adv[~adv.algo.str.startswith("allmatch")]
    fig, axes = plt.subplots(1, 2, figsize=(12, 4.2))
    for a in ALGOS:
        g = m[m.algo == a].groupby("m").ms.median()
        axes[0].plot(g.index, g.values, "o-", color=COLORS[a], label=ALGOS[a])
        h = adv[adv.algo == a]
        axes[1].plot(h.m, h.ms, "o-", color=COLORS[a], label=ALGOS[a])
    axes[0].set_title("Shakespeare text (5.1 MB), random patterns")
    axes[1].set_title("Adversarial: text a^1,000,000, pattern a^(m-1)b")
    for ax in axes:
        ax.set_xscale("log", base=2)
        ax.set_xlabel("pattern length m")
        ax.set_ylabel("time (ms)")
        ax.grid(alpha=0.3)
    axes[1].set_yscale("log")
    axes[0].legend(fontsize=8)
    fig.tight_layout()
    fig.savefig(f"{D}/matching.png", dpi=150)


if __name__ == "__main__":
    summary()
    plot_dicts()
    plot_matching()
