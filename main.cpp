#include "engine.hpp"
#include <iostream>
#include <sstream>

namespace {
using namespace mini;

void demo(std::size_t cache) {
    fs::path dir;
    for (int i = 1; ; ++i) {
        dir = "demo-db-" + std::to_string(i);
        if (fs::create_directory(dir)) break;
    }
    std::cout << "Directory: " << dir.string() << "\n";
    {
        Database db(dir, cache);
        db.execute("CREATE TABLE students (id INT PRIMARY KEY, name CHAR(24), score INT)", std::cout);
        std::ostringstream sink;
        for (int i = 1; i <= 10000; ++i) {
            sink.str("");
            db.execute("INSERT INTO students VALUES (" + std::to_string(i) +
                       ", 's" + std::to_string(i) + "', " + std::to_string(i % 101) + ")", sink);
        }
        db.flush();
    }
    // 每次新建连接，两个方案都从空的应用层缓存开始。
    for (bool force : {false, true}) {
        Database db(dir, cache);
        if (force) db.execute("SET FULLSCAN ON", std::cout);
        const std::string sql = "EXPLAIN ANALYZE SELECT name FROM students WHERE id = 4080";
        std::cout << "> " << sql << ";\n";
        db.execute(sql, std::cout);
    }
    Database db(dir, cache);
    for (const auto* sql : {
             "CHECK TABLE students",
             "SELECT * FROM students WHERE id >= 4079 AND id <= 4081",
             "EXPLAIN ANALYZE SELECT * FROM students WHERE id >= 4000 AND id < 4250 AND score >= 80",
             "UPDATE students SET score = 100 WHERE id = 4080",
             "SELECT * FROM students WHERE id = 4080"}) {
        std::cout << "> " << sql << ";\n";
        db.execute(sql, std::cout);
    }
    db.flush();
}

void usage() {
    std::cout << "minisql [--dir PATH] [--cache PAGES] [--file SCRIPT|-] [--demo]\n"
                 "Interactive SQL ends with ;   Exit with EXIT;\n";
}
} // namespace

int main(int argc, char** argv) {
    try {
        mini::fs::path dir = "data";
        std::string file;
        std::size_t cache = 16;
        bool runDemo = false, customDir = false;
        for (int i = 1; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--demo") runDemo = true;
            else if (arg == "--help") { usage(); return 0; }
            else if (arg == "--dir" && i+1 < argc) { dir = argv[++i]; customDir = true; }
            else if (arg == "--file" && i+1 < argc) file = argv[++i];
            else if (arg == "--cache" && i+1 < argc) {
                std::string s = argv[++i];
                auto end = s.data() + s.size();
                auto v = std::from_chars(s.data(), end, cache);
                mini::require(v.ec == std::errc{} && v.ptr == end && cache >= 1 && cache <= 65536,
                              "expected 1..65536 cache pages");
            } else { usage(); return 2; }
        }
        if (runDemo) {
            mini::require(file.empty() && !customDir, "--demo creates a fresh demo-db-N directory");
            demo(cache);
            return 0;
        }
        std::ifstream script;
        if (!file.empty() && file != "-") {
            script.open(file);
            mini::require(script.is_open(), "cannot open SQL script");
        }
        std::istream& input = script.is_open() ? script : std::cin;
        const bool interactive = file.empty();
        if (interactive) usage();
        mini::Database db(dir, cache);
        std::string sql;
        for (;;) {
            if (interactive) std::cout << "sql> " << std::flush;
            if (!mini::readStatement(input, sql)) break;
            try {
                if (!db.execute(sql, std::cout)) break;
                if (interactive) db.flush();
            } catch (const std::ios_base::failure&) {
                throw;
            } catch (const std::runtime_error& e) {
                if (!interactive) throw;
                std::cerr << "Error: " << e.what() << '\n';
            }
        }
        db.flush();
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }
}
