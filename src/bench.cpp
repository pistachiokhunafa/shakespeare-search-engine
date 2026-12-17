// Benchmarks for the dictionaries and the string-matching algorithms on the complete works.
//
//   ./build/bench --corpus data/works --out results
//
// Writes CSV files to the output directory; scripts/analyze.py turns them into tables and plots.
// Memory is measured by counting live heap bytes through a replaced global operator new.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <map>
#include <new>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#include "avl.hpp"
#include "corpus.hpp"
#include "hash_map.hpp"
#include "matching.hpp"
#include "trie.hpp"

// ---------------------------------------------------------------------------------------------
// Heap accounting: every allocation carries a 16-byte header with its size.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Warray-bounds"
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"
static std::size_t g_live_bytes = 0;
void* operator new(std::size_t n) {
    void* p = std::malloc(n + 16);
    if (!p) throw std::bad_alloc();
    *static_cast<std::size_t*>(p) = n;
    g_live_bytes += n;
    return static_cast<char*>(p) + 16;
}
void operator delete(void* p) noexcept {
    if (!p) return;
    char* base = static_cast<char*>(p) - 16;
    g_live_bytes -= *reinterpret_cast<std::size_t*>(base);
    std::free(base);
}
void operator delete(void* p, std::size_t) noexcept { operator delete(p); }
#pragma GCC diagnostic pop

// ---------------------------------------------------------------------------------------------
using Clock = std::chrono::steady_clock;
static double ms_since(Clock::time_point t0) {
    return std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
}
static double median(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

static volatile std::size_t g_sink = 0;  // keeps the optimiser from deleting lookups

// Thin adapters so std::map and std::unordered_map can be driven like our structures.
template <class V>
struct StdMap {
    std::map<std::string, V, std::less<>> m;
    V& operator[](std::string_view k) {
        auto it = m.find(k);
        if (it != m.end()) return it->second;
        return m.emplace(std::string(k), V{}).first->second;
    }
    V* find(std::string_view k) {
        auto it = m.find(k);
        return it == m.end() ? nullptr : &it->second;
    }
    template <class F>
    void for_each_prefix(std::string_view p, F&& f) {
        for (auto it = m.lower_bound(p); it != m.end() && std::string_view(it->first).substr(0, p.size()) == p; ++it)
            f(it->first, it->second);
    }
    std::size_t size() const { return m.size(); }
};

struct SvHash {
    using is_transparent = void;
    std::size_t operator()(std::string_view s) const { return std::hash<std::string_view>{}(s); }
};
template <class V>
struct StdUnordered {
    std::unordered_map<std::string, V, SvHash, std::equal_to<>> m;
    V& operator[](std::string_view k) {
        auto it = m.find(k);
        if (it != m.end()) return it->second;
        return m.emplace(std::string(k), V{}).first->second;
    }
    V* find(std::string_view k) {
        auto it = m.find(k);
        return it == m.end() ? nullptr : &it->second;
    }
    template <class F>
    void for_each_prefix(std::string_view p, F&& f) {
        for (auto& [k, v] : m)
            if (std::string_view(k).substr(0, p.size()) == p) f(k, v);
    }
    std::size_t size() const { return m.size(); }
};

// Plain (unbalanced) BST height, to show what AVL balancing buys.
static int plain_bst_height(const std::vector<std::string>& keys) {
    struct N {
        const std::string* k;
        int l = -1, r = -1;
    };
    std::vector<N> t;
    int height = 0;
    for (const auto& k : keys) {
        if (t.empty()) {
            t.push_back({&k});
            height = 1;
            continue;
        }
        int x = 0, depth = 1;
        while (true) {
            const int c = k.compare(*t[x].k);
            if (c == 0) break;
            int& next = c < 0 ? t[x].l : t[x].r;
            ++depth;
            if (next == -1) {
                next = static_cast<int>(t.size());
                t.push_back({&k});
                height = std::max(height, depth);
                break;
            }
            x = next;
        }
    }
    return height;
}

struct DictRow {
    std::string name;
    double build_ms, hit_ns, miss_ns, prefix_ms;
    std::size_t bytes, size;
};

template <class D>
static DictRow bench_dict(const char* name, const std::vector<std::string>& tokens,
                          const std::vector<std::string>& misses, const std::vector<std::string>& prefixes,
                          int runs, const std::function<void(D&)>& extra = {}) {
    std::vector<double> build, hit, miss, pre;
    std::size_t bytes = 0, size = 0;
    for (int r = 0; r < runs; ++r) {
        const std::size_t before = g_live_bytes;
        auto* d = new D();
        auto t0 = Clock::now();
        for (const auto& w : tokens) (*d)[w] += 1;
        build.push_back(ms_since(t0));
        bytes = g_live_bytes - before - sizeof(D);
        size = d->size();

        t0 = Clock::now();
        std::size_t s = 0;
        for (const auto& w : tokens) s += *d->find(w);
        hit.push_back(ms_since(t0) * 1e6 / tokens.size());

        t0 = Clock::now();
        for (const auto& w : misses) s += d->find(w) != nullptr;
        miss.push_back(ms_since(t0) * 1e6 / misses.size());

        t0 = Clock::now();
        for (const auto& p : prefixes) d->for_each_prefix(p, [&](const std::string&, const int& v) { s += v; });
        pre.push_back(ms_since(t0));
        g_sink += s;
        if (r == 0 && extra) extra(*d);
        delete d;
    }
    std::fprintf(stderr, "  %-14s build %7.1f ms  hit %6.1f ns  miss %6.1f ns  prefix %7.2f ms  %6.2f MB\n", name,
                 median(build), median(hit), median(miss), median(pre), bytes / 1048576.0);
    return {name, median(build), median(hit), median(miss), median(pre), bytes, size};
}

// Lookup cost as the dictionary grows: insert the first n distinct words, then look up random ones.
template <class D>
static double lookup_ns_at_size(const std::vector<std::string>& vocab, std::size_t n, std::mt19937& rng) {
    D d;
    for (std::size_t i = 0; i < n; ++i) d[vocab[i]] = 1;
    std::uniform_int_distribution<std::size_t> pick(0, n - 1);
    std::vector<const std::string*> q(200000);
    for (auto& x : q) x = &vocab[pick(rng)];
    std::vector<double> t;
    for (int r = 0; r < 3; ++r) {
        auto t0 = Clock::now();
        std::size_t s = 0;
        for (auto* w : q) s += *d.find(*w);
        t.push_back(ms_since(t0) * 1e6 / q.size());
        g_sink += s;
    }
    return median(t);
}

// ---------------------------------------------------------------------------------------------
using Matcher = std::function<std::vector<std::size_t>(std::string_view, std::string_view, match::Stats*)>;

static std::vector<std::pair<std::string, Matcher>> matchers() {
    return {
        {"naive", [](auto t, auto p, auto s) { return match::naive(t, p, s); }},
        {"rabin_karp", [](auto t, auto p, auto s) { return match::rabin_karp(t, p, s); }},
        {"kmp", [](auto t, auto p, auto s) { return match::kmp(t, p, s); }},
        {"z", [](auto t, auto p, auto s) { return match::z_search(t, p, s); }},
        {"std_find", [](std::string_view t, std::string_view p, match::Stats*) {
             std::vector<std::size_t> out;
             for (auto i = t.find(p); i != std::string_view::npos; i = t.find(p, i + 1)) out.push_back(i);
             return out;
         }},
        {"std_bmh", [](std::string_view t, std::string_view p, match::Stats*) {
             std::vector<std::size_t> out;
             std::boyer_moore_horspool_searcher srch(p.begin(), p.end());
             for (auto it = t.begin();;) {
                 auto [b, e] = srch(it, t.end());
                 if (b == t.end()) break;
                 out.push_back(static_cast<std::size_t>(b - t.begin()));
                 it = b + 1;
             }
             return out;
         }},
    };
}

static double time_match(const Matcher& f, std::string_view t, std::string_view p, match::Stats* st,
                         std::size_t* found, int reps = 3) {
    double best = 1e18;
    for (int r = 0; r < reps; ++r) {
        match::Stats local;
        auto t0 = Clock::now();
        auto res = f(t, p, &local);
        best = std::min(best, ms_since(t0));
        *found = res.size();
        if (r == 0 && st) *st = local;
    }
    return best;
}

int main(int argc, char** argv) {
    std::string corpus_dir = "data/works", out = "results";
    int runs = 5;
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string k = argv[i], v = argv[i + 1];
        if (k == "--corpus") corpus_dir = v;
        else if (k == "--out") out = v;
        else if (k == "--runs") runs = std::stoi(v);
    }
    const auto corpus = search::Corpus::load(corpus_dir);
    std::vector<std::string> tokens;
    for (const auto& d : corpus.docs)
        search::tokenize(d.text, [&](std::string_view w, std::size_t) { tokens.emplace_back(w); });

    // Distinct words in first-seen order, and a shuffled copy.
    std::vector<std::string> vocab;
    {
        StdUnordered<int> seen;
        for (const auto& w : tokens)
            if (seen[w]++ == 0) vocab.push_back(w);
    }
    std::mt19937 rng(42);
    std::vector<std::string> shuffled = vocab;
    std::shuffle(shuffled.begin(), shuffled.end(), rng);
    std::vector<std::string> sorted_vocab = vocab;
    std::sort(sorted_vocab.begin(), sorted_vocab.end());

    // Absent words: every distinct word with "q'" appended (no English word contains q').
    std::vector<std::string> misses;
    for (const auto& w : vocab) misses.push_back(w + "q'");
    std::vector<std::string> prefixes;
    for (char a = 'a'; a <= 'z'; ++a)
        for (char b = 'a'; b <= 'z'; ++b) prefixes.push_back(std::string{a, b});

    std::fprintf(stderr, "corpus: %zu works, %zu bytes, %zu tokens, %zu distinct words\n", corpus.docs.size(),
                 corpus.total_bytes(), tokens.size(), vocab.size());

    // 1. Dictionaries on the full token stream ----------------------------------------------
    std::ofstream stats(out + "/structure_stats.csv");
    stats << "structure,stat,value\n";
    std::vector<DictRow> rows;
    rows.push_back(bench_dict<dict::AvlMap<int>>("avl", tokens, misses, prefixes, runs, [&](auto& d) {
        stats << "avl,height," << d.height() << "\navl,rotations," << d.rotations() << "\n";
        d.reset_counters();
        for (const auto& w : tokens) d.find(w);
        stats << "avl,mean_comparisons_per_hit," << double(d.comparisons()) / tokens.size() << "\n";
    }));
    rows.push_back(bench_dict<dict::ChainedHashMap<int>>("hash_chained", tokens, misses, prefixes, runs, [&](auto& d) {
        stats << "hash_chained,buckets," << d.bucket_count() << "\nhash_chained,load_factor," << d.load_factor()
              << "\nhash_chained,max_chain," << d.max_chain() << "\nhash_chained,rehashes," << d.rehashes() << "\n";
        d.reset_counters();
        for (const auto& w : tokens) d.find(w);
        stats << "hash_chained,mean_probes_per_hit," << double(d.probes()) / tokens.size() << "\n";
    }));
    rows.push_back(bench_dict<dict::Trie<int>>("trie", tokens, misses, prefixes, runs, [&](auto& d) {
        stats << "trie,nodes," << d.node_count() << "\n";
        double total_len = 0;
        for (const auto& w : tokens) total_len += w.size();
        stats << "trie,mean_token_length," << total_len / tokens.size() << "\n";
    }));
    rows.push_back(bench_dict<StdMap<int>>("std_map", tokens, misses, prefixes, runs));
    rows.push_back(bench_dict<StdUnordered<int>>("std_unordered_map", tokens, misses, prefixes, runs));
    {
        double total = 0;
        for (const auto& w : vocab) total += w.size();
        stats << "corpus,distinct_words," << vocab.size() << "\ncorpus,tokens," << tokens.size()
              << "\ncorpus,mean_distinct_word_length," << total / vocab.size() << "\n";
        stats << "plain_bst,height_corpus_order," << plain_bst_height(vocab) << "\n";
        stats << "plain_bst,height_shuffled," << plain_bst_height(shuffled) << "\n";
        stats << "plain_bst,height_sorted," << plain_bst_height(sorted_vocab) << "\n";
        dict::AvlMap<int> s;
        for (const auto& w : sorted_vocab) s[w] = 1;
        stats << "avl,height_sorted_insert," << s.height() << "\navl,rotations_sorted_insert," << s.rotations() << "\n";
    }
    {
        std::ofstream f(out + "/dict_bench.csv");
        f << "structure,build_ms,hit_ns,miss_ns,prefix_676_ms,heap_bytes,size\n";
        for (const auto& r : rows)
            f << r.name << ',' << r.build_ms << ',' << r.hit_ns << ',' << r.miss_ns << ',' << r.prefix_ms << ','
              << r.bytes << ',' << r.size << '\n';
    }

    // 2. Lookup time as the dictionary grows ---------------------------------------------------
    {
        std::ofstream f(out + "/dict_scaling.csv");
        f << "n,avl_ns,hash_ns,trie_ns\n";
        for (std::size_t n : {100, 300, 1000, 3000, 10000, 25000}) {
            n = std::min(n, shuffled.size());
            const double a = lookup_ns_at_size<dict::AvlMap<int>>(shuffled, n, rng);
            const double h = lookup_ns_at_size<dict::ChainedHashMap<int>>(shuffled, n, rng);
            const double t = lookup_ns_at_size<dict::Trie<int>>(shuffled, n, rng);
            f << n << ',' << a << ',' << h << ',' << t << '\n';
            std::fprintf(stderr, "  n=%6zu  avl %.1f  hash %.1f  trie %.1f ns\n", n, a, h, t);
        }
    }

    // 3. Pattern matching on the full text -----------------------------------------------------
    std::string text;
    for (const auto& d : corpus.docs) text += d.text;
    {
        std::ofstream f(out + "/match_bench.csv");
        f << "m,pattern_id,algo,ms,comparisons,matches\n";
        std::uniform_int_distribution<std::size_t> pos(0, text.size() - 300);
        for (std::size_t m : {2, 4, 8, 16, 32, 64, 128, 256}) {
            for (int k = 0; k < 10; ++k) {
                const std::string p = text.substr(pos(rng), m);
                for (const auto& [name, fn] : matchers()) {
                    match::Stats st;
                    std::size_t found = 0;
                    const double ms = time_match(fn, text, p, &st, &found);
                    f << m << ',' << k << ',' << name << ',' << ms << ',' << st.comparisons << ',' << found << '\n';
                }
            }
            std::fprintf(stderr, "  matching m=%zu done\n", m);
        }
    }

    // 4. Adversarial input: T = a^n, P = a^(m-1) b ---------------------------------------------
    {
        std::ofstream f(out + "/match_adversarial.csv");
        f << "n,m,algo,ms,comparisons\n";
        const std::string t(1000000, 'a');
        for (std::size_t m : {2, 8, 32, 128, 512}) {
            const std::string p = std::string(m - 1, 'a') + "b";
            for (const auto& [name, fn] : matchers()) {
                match::Stats st;
                std::size_t found = 0;
                const double ms = time_match(fn, t, p, &st, &found, 1);
                f << t.size() << ',' << m << ',' << name << ',' << ms << ',' << st.comparisons << '\n';
            }
        }
        // Many true matches: P = a^m. Every window matches, so any algorithm reports n - m + 1
        // positions, but Rabin-Karp and naive also re-verify every one of them: Theta(nm).
        for (std::size_t m : {8, 128}) {
            const std::string p(m, 'a');
            for (const auto& [name, fn] : matchers()) {
                match::Stats st;
                std::size_t found = 0;
                const double ms = time_match(fn, t, p, &st, &found, 1);
                f << t.size() << ',' << m << ",allmatch_" << name << ',' << ms << ',' << st.comparisons << '\n';
            }
        }
    }

    // 5. Rabin-Karp modulus and spurious hits --------------------------------------------------
    {
        std::ofstream f(out + "/rk_modulus.csv");
        f << "modulus,m,patterns,ms_total,hash_hits,spurious,true_matches\n";
        std::uniform_int_distribution<std::size_t> pos(0, text.size() - 300);
        std::vector<std::string> pats;
        for (int k = 0; k < 10; ++k) pats.push_back(text.substr(pos(rng), 8));
        for (std::uint64_t q : std::vector<std::uint64_t>{97, 1009, 65521, 2147483647, match::kMersenne61}) {
            match::Stats st;
            std::size_t matches = 0;
            auto t0 = Clock::now();
            for (const auto& p : pats) matches += match::rabin_karp(text, p, &st, q, 256).size();
            f << q << ",8," << pats.size() << ',' << ms_since(t0) << ',' << st.hash_hits << ',' << st.spurious << ','
              << matches << '\n';
            std::fprintf(stderr, "  rk q=%llu spurious %llu\n", (unsigned long long)q, (unsigned long long)st.spurious);
        }
    }
    std::fprintf(stderr, "wrote CSVs to %s\n", out.c_str());
    return 0;
}
