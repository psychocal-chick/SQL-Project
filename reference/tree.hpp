#pragma once
#include "pager.hpp"
#include "record.hpp"
#include <functional>
#include <optional>
#include <unordered_set>

namespace mini {
enum class Action { Keep, Replace, Erase };
struct ScanStats {
    std::size_t branches = 0, leaves = 0, examined = 0;
};
struct CheckStats {
    std::size_t height = 0, branches = 0, leaves = 0, rows = 0;
};

// 0 号页为元数据。节点共用 8 字节页头，叶页存整行，内页存分隔键和孩子页号。
class Tree {
    static constexpr Byte leaf = 1, branch = 2;
    static constexpr std::size_t head = 8;
    static constexpr std::size_t maxKeys = (kPageSize - head) / 8;
    struct Entry { Key key; Id right; };
    using Entries = std::vector<Entry>;
    Pager pager_;
    Schema schema_;
    Id root_ = 1;

    static std::size_t count(const Page& p) { return read16(p.data() + 2); }
    static Id link(const Page& p) { return read32(p.data() + 4); }
    static void setLink(Page& p, Id id) { write32(p.data() + 4, id); }
    static void setCount(Page& p, std::size_t n) { write16(p.data() + 2, n); }
    static Page newLeaf(Id next) {
        Page p{};
        p[0] = leaf;
        setLink(p, next);
        return p;
    }
    static Page newBranch(Id first, const Entries& entries) {
        require(entries.size() <= maxKeys, "internal overflow");
        Page p{};
        p[0] = branch;
        setCount(p, entries.size());
        setLink(p, first);
        for (std::size_t i = 0; i < entries.size(); ++i) {
            writeKey(p.data() + head + i * 8, entries[i].key);
            write32(p.data() + head + i * 8 + 4, entries[i].right);
        }
        return p;
    }
    std::size_t leafCap() const { return (kPageSize - head) / schema_.width(); }
    const Byte* slot(const Page& p, std::size_t i) const {
        return p.data() + head + i * schema_.width();
    }
    Page node(Id id) {
        require(id > 0, "null page");
        Page p = pager_.get(id);
        require((p[0] == leaf && count(p) <= leafCap()) ||
                (p[0] == branch && count(p) > 0 && count(p) <= maxKeys), "invalid node");
        return p;
    }
    static Key separator(const Page& p, std::size_t i) {
        return readKey(p.data() + head + i * 8);
    }
    static Id child(const Page& p, std::size_t i) {
        return i == 0 ? link(p) : read32(p.data() + head + (i - 1) * 8 + 4);
    }

    // lower_bound：在叶页找到第一个 >= key 的槽。
    std::size_t lower(const Page& p, Key key) const {
        // LAB 3 BEGIN
        std::size_t lo = 0, hi = count(p);
        while (lo < hi) {
            auto mid = lo + (hi - lo) / 2;
            if (readKey(slot(p, mid)) < key) lo = mid + 1;
            else hi = mid;
        }
        return lo;
        // LAB 3 END
    }
    // upper_bound：相等的分隔键属于右子树。
    static std::size_t route(const Page& p, Key key) {
        // LAB 3 BEGIN
        std::size_t lo = 0, hi = count(p);
        while (lo < hi) {
            auto mid = lo + (hi - lo) / 2;
            if (separator(p, mid) <= key) lo = mid + 1;
            else hi = mid;
        }
        return lo;
        // LAB 3 END
    }

    // rows 包含了新插入的记录，按主键排序，恰有 leafCap()+1 行。
    Entry splitLeaf(Id id, Page& left, const Bytes& rows) {
        // LAB 4 BEGIN
        const auto w = schema_.width();
        const auto n = rows.size() / w, cut = n / 2;
        Page right = newLeaf(link(left));
        setCount(right, n - cut);
        std::copy(rows.begin() + cut * w, rows.end(), right.begin() + head);
        const auto rightId = pager_.allocate(right);
        setCount(left, cut);
        setLink(left, rightId);
        std::fill(left.begin() + head, left.end(), 0);
        std::copy_n(rows.begin(), cut * w, left.begin() + head);
        pager_.put(id, left);
        return {readKey(slot(right, 0)), rightId};
        // LAB 4 END
    }
    // 内页分裂时，中间键上移，原中间键右侧的孩子成为新页的第一个孩子。
    Entry splitBranch(Id id, Id first, const Entries& all) {
        // LAB 5 BEGIN
        const auto mid = all.size() / 2;
        Entries left(all.begin(), all.begin() + mid);
        Entries right(all.begin() + mid + 1, all.end());
        const Id rightId = pager_.allocate(newBranch(all[mid].right, right));
        pager_.put(id, newBranch(first, left));
        return {all[mid].key, rightId};
        // LAB 5 END
    }

    // 没有分裂就返回 nullopt。分裂只向上一层传递一个分隔键和新页号。
    std::optional<Entry> insertAt(Id id, Key key, const Bytes& row, unsigned depth) {
        require(depth <= 32, "invalid tree depth");
        Page p = node(id);
        const auto n = count(p);
        if (p[0] == leaf) {
            const auto i = lower(p, key);
            require(i == n || readKey(slot(p, i)) != key, "duplicate primary key");
            const auto w = schema_.width();
            if (n < leafCap()) {
                Byte* dst = p.data() + head + i * w;
                std::memmove(dst + w, dst, (n - i) * w);
                std::copy(row.begin(), row.end(), dst);
                setCount(p, n + 1);
                pager_.put(id, p);
                return std::nullopt;
            }
            Bytes rows(slot(p, 0), slot(p, n));
            rows.insert(rows.begin() + i * w, row.begin(), row.end());
            return splitLeaf(id, p, rows);
        }
        const auto i = route(p, key);
        auto split = insertAt(child(p, i), key, row, depth + 1);
        if (!split) return std::nullopt;
        Entries entries;
        for (std::size_t j = 0; j < n; ++j)
            entries.push_back({separator(p, j), child(p, j + 1)});
        entries.insert(entries.begin() + i, *split);
        if (entries.size() > maxKeys) return splitBranch(id, link(p), entries);
        pager_.put(id, newBranch(link(p), entries));
        return std::nullopt;
    }

public:
    Tree(const std::filesystem::path& path, std::size_t cache, const Schema& schema)
        : pager_(path, cache, true), schema_(schema) {
        pager_.allocate(schema_.header(root_));
        pager_.allocate(newLeaf(0));
        pager_.flush();
    }
    Tree(const std::filesystem::path& path, std::size_t cache)
        : pager_(path, cache, false), schema_(Schema::load(pager_.get(0))) {
        root_ = read32(pager_.get(0).data() + 8);
        require(root_ > 0 && root_ < pager_.count(), "invalid root");
    }
    const Schema& schema() const { return schema_; }
    IO stats() const { return pager_.stats(); }
    void flush() { pager_.flush(); }
    void insert(const Row& row) {
        const auto bytes = schema_.encode(row);
        auto split = insertAt(root_, readKey(bytes.data()), bytes, 1);
        if (split) {
            root_ = pager_.allocate(newBranch(root_, {*split}));
            pager_.put(0, schema_.header(root_));
        }
    }

    // 定位左端点后沿叶链访问。删除只在页内紧缩，不回收空页，分隔键仍是合法边界。
    template<class Visit>
    ScanStats scan(Range range, Visit visit) {
        ScanStats stats;
        if (range.empty()) return stats;
        Id id = root_;
        Page p = node(id);
        // fence 是当前子树右侧的上界。点查未命中时也无需多读一个叶页。
        std::int64_t fence = Range{}.hi;
        while (p[0] == branch) {
            require(++stats.branches <= 32, "cyclic tree");
            const auto i = route(p, Key(range.lo));
            if (i < count(p)) fence = separator(p, i);
            id = child(p, i);
            p = node(id);
        }
        std::size_t i = lower(p, Key(range.lo));
        const auto w = schema_.width();
        for (;;) {
            require(p[0] == leaf && ++stats.leaves < pager_.count(), "invalid leaf chain");
            bool dirty = false, done = false;
            while (i < count(p)) {
                Byte* dst = p.data() + head + w * i;
                const auto key = readKey(dst);
                if (key >= range.hi) { done = true; break; }
                ++stats.examined;
                Row row = schema_.decode(dst);
                const auto action = visit(row);
                if (action == Action::Erase) {
                    std::memmove(dst, dst + w, (count(p) - i - 1) * w);
                    setCount(p, count(p) - 1);
                    std::fill_n(p.data() + head + count(p) * w, w, Byte(0));
                    dirty = true;
                    continue; // 下一行已经移到当前槽
                }
                if (action == Action::Replace) {
                    const auto bytes = schema_.encode(row);
                    require(readKey(bytes.data()) == key, "cannot change primary key");
                    std::copy(bytes.begin(), bytes.end(), dst);
                    dirty = true;
                }
                ++i;
                if (std::int64_t(key) + 1 >= range.hi) { done = true; break; }
            }
            if (dirty) pager_.put(id, p);
            if (done || !link(p) || (stats.leaves == 1 && range.hi <= fence)) break;
            id = link(p);
            p = node(id);
            i = 0;
            // 叶链只记录页号，跨页后无法从父路径推出新的精确上界。
        }
        return stats;
    }

    // 从根独立遍历，校验叶链是否与中序次序一致。
    CheckStats check() {
        CheckStats st;
        std::unordered_set<Id> seen;
        std::vector<std::pair<Id, Id>> chain;
        std::function<void(Id, Range, std::size_t)> walk =
            [&](Id id, Range r, std::size_t depth) {
                require(depth <= 32 && seen.insert(id).second, "cycle or shared page");
                Page p = node(id);
                if (p[0] == leaf) {
                    if (st.height == 0) st.height = depth;
                    require(st.height == depth, "leaves at different depths");
                    chain.emplace_back(id, link(p));
                    ++st.leaves;
                    st.rows += count(p);
                    for (std::size_t i = 0; i < count(p); ++i) {
                        const auto k = readKey(slot(p, i));
                        require(r.lo <= k && k < r.hi, "leaf key out of order or range");
                        schema_.decode(slot(p, i));
                        r.lo = std::int64_t(k) + 1;
                    }
                    return;
                }
                ++st.branches;
                for (std::size_t i = 0; i < count(p); ++i) {
                    const auto k = separator(p, i);
                    require(r.lo < k && k < r.hi, "bad separator");
                    walk(child(p, i), {r.lo, k}, depth + 1);
                    r.lo = k;
                }
                walk(child(p, count(p)), r, depth + 1);
            };
        walk(root_, {}, 1);
        for (std::size_t i = 0; i < chain.size(); ++i)
            require(chain[i].second == (i + 1 < chain.size() ? chain[i+1].first : 0),
                    "broken leaf link");
        require(seen.size() + 1 == pager_.count(), "unreachable page");
        return st;
    }
};
} // namespace mini
