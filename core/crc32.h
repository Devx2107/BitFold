#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
namespace bitfold {
class Crc32 {
    std::uint32_t value_ = 0xffffffffU;
    static const std::array<std::uint32_t, 256>& table() {
        static const auto data = [] {
            std::array<std::uint32_t, 256> result{};
            for (std::uint32_t i = 0; i < 256; ++i) {
                auto c = i;
                for (int b = 0; b < 8; ++b) c = (c >> 1) ^ ((c & 1) ? 0xedb88320U : 0U);
                result[i] = c;
            }
            return result;
        }();
        return data;
    }
public:
    void update(const std::uint8_t* bytes, std::size_t size) {
        const auto& t = table();
        for (std::size_t i = 0; i < size; ++i) value_ = t[(value_ ^ bytes[i]) & 255] ^ (value_ >> 8);
    }
    std::uint32_t value() const { return value_ ^ 0xffffffffU; }
};
}
