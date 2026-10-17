#pragma once
#include "files.h"
#include "huffman.h"

namespace bitfold {
constexpr std::size_t BufferSize = 65536;
class BitWriter {
    Output& output_;
    std::array<std::uint8_t, BufferSize> buffer_{};
    std::size_t used_ = 0;
    std::uint8_t byte_ = 0;
    unsigned occupied_ = 0;
    std::uint64_t bits_ = 0;
    void put(std::uint8_t byte);
public:
    explicit BitWriter(Output& output) : output_(output) {}
    void write(const Code& code);
    void finish();
    std::uint64_t bits() const { return bits_; }
};
class BitReader {
    Input& input_;
    std::array<std::uint8_t, BufferSize> buffer_{};
    std::size_t at_ = 0, size_ = 0;
    std::uint64_t remainingBytes_, totalBits_, consumed_ = 0;
    unsigned remainingBits_ = 0;
    std::uint8_t byte_ = 0;
public:
    BitReader(Input& input, std::uint64_t bits);
    bool read();
    void finish();
    std::uint64_t consumed() const { return consumed_; }
};
}
