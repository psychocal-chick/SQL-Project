#include "engine.hpp"
#include <iostream>
#include <numeric>
#include <random>
#include <sstream>

using namespace mini;
namespace {
void check(bool ok, const std::string& detail) {
    if (!ok) throw std::runtime_error("check failed: " + detail);
}
template<class Func>
void rejected(Func f, const std::string& reason) {
    try { f(); }
    catch (const std::runtime_error& e) {
        check(std::string(e.what()).find(reason) != std::string::npos,
              "expected '" + reason + "', got '" + e.what() + "'");
        return;
    }
    throw std::runtime_error("missing error: " + reason);
}

void lab1(const fs::path&) {
    Schema s({{"id", 0}, {"name", 5}, {"score", 0}});
    Row r{Key(-2), std::string("A"), Key(408)};
    Bytes expected{254,255,255,255, 1,0,65,0,0,0,0, 152,1,0,0};
    check(s.width() == 15 && s.encode(r) == expected, "layout or padding");
    check(s.decode(expected.data()) == r, "decode");
    for (auto k : {INT32_MIN, -1, 0, INT32_MAX}) {
        Row row{Key(k), std::string("张"), Key(100)};
        check(s.decode(s.encode(row).data()) == row, "signed key / UTF-8");
    }
    rejected([&] { s.encode({Key(1), std::string("张三"), Key(9)}); }, "too long");
    rejected([&] { s.encode({Key(1), Key(5), Key(8)}); }, "wrong type");
    rejected([&] { s.encode({Key(1)}); }, "number of values");
    check(Schema::load(s.header(42)).width() == s.width(), "schema header");
}

void lab2(const fs::path& dir) {
    const auto file = dir / "cache.bin";
    {
        Pager p(file, 2, true);
        Page a{}, b{}, c{};
        a[0] = 11; b[0] = 22; c[0] = 33;
        p.allocate(a); p.allocate(b);
        check(p.get(0)[0] == 11, "get page A");
        p.allocate(c);
        check(p.stats().writes == 1, "write dirty B before eviction");
        check(p.get(0)[0] == 11 && p.stats().reads == 0, "hit A after touch");
        check(p.get(1)[0] == 22 && p.stats().reads == 1, "read B from file");
        a[0] = 55;
        p.put(0, a);
        p.flush();
    }
    Pager p(file, 1, false);
    for (Id id : {0,1,2,0}) check(p.get(id)[0] == std::array<int,3>{55,22,33}[id], "reopen");
    check(p.stats().writes == 0, "do not write clean pages");
    rejected([&] { p.get(3); }, "bounds");
}

std::vector<Key> keys(Tree& t, Range range = {}) {
    std::vector<Key> result;
    t.scan(range, [&](const Row& row) {
        result.push_back(std::get<Key>(row[0]));
        return Action::Keep;
    });
    return result;
}

void lab3(const fs::path& dir) {
    // 手工写两叶一根，区分“插入有序”和“分隔键相等时向右”。
    const auto file = dir / "route.msq";
    {
        Schema schema({{"id", 0}});
        Pager p(file, 2, true);
        p.allocate(schema.header(3));
        for (int i = 0; i < 2; ++i) {
            Page leaf{};
            leaf[0] = 1;
            write16(leaf.data()+2, 2);
            write32(leaf.data()+4, i == 0 ? 2 : 0);
            writeKey(leaf.data()+8, i == 0 ? -8 : 5);
            writeKey(leaf.data()+12, i == 0 ? 0 : 11);
            p.allocate(leaf);
        }
        Page root{};
        root[0] = 2;
        write16(root.data()+2, 1);
        write32(root.data()+4, 1);
        writeKey(root.data()+8, 5);
        write32(root.data()+12, 2);
        p.allocate(root);
        p.flush();
    }
    Tree t(file, 2);
    check(t.check().rows == 4, "fixture");
    check(keys(t, {5,6}) == std::vector<Key>{5}, "equal separator routes right");
    check(keys(t, {-1,11}) == std::vector<Key>({0,5}), "cross-leaf range");
    check(keys(t, {1,5}).empty() && keys(t, {12,13}).empty(), "absent key");
    t.insert({Key(2)});
    t.insert({Key(-12)});
    t.insert({Key(9)});
    rejected([&] { t.insert({Key(5)}); }, "duplicate");
    check(t.check().rows == 7, "sorted insert");
}

Schema wide() { return Schema({{"id", 0}, {"note", 1000}}); }
void add(Tree& t, int k) { t.insert({Key(k), std::string("v") + std::to_string(k)}); }
void lab4(const fs::path& dir) {
    auto file = dir / "split.msq";
    {
        Tree t(file, 1, wide()); // 每个叶子仅能存 4 行
        for (int i = 0; i < 60; ++i) add(t, i);
        for (int i = -1; i >= -20; --i) add(t, i);
        auto st = t.check();
        check(st.height == 2 && st.leaves >= 20 && st.rows == 80, "leaf split + new root");
        check(keys(t).size() == 80, "full scan must not stop at leaf 2");
        check(keys(t, {1,50}).size() == 49, "range across many pages");
        t.scan({2,42}, [](Row&) { return Action::Erase; });
        check(t.check().rows == 40 && keys(t, {2,42}).empty(), "empty leaves");
        for (int i = 41; i >= 2; --i) add(t, i);
        check(t.check().rows == 80, "reuse empty leaf after deleting separators");
        t.flush();
    }
    Tree t(file, 3);
    std::vector<Key> expect(80);
    std::iota(expect.begin(), expect.end(), -20);
    check(keys(t) == expect, "leaf chain after restart");
}

void lab5(const fs::path& dir) {
    auto file = dir / "deep.msq";
    std::vector<Key> all(3200);
    std::iota(all.begin(), all.end(), -1600);
    {
        auto order = all;
        std::mt19937 rng(408);
        std::shuffle(order.begin(), order.end(), rng);
        Tree t(file, 3, wide());
        for (auto k : order) add(t, k);
        check(t.check().height == 3, "internal split creates height 3");
        t.flush();
    }
    Tree t(file, 1);
    check(t.check().rows == all.size() && keys(t) == all, "height 3 restart, cache=1");
    for (auto k : all) {
        auto got = keys(t, {k, k + 1});
        check(got.size() == 1 && got[0] == k, "route key " + std::to_string(k));
    }
    t.scan({-800,800}, [](Row&) { return Action::Erase; });
    check(t.check().rows == 1600 && keys(t).size() == 1600, "post-delete structure");
    for (int k = -800; k < 800; ++k) add(t, k);
    check(t.check().rows == 3200 && keys(t) == all, "reinsert after delete");
}

void lab6(const fs::path& dir) {
    check(plan({{0,Op::Gt,Key(INT32_MAX)}}).empty(), "INT_MAX + 1");
    check(plan({{0,Op::Lt,Key(INT32_MIN)}}).empty(), "INT_MIN");
    check(plan({{0,Op::Eq,Key(INT32_MAX)}}).hi == 2147483648LL, "inclusive max");
    check(plan({{0,Op::Ge,Key(3)}, {0,Op::Le,Key(2)}}).empty(), "contradiction");
    auto r = plan({{0,Op::Gt,Key(5)}, {0,Op::Le,Key(9)}, {0,Op::Ne,Key(7)},
                   {1,Op::Eq,std::string("x")}});
    check(r.lo == 6 && r.hi == 10, "intersection and residual filter");
    Database db(dir, 2);
    auto run = [&](const std::string& sql) {
        std::ostringstream out;
        db.execute(sql, out);
        return out.str();
    };
    run("CREATE TABLE t (id INT PRIMARY KEY, x CHAR(12), score INT)");
    for (int i = 1; i <= 400; ++i)
        run("insert into t values (" + std::to_string(i) + ",'old'," + std::to_string(i%2) + ")");
    run("insert into t values (-2147483648, 'A;B''s', 0)");
    run("insert into t values (2147483647, '尾', 1)");
    check(run("select x from t where id = -2147483648") == "x\nA;B's\n1 row(s)\n", "escaped quote");
    check(run("select x from t where id = 2147483647") == "x\n尾\n1 row(s)\n", "max point");
    auto query = "select id from t where id >= 123 and id <= 130 and score = 1 and id != 127";
    auto expected = run(query);
    check(expected == "id\n123\n125\n129\n3 row(s)\n", "projection + filters");
    auto report = run(std::string("explain analyze ") + query);
    check(report.find("PK_RANGE") != std::string::npos &&
          report.find("examined=8 matched=3") != std::string::npos, "range plan");
    run("set fullscan on");
    check(run(query) == expected, "same query with forced scan");
    run("set fullscan off");
    check(run("update t set x = 'ok' where score = 1 and id < 1000") == "200 row(s)\n", "update");
    check(run("delete from t where x = 'ok'") == "200 row(s)\n", "delete");
    rejected([&] { run("update t set id = 1"); }, "primary key");
    rejected([&] { run("insert into t values (2, 'y', 1)"); }, "duplicate");
    rejected([&] { run("delete from t where id=4 garbage"); }, "unexpected");
    rejected([&] { run("select bad from t"); }, "unknown column");
    rejected([&] { run("select * from t where id = '1'"); }, "comparison type");
    rejected([&] { run("delete from t where id = 2147483648"); }, "out of range");
    rejected([&] { run("create table t (x int primary key)"); }, "table exists");
    run("create table other (num int primary key)");
    check(run("show tables") == "other\nt\n", "catalog");
    check(run("check table t").find("rows=202") != std::string::npos, "switch back to t");
    check(run("delete from t") == "202 row(s)\n", "delete all");
    check(run("select * from t") == "id\tx\tscore\n0 row(s)\n", "empty scan");
    std::istringstream input("-- demo\n select 'a;--b''c';\n EXIT;  ");
    std::string sql;
    check(readStatement(input, sql) && sql.find("a;--b''c") != std::string::npos,
          "semicolon inside quoted value");
    check(readStatement(input, sql) && !readStatement(input, sql), "statement count");
    db.flush();
}
} // namespace

int main(int argc, char** argv) {
    if (argc > 2 || (argc == 2 && (std::string(argv[1]).size() != 1 ||
            argv[1][0] < '1' || argv[1][0] > '6'))) return 2;
    const int first = argc == 2 ? argv[1][0] - '0' : 1;
    const int last = argc == 2 ? first : 6;
    using Lab = void (*)(const fs::path&);
    Lab labs[] = {lab1,lab2,lab3,lab4,lab5,lab6};
    for (int i = first; i <= last; ++i) {
        fs::path temp;
        bool created = false;
        try {
            for (int j = 0; ; ++j) {
                temp = fs::temp_directory_path() / ("minisql-lab-" + std::to_string(j));
                if (fs::create_directory(temp)) { created = true; break; }
            }
            labs[i-1](temp);
            fs::remove_all(temp);
            std::cout << "PASS lab" << i << '\n';
        } catch (const std::exception& ex) {
            std::cerr << "FAIL lab" << i << ": " << ex.what() << '\n';
            std::error_code ec;
            if (created) fs::remove_all(temp, ec);
            return 1;
        }
    }
}
