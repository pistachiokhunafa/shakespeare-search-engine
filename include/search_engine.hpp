// Inverted-index search engine over a Corpus, generic in the dictionary that maps words to terms.
//
// Dict<V> must provide V& operator[](string_view), V* find(string_view) and
// for_each_prefix(string_view, f). AvlMap, ChainedHashMap and Trie all do.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "corpus.hpp"
#include "matching.hpp"

namespace search {

struct Posting {
    std::uint32_t doc;     // document index
    std::uint32_t pos;     // token index inside the document
    std::uint32_t offset;  // byte offset of the token inside the document
};

enum class Algo { kNaive, kRabinKarp, kKmp, kZ };

inline std::vector<std::string> words_of(std::string_view query) {
    std::vector<std::string> out;
    tokenize(query, [&](std::string_view w, std::size_t) { out.emplace_back(w); });
    return out;
}

template <template <class> class Dict>
class SearchEngine {
  public:
    struct Hit {
        std::uint32_t doc;
        double score;
        std::uint32_t matches;  // total occurrences of the query words in the document
    };
    struct TextHit {
        std::uint32_t doc;
        int line;
        std::size_t offset;
    };

    explicit SearchEngine(const Corpus& c) : corpus_(c), doc_tokens_(c.docs.size(), 0) {
        for (std::uint32_t d = 0; d < c.docs.size(); ++d) {
            std::uint32_t pos = 0;
            tokenize(c.docs[d].text, [&](std::string_view w, std::size_t off) {
                std::uint32_t& id = terms_[w];  // 0 means "new word"
                if (id == 0) {
                    postings_.emplace_back();
                    words_.emplace_back(w);
                    id = static_cast<std::uint32_t>(postings_.size());
                }
                postings_[id - 1].push_back({d, pos++, static_cast<std::uint32_t>(off)});
            });
            doc_tokens_[d] = pos;
            total_tokens_ += pos;
        }
    }

    std::size_t vocabulary() const { return postings_.size(); }
    std::size_t total_tokens() const { return total_tokens_; }
    Dict<std::uint32_t>& dictionary() { return terms_; }

    // Postings of a word (case-insensitive), or nullptr if the word never occurs.
    const std::vector<Posting>* lookup(std::string_view word) {
        std::uint32_t* id = terms_.find(word);
        return id ? &postings_[*id - 1] : nullptr;
    }

    std::size_t count(std::string_view word) {
        const auto* p = lookup(word);
        return p ? p->size() : 0;
    }

    // Ranks documents by TF-IDF: score(d) = sum over query words of (1 + ln tf) * ln(1 + N / df).
    std::vector<Hit> rank(const std::vector<std::string>& query, std::size_t k = 10) {
        const double n_docs = static_cast<double>(corpus_.docs.size());
        std::vector<double> score(corpus_.docs.size(), 0.0);
        std::vector<std::uint32_t> matches(corpus_.docs.size(), 0);
        for (const std::string& w : query) {
            const auto* p = lookup(w);
            if (!p) continue;
            std::vector<std::uint32_t> tf(corpus_.docs.size(), 0);
            for (const Posting& x : *p) ++tf[x.doc];
            const double df = static_cast<double>(std::count_if(tf.begin(), tf.end(), [](auto t) { return t > 0; }));
            const double idf = std::log(1.0 + n_docs / df);  // smoothed: never exactly 0
            for (std::size_t d = 0; d < tf.size(); ++d)
                if (tf[d]) score[d] += (1.0 + std::log(tf[d])) * idf, matches[d] += tf[d];
        }
        std::vector<Hit> hits;
        for (std::uint32_t d = 0; d < score.size(); ++d)
            if (matches[d]) hits.push_back({d, score[d], matches[d]});
        std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) {
            return a.score != b.score ? a.score > b.score : a.matches > b.matches;
        });
        if (hits.size() > k) hits.resize(k);
        return hits;
    }

    // Occurrences of consecutive words, e.g. {"to", "be", "or", "not"}. Returns the posting of the
    // first word of each occurrence. Uses positional postings: word i must sit at position p + i.
    std::vector<Posting> phrase(const std::vector<std::string>& words) {
        std::vector<Posting> out;
        if (words.empty()) return out;
        std::vector<const std::vector<Posting>*> lists;
        for (const auto& w : words) {
            const auto* p = lookup(w);
            if (!p) return out;
            lists.push_back(p);
        }
        // Start from the rarest word to do the fewest probes.
        std::size_t anchor = 0;
        for (std::size_t i = 1; i < lists.size(); ++i)
            if (lists[i]->size() < lists[anchor]->size()) anchor = i;
        for (const Posting& a : *lists[anchor]) {
            if (a.pos < anchor) continue;
            const std::uint32_t start = a.pos - static_cast<std::uint32_t>(anchor);
            bool ok = true;
            for (std::size_t i = 0; i < lists.size() && ok; ++i) {
                if (i == anchor) continue;
                const auto& L = *lists[i];
                const Posting key{a.doc, start + static_cast<std::uint32_t>(i), 0};
                auto it = std::lower_bound(L.begin(), L.end(), key, [](const Posting& x, const Posting& y) {
                    return x.doc != y.doc ? x.doc < y.doc : x.pos < y.pos;
                });
                ok = it != L.end() && it->doc == key.doc && it->pos == key.pos;
            }
            if (ok) {
                const auto& first = *lists[0];
                const Posting key{a.doc, start, 0};
                auto it = std::lower_bound(first.begin(), first.end(), key, [](const Posting& x, const Posting& y) {
                    return x.doc != y.doc ? x.doc < y.doc : x.pos < y.pos;
                });
                out.push_back(*it);
            }
        }
        std::sort(out.begin(), out.end(), [](const Posting& x, const Posting& y) {
            return x.doc != y.doc ? x.doc < y.doc : x.pos < y.pos;
        });
        return out;
    }

    // Words starting with `prefix`, most frequent first.
    std::vector<std::pair<std::string, std::size_t>> complete(std::string_view prefix, std::size_t k = 10) {
        std::vector<std::pair<std::string, std::size_t>> out;
        terms_.for_each_prefix(prefix, [&](const std::string& w, const std::uint32_t& id) {
            out.emplace_back(w, postings_[id - 1].size());
        });
        std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
            return a.second != b.second ? a.second > b.second : a.first < b.first;
        });
        if (out.size() > k) out.resize(k);
        return out;
    }

    // Exact, case-sensitive substring search over the raw text with the chosen algorithm.
    std::vector<TextHit> grep(std::string_view pattern, Algo algo, match::Stats* stats = nullptr) const {
        std::vector<TextHit> out;
        for (std::uint32_t d = 0; d < corpus_.docs.size(); ++d) {
            const std::string_view text = corpus_.docs[d].text;
            std::vector<std::size_t> pos;
            switch (algo) {
                case Algo::kNaive: pos = match::naive(text, pattern, stats); break;
                case Algo::kRabinKarp: pos = match::rabin_karp(text, pattern, stats); break;
                case Algo::kKmp: pos = match::kmp(text, pattern, stats); break;
                case Algo::kZ: pos = match::z_search(text, pattern, stats); break;
            }
            for (std::size_t p : pos) out.push_back({d, corpus_.docs[d].line_of(p), p});
        }
        return out;
    }

  private:
    const Corpus& corpus_;
    Dict<std::uint32_t> terms_;                  // word -> term id + 1
    std::vector<std::vector<Posting>> postings_;  // per term, sorted by (doc, pos)
    std::vector<std::string> words_;
    std::vector<std::uint32_t> doc_tokens_;
    std::size_t total_tokens_ = 0;
};

}  // namespace search
