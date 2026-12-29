#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace mini {
using Byte = std::uint8_t;
using Key = std::int32_t;
using Id = std::uint32_t;
using Bytes = std::vector<Byte>;
constexpr std::size_t kPageSize = 4096;
using Page = std::array<Byte, kPageSize>;

inline void require(bool ok, const std::string& why) {
    if (!ok) throw std::runtime_error(why);
}

// 磁盘字节序固定为小端。逐字节编码，不依赖结构体对齐。
inline std::uint16_t read16(const Byte* p) {
    return std::uint16_t(p[0] | (unsigned(p[1]) << 8));
}
inline void write16(Byte* p, std::size_t x) {
    require(x <= 65535, "uint16 overflow");
    p[0] = Byte(x);
    p[1] = Byte(x >> 8);
}
inline std::uint32_t read32(const Byte* p) {
    std::uint32_t x = 0;
    for (int i = 0; i < 4; ++i) x |= std::uint32_t(p[i]) << (8 * i);
    return x;
}
inline void write32(Byte* p, std::uint32_t x) {
    for (int i = 0; i < 4; ++i) p[i] = Byte(x >> (8 * i));
}
inline Key readKey(const Byte* p) {
    const auto x = read32(p);
    return x < 0x80000000u ? Key(x) : Key(std::int64_t(x) - (1LL << 32));
}
inline void writeKey(Byte* p, Key x) { write32(p, std::uint32_t(x)); }

struct Range {
    // 用 int64_t 表示半开区间，INT_MAX + 1 也不会溢出。
    std::int64_t lo = std::numeric_limits<Key>::min();
    std::int64_t hi = std::int64_t(std::numeric_limits<Key>::max()) + 1;
    bool empty() const { return lo >= hi; }
};
} // namespace mini
