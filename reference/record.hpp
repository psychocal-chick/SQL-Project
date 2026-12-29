#pragma once
#include "bytes.hpp"
#include <variant>

namespace mini {
using Value = std::variant<Key, std::string>;
using Row = std::vector<Value>;

inline bool validName(const std::string& s) {
    auto head = [](char c) { return (c >= 'a' && c <= 'z') || c == '_'; };
    if (s.empty() || s.size() > 31 || !head(s.front())) return false;
    for (char c : s) if (!head(c) && !(c >= '0' && c <= '9')) return false;
    return true;
}

struct Column {
    std::string name;
    std::size_t limit; // 0 表示 INT，其他值为 CHAR(n) 的字节上限。
    std::size_t size() const { return limit == 0 ? 4 : 2 + limit; }
    void validate(const Value& v) const {
        require((limit == 0) == std::holds_alternative<Key>(v), "wrong type: " + name);
        if (limit) require(std::get<std::string>(v).size() <= limit, "too long: " + name);
    }
};

class Schema {
    std::vector<Column> cols_;
    std::size_t width_ = 0;
public:
    explicit Schema(std::vector<Column> cols) : cols_(std::move(cols)) {
        require(!cols_.empty() && cols_.size() <= 64, "expected 1..64 columns");
        require(cols_[0].limit == 0, "first column must be INT PRIMARY KEY");
        for (std::size_t i = 0; i < cols_.size(); ++i) {
            const auto& c = cols_[i];
            require(validName(c.name) && c.limit <= 1024, "invalid column definition");
            for (std::size_t j = 0; j < i; ++j)
                require(cols_[j].name != c.name, "duplicate column: " + c.name);
            width_ += c.size();
        }
        require(width_ <= 1022, "row too wide (max 1022 bytes)");
    }
    std::size_t width() const { return width_; }
    const std::vector<Column>& columns() const { return cols_; }
    std::size_t index(const std::string& name) const {
        for (std::size_t i = 0; i < cols_.size(); ++i)
            if (cols_[i].name == name) return i;
        throw std::runtime_error("unknown column: " + name);
    }

    Bytes encode(const Row& row) const {
        require(row.size() == cols_.size(), "wrong number of values");
        Bytes out(width_, 0);
        for (std::size_t i = 0; i < cols_.size(); ++i) cols_[i].validate(row[i]);
        // LAB 1 BEGIN
        std::size_t offset = 0;
        for (std::size_t i = 0; i < cols_.size(); ++i) {
            Byte* p = out.data() + offset;
            if (cols_[i].limit == 0) {
                writeKey(p, std::get<Key>(row[i]));
            } else {
                const auto& s = std::get<std::string>(row[i]);
                write16(p, s.size());
                std::memcpy(p + 2, s.data(), s.size());
            }
            offset += cols_[i].size();
        }
        // LAB 1 END
        return out;
    }

    Row decode(const Byte* p) const {
        Row row;
        for (const auto& c : cols_) {
            if (!c.limit) row.emplace_back(readKey(p));
            else {
                const auto n = read16(p);
                require(n <= c.limit, "corrupt CHAR length");
                row.emplace_back(std::string(reinterpret_cast<const char*>(p + 2), n));
            }
            p += c.size();
        }
        return row;
    }

    Page header(Id root) const {
        Page h{};
        std::memcpy(h.data(), "MSQLv001", 8);
        write32(h.data() + 8, root);
        write16(h.data() + 12, cols_.size());
        std::size_t off = 16;
        for (const auto& c : cols_) {
            write16(h.data() + off, c.limit);
            std::memcpy(h.data() + off + 2, c.name.data(), c.name.size());
            off += 34;
        }
        return h;
    }
    static Schema load(const Page& h) {
        require(std::memcmp(h.data(), "MSQLv001", 8) == 0, "wrong file format");
        const auto n = read16(h.data() + 12);
        require(n <= 64, "corrupt column count");
        std::vector<Column> cols;
        for (std::size_t i = 0; i < n; ++i) {
            const Byte* p = h.data() + 16 + i * 34;
            const char* s = reinterpret_cast<const char*>(p + 2);
            const auto end = std::find(s, s + 32, '\0');
            cols.push_back({std::string(s, end), read16(p)});
        }
        return Schema(std::move(cols));
    }
};
} // namespace mini
