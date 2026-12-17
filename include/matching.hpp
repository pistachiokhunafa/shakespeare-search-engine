// Exact string matching: find every occurrence of pattern P (length m) in text T (length n).
//
//   naive        O(nm) worst case, no preprocessing
//   Rabin-Karp   rolling hash; O(n + m) expected, O(nm) worst case (collisions or many matches)
//   KMP          prefix (failure) function; O(n + m) worst case
//   Z-algorithm  Z array of P + sentinel + T; O(n + m) worst case
//
// Every function returns the 0-based start positions in increasing order. If `stats` is given it
// receives the number of character comparisons (and, for Rabin-Karp, hash hits and false alarms).
#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

namespace match {

struct Stats {
    std::uint64_t comparisons = 0;  // character equality tests
    std::uint64_t hash_hits = 0;    // Rabin-Karp: windows whose hash equalled the pattern's
    std::uint64_t spurious = 0;     // Rabin-Karp: hash hits that were not real matches
};

std::vector<std::size_t> naive(std::string_view text, std::string_view pat, Stats* stats = nullptr);

// Rabin-Karp with modulus `mod` (default the Mersenne prime 2^61 - 1) and base `base`.
// Candidate windows are always verified character by character, so results are exact for any
// modulus; a small modulus only causes more spurious hits and therefore more work.
constexpr std::uint64_t kMersenne61 = (1ULL << 61) - 1;
std::vector<std::size_t> rabin_karp(std::string_view text, std::string_view pat, Stats* stats = nullptr,
                                    std::uint64_t mod = kMersenne61, std::uint64_t base = 1000003);

// pi[i] = length of the longest proper prefix of pat[0..i] that is also a suffix of it.
std::vector<int> prefix_function(std::string_view pat, Stats* stats = nullptr);
std::vector<std::size_t> kmp(std::string_view text, std::string_view pat, Stats* stats = nullptr);

// z[i] = length of the longest common prefix of s and s[i..]; z[0] = 0 by convention.
std::vector<int> z_function(std::string_view s, Stats* stats = nullptr);
std::vector<std::size_t> z_search(std::string_view text, std::string_view pat, Stats* stats = nullptr);

}  // namespace match
