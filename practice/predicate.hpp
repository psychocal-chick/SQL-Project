#pragma once
#include "record.hpp"

namespace mini {
enum class Op { Eq, Ne, Lt, Le, Gt, Ge };
struct Condition {
    std::size_t col;
    Op op;
    Value value;

    bool matches(const Row& row) const {
        const auto& x = row[col];
        switch (op) {
            case Op::Eq: return x == value;
            case Op::Ne: return x != value;
            case Op::Lt: return x < value;
            case Op::Le: return x <= value;
            case Op::Gt: return x > value;
            case Op::Ge: return x >= value;
        }
        throw std::logic_error("invalid operator");
    }
};

// 只提取能缩小连续主键区间的条件。执行时仍需对每一行检查完整的 WHERE。
inline Range plan(const std::vector<Condition>& conditions) {
    Range r;
    // TODO Lab 6  将主键上的 AND 条件求交，保留 int64_t 半开区间。
    throw std::logic_error("TODO Lab 6");
    return r;
}
} // namespace mini
