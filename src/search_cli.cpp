// Command-line search over the complete works.
//
//   ./build/search love death                       ranked works (TF-IDF)
//   ./build/search --phrase "to be or not to be"    phrase occurrences with line numbers
//   ./build/search --prefix rom                     word completions with counts
//   ./build/search --grep "Exit, pursued" --algo kmp   exact substring search in the raw text
//   options: --corpus DIR (default data/works), --dict trie|avl|hash (default trie)
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

#include "avl.hpp"
#include "corpus.hpp"
#include "hash_map.hpp"
#include "search_engine.hpp"
#include "trie.hpp"

using namespace search;

struct Args {
    std::string corpus = "data/works", dict = "trie", algo = "kmp", mode = "rank", query;
    int limit = 10;
};

template <template <class> class Dict>
int run(const Args& a) {
    const auto t0 = std::chrono::steady_clock::now();
    const Corpus corpus = Corpus::load(a.corpus);
    SearchEngine<Dict> eng(corpus);
    const double build_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("%zu works, %zu tokens, %zu distinct words; index built with %s in %.0f ms\n\n",
                corpus.docs.size(), eng.total_tokens(), eng.vocabulary(), a.dict.c_str(), build_ms);

    auto show_line = [&](std::uint32_t doc, int line) {
        const auto& d = corpus.docs[doc];
        std::printf("  %-28.28s line %5d | %.*s\n", d.title.c_str(), line,
                    static_cast<int>(d.line_text(line).size()), d.line_text(line).data());
    };

    if (a.mode == "rank") {
        const auto hits = eng.rank(words_of(a.query), a.limit);
        if (hits.empty()) std::printf("no matches\n");
        for (const auto& h : hits)
            std::printf("  %6.2f  %-40s (%u occurrences)\n", h.score, corpus.docs[h.doc].title.c_str(), h.matches);
    } else if (a.mode == "phrase") {
        const auto hits = eng.phrase(words_of(a.query));
        std::printf("%zu occurrences\n", hits.size());
        for (std::size_t i = 0; i < hits.size() && i < static_cast<std::size_t>(a.limit); ++i)
            show_line(hits[i].doc, corpus.docs[hits[i].doc].line_of(hits[i].offset));
    } else if (a.mode == "prefix") {
        for (const auto& [w, n] : eng.complete(words_of(a.query).empty() ? "" : words_of(a.query)[0], a.limit))
            std::printf("  %-20s %zu\n", w.c_str(), n);
    } else {
        const Algo algo = a.algo == "naive" ? Algo::kNaive
                          : a.algo == "rk"  ? Algo::kRabinKarp
                          : a.algo == "z"   ? Algo::kZ
                                            : Algo::kKmp;
        match::Stats st;
        const auto t1 = std::chrono::steady_clock::now();
        const auto hits = eng.grep(a.query, algo, &st);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
        std::printf("%zu matches in %.1f ms with %s (%llu character comparisons for %zu bytes)\n", hits.size(), ms,
                    a.algo.c_str(), static_cast<unsigned long long>(st.comparisons), corpus.total_bytes());
        for (std::size_t i = 0; i < hits.size() && i < static_cast<std::size_t>(a.limit); ++i)
            show_line(hits[i].doc, hits[i].line);
    }
    return 0;
}

int main(int argc, char** argv) {
    Args a;
    std::vector<std::string> rest;
    for (int i = 1; i < argc; ++i) {
        const std::string k = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "missing value for %s\n", k.c_str());
                std::exit(2);
            }
            return argv[++i];
        };
        if (k == "--corpus") a.corpus = next();
        else if (k == "--dict") a.dict = next();
        else if (k == "--algo") a.algo = next();
        else if (k == "--limit") a.limit = std::stoi(next());
        else if (k == "--phrase") a.mode = "phrase", a.query = next();
        else if (k == "--prefix") a.mode = "prefix", a.query = next();
        else if (k == "--grep") a.mode = "grep", a.query = next();
        else rest.push_back(k);
    }
    if (a.mode == "rank") {
        for (const auto& w : rest) a.query += w + " ";
    }
    if (a.query.empty()) {
        std::fprintf(stderr, "usage: search [--dict trie|avl|hash] (WORDS... | --phrase P | --prefix P | --grep TEXT [--algo naive|rk|kmp|z])\n");
        return 2;
    }
    if (a.dict == "avl") return run<dict::AvlMap>(a);
    if (a.dict == "hash") return run<dict::ChainedHashMap>(a);
    return run<dict::Trie>(a);
}
