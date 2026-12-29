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
    // LAB 6 BEGIN
    for (const auto& c : conditions) {
        if (c.col != 0 || c.op == Op::Ne) continue;
        const std::int64_t k = std::get<Key>(c.value);
        switch (c.op) {
            case Op::Eq:
                r.lo = std::max(r.lo, k);
                r.hi = std::min(r.hi, k + 1);
                break;
            case Op::Gt: r.lo = std::max(r.lo, k + 1); break;
            case Op::Ge: r.lo = std::max(r.lo, k); break;
            case Op::Lt: r.hi = std::min(r.hi, k); break;
            case Op::Le: r.hi = std::min(r.hi, k + 1); break;
            case Op::Ne: break;
        }
    }
    // LAB 6 END
    return r;
}
} // namespace mini
