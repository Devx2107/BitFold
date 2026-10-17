#include "bitio.h"
#include <algorithm>
namespace bitfold {
void readExact(Input& input, std::uint8_t* data, std::size_t size) {
    while (size) {
        const auto n = input.read(data, size);
        if (!n) throw Error(ErrorCode::InvalidFormat, "Unexpected end of file.");
        if (n > size) throw Error(ErrorCode::InternalError, "Invalid input adapter read.");
        data += n; size -= n;
    }
}
void BitWriter::put(std::uint8_t byte) {
    buffer_[used_++] = byte;
    if (used_ == buffer_.size()) { output_.write(buffer_.data(), used_); used_ = 0; }
}
void BitWriter::write(const Code& code) {
    bits_ = checkedAdd(bits_, code.size());
    for (auto bit : code) {
        byte_ |= static_cast<std::uint8_t>(bit << (7 - occupied_));
        if (++occupied_ == 8) { put(byte_); byte_ = 0; occupied_ = 0; }
    }
}
void BitWriter::finish() {
    if (occupied_) { put(byte_); byte_ = 0; occupied_ = 0; }
    if (used_) { output_.write(buffer_.data(), used_); used_ = 0; }
}
BitReader::BitReader(Input& input, std::uint64_t bits)
    : input_(input), remainingBytes_(bits / 8 + (bits % 8 != 0)), totalBits_(bits) {}
bool BitReader::read() {
    if (consumed_ == totalBits_) throw Error(ErrorCode::InvalidFormat, "Payload ended inside a symbol.");
    if (!remainingBits_) {
        if (at_ == size_) {
            size_ = static_cast<std::size_t>((std::min)(remainingBytes_, std::uint64_t(buffer_.size())));
            if (!size_) throw Error(ErrorCode::InvalidFormat, "Truncated payload.");
            readExact(input_, buffer_.data(), size_);
            remainingBytes_ -= size_; at_ = 0;
        }
        byte_ = buffer_[at_++]; remainingBits_ = 8;
    }
    ++consumed_;
    return ((byte_ >> --remainingBits_) & 1) != 0;
}
void BitReader::finish() {
    if (consumed_ != totalBits_) throw Error(ErrorCode::InvalidFormat, "Unused payload bits.");
    if (remainingBits_ && (byte_ & ((1U << remainingBits_) - 1U)))
        throw Error(ErrorCode::InvalidFormat, "Nonzero padding bits.");
    std::uint8_t extra{};
    if (input_.read(&extra, 1)) throw Error(ErrorCode::InvalidFormat, "Trailing bytes are not allowed.");
}
}
