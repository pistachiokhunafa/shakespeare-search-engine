<div align="center">

# 📜 shakespeare-search-engine

**A search engine for the complete works of Shakespeare, built from scratch in C++ to put AVL trees, hash maps, tries, Rabin-Karp, KMP and the Z-algorithm head to head on real text.**

[![CI](https://github.com/pistachiokhunafa/shakespeare-search-engine/actions/workflows/ci.yml/badge.svg)](https://github.com/pistachiokhunafa/shakespeare-search-engine/actions/workflows/ci.yml)
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)
![CMake](https://img.shields.io/badge/build-CMake-064F8C?logo=cmake&logoColor=white)
![No dependencies](https://img.shields.io/badge/dependencies-none-brightgreen)
![Corpus](https://img.shields.io/badge/corpus-public%20domain-blue)
[![License: MIT](https://img.shields.io/badge/license-MIT-green.svg)](LICENSE)

**41 works** · **932,681 words** · **25,927 distinct words** · **3 dictionaries** · **4 matching algorithms** · **95,017 test checks**

</div>

```console
$ ./build/search --phrase "to be or not to be"
1 occurrences
  The Tragedy of Hamlet, Princ line  3327 | To be, or not to be, that is the question,

$ ./build/search --grep "Exit, pursued" --algo kmp
1 matches in 4.7 ms with kmp (5155050 character comparisons for 5121396 bytes)
  Winter's Tale                line  2555 | Exit, pursued by a bear

$ ./build/search love death
    7.83  Romeo and Juliet                         (210 occurrences)
    7.30  The Life and Death of Richard the Third  (136 occurrences)
    6.91  Sonnets                                  (184 occurrences)

$ ./build/search --prefix rom
  rome                 319
  romeo                294
  roman                117
```

---

## Contents

- [Highlights](#-highlights)
- [Results: dictionaries](#-results-dictionaries)
- [Results: string matching](#-results-string-matching)
- [Quick start](#-quick-start)
- [How it works](#-how-it-works)
- [Architecture](#-architecture)
- [Project structure](#-project-structure)
- [Testing](#-testing)
- [Roadmap](#-roadmap)
- [Corpus and licence](#-corpus-and-licence)

## ✨ Highlights

- **Everything from scratch.** The AVL tree (with erase), the separate-chaining hash map and the 27-way trie are all hand-written. So are naive search, Rabin-Karp over the Mersenne prime 2⁶¹−1, KMP and the Z-algorithm.
- **A real search engine on top.** It has a positional inverted index, TF-IDF ranking, phrase search, prefix autocomplete, and exact text search with line numbers.
- **Pluggable dictionaries.** `SearchEngine<dict::Trie>`, `SearchEngine<dict::AvlMap>` and `SearchEngine<dict::ChainedHashMap>` run the same index code, so the comparison is fair.
- **Measured, not assumed.** The benchmarks cover time, string comparisons and heap bytes (through a counting `operator new`), with `std::map` and `std::unordered_map` as references.
- **Theory checked against practice.** Rabin-Karp's spurious hits follow the `n/q` prediction. KMP stays within its `2n` comparison bound. The AVL height stays within `1.44 log₂ n`.

## 📊 Results: dictionaries

Each structure is built from all 932,681 tokens and then queried. The figures are medians of 5 runs on one thread (Intel Xeon 2.1 GHz, GCC 13 `-O2`). Full tables are in [`results/summary.md`](results/summary.md).

| Structure | Build | Lookup, word present | Lookup, word absent | 676 prefix queries | Heap |
|---|---:|---:|---:|---:|---:|
| AVL tree | 172 ms | 143 ns | 273 ns | **0.64 ms** | **1.38 MB** |
| Hash map (chaining) | **27 ms** | 28 ns | **35 ns** | 316 ms | 1.63 MB |
| Trie | 29 ms | **24 ns** | 96 ns | 3.89 ms | 7.13 MB |
| `std::map` | 171 ms | 178 ns | 295 ns | 0.84 ms | 1.78 MB |
| `std::unordered_map` | 36 ms | 32 ns | 50 ns | 247 ms | 1.71 MB |

<p align="center"><img src="docs/dictionaries.png" width="100%" alt="Dictionary benchmark"></p>

> **No structure wins everything.** The hash map is fast and small but has no key order. The trie is fast and ordered but takes 5× the memory. The AVL tree is small and ordered but about 5× slower on lookups. Pick the two properties you need.

- **The AVL tree pays for pointer chasing.** It averages 11.2 string comparisons per lookup (tree height 17), each at a different place in memory. The hash map inspects 1.47 nodes per lookup at load factor 0.79.
- **Prefix queries need key order.** One prefix query takes 1 µs on the AVL tree and 6 µs on the trie, but 467 µs on the hash map, which has to scan all 25,927 entries.
- **Balancing is not optional.** Inserting the vocabulary in sorted order gives a plain BST of height **25,927**. The AVL tree stays at height **15**.

<p align="center"><img src="docs/dictionary_scaling.png" width="55%" alt="Lookup cost as the dictionary grows"></p>

As the dictionary grows from 100 to 25,000 words, AVL lookups grow with `log n` (66 → 245 ns) and the hash map stays flat (23 → 33 ns). The trie slows from 18 to 64 ns even though its step count never changes: its 7 MB of nodes no longer fit in cache. *Big-O counts the steps; the memory hierarchy sets the cost of each step.*

## 🔎 Results: string matching

<p align="center"><img src="docs/matching.png" width="100%" alt="Pattern matching benchmark"></p>

| Scenario | Naive | Rabin-Karp | KMP | Z-algorithm |
|---|---:|---:|---:|---:|
| Shakespeare text, 5.1 MB, m = 8 | 8.1 ms | 29.2 ms | 8.3 ms | 14.1 ms |
| Comparisons per text character | 1.05 | ≈ 0 | 1.04 | 1.05 |
| Adversarial: `a`×10⁶ vs `a`×511 + `b` | **196.8 ms** | 5.9 ms | **2.1 ms** | 3.8 ms |
| Every window matches: `a`×10⁶ vs `a`×128 | 48.3 ms | 48.3 ms | 3.4 ms | 5.7 ms |

- **On English prose, naive search is as fast as KMP.** Mismatches almost always happen on the first character, so the `O(nm)` worst case never shows up.
- **On adversarial input it does.** Naive needs **512 million** comparisons; KMP needs **2.0 million**, within its `2n` bound for every pattern length.
- **Rabin-Karp is about 3.5× slower than KMP on prose.** Each step is a 128-bit multiply and a modular reduction in a serial dependency chain. When every window matches, it has to verify each one, and it falls to naive speed.
- **Rabin-Karp collisions behave as theory predicts.** Below are the spurious hits for 10 patterns of length 8, against the estimate `10n/q`:

| Modulus q | 97 | 1,009 | 65,521 | 2³¹ − 1 | **2⁶¹ − 1 (used)** |
|---|---:|---:|---:|---:|---:|
| Spurious hits | 526,984 | 51,405 | 628 | 0 | **0** |
| Estimate 10n/q | 527,979 | 50,757 | 782 | 0.02 | ≈ 0 |

## 🚀 Quick start

**Requirements:** a C++20 compiler and CMake ≥ 3.16. There are no other dependencies, and the corpus is included.

```bash
git clone https://github.com/pistachiokhunafa/shakespeare-search-engine.git
cd shakespeare-search-engine
cmake -S . -B build && cmake --build build -j
./build/tests data/works
```

| Command | What it does |
|---|---|
| `./build/search love death` | Ranks the works by TF-IDF for these words |
| `./build/search --phrase "now is the winter of our discontent"` | Finds an exact word sequence, with line numbers |
| `./build/search --prefix rom` | Completes a word prefix, most frequent first |
| `./build/search --grep "Exit, pursued" --algo kmp` | Finds an exact substring with `naive`, `rk`, `kmp` or `z` |
| `--dict avl` / `--dict hash` / `--dict trie` | Chooses the dictionary behind the index (default: trie) |

## 🧠 How it works

### Dictionaries

| | AVL tree | Hash map | Trie |
|---|---|---|---|
| **Idea** | A BST in which the subtree heights at each node differ by at most 1, kept that way by rotations | FNV-1a hash, Fibonacci hashing into 2ᵏ buckets, chaining | One node per prefix, with 27 child slots (`'` and `a`–`z`) |
| **Lookup** | `O(log n)` worst case | `O(1)` expected | `O(L)`, where L is the word length |
| **Ordered / prefix queries** | ✅ `O(log n + k)` | ❌ needs an `O(n)` scan | ✅ `O(L + subtree)` |
| **Worst case** | guaranteed | `O(n)` if every key collides | guaranteed |
| **Memory here** | 1.38 MB | 1.63 MB | 7.13 MB |

### String matching

| Algorithm | Key idea | Time | Extra space |
|---|---|---|---|
| **Naive** | Try every shift | `O(nm)` worst case | `O(1)` |
| **Rabin-Karp** | A rolling polynomial hash mod a prime; check a window only when its hash matches | `O(n + m)` expected | `O(1)` |
| **KMP** | The failure function `π` says where to resume after a mismatch, so the text is never re-read | `O(n + m)`, ≤ 2n comparisons | `O(m)` |
| **Z-algorithm** | The Z-array of `P$T`, reusing the rightmost Z-box | `O(n + m)` | `O(n + m)` |

### Search engine

- **Tokenizer:** lower-cased runs of letters. An apostrophe is kept only between letters, as in `feed'st` and `o'er`.
- **Index:** word → term id → postings of `(document, token position, byte offset)`.
- **Ranking:** `score(d) = Σ (1 + ln tf) · ln(1 + N/df)`.
- **Phrase search:** start from the rarest word's postings, then binary-search the other words' postings for the matching positions.

## 🏗️ Architecture

```mermaid
flowchart LR
    W[(41 works<br/>data/works)] --> T[Tokenizer]
    T --> D{Dictionary<br/>word → term id}
    D -.->|choose one| AVL[AVL tree]
    D -.-> HM[Hash map]
    D -.-> TR[Trie]
    D --> P[Positional postings]
    P --> Q1[Ranked search<br/>TF-IDF]
    P --> Q2[Phrase search]
    D --> Q3[Prefix completion]
    W --> M{Matcher}
    M -.-> NV[Naive]
    M -.-> RK[Rabin-Karp]
    M -.-> KMP[KMP]
    M -.-> Z[Z-algorithm]
    M --> Q4[Exact text search<br/>with line numbers]
```

## 📁 Project structure

```
shakespeare-search-engine/
├── include/
│   ├── avl.hpp              # AVL tree map: insert, erase, find, ordered + prefix traversal
│   ├── hash_map.hpp         # separate chaining, FNV-1a, Fibonacci hashing, doubling
│   ├── trie.hpp             # 27-ary trie, nodes in one vector, 32-bit links
│   ├── matching.hpp         # naive, Rabin-Karp, KMP, Z-algorithm
│   ├── search_engine.hpp    # inverted index, TF-IDF, phrase, prefix, grep
│   └── corpus.hpp           # corpus loader + tokenizer
├── src/
│   ├── matching.cpp
│   ├── corpus.cpp
│   ├── search_cli.cpp       # the `search` command
│   └── bench.cpp            # benchmarks; heap measured with a counting operator new
├── tests/test_main.cpp      # differential tests against the standard library
├── scripts/
│   ├── fetch_corpus.py      # downloads and converts the corpus
│   └── analyze.py           # results/summary.md + docs/*.png
├── data/works/              # 41 plain-text works + MANIFEST.tsv
├── results/                 # raw benchmark CSVs and summary
└── docs/                    # figures
```

## 🧪 Testing

```bash
./build/tests              # unit and randomised tests
./build/tests data/works   # also end-to-end tests on the corpus
```

- **Differential testing:** each dictionary is checked against `std::map` over 20,000 random inserts, updates, finds and erases. The alphabet is tiny so that keys collide and share prefixes.
- **Invariants:** the AVL order, heights and balance are checked throughout, including while deleting down to an empty tree. The height of 100,000 sorted inserts must stay within the bound.
- **Matchers:** every matcher is checked against `std::string::find` on 9,000 random texts over 2-, 3- and 10-letter alphabets. This includes Rabin-Karp with modulus 7, which forces constant collisions.
- **Complexity:** KMP and Z must stay within `2(n + m)` comparisons on adversarial input.
- **End to end:** word counts, phrase search and all four matchers must agree on the real corpus.

CI runs the full suite on every push.

### Reproduce the benchmarks

```bash
./build/bench --corpus data/works --out results      # about 30 s
pip install pandas matplotlib && python3 scripts/analyze.py
```

## 🛣️ Roadmap

- [ ] BM25 ranking
- [ ] A radix (compressed) trie to reduce trie memory
- [ ] An open-addressing hash map, to compare with chaining
- [ ] Aho-Corasick for searching many patterns at once
- [ ] A suffix array for arbitrary substring queries without scanning
- [ ] Compressed postings (delta + varint)

## 📜 Corpus and licence

The corpus is *The Complete Works of William Shakespeare*, web edition by Jeremy Hylton (shakespeare.mit.edu), based on the public-domain Moby Shakespeare. It is fetched from [github.com/TheMITTech/shakespeare](https://github.com/TheMITTech/shakespeare) by `scripts/fetch_corpus.py`, and contains 37 plays, the 154 sonnets, *Venus and Adonis*, *The Rape of Lucrece* and *A Lover's Complaint*.

The code is released under the [MIT licence](LICENSE).
