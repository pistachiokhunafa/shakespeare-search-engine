// Trie (prefix tree) from words over the alphabet {', a..z} to V.
//
// Every node has 27 child slots, one per symbol. Looking up a word of length L follows L child
// links: O(L) whatever the number of stored words, with no string comparisons and no hashing.
// All words sharing a prefix share the path for that prefix, so prefix queries are
// O(|prefix| + size of the answer). The cost is memory: every node pays for 27 slots.
//
// Nodes live in one vector and refer to each other by 32-bit index (not pointers): fewer
// allocations, half the slot size of a pointer, and the vector can grow without invalidating links.
#pragma once

#include <array>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace dict {

template <class V>
class Trie {
  public:
    static constexpr int kAlphabet = 27;

    // Symbol order matches ASCII (apostrophe sorts before letters), so traversal is sorted.
    static int symbol(char c) {
        if (c >= 'a' && c <= 'z') return c - 'a' + 1;
        if (c == '\'') return 0;
        return -1;
    }
    static char letter(int s) { return s == 0 ? '\'' : static_cast<char>('a' + s - 1); }

    Trie() { nodes_.emplace_back(); }

    V& operator[](std::string_view word) {
        std::uint32_t x = 0;
        for (char c : word) {
            const int s = symbol(c);
            if (s < 0) throw std::invalid_argument("trie: unsupported character in '" + std::string(word) + "'");
            if (nodes_[x].child[s] == 0) {
                const auto fresh = static_cast<std::uint32_t>(nodes_.size());
                nodes_.emplace_back();  // may reallocate: index again after this line
                nodes_[x].child[s] = fresh;
            }
            x = nodes_[x].child[s];
        }
        if (nodes_[x].value == kNone) {
            nodes_[x].value = static_cast<std::uint32_t>(values_.size());
            values_.emplace_back();
        }
        return values_[nodes_[x].value];
    }

    V* find(std::string_view word) {
        const std::uint32_t x = walk(word);
        if (x == kMissing || nodes_[x].value == kNone) return nullptr;
        return &values_[nodes_[x].value];
    }

    std::size_t size() const { return values_.size(); }
    std::size_t node_count() const { return nodes_.size(); }
    std::size_t memory_bytes() const {
        return nodes_.capacity() * sizeof(Node) + values_.capacity() * sizeof(V);
    }

    template <class F>
    void for_each(F&& f) const { for_each_prefix("", f); }

    // Visits every stored word that starts with `prefix`, in sorted order.
    template <class F>
    void for_each_prefix(std::string_view prefix, F&& f) const {
        const std::uint32_t x = walk(prefix);
        if (x == kMissing) return;
        std::string buf(prefix);
        dfs(x, buf, f);
    }

  private:
    static constexpr std::uint32_t kNone = UINT32_MAX;
    static constexpr std::uint32_t kMissing = UINT32_MAX;

    struct Node {
        std::array<std::uint32_t, kAlphabet> child{};  // 0 = no child (the root is never a child)
        std::uint32_t value = kNone;
    };

    std::uint32_t walk(std::string_view word) const {
        std::uint32_t x = 0;
        for (char c : word) {
            const int s = symbol(c);
            if (s < 0 || nodes_[x].child[s] == 0) return kMissing;
            x = nodes_[x].child[s];
        }
        return x;
    }

    template <class F>
    void dfs(std::uint32_t x, std::string& buf, F& f) const {
        if (nodes_[x].value != kNone) f(static_cast<const std::string&>(buf), values_[nodes_[x].value]);
        for (int s = 0; s < kAlphabet; ++s) {
            if (const std::uint32_t c = nodes_[x].child[s]) {
                buf.push_back(letter(s));
                dfs(c, buf, f);
                buf.pop_back();
            }
        }
    }

    std::vector<Node> nodes_;
    std::vector<V> values_;
};

}  // namespace dict
