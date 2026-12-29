#pragma once
#include "predicate.hpp"
#include <charconv>
#include <cctype>
#include <istream>

namespace mini {
// 按分号读完整语句，处理字符串内分号、连续两个单引号和 -- 行注释。
inline bool readStatement(std::istream& in, std::string& sql) {
    sql.clear();
    bool quoted = false;
    char c;
    while (in.get(c)) {
        if (!quoted && c == '-' && in.peek() == '-') {
            in.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
            sql += ' ';
            continue;
        }
        if (!quoted && c == ';') {
            if (sql.find_first_not_of(" \t\r\n") != std::string::npos) return true;
            sql.clear();
            continue;
        }
        sql += c;
        if (c == '\'') {
            if (quoted && in.peek() == '\'') sql += char(in.get());
            else quoted = !quoted;
        }
    }
    require(sql.find_first_not_of(" \t\r\n") == std::string::npos,
            quoted ? "unclosed string" : "missing semicolon");
    return false;
}

enum class Kind { Word, Number, String, Symbol, End };
struct Token { Kind kind; std::string text; };
class Lexer {
    const std::string sql_;
    std::size_t pos_ = 0;
    unsigned char peek() const { return pos_ < sql_.size() ? sql_[pos_] : 0; }
public:
    explicit Lexer(std::string sql) : sql_(std::move(sql)) {}
    Token next() {
        while (std::isspace(peek())) ++pos_;
        if (pos_ == sql_.size()) return {Kind::End, "<end>"};
        const auto begin = pos_;
        const unsigned char c = sql_[pos_++];
        if (std::isalpha(c) || c == '_') {
            while (std::isalnum(peek()) || peek() == '_') ++pos_;
            auto s = sql_.substr(begin, pos_ - begin);
            for (auto& ch : s) ch = char(std::tolower(static_cast<unsigned char>(ch)));
            return {Kind::Word, s};
        }
        if (std::isdigit(c) || (c == '-' && std::isdigit(peek()))) {
            while (std::isdigit(peek())) ++pos_;
            return {Kind::Number, sql_.substr(begin, pos_ - begin)};
        }
        if (c == '\'') {
            std::string s;
            while (pos_ < sql_.size()) {
                const char ch = sql_[pos_++];
                if (ch != '\'') s += ch;
                else if (peek() == '\'') { s += '\''; ++pos_; }
                else return {Kind::String, s};
            }
            throw std::runtime_error("unclosed string");
        }
        if (((c == '<' || c == '>' || c == '!') && peek() == '=') ||
            (c == '<' && peek() == '>')) ++pos_;
        return {Kind::Symbol, sql_.substr(begin, pos_ - begin)};
    }
};

enum class Command { Create, Insert, Select, Update, Delete, Show, Describe, Check,
                     Fullscan, Exit };
struct Filter { std::string column; Op op; Value value; };
struct Statement {
    Command command = Command::Select;
    std::string table, target;
    std::vector<Column> columns;
    Row values;
    std::vector<std::string> projection; // 空表示 *
    std::vector<Filter> where;
    bool explain = false, analyze = false, enabled = false;
};

// 递归下降，整句解析通过才交给执行器，避免无效语句先产生部分效果。
class Parser {
    Lexer lexer_;
    Token tok_;
    void advance() { tok_ = lexer_.next(); }
    bool take(const std::string& s) {
        if ((tok_.kind != Kind::Word && tok_.kind != Kind::Symbol) || tok_.text != s)
            return false;
        advance();
        return true;
    }
    void expect(const std::string& s) {
        require(take(s), "expected " + s + " near " + tok_.text);
    }
    std::string name() {
        require(tok_.kind == Kind::Word && validName(tok_.text), "expected identifier");
        auto s = tok_.text;
        advance();
        return s;
    }
    Key number() {
        require(tok_.kind == Kind::Number, "expected INT");
        Key x{};
        const auto* first = tok_.text.data();
        auto result = std::from_chars(first, first + tok_.text.size(), x);
        require(result.ec == std::errc{} && result.ptr == first + tok_.text.size(),
                "INT out of range");
        advance();
        return x;
    }
    Value value() {
        if (tok_.kind == Kind::String) {
            auto s = tok_.text;
            advance();
            return s;
        }
        return number();
    }
    Op op() {
        if (take("=")) return Op::Eq;
        if (take("!=") || take("<>")) return Op::Ne;
        if (take("<")) return Op::Lt;
        if (take("<=")) return Op::Le;
        if (take(">")) return Op::Gt;
        if (take(">=")) return Op::Ge;
        throw std::runtime_error("expected comparison");
    }
    void filters(Statement& s) {
        if (take("where")) {
            do { s.where.push_back({name(), op(), value()}); } while (take("and"));
        }
    }
    void create(Statement& s) {
        s.command = Command::Create;
        expect("table");
        s.table = name();
        expect("(");
        do {
            auto column = name();
            std::size_t limit = 0;
            if (take("char")) {
                expect("(");
                const auto n = number();
                require(n >= 1 && n <= 1024, "bad CHAR width");
                limit = std::size_t(n);
                expect(")");
            } else expect("int");
            if (s.columns.empty()) {
                expect("primary");
                expect("key");
            }
            s.columns.push_back({column, limit});
        } while (take(","));
        expect(")");
    }
public:
    explicit Parser(const std::string& text) : lexer_(text), tok_(lexer_.next()) {}
    Statement parse() {
        Statement s;
        if (take("create")) create(s);
        else if (take("insert")) {
            s.command = Command::Insert;
            expect("into");
            s.table = name();
            expect("values");
            expect("(");
            do { s.values.push_back(value()); } while (take(","));
            expect(")");
        } else if (take("update")) {
            s.command = Command::Update;
            s.table = name();
            expect("set");
            s.target = name();
            expect("=");
            s.values.push_back(value());
            filters(s);
        } else if (take("delete")) {
            s.command = Command::Delete;
            expect("from");
            s.table = name();
            filters(s);
        } else if (take("show")) {
            expect("tables");
            s.command = Command::Show;
        } else if (take("describe")) {
            s.command = Command::Describe;
            s.table = name();
        } else if (take("check")) {
            expect("table");
            s.command = Command::Check;
            s.table = name();
        } else if (take("set")) {
            expect("fullscan");
            s.command = Command::Fullscan;
            s.enabled = take("on");
            if (!s.enabled) expect("off");
        } else if (take("exit") || take("quit")) {
            s.command = Command::Exit;
        } else {
            s.explain = take("explain");
            s.analyze = s.explain && take("analyze");
            expect("select");
            if (!take("*")) {
                do { s.projection.push_back(name()); } while (take(","));
            }
            expect("from");
            s.table = name();
            filters(s);
        }
        require(tok_.kind == Kind::End, "unexpected token: " + tok_.text);
        return s;
    }
};
} // namespace mini
