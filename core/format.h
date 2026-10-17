#pragma once
#include "files.h"
#include "huffman.h"
namespace bitfold {
constexpr std::size_t HeaderSize = 2076;
struct Header {
    std::uint64_t originalSize = 0;
    std::uint64_t payloadBits = 0;
    Frequencies frequencies{};
    std::uint32_t contentCrc = 0;
};
std::array<std::uint8_t, HeaderSize> serializeHeader(const Header& header);
Header readHeader(Input& input);
Tree validateHeader(const Header& header, std::uint64_t archiveSize);
std::uint64_t archiveSize(const Header& header);
}
