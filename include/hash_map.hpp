// Hash map from std::string to V with separate chaining.
//
// The table has a power-of-two number of buckets; each bucket is a singly linked list. When the
// load factor size / buckets would exceed max_load (default 1.0) the table doubles and every entry is
// re-linked, so a sequence of n inserts costs O(n) expected time in total (amortised O(1) each).
// Bucket index = top bits of (FNV-1a(key) * golden-ratio constant), "Fibonacci hashing", so that
// all 64 bits of the hash influence the bucket.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace dict {

inline std::uint64_t fnv1a(std::string_view s) {
    std::uint64_t h = 1469598103934665603ULL;
    for (unsigned char c : s) {
        h ^= c;
        h *= 1099511628211ULL;
    }
    return h;
}

template <class V>
class ChainedHashMap {
    struct Node {
        std::string key;
        V value{};
        std::uint64_t hash;
        Node* next;
    };

  public:
    explicit ChainedHashMap(std::size_t initial_buckets = 16, double max_load = 1.0)
        : max_load_(max_load) {
        std::size_t b = 2;  // at least 2 so the shift below is < 64
        while (b < initial_buckets) b <<= 1;
        init_buckets(b);
    }
    ChainedHashMap(const ChainedHashMap&) = delete;
    ChainedHashMap& operator=(const ChainedHashMap&) = delete;
    ~ChainedHashMap() { clear(); }

    V& operator[](std::string_view key) {
        const std::uint64_t hv = fnv1a(key);
        if (Node* n = lookup(key, hv)) return n->value;
        if (static_cast<double>(size_ + 1) > max_load_ * buckets_.size()) rehash(buckets_.size() * 2);
        Node*& head = buckets_[index(hv)];
        head = new Node{std::string(key), V{}, hv, head};
        ++size_;
        return head->value;
    }

    V* find(std::string_view key) {
        Node* n = lookup(key, fnv1a(key));
        return n ? &n->value : nullptr;
    }

    bool erase(std::string_view key) {
        const std::uint64_t hv = fnv1a(key);
        Node** link = &buckets_[index(hv)];
        while (*link) {
            if ((*link)->hash == hv && (*link)->key == key) {
                Node* dead = *link;
                *link = dead->next;
                delete dead;
                --size_;
                return true;
            }
            link = &(*link)->next;
        }
        return false;
    }

    std::size_t size() const { return size_; }
    std::size_t bucket_count() const { return buckets_.size(); }
    double load_factor() const { return static_cast<double>(size_) / buckets_.size(); }
    std::size_t rehashes() const { return rehashes_; }
    std::size_t probes() const { return probes_; }  // chain nodes inspected by lookups
    void reset_counters() { probes_ = 0; }

    std::size_t max_chain() const {
        std::size_t best = 0;
        for (Node* head : buckets_) {
            std::size_t len = 0;
            for (Node* n = head; n; n = n->next) ++len;
            best = len > best ? len : best;
        }
        return best;
    }

    template <class F>
    void for_each(F&& f) const {  // unordered
        for (Node* head : buckets_)
            for (Node* n = head; n; n = n->next) f(n->key, n->value);
    }

    // A hash map has no key order, so a prefix query must scan every entry: O(n).
    template <class F>
    void for_each_prefix(std::string_view prefix, F&& f) const {
        for_each([&](const std::string& k, const V& v) {
            if (std::string_view(k).substr(0, prefix.size()) == prefix) f(k, v);
        });
    }

    std::size_t memory_bytes() const {
        std::size_t total = buckets_.capacity() * sizeof(Node*);
        for_each([&](const std::string& k, const V&) {
            total += sizeof(Node) + (k.capacity() > 15 ? k.capacity() + 1 : 0);
        });
        return total;
    }

  private:
    std::size_t index(std::uint64_t hv) const { return (hv * 11400714819323198485ULL) >> shift_; }

    void init_buckets(std::size_t b) {
        buckets_.assign(b, nullptr);
        int bits = 0;
        while ((std::size_t{1} << bits) < b) ++bits;
        shift_ = 64 - bits;
    }

    Node* lookup(std::string_view key, std::uint64_t hv) {
        for (Node* n = buckets_[index(hv)]; n; n = n->next) {
            ++probes_;
            if (n->hash == hv && n->key == key) return n;
        }
        return nullptr;
    }

    void rehash(std::size_t new_buckets) {
        std::vector<Node*> old;
        old.swap(buckets_);
        init_buckets(new_buckets);
        for (Node* head : old) {
            while (head) {
                Node* next = head->next;
                Node*& slot = buckets_[index(head->hash)];
                head->next = slot;
                slot = head;
                head = next;
            }
        }
        ++rehashes_;
    }

    void clear() {
        for (Node*& head : buckets_) {
            while (head) {
                Node* next = head->next;
                delete head;
                head = next;
            }
        }
        size_ = 0;
    }

    std::vector<Node*> buckets_;
    int shift_ = 60;
    std::size_t size_ = 0;
    double max_load_;
    std::size_t rehashes_ = 0;
    std::size_t probes_ = 0;
};

}  // namespace dict
