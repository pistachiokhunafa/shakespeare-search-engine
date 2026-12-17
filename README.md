# Dictionary-based search engine for the complete works of Shakespeare

A C++20 document search and retrieval engine, written from scratch to compare the data structures
and string algorithms behind it:

* **Dictionaries:** AVL tree, hash map with separate chaining, and trie (plus `std::map` and
  `std::unordered_map` as references).
* **Pattern matching:** naive, Rabin-Karp, Knuth-Morris-Pratt (KMP) and the Z-algorithm (plus
  `std::string_view::find` and the standard Boyer-Moore-Horspool searcher as references).
* **Corpus:** all 37 plays, the 154 sonnets and three narrative poems: 41 works, 5.1 MB,
  932,681 words, 25,927 distinct words.

```text
$ ./build/search --phrase "to be or not to be"
1 occurrences
  The Tragedy of Hamlet, Princ line  3327 | To be, or not to be, that is the question,

$ ./build/search --grep "Exit, pursued" --algo kmp
1 matches in 4.7 ms with kmp (5155050 character comparisons for 5121396 bytes)
  Winter's Tale                line  2555 | Exit, pursued by a bear

$ ./build/search --prefix rom
  rome     319
  romeo    294
  roman    117
  ...
```

## Results

Full tables: [`results/summary.md`](results/summary.md). Median of 5 runs, single thread, Intel Xeon
2.1 GHz, `-O2`.

### Dictionaries

| Structure | Build from 932,681 tokens | Lookup (word present) | Lookup (word absent) | 676 prefix queries | Heap |
|---|---:|---:|---:|---:|---:|
| AVL tree | 172 ms | 143 ns | 273 ns | **0.6 ms** | **1.4 MB** |
| Hash map (chaining) | **27 ms** | 28 ns | **35 ns** | 316 ms | 1.6 MB |
| Trie | 29 ms | **24 ns** | 96 ns | 3.9 ms | 7.1 MB |
| `std::map` | 171 ms | 178 ns | 295 ns | 0.8 ms | 1.8 MB |
| `std::unordered_map` | 36 ms | 32 ns | 50 ns | 247 ms | 1.7 MB |

![Dictionary comparison](docs/dictionaries.png)

* **Hash map and trie are 5-6x faster than the AVL tree for exact lookups.** The AVL tree needs
  about 11 string comparisons per lookup (height 17), each a pointer chase to a different node. The
  hash map inspects 1.5 nodes on average; the trie follows one link per character, and Shakespeare's
  words average 4.2 letters.
* **Only ordered structures answer prefix queries cheaply.** All words starting with a given two
  letters take 1 µs per query on the AVL tree and 6 µs on the trie, but 470 µs on the hash map,
  which has to scan every entry.
* **The trie pays in memory:** 63,431 nodes of 27 child slots each, 5x the memory of the others.
* **Absent words** are fastest on the hash map (one bucket, usually empty or short) and slowest on
  the AVL tree (always walks to a leaf).
* **Balancing matters:** inserting the vocabulary in sorted order gives a plain binary search tree of
  height 25,927 (a linked list); the AVL tree stays at height 15.

![Lookup cost as the dictionary grows](docs/dictionary_scaling.png)

As the dictionary grows from 100 to 25,000 words, AVL lookups grow with log n (66 to 245 ns),
the hash map stays flat (23 to 33 ns), and the trie rises (18 to 64 ns) only because its 7 MB of nodes
stop fitting in cache, not because it does more steps.

### Pattern matching

![Pattern matching](docs/matching.png)

* **On real English text the naive algorithm is as fast as KMP** (about 8 ms for 5.1 MB, 1.05
  character comparisons per text character for both). A mismatch almost always happens on the
  first character, so the naive worst case `O(nm)` never shows up.
* **On adversarial input it does.** Text `aaaa...a` (1,000,000 characters) and pattern `a...ab`:
  naive needs 512 million comparisons and 197 ms for m = 512; KMP needs 2.0 million and 2.1 ms for
  every m, as its `2n` bound promises.
* **Rabin-Karp is about 3.5x slower than KMP on real text** (29 ms) even though it makes almost no
  character comparisons: each step is a 128-bit multiply and a modular reduction in a serial
  dependency chain. When every window matches (`a^128` in `a^1,000,000`) it has to verify each one
  and degrades to naive speed (48 ms).
* **The Z-algorithm** is linear like KMP but about 2x slower here because it builds `P + $ + T` and
  an integer array of the same length (25 MB for this text).
* **Boyer-Moore-Horspool** skips ahead by up to m characters, so it gets faster as patterns get
  longer (0.7 ms for m = 256). It is not one of the four algorithms studied, but it shows why
  production `grep` uses skip-based algorithms.

Rabin-Karp spurious hits follow the `n/q` prediction for 10 patterns of length 8:

| Modulus q | Spurious hits | Expected ≈ 10 n / q |
|---:|---:|---:|
| 97 | 526,984 | 527,979 |
| 1,009 | 51,405 | 50,757 |
| 65,521 | 628 | 782 |
| 2^31 − 1 | 0 | 0.02 |
| 2^61 − 1 (default) | 0 | ≈ 0 |

## How it works

### Search engine (`include/search_engine.hpp`)

An inverted index generic in the dictionary type: `SearchEngine<dict::Trie>`,
`SearchEngine<dict::AvlMap>` or `SearchEngine<dict::ChainedHashMap>`.

* **Tokenizer:** lower-cased runs of letters, keeping apostrophes inside words (`feed'st`, `o'er`).
* **Index:** dictionary maps each word to a term id; each term has a positional postings list of
  `(document, token position, byte offset)`, sorted.
* **Ranked search:** TF-IDF, `score(d) = Σ (1 + ln tf) · ln(1 + N/df)` over the query words.
* **Phrase search:** start from the rarest word's postings and binary-search the other words'
  lists for the required positions.
* **Prefix completion:** `for_each_prefix` on the dictionary (fast on trie and AVL, full scan on
  the hash map).
* **Text search:** exact, case-sensitive substring search over the raw text with any of the four
  matching algorithms, reported with line numbers.

### Dictionaries

| | AVL tree (`avl.hpp`) | Hash map (`hash_map.hpp`) | Trie (`trie.hpp`) |
|---|---|---|---|
| Lookup | `O(log n)` comparisons, worst case | `O(1)` expected, `O(n)` worst | `O(L)`, L = word length |
| Ordered iteration / prefix | yes, `O(log n + k)` | no, `O(n)` scan | yes, `O(L + subtree)` |
| Key idea | rotations keep subtree heights within 1 | FNV-1a hash, Fibonacci hashing to a power-of-two table, double at load 1.0 | 27-way branching on `'` and `a`-`z`, nodes in one vector linked by 32-bit indices |

### Pattern matching (`src/matching.cpp`)

| Algorithm | Preprocessing | Matching | Extra space |
|---|---|---|---|
| Naive | none | `O(nm)` worst | `O(1)` |
| Rabin-Karp | `O(m)` | `O(n + m)` expected, `O(nm)` worst | `O(1)` |
| KMP | `O(m)` prefix function | `O(n)`, at most `2n` comparisons | `O(m)` |
| Z-algorithm | (on `P$T`) | `O(n + m)` | `O(n + m)` |

Rabin-Karp uses the Mersenne prime `2^61 − 1` as modulus with a division-free reduction, and
always verifies a hash hit character by character, so its answers are exact for any modulus.

## Repository layout

```
include/avl.hpp            AVL tree map (insert, erase, find, ordered and prefix traversal)
include/hash_map.hpp       separate-chaining hash map with incremental doubling
include/trie.hpp           27-ary trie with sorted prefix traversal
include/matching.hpp       naive, Rabin-Karp, KMP, Z-algorithm
include/search_engine.hpp  inverted index, TF-IDF ranking, phrase, prefix and text search
include/corpus.hpp         corpus loader and tokenizer
src/search_cli.cpp         command-line search
src/bench.cpp              benchmarks (CSV output), heap measured by a counting operator new
tests/test_main.cpp        tests against std::map, std::string::find and brute force
scripts/fetch_corpus.py    downloads and converts the corpus
scripts/analyze.py         results/summary.md and docs/*.png
data/works/                the corpus as plain text, one file per work
```

## Run it

```bash
cmake -S . -B build && cmake --build build -j
./build/tests data/works        # 95,017 checks
./build/search love death
./build/search --dict avl --phrase "now is the winter of our discontent"
./build/search --grep "wherefore art thou" --algo rk
./build/bench --corpus data/works --out results
pip install pandas matplotlib && python3 scripts/analyze.py
```

## Tests

* AVL tree, hash map and trie against `std::map` under 20,000 random inserts, updates, lookups
  and erases on a 6-letter alphabet (many collisions and shared prefixes).
* AVL invariants (order, stored heights, balance) checked after inserts and while deleting
  down to empty; height of 100,000 sorted inserts within the `1.44 log2 n` bound.
* Hash map resizing from 2 buckets; longest chain bounded on 200,000 keys.
* All four matchers against `std::string::find` on 9,000 random texts over 2-, 3- and
  10-letter alphabets, including Rabin-Karp with modulus 7 (constant collisions).
* KMP and Z stay within `2(n + m)` comparisons on the adversarial input where naive needs ~`nm`.
* On the real corpus: word counts match a direct count, the phrase "to be or not to be" is found
  in Hamlet, and all four algorithms return identical match lists.

## Corpus

*The Complete Works of William Shakespeare* web edition by Jeremy Hylton (shakespeare.mit.edu),
based on the public-domain Moby Shakespeare, downloaded from the mirror at
[github.com/TheMITTech/shakespeare](https://github.com/TheMITTech/shakespeare) by
`scripts/fetch_corpus.py`. The edition does not include *The Phoenix and the Turtle* or *The
Passionate Pilgrim*.
