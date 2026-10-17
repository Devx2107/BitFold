#include "format.h"
#include "crc32.h"
#include <algorithm>
namespace bitfold {
namespace {
void put(std::uint8_t* p, std::uint64_t v, unsigned count) {
    for (unsigned i = 0; i < count; ++i) { p[i] = static_cast<std::uint8_t>(v & 255); v >>= 8; }
}
std::uint64_t get(const std::uint8_t* p, unsigned count) {
    std::uint64_t v = 0;
    for (unsigned i = 0; i < count; ++i) v |= std::uint64_t(p[i]) << (i * 8);
    return v;
}
}
std::array<std::uint8_t, HeaderSize> serializeHeader(const Header& h) {
    std::array<std::uint8_t, HeaderSize> bytes{};
    bytes[0] = 'H'; bytes[1] = 'U'; bytes[2] = 'F'; bytes[3] = '1';
    put(bytes.data() + 4, h.originalSize, 8);
    put(bytes.data() + 12, h.payloadBits, 8);
    for (std::size_t i = 0; i < 256; ++i) put(bytes.data() + 20 + i * 8, h.frequencies[i], 8);
    put(bytes.data() + 2068, h.contentCrc, 4);
    Crc32 crc; crc.update(bytes.data(), 2072);
    put(bytes.data() + 2072, crc.value(), 4);
    return bytes;
}
Header readHeader(Input& input) {
    std::array<std::uint8_t, HeaderSize> bytes{};
    readExact(input, bytes.data(), bytes.size());
    if (bytes[0] != 'H' || bytes[1] != 'U' || bytes[2] != 'F')
        throw Error(ErrorCode::InvalidFormat, "Not a HUF1 archive.");
    if (bytes[3] != '1') throw Error(ErrorCode::UnsupportedVersion, "Unsupported HUF format version.");
    Crc32 crc; crc.update(bytes.data(), 2072);
    if (crc.value() != get(bytes.data() + 2072, 4))
        throw Error(ErrorCode::ChecksumMismatch, "Header checksum mismatch.");
    Header h;
    h.originalSize = get(bytes.data() + 4, 8);
    h.payloadBits = get(bytes.data() + 12, 8);
    for (std::size_t i = 0; i < 256; ++i) h.frequencies[i] = get(bytes.data() + 20 + i * 8, 8);
    h.contentCrc = static_cast<std::uint32_t>(get(bytes.data() + 2068, 4));
    return h;
}
std::uint64_t archiveSize(const Header& h) {
    return checkedAdd(HeaderSize, h.payloadBits / 8 + (h.payloadBits % 8 != 0));
}
Tree validateHeader(const Header& h, std::uint64_t size) {
    std::uint64_t sum = 0;
    for (auto n : h.frequencies) sum = checkedAdd(sum, n);
    if (sum != h.originalSize) throw Error(ErrorCode::InvalidFormat, "Frequency sum does not match original size.");
    Tree tree = buildTree(h.frequencies);
    if (encodedBitCount(h.frequencies, tree) != h.payloadBits)
        throw Error(ErrorCode::InvalidFormat, "Payload bit count does not match the frequency table.");
    if (archiveSize(h) != size) throw Error(ErrorCode::InvalidFormat, "Archive length does not match the header.");
    if (!h.originalSize && h.contentCrc) throw Error(ErrorCode::InvalidFormat, "Invalid empty-file checksum.");
    return tree;
}
}
