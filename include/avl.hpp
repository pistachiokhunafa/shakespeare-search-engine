// AVL tree map from std::string to V.
//
// Invariant: for every node, |height(left) - height(right)| <= 1. This keeps the height below
// 1.44 log2(n + 2), so find, insert and erase are O(log n) string comparisons in the worst case.
// Keys are kept in sorted order, which gives ordered iteration and prefix (range) queries.
#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

namespace dict {

template <class V>
class AvlMap {
    struct Node {
        std::string key;
        V value{};
        int height = 1;
        Node* left = nullptr;
        Node* right = nullptr;
        explicit Node(std::string_view k) : key(k) {}
    };

  public:
    AvlMap() = default;
    AvlMap(const AvlMap&) = delete;
    AvlMap& operator=(const AvlMap&) = delete;
    ~AvlMap() { destroy(root_); }

    // Returns the value for key, inserting a default-constructed one if absent.
    V& operator[](std::string_view key) {
        Node* hit = nullptr;
        root_ = insert(root_, key, hit);
        return hit->value;
    }

    V* find(std::string_view key) {
        Node* x = root_;
        while (x) {
            ++comparisons_;
            const int c = key.compare(x->key);
            if (c == 0) return &x->value;
            x = c < 0 ? x->left : x->right;
        }
        return nullptr;
    }

    bool erase(std::string_view key) {
        bool removed = false;
        root_ = erase(root_, key, removed);
        if (removed) --size_;
        return removed;
    }

    std::size_t size() const { return size_; }
    int height() const { return h(root_); }
    std::size_t rotations() const { return rotations_; }
    std::size_t comparisons() const { return comparisons_; }
    void reset_counters() { rotations_ = comparisons_ = 0; }

    // In-order traversal: f(key, value) in sorted key order.
    template <class F>
    void for_each(F&& f) const { inorder(root_, f); }

    // Visits keys that start with `prefix`, in sorted order. O(log n + k) for k results.
    template <class F>
    void for_each_prefix(std::string_view prefix, F&& f) const { prefix_walk(root_, prefix, f); }

    // Checks ordering, stored heights and the balance condition. Used by the tests.
    bool validate() const {
        int height = 0;
        const std::string* prev = nullptr;
        return check(root_, height, prev);
    }

    // Bytes used: nodes plus key characters that do not fit in the small-string buffer.
    std::size_t memory_bytes() const {
        std::size_t total = 0;
        for_each([&](const std::string& k, const V&) {
            total += sizeof(Node) + (k.capacity() > 15 ? k.capacity() + 1 : 0);
        });
        return total;
    }

  private:
    static int h(const Node* x) { return x ? x->height : 0; }
    static void update(Node* x) { x->height = 1 + std::max(h(x->left), h(x->right)); }
    static int balance(const Node* x) { return h(x->left) - h(x->right); }

    // Right rotation at y (left rotation is the mirror image):
    //   before: y has left child x; x has children A, B; y's right child is C
    //   after:  x has left child A and right child y; y has children B, C
    // In-order sequence A x B y C is unchanged, so the tree is still a BST.
    Node* rotate_right(Node* y) {
        ++rotations_;
        Node* x = y->left;
        y->left = x->right;
        x->right = y;
        update(y);
        update(x);
        return x;
    }

    Node* rotate_left(Node* x) {
        ++rotations_;
        Node* y = x->right;
        x->right = y->left;
        y->left = x;
        update(x);
        update(y);
        return y;
    }

    // Restores the AVL condition at x after one of its subtrees changed height by one.
    Node* rebalance(Node* x) {
        update(x);
        const int b = balance(x);
        if (b > 1) {                                                // left heavy
            if (balance(x->left) < 0) x->left = rotate_left(x->left);  // left-right case
            return rotate_right(x);                                 // left-left case
        }
        if (b < -1) {                                                  // right heavy
            if (balance(x->right) > 0) x->right = rotate_right(x->right);  // right-left case
            return rotate_left(x);                                         // right-right case
        }
        return x;
    }

    Node* insert(Node* x, std::string_view key, Node*& hit) {
        if (!x) {
            ++size_;
            hit = new Node(key);
            return hit;
        }
        ++comparisons_;
        const int c = key.compare(x->key);
        if (c == 0) {
            hit = x;
            return x;  // already present: no structural change
        }
        if (c < 0)
            x->left = insert(x->left, key, hit);
        else
            x->right = insert(x->right, key, hit);
        return rebalance(x);
    }

    Node* erase(Node* x, std::string_view key, bool& removed) {
        if (!x) return nullptr;
        const int c = key.compare(x->key);
        if (c < 0) {
            x->left = erase(x->left, key, removed);
        } else if (c > 0) {
            x->right = erase(x->right, key, removed);
        } else {
            removed = true;
            Node* l = x->left;
            Node* r = x->right;
            delete x;
            if (!r) return l;
            Node* succ = nullptr;
            r = erase_min(r, succ);  // in-order successor replaces the deleted node
            succ->left = l;
            succ->right = r;
            return rebalance(succ);
        }
        return rebalance(x);
    }

    Node* erase_min(Node* x, Node*& min) {
        if (!x->left) {
            min = x;
            return x->right;
        }
        x->left = erase_min(x->left, min);
        return rebalance(x);
    }

    template <class F>
    static void inorder(const Node* x, F& f) {
        if (!x) return;
        inorder(x->left, f);
        f(x->key, x->value);
        inorder(x->right, f);
    }

    template <class F>
    static void prefix_walk(const Node* x, std::string_view p, F& f) {
        if (!x) return;
        const std::string_view k = x->key;
        const bool has = k.substr(0, p.size()) == p;
        const int c = k.substr(0, p.size()).compare(p);
        if (c >= 0) prefix_walk(x->left, p, f);  // smaller keys may still match
        if (has) f(x->key, x->value);
        if (c <= 0) prefix_walk(x->right, p, f);
    }

    static bool check(const Node* x, int& height, const std::string*& prev) {
        if (!x) {
            height = 0;
            return true;
        }
        int hl = 0, hr = 0;
        if (!check(x->left, hl, prev)) return false;
        if (prev && !(*prev < x->key)) return false;
        prev = &x->key;
        if (!check(x->right, hr, prev)) return false;
        height = 1 + std::max(hl, hr);
        return x->height == height && hl - hr <= 1 && hr - hl <= 1;
    }

    static void destroy(Node* x) {
        if (!x) return;
        destroy(x->left);
        destroy(x->right);
        delete x;
    }

    Node* root_ = nullptr;
    std::size_t size_ = 0;
    std::size_t rotations_ = 0;
    std::size_t comparisons_ = 0;
};

}  // namespace dict
