#pragma once

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace mini {

using Byte = std::uint8_t;  //表示1字节（8位）的无符号整数
using Bytes = std::vector<Byte>; //某字段占用5个字节，那么Bytes就是一个长度为5的vector，里面存放着5个Byte类型的元素
using Key = std::int32_t;   //表示4字节（32位）的有符号整数，用于 id、score 等字段

// 从 offset 开始按小端序写入 4 字节，不改变数组长度或调用方的偏移量。
inline void writeKey(Bytes& out, std::size_t offset, Key value) {
    if (offset > out.size() || out.size() - offset < sizeof(Key)) {
        throw std::out_of_range("not enough space for INT");
    }
    const auto bits = static_cast<std::uint32_t>(value);
    for (std::size_t i = 0; i < sizeof(Key); ++i) {
        out[offset + i] = static_cast<Byte>(bits >> (8 * i));
    }
}

} // namespace mini
