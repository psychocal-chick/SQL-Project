#pragma once
#include "bytes.hpp"
#include <filesystem>
#include <fstream>
#include <list>
#include <unordered_map>

namespace mini {
struct IO {
    std::uint64_t hits = 0, misses = 0, reads = 0, writes = 0;
};

// get 返回副本，改动后显式 put。递归分裂时，淘汰缓存页不会让上层引用悬空。
class Pager {
    struct Frame {
        Page bytes;
        bool dirty;
        std::list<Id>::iterator pos;
    };
    std::fstream file_;
    std::size_t capacity_;
    Id count_ = 0;
    std::list<Id> lru_; // front 最新，back 最旧
    std::unordered_map<Id, Frame> frames_;
    IO io_;

    void writeBack(Id id, Frame& f) {
        if (!f.dirty) return;
        file_.seekp(std::streamoff(id) * kPageSize);
        file_.write(reinterpret_cast<const char*>(f.bytes.data()), kPageSize);
        f.dirty = false;
        ++io_.writes;
    }
    void touch(Frame& f) {
        // LAB 2 BEGIN
        lru_.splice(lru_.begin(), lru_, f.pos);
        // LAB 2 END
    }
    void evict() {
        // LAB 2 BEGIN
        const Id id = lru_.back();
        auto it = frames_.find(id);
        writeBack(id, it->second);
        frames_.erase(it);
        lru_.pop_back();
        // LAB 2 END
    }
    void add(Id id, const Page& bytes, bool dirty) {
        if (frames_.size() == capacity_) evict();
        lru_.push_front(id);
        frames_.emplace(id, Frame{bytes, dirty, lru_.begin()});
    }

public:
    Pager(const std::filesystem::path& path, std::size_t capacity, bool create)
        : capacity_(capacity) {
        require(capacity_ >= 1, "cache needs at least one page");
        require(create != std::filesystem::exists(path), create ? "table exists" : "table not found");
        auto mode = std::ios::binary | std::ios::in | std::ios::out;
        if (create) mode |= std::ios::trunc;
        file_.exceptions(std::ios::badbit | std::ios::failbit);
        file_.open(path, mode);
        auto size = std::filesystem::file_size(path);
        require(size % kPageSize == 0 && size / kPageSize <= std::numeric_limits<Id>::max(),
                "invalid file size");
        count_ = Id(size / kPageSize);
    }
    Pager(const Pager&) = delete;
    Pager& operator=(const Pager&) = delete;
    ~Pager() { try { flush(); } catch (...) {} } // 正常退出路径应显式调用 flush()
    Id count() const { return count_; }
    IO stats() const { return io_; }

    Page get(Id id) {
        require(id < count_, "page id out of bounds");
        auto it = frames_.find(id);
        if (it != frames_.end()) {
            ++io_.hits;
            touch(it->second);
            return it->second.bytes;
        }
        ++io_.misses;
        Page bytes{};
        file_.seekg(std::streamoff(id) * kPageSize);
        file_.read(reinterpret_cast<char*>(bytes.data()), kPageSize);
        ++io_.reads;
        add(id, bytes, false);
        return bytes;
    }
    void put(Id id, const Page& bytes) {
        require(id < count_, "page id out of bounds");
        auto it = frames_.find(id);
        if (it == frames_.end()) add(id, bytes, true);
        else {
            it->second.bytes = bytes;
            it->second.dirty = true;
            touch(it->second);
        }
    }
    Id allocate(const Page& page) {
        require(count_ < std::numeric_limits<Id>::max(), "file too large");
        add(count_, page, true);
        return count_++;
    }
    void flush() {
        for (auto& pair : frames_) writeBack(pair.first, pair.second);
        file_.flush();
    }
};
} // namespace mini
