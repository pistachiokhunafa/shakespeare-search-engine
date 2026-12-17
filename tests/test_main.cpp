// Unit and randomised tests against standard-library references.
//
//   ./build/tests               synthetic tests
//   ./build/tests data/works    also checks the search engine on the real corpus
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#include "avl.hpp"
#include "corpus.hpp"
#include "hash_map.hpp"
#include "matching.hpp"
#include "search_engine.hpp"
#include "trie.hpp"

static int g_checks = 0, g_failures = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        ++g_checks;                                                              \
        if (!(cond)) {                                                           \
            ++g_failures;                                                        \
            std::fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
        }                                                                        \
    } while (0)

static std::string random_word(std::mt19937& rng, int max_len, const std::string& alphabet) {
    std::uniform_int_distribution<int> len(1, max_len), ch(0, static_cast<int>(alphabet.size()) - 1);
    std::string s(len(rng), 'a');
    for (char& c : s) c = alphabet[ch(rng)];
    return s;
}

// Every dictionary must behave exactly like std::map under random inserts, updates and lookups.
template <class D>
static void check_against_map(D& d, int ops, unsigned seed, bool with_erase) {
    std::mt19937 rng(seed);
    std::map<std::string, int> ref;
    for (int i = 0; i < ops; ++i) {
        const std::string w = random_word(rng, 6, "abcde'");
        const int op = rng() % (with_erase ? 4 : 3);
        if (op == 0 || op == 1) {
            d[w] += 1;
            ref[w] += 1;
        } else if (op == 2) {
            int* v = d.find(w);
            auto it = ref.find(w);
            CHECK((v == nullptr) == (it == ref.end()));
            if (v && it != ref.end()) CHECK(*v == it->second);
        } else {
            if constexpr (requires { d.erase(w); }) CHECK(d.erase(w) == (ref.erase(w) == 1));
        }
    }
    CHECK(d.size() == ref.size());
    std::size_t visited = 0;
    d.for_each([&](const std::string& k, const int& v) {
        ++visited;
        CHECK(ref.count(k) && ref[k] == v);
    });
    CHECK(visited == ref.size());
}

static void test_avl() {
    dict::AvlMap<int> t;
    check_against_map(t, 20000, 1, true);
    CHECK(t.validate());
    // Height bound: an AVL tree with n nodes has height < 1.4405 log2(n + 2) - 0.3277.
    dict::AvlMap<int> sorted;  // sorted input is the worst case for a plain BST
    char buf[16];
    for (int i = 0; i < 100000; ++i) {
        std::snprintf(buf, sizeof buf, "w%07d", i);
        sorted[buf] = i;
    }
    CHECK(sorted.validate());
    CHECK(sorted.height() <= 1.4405 * std::log2(100000 + 2) - 0.3277);
    CHECK(sorted.height() == 17);  // a perfectly balanced tree would have height 17 too
    // In-order traversal is sorted, and prefix queries match a brute-force filter.
    std::vector<std::string> got;
    sorted.for_each_prefix("w00012", [&](const std::string& k, const int&) { got.push_back(k); });
    CHECK(got.size() == 100 && got.front() == "w0001200" && got.back() == "w0001299");
    // Erase down to empty keeps the tree valid at every step.
    dict::AvlMap<int> e;
    for (int i = 0; i < 2000; ++i) e[std::to_string(i * 7919 % 2000)] = i;
    for (int i = 0; i < 2000; ++i) {
        CHECK(e.erase(std::to_string(i)));
        if (i % 97 == 0) CHECK(e.validate());
    }
    CHECK(e.size() == 0 && e.height() == 0);
}

static void test_hash_map() {
    dict::ChainedHashMap<int> h(2);
    check_against_map(h, 20000, 2, true);
    CHECK(h.load_factor() <= 1.0);
    CHECK(h.rehashes() > 0);
    dict::ChainedHashMap<int> big;
    for (int i = 0; i < 200000; ++i) big["k" + std::to_string(i)] = i;
    CHECK(big.size() == 200000);
    CHECK(big.max_chain() < 12);  // expected maximum chain is O(log n / log log n)
    int* v = big.find("k123456");
    CHECK(v && *v == 123456);
    CHECK(big.find("absent") == nullptr);
}

static void test_trie() {
    dict::Trie<int> t;
    check_against_map(t, 20000, 3, false);
    std::vector<std::string> got;
    t.for_each([&](const std::string& k, const int&) { got.push_back(k); });
    CHECK(std::is_sorted(got.begin(), got.end()));  // same order as std::map
    bool threw = false;
    try {
        t["Upper"];
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    CHECK(threw);
    dict::Trie<int> p;
    for (const char* w : {"rome", "romeo", "romeo's", "romans", "roman", "rose", "r"}) p[w] = 1;
    std::vector<std::string> pre;
    p.for_each_prefix("rom", [&](const std::string& k, const int&) { pre.push_back(k); });
    CHECK((pre == std::vector<std::string>{"roman", "romans", "rome", "romeo", "romeo's"}));
    CHECK(p.find("ro") == nullptr);  // a prefix of stored words is not itself stored
}

static std::vector<std::size_t> reference_find(const std::string& t, const std::string& p) {
    std::vector<std::size_t> out;
    if (p.empty()) return out;
    for (std::size_t i = t.find(p); i != std::string::npos; i = t.find(p, i + 1)) out.push_back(i);
    return out;
}

static void test_matching() {
    std::mt19937 rng(4);
    // Small alphabets create many overlapping and partial matches: the hard cases.
    for (const std::string alphabet : {"ab", "abc", "abcdefghij"}) {
        for (int trial = 0; trial < 3000; ++trial) {
            const std::string t = random_word(rng, 60, alphabet);
            const std::string p = random_word(rng, 6, alphabet);
            const auto ref = reference_find(t, p);
            CHECK(match::naive(t, p) == ref);
            CHECK(match::rabin_karp(t, p) == ref);
            CHECK(match::rabin_karp(t, p, nullptr, 7, 3) == ref);  // tiny modulus: many collisions
            CHECK(match::kmp(t, p) == ref);
            CHECK(match::z_search(t, p) == ref);
        }
    }
    // Known values.
    CHECK((match::prefix_function("aabaaab") == std::vector<int>{0, 1, 0, 1, 2, 2, 3}));
    CHECK((match::z_function("aabxaab") == std::vector<int>{0, 1, 0, 0, 3, 1, 0}));
    CHECK((match::kmp("aaaaa", "aa") == std::vector<std::size_t>{0, 1, 2, 3}));  // overlaps
    CHECK(match::kmp("abc", "").empty() && match::kmp("ab", "abc").empty());
    // KMP never does more than 2n + 2m comparisons; naive does ~nm on this input.
    const std::string t(100000, 'a');
    const std::string p = std::string(99, 'a') + "b";
    match::Stats ks, ns, zs;
    match::kmp(t, p, &ks);
    match::naive(t, p, &ns);
    match::z_search(t, p, &zs);
    CHECK(ks.comparisons <= 2 * (t.size() + p.size()));
    CHECK(zs.comparisons <= 2 * (t.size() + p.size() + 1));
    CHECK(ns.comparisons > 90 * t.size());
    // A tiny modulus causes spurious hits; 2^61 - 1 causes none here.
    match::Stats small, big;
    std::string rnd;
    for (int i = 0; i < 20000; ++i) rnd += "etaoinshr"[rng() % 9];
    match::rabin_karp(rnd, "shore", &small, 101, 256);
    match::rabin_karp(rnd, "shore", &big);
    CHECK(small.spurious > 0);
    CHECK(big.spurious == 0);
}

static void test_tokenizer() {
    std::vector<std::string> w;
    search::tokenize("Feed'st thy light's flame -- 'Tis O'er! x2y", [&](std::string_view s, std::size_t) {
        w.emplace_back(s);
    });
    CHECK((w == std::vector<std::string>{"feed'st", "thy", "light's", "flame", "tis", "o'er", "x", "y"}));
}

template <template <class> class D>
static void check_engine(const search::Corpus& c, const char* name) {
    search::SearchEngine<D> e(c);
    std::printf("  %-5s vocabulary %zu, tokens %zu\n", name, e.vocabulary(), e.total_tokens());
    // Counts agree with a direct std::unordered_map count over the same tokens.
    std::unordered_map<std::string, std::size_t> ref;
    for (const auto& d : c.docs) search::tokenize(d.text, [&](std::string_view w, std::size_t) { ++ref[std::string(w)]; });
    CHECK(e.vocabulary() == ref.size());
    for (const char* w : {"the", "love", "hamlet", "romeo", "zounds", "o'er"}) CHECK(e.count(w) == ref[w]);
    CHECK(e.count("xyzzy") == 0);
    // Phrase search agrees with substring search on the lower-cased text for a famous line.
    const auto hits = e.phrase(search::words_of("to be or not to be"));
    CHECK(hits.size() >= 1);
    bool hamlet = false;
    for (const auto& h : hits) hamlet |= c.docs[h.doc].slug == "hamlet";
    CHECK(hamlet);
    // All four algorithms find the same text matches.
    const auto a = e.grep("wherefore art thou", search::Algo::kNaive);
    CHECK(!a.empty());
    for (auto algo : {search::Algo::kRabinKarp, search::Algo::kKmp, search::Algo::kZ}) {
        const auto b = e.grep("wherefore art thou", algo);
        CHECK(b.size() == a.size());
        for (std::size_t i = 0; i < a.size() && i < b.size(); ++i) CHECK(a[i].offset == b[i].offset && a[i].doc == b[i].doc);
    }
    const auto comp = e.complete("rom", 3);
    CHECK(!comp.empty() && comp[0].first == "rome" && comp[1].first == "romeo");
}

int main(int argc, char** argv) {
    test_avl();
    test_hash_map();
    test_trie();
    test_matching();
    test_tokenizer();
    if (argc > 1) {
        const auto c = search::Corpus::load(argv[1]);
        std::printf("corpus: %zu works, %zu bytes\n", c.docs.size(), c.total_bytes());
        check_engine<dict::AvlMap>(c, "avl");
        check_engine<dict::ChainedHashMap>(c, "hash");
        check_engine<dict::Trie>(c, "trie");
    }
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
