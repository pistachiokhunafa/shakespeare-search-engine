// The document collection and the tokenizer.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace search {

struct Document {
    std::string slug;   // file name without .txt, e.g. "hamlet"
    std::string title;  // first line of the file
    std::string kind;   // "play" or "poem"
    std::string text;
    std::vector<std::uint32_t> line_starts;  // byte offset where each line begins

    int line_of(std::size_t offset) const;  // 1-based line number containing `offset`
    std::string_view line_text(int line) const;
};

struct Corpus {
    std::vector<Document> docs;
    static Corpus load(const std::string& dir);  // reads dir/MANIFEST.tsv and dir/<slug>.txt
    std::size_t total_bytes() const;
};

// A token is a maximal run of ASCII letters, with apostrophes allowed between letters
// ("feed'st", "o'er"), lower-cased. Calls f(word, byte_offset) for each token in order.
template <class F>
void tokenize(std::string_view text, F&& f) {
    std::string word;
    std::size_t i = 0;
    const std::size_t n = text.size();
    auto is_letter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
    while (i < n) {
        if (!is_letter(text[i])) {
            ++i;
            continue;
        }
        const std::size_t start = i;
        word.clear();
        while (i < n) {
            const char c = text[i];
            if (is_letter(c)) {
                word.push_back(static_cast<char>(c | 0x20));  // ASCII lower-case
                ++i;
            } else if (c == '\'' && i + 1 < n && is_letter(text[i + 1])) {
                word.push_back('\'');
                ++i;
            } else {
                break;
            }
        }
        f(std::string_view(word), start);
    }
}

}  // namespace search
