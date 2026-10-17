#include "huffman.h"
#include <algorithm>
#include <limits>
#include <queue>
#include <tuple>

namespace bitfold {
std::uint64_t checkedAdd(std::uint64_t a, std::uint64_t b) {
    if (b > (std::numeric_limits<std::uint64_t>::max)() - a)
        throw Error(ErrorCode::Overflow, "File size or frequency sum exceeds the supported range.");
    return a + b;
}
std::uint64_t checkedMultiply(std::uint64_t a, std::uint64_t b) {
    if (b && a > (std::numeric_limits<std::uint64_t>::max)() / b)
        throw Error(ErrorCode::Overflow, "Encoded bit count exceeds the supported range.");
    return a * b;
}
Tree buildTree(const Frequencies& frequencies) {
    Tree tree;
    tree.nodes.reserve(511);
    auto later = [&tree](int a, int b) {
        const auto& x = tree.nodes[static_cast<std::size_t>(a)];
        const auto& y = tree.nodes[static_cast<std::size_t>(b)];
        return std::tie(x.frequency, x.minimumSymbol) > std::tie(y.frequency, y.minimumSymbol);
    };
    std::priority_queue<int, std::vector<int>, decltype(later)> queue(later);
    for (int s = 0; s < 256; ++s) {
        if (frequencies[static_cast<std::size_t>(s)]) {
            tree.nodes.push_back({frequencies[static_cast<std::size_t>(s)], s, s});
            queue.push(static_cast<int>(tree.nodes.size()) - 1);
        }
    }
    while (queue.size() > 1) {
        int left = queue.top(); queue.pop();
        int right = queue.top(); queue.pop();
        const auto& l = tree.nodes[static_cast<std::size_t>(left)];
        const auto& r = tree.nodes[static_cast<std::size_t>(right)];
        tree.nodes.push_back({checkedAdd(l.frequency, r.frequency),
                             (std::min)(l.minimumSymbol, r.minimumSymbol), -1, left, right});
        queue.push(static_cast<int>(tree.nodes.size()) - 1);
    }
    if (queue.empty()) return tree;
    tree.root = queue.top();
    Code path;
    std::function<void(int)> visit = [&](int index) {
        const auto& node = tree.nodes[static_cast<std::size_t>(index)];
        if (node.leaf()) {
            tree.codes[static_cast<std::size_t>(node.symbol)] = path.empty() ? Code{0} : path;
            return;
        }
        path.push_back(0); visit(node.left);
        path.back() = 1; visit(node.right); path.pop_back();
    };
    visit(tree.root);
    return tree;
}
std::uint64_t encodedBitCount(const Frequencies& frequencies, const Tree& tree) {
    std::uint64_t bits = 0;
    for (std::size_t i = 0; i < 256; ++i)
        bits = checkedAdd(bits, checkedMultiply(frequencies[i], tree.codes[i].size()));
    return bits;
}
}
