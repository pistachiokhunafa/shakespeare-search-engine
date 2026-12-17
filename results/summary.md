# Benchmark summary

Corpus: 41 works, 5,121,396 bytes, 932,681 tokens, 25,927 distinct words. Median of 5 runs; single thread.

## Dictionaries (build = insert or increment every token; hit = look up every token; miss = 25,927 absent words; prefix = all 676 two-letter prefixes)

| structure | build (ms) | hit (ns/lookup) | miss (ns/lookup) | 676 prefix queries (ms) | heap (MB) |
|---|---:|---:|---:|---:|---:|
| AVL tree | 172.2 | 142.9 | 272.8 | 0.64 | 1.38 |
| hash map (chaining) | 27.2 | 28.1 | 35.3 | 315.65 | 1.63 |
| trie | 28.8 | 24.1 | 95.8 | 3.89 | 7.13 |
| std::map (red-black) | 171.2 | 178.4 | 294.6 | 0.84 | 1.78 |
| std::unordered_map | 35.9 | 32.1 | 50.0 | 247.21 | 1.71 |

Structure statistics:

* AVL height 17 for 25,927 keys (bound 1.44 log2 n = 21.1); 11.2 string comparisons per successful lookup; 18,784 rotations while building.
* Same words inserted in sorted order: AVL height 15, plain BST height 25,927 (a linked list). Plain BST in first-seen order: 58; shuffled: 35.
* Hash map: 32,768 buckets, load factor 0.79, longest chain 6, 1.47 nodes inspected per successful lookup, 11 doublings.
* Trie: 63,431 nodes x 112 bytes; mean token length 4.21 characters (so a hit follows about 4 links).

## Pattern matching on the full text (5.1 MB)

Median over 10 random patterns per length, best of 3 runs. Comparisons are per text character.

| m | naive ms | Rabin-Karp ms | KMP ms | Z-algorithm ms | std::string_view::find ms | std Boyer-Moore-Horspool ms | naive cmp/char | KMP cmp/char |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 2 | 8.04 | 29.29 | 7.82 | 14.84 | 3.32 | 12.43 | 1.043 | 1.032 |
| 4 | 8.01 | 29.26 | 8.24 | 15.04 | 2.66 | 5.92 | 1.052 | 1.044 |
| 8 | 8.11 | 29.18 | 8.30 | 14.13 | 2.63 | 3.30 | 1.049 | 1.044 |
| 16 | 8.04 | 29.03 | 8.13 | 15.93 | 2.66 | 2.24 | 1.052 | 1.045 |
| 32 | 7.41 | 28.79 | 7.12 | 14.38 | 2.61 | 1.14 | 1.045 | 1.043 |
| 64 | 11.00 | 28.76 | 12.48 | 19.75 | 4.14 | 0.87 | 1.108 | 1.104 |
| 128 | 8.00 | 28.93 | 8.03 | 15.61 | 2.64 | 0.81 | 1.055 | 1.043 |
| 256 | 7.04 | 28.53 | 6.54 | 14.47 | 2.41 | 0.71 | 1.034 | 1.030 |

## Adversarial input: text a^1,000,000, pattern a^(m-1)b

| m | naive ms | Rabin-Karp ms | KMP ms | Z-algorithm ms | std::string_view::find ms | std Boyer-Moore-Horspool ms | naive comparisons | KMP comparisons |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 2 | 1.51 | 5.76 | 2.11 | 2.72 | 7.17 | 3.84 | 1,999,998 | 2,000,000 |
| 8 | 4.90 | 5.57 | 2.06 | 3.49 | 7.18 | 3.75 | 7,999,944 | 2,000,006 |
| 32 | 13.31 | 5.71 | 2.07 | 3.50 | 7.10 | 3.75 | 31,999,008 | 2,000,030 |
| 128 | 47.39 | 5.72 | 2.11 | 3.70 | 7.92 | 3.88 | 127,983,744 | 2,000,126 |
| 512 | 196.83 | 5.92 | 2.11 | 3.75 | 12.28 | 3.73 | 511,738,368 | 2,000,510 |

Every window matches (text a^1,000,000, pattern a^m):

| m | naive ms | Rabin-Karp ms | KMP ms | Z-algorithm ms | std::string_view::find ms | std Boyer-Moore-Horspool ms |
|---:|---:|---:|---:|---:|---:|---:|
| 8 | 7.25 | 7.40 | 3.06 | 5.54 | 8.72 | 7.57 |
| 128 | 48.25 | 48.26 | 3.42 | 5.65 | 8.83 | 90.86 |

## Rabin-Karp modulus (base 256, 10 patterns of length 8)

| modulus q | hash hits | spurious hits | true matches | expected spurious ~ 10 n / q |
|---:|---:|---:|---:|---:|
| 97 | 527,547 | 526,984 | 563 | 527,979.0 |
| 1,009 | 51,968 | 51,405 | 563 | 50,757.1 |
| 65,521 | 1,191 | 628 | 563 | 781.6 |
| 2,147,483,647 | 563 | 0 | 563 | 0.0 |
| 2,305,843,009,213,693,951 | 563 | 0 | 563 | 0.0 |
