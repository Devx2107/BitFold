#pragma once
#include "types.h"
#include <vector>

namespace bitfold {
struct Node {
    std::uint64_t frequency;
    int minimumSymbol;
    int symbol;
    int left = -1;
    int right = -1;
    bool leaf() const { return symbol >= 0; }
};
using Code = std::vector<std::uint8_t>;
struct Tree {
    std::vector<Node> nodes;
    std::array<Code, 256> codes;
    int root = -1;
};
Tree buildTree(const Frequencies& frequencies);
std::uint64_t encodedBitCount(const Frequencies& frequencies, const Tree& tree);
}
