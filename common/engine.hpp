#pragma once
#include "sql.hpp"
#include "tree.hpp"
#include <memory>
#include <ostream>

namespace mini {
namespace fs = std::filesystem;
class Database {
    fs::path dir_;
    std::size_t cache_;
    std::string active_;
    std::unique_ptr<Tree> tree_;
    bool fullscan_ = false;

    fs::path path(const std::string& table) const { return dir_ / (table + ".msq"); }
    Tree& open(const std::string& table) {
        if (!tree_ || active_ != table) {
            flush();
            auto next = std::make_unique<Tree>(path(table), cache_);
            active_ = table;
            tree_ = std::move(next);
        }
        return *tree_;
    }
    static void showValue(std::ostream& out, const Value& v) {
        if (auto k = std::get_if<Key>(&v)) { out << *k; return; }
        for (char c : std::get<std::string>(v)) {
            if (c == '\t') out << "\\t";
            else if (c == '\n') out << "\\n";
            else if (c == '\r') out << "\\r";
            else if (c == '\\') out << "\\\\";
            else out << c;
        }
    }
    static std::string strategy(Range r) {
        if (r.empty()) return "EMPTY";
        if (r.lo == Range{}.lo && r.hi == Range{}.hi) return "FULL_SCAN";
        if (r.hi - r.lo == 1) return "PK_POINT";
        return "PK_RANGE";
    }
    void query(Tree& tree, const Statement& s, std::ostream& out) {
        const auto& schema = tree.schema();
        std::vector<Condition> conditions;
        for (const auto& f : s.where) {
            auto i = schema.index(f.column);
            require((schema.columns()[i].limit == 0) == std::holds_alternative<Key>(f.value),
                    "wrong comparison type");
            conditions.push_back({i, f.op, f.value});
        }
        std::size_t target = 0;
        std::vector<std::size_t> projection;
        if (s.command == Command::Update) {
            target = schema.index(s.target);
            require(target != 0, "cannot change primary key");
            schema.columns()[target].validate(s.values[0]);
        } else if (s.command == Command::Select) {
            for (const auto& name : s.projection) projection.push_back(schema.index(name));
            if (projection.empty())
                for (std::size_t i = 0; i < schema.columns().size(); ++i) projection.push_back(i);
        }
        const auto range = fullscan_ ? Range{} : plan(conditions);
        if (s.explain) {
            out << "plan=" << strategy(range) << " range=[" << range.lo << ',' << range.hi << ")\n";
            if (!s.analyze) return;
        } else if (s.command == Command::Select) {
            for (std::size_t i = 0; i < projection.size(); ++i)
                out << (i ? "\t" : "") << schema.columns()[projection[i]].name;
            out << '\n';
        }
        std::size_t matched = 0;
        const auto before = tree.stats();
        const auto stats = tree.scan(range, [&](Row& row) {
            for (const auto& c : conditions) if (!c.matches(row)) return Action::Keep;
            ++matched;
            if (s.command == Command::Delete) return Action::Erase;
            if (s.command == Command::Update) {
                row[target] = s.values[0];
                return Action::Replace;
            }
            if (!s.analyze) {
                for (std::size_t i = 0; i < projection.size(); ++i) {
                    if (i) out << '\t';
                    showValue(out, row[projection[i]]);
                }
                out << '\n';
            }
            return Action::Keep;
        });
        if (s.analyze) {
            const auto after = tree.stats();
            out << "branch_pages=" << stats.branches << " leaf_pages=" << stats.leaves
                << " examined=" << stats.examined << " matched=" << matched
                << " cache_hits=" << after.hits - before.hits
                << " file_reads=" << after.reads - before.reads << '\n';
        } else out << matched << " row(s)\n";
    }
public:
    Database(fs::path dir, std::size_t cache) : dir_(std::move(dir)), cache_(cache) {
        fs::create_directories(dir_);
    }
    void flush() { if (tree_) tree_->flush(); }
    bool execute(const std::string& sql, std::ostream& out) {
        const auto s = Parser(sql).parse();
        switch (s.command) {
            case Command::Exit: return false;
            case Command::Fullscan:
                fullscan_ = s.enabled;
                out << "fullscan=" << (fullscan_ ? "on" : "off") << '\n';
                break;
            case Command::Show: {
                std::vector<std::string> tables;
                for (const auto& f : fs::directory_iterator(dir_)) {
                    if (f.is_regular_file() && f.path().extension() == ".msq" &&
                        validName(f.path().stem().string()))
                        tables.push_back(f.path().stem().string());
                }
                std::sort(tables.begin(), tables.end());
                for (const auto& t : tables) out << t << '\n';
                break;
            }
            case Command::Create: {
                Schema schema(s.columns);
                flush();
                auto next = std::make_unique<Tree>(path(s.table), cache_, schema);
                active_ = s.table;
                tree_ = std::move(next);
                out << "created " << active_ << '\n';
                break;
            }
            case Command::Insert:
                open(s.table).insert(s.values);
                out << "1 row(s)\n";
                break;
            case Command::Describe: {
                const auto& cols = open(s.table).schema().columns();
                for (std::size_t i = 0; i < cols.size(); ++i) {
                    out << cols[i].name << ' ';
                    if (cols[i].limit) out << "CHAR(" << cols[i].limit << ')';
                    else out << "INT";
                    out << (i == 0 ? " PRIMARY KEY\n" : "\n");
                }
                break;
            }
            case Command::Check: {
                const auto st = open(s.table).check();
                out << "OK height=" << st.height << " branches=" << st.branches
                    << " leaves=" << st.leaves << " rows=" << st.rows << '\n';
                break;
            }
            default: query(open(s.table), s, out);
        }
        return true;
    }
};
} // namespace mini
