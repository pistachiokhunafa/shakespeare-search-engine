#include "corpus.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace search {

int Document::line_of(std::size_t offset) const {
    auto it = std::upper_bound(line_starts.begin(), line_starts.end(), offset);
    return static_cast<int>(it - line_starts.begin());
}

std::string_view Document::line_text(int line) const {
    const std::size_t a = line_starts[line - 1];
    const std::size_t b = line < static_cast<int>(line_starts.size()) ? line_starts[line] - 1 : text.size();
    return std::string_view(text).substr(a, b - a);
}

static std::string read_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + path);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

Corpus Corpus::load(const std::string& dir) {
    Corpus c;
    std::istringstream manifest(read_file(dir + "/MANIFEST.tsv"));
    std::string line;
    std::getline(manifest, line);  // header
    while (std::getline(manifest, line)) {
        if (line.empty()) continue;
        Document d;
        std::istringstream row(line);
        std::getline(row, d.slug, '\t');
        std::getline(row, d.title, '\t');
        std::getline(row, d.kind, '\t');
        d.text = read_file(dir + "/" + d.slug + ".txt");
        d.line_starts.push_back(0);
        for (std::size_t i = 0; i < d.text.size(); ++i)
            if (d.text[i] == '\n' && i + 1 < d.text.size()) d.line_starts.push_back(static_cast<std::uint32_t>(i + 1));
        c.docs.push_back(std::move(d));
    }
    if (c.docs.empty()) throw std::runtime_error("no documents in " + dir);
    return c;
}

std::size_t Corpus::total_bytes() const {
    std::size_t total = 0;
    for (const auto& d : docs) total += d.text.size();
    return total;
}

}  // namespace search
