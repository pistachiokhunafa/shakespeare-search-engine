#include "matching.hpp"

#include <algorithm>
#include <string>

namespace match {

std::vector<std::size_t> naive(std::string_view t, std::string_view p, Stats* stats) {
    std::vector<std::size_t> out;
    const std::size_t n = t.size(), m = p.size();
    if (m == 0 || m > n) return out;
    std::uint64_t cmp = 0;
    for (std::size_t i = 0; i + m <= n; ++i) {
        std::size_t j = 0;
        while (j < m) {
            ++cmp;
            if (t[i + j] != p[j]) break;
            ++j;
        }
        if (j == m) out.push_back(i);
    }
    if (stats) stats->comparisons += cmp;
    return out;
}

namespace {
__extension__ typedef unsigned __int128 u128;

// (a * b) mod m without overflow, for any m < 2^63.
inline std::uint64_t mulmod(std::uint64_t a, std::uint64_t b, std::uint64_t m) {
    return static_cast<std::uint64_t>((static_cast<u128>(a) * b) % m);
}
// Specialised reduction for the Mersenne prime 2^61 - 1: x mod (2^61-1) = (x >> 61) + (x & mask).
inline std::uint64_t mulmod61(std::uint64_t a, std::uint64_t b) {
    const u128 x = static_cast<u128>(a) * b;
    std::uint64_t r = static_cast<std::uint64_t>(x & kMersenne61) + static_cast<std::uint64_t>(x >> 61);
    if (r >= kMersenne61) r -= kMersenne61;
    return r;
}
}  // namespace

namespace {
// Arithmetic mod q. The Mersenne prime 2^61 - 1 gets a division-free reduction, which is what
// makes the rolling hash fast; any other modulus uses 128-bit %.
template <bool kMersenne>
struct ModArith {
    std::uint64_t q;
    std::uint64_t mul(std::uint64_t a, std::uint64_t b) const {
        return kMersenne ? mulmod61(a, b) : mulmod(a, b, q);
    }
    std::uint64_t add(std::uint64_t a, std::uint64_t b) const {  // a, b < q
        const std::uint64_t r = a + b;
        return r >= q ? r - q : r;
    }
    std::uint64_t sub(std::uint64_t a, std::uint64_t b) const { return a >= b ? a - b : a + q - b; }
};

template <bool kMersenne>
std::vector<std::size_t> rabin_karp_impl(std::string_view t, std::string_view p, Stats* stats,
                                         std::uint64_t mod, std::uint64_t base) {
    std::vector<std::size_t> out;
    const std::size_t n = t.size(), m = p.size();
    if (m == 0 || m > n) return out;
    const ModArith<kMersenne> ar{mod};
    base %= mod;
    auto digit = [&](char c) -> std::uint64_t {  // byte value as a digit mod q (q > 255 needs no %)
        const auto v = static_cast<unsigned char>(c);
        return kMersenne ? v : v % mod;
    };

    // H(s[0..m)) = s0*B^(m-1) + s1*B^(m-2) + ... + s(m-1)   (mod q)
    std::uint64_t hp = 0, ht = 0, high = 1;  // high = B^(m-1) mod q
    for (std::size_t i = 0; i < m; ++i) {
        hp = ar.add(ar.mul(hp, base), digit(p[i]));
        ht = ar.add(ar.mul(ht, base), digit(t[i]));
        if (i + 1 < m) high = ar.mul(high, base);
    }
    // drop[c] = c * B^(m-1) mod q for every byte value: one multiplication per step instead of two.
    std::uint64_t drop[256];
    for (int c = 0; c < 256; ++c) drop[c] = ar.mul(static_cast<std::uint64_t>(c) % mod, high);
    std::uint64_t cmp = 0, hits = 0, spurious = 0;
    for (std::size_t i = 0;; ++i) {
        if (ht == hp) {  // candidate: verify to rule out a collision
            ++hits;
            std::size_t j = 0;
            while (j < m) {
                ++cmp;
                if (t[i + j] != p[j]) break;
                ++j;
            }
            if (j == m)
                out.push_back(i);
            else
                ++spurious;
        }
        if (i + m >= n) break;
        // Roll the window one step: remove t[i]*B^(m-1), multiply by B, add t[i+m].
        ht = ar.add(ar.mul(ar.sub(ht, drop[static_cast<unsigned char>(t[i])]), base), digit(t[i + m]));
    }
    if (stats) {
        stats->comparisons += cmp;
        stats->hash_hits += hits;
        stats->spurious += spurious;
    }
    return out;
}
}  // namespace

std::vector<std::size_t> rabin_karp(std::string_view t, std::string_view p, Stats* stats,
                                    std::uint64_t mod, std::uint64_t base) {
    if (mod == kMersenne61) return rabin_karp_impl<true>(t, p, stats, mod, base);
    return rabin_karp_impl<false>(t, p, stats, mod, base);
}

std::vector<int> prefix_function(std::string_view p, Stats* stats) {
    const int m = static_cast<int>(p.size());
    std::vector<int> pi(m, 0);
    std::uint64_t cmp = 0;
    for (int i = 1, k = 0; i < m; ++i) {
        // k = pi[i-1]: length of the current border. Shrink it until p[k] can extend it.
        // Each comparison either extends the border (at most once per i) or shrinks it
        // (at most as often as it grew) or ends the step with k = 0: at most 2m in total.
        while (true) {
            ++cmp;
            if (p[i] == p[k]) {
                ++k;
                break;
            }
            if (k == 0) break;
            k = pi[k - 1];
        }
        pi[i] = k;
    }
    if (stats) stats->comparisons += cmp;
    return pi;
}

std::vector<std::size_t> kmp(std::string_view t, std::string_view p, Stats* stats) {
    std::vector<std::size_t> out;
    const std::size_t n = t.size(), m = p.size();
    if (m == 0 || m > n) return out;
    const std::vector<int> pi = prefix_function(p, stats);
    std::uint64_t cmp = 0;
    std::size_t k = 0;  // number of pattern characters currently matched
    for (std::size_t i = 0; i < n; ++i) {
        while (true) {  // same amortised argument as prefix_function: at most 2n comparisons
            ++cmp;
            if (t[i] == p[k]) {
                ++k;
                break;
            }
            if (k == 0) break;
            k = pi[k - 1];
        }
        if (k == m) {
            out.push_back(i + 1 - m);
            k = pi[k - 1];  // keep going: occurrences may overlap
        }
    }
    if (stats) stats->comparisons += cmp;
    return out;
}

std::vector<int> z_function(std::string_view s, Stats* stats) {
    const int n = static_cast<int>(s.size());
    std::vector<int> z(n, 0);
    std::uint64_t cmp = 0;
    // [l, r) is the rightmost Z-box found so far: s[l..r) == s[0..r-l).
    for (int i = 1, l = 0, r = 0; i < n; ++i) {
        if (i < r) z[i] = std::min(r - i, z[i - l]);  // reuse what the box already tells us
        while (i + z[i] < n && (++cmp, s[z[i]] == s[i + z[i]])) ++z[i];
        if (i + z[i] > r) l = i, r = i + z[i];
    }
    if (stats) stats->comparisons += cmp;
    return z;
}

std::vector<std::size_t> z_search(std::string_view t, std::string_view p, Stats* stats) {
    std::vector<std::size_t> out;
    const std::size_t n = t.size(), m = p.size();
    if (m == 0 || m > n) return out;
    std::string s;
    s.reserve(n + m + 1);
    s.append(p);
    s.push_back('\0');  // separator: no Z value can run past the end of P into T
    s.append(t);
    const std::vector<int> z = z_function(s, stats);
    for (std::size_t i = m + 1; i < s.size(); ++i)
        if (static_cast<std::size_t>(z[i]) >= m) out.push_back(i - m - 1);
    return out;
}

}  // namespace match
