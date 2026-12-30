#pragma once

#include "bytes.hpp"

#include <string>
#include <variant>
#include <vector>

namespace mini {

// 一格的实际值。INT 列（如 id 和 score）统一使用 Key。
using Value = std::variant<Key, std::string>;

// 按表中列的顺序存放一行值，例如 Row{Key(-2), std::string("A"), Key(408)}。
using Row = std::vector<Value>;

} // namespace mini
