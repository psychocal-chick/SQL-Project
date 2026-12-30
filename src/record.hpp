#pragma once

#include "bytes.hpp"
#include "row.hpp"

#include <cstddef>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace mini {

// student 示例：id 和 score 各占 4 字节，name 占 2 字节长度和 n 字节内容区。
struct Column {
    std::string name;
    std::size_t limit;  // 0 表示 INT，正数表示 CHAR(n) 的字节上限 n。
    // std::size_t 是无符号整数类型。

    // 返回这一列在一条记录中占用的字节数。
    std::size_t size() const {
        if (limit == 0) {  // INT 列，例如 id 和 score。
            return sizeof(Key);
        } else {
            return limit + 2;  // 另用 2 字节保存字符串的实际字节数。
        }
    }
};

// 一张表的列定义，顺序与建表时一致。
class Schema {
    std::vector<Column> columns_;

public:
    explicit Schema(const std::vector<Column>& columns) : columns_(columns) {}

    // 返回一条完整记录的固定字节数。每列的存储宽度由 Column::size() 给出。
    // 例：student(id INT, name CHAR(5), score INT) 的行宽为 15 字节。
    std::size_t width() const {//返回一条完整记录的固定字节数
        std::size_t cnt = 0;
        for (const auto& celement : columns_) {
            cnt += celement.size();
        }
        return cnt;
    }

    // 检验用户插入的 一行数据 是否符合表定义。若不符合，抛出异常。
    void validate(const Row& row) const {
        // row.size() 是值的个数，width() 才是整条记录的固定字节数。
        if (row.size() != columns_.size()) {
            throw std::runtime_error("wrong number of values");
        }

        for (std::size_t i = 0; i < columns_.size(); ++i) {
            if (columns_[i].limit == 0) {  // INT 列
                if (!std::holds_alternative<Key>(row[i])) {
                    throw std::runtime_error("wrong type of value");
                }
            } else {  // CHAR(n) 列
                if (!std::holds_alternative<std::string>(row[i])) {
                    throw std::runtime_error("wrong type of value");
                }
                // CHAR(n) 的内容最多占 n 字节。
                const auto& str = std::get<std::string>(row[i]);
                if (str.size() > columns_[i].limit) {
                    throw std::runtime_error("string value too long");
                }
            }
        }
    }

    // 将一行数据编码为 width() 字节的定长记录，整数和字符串长度采用小端序。
    Bytes encode(const Row& row) const{
        //用到 writeKey(Bytes& out, std::size_t offset, Key value);（在bytes.hpp中）
        // out：要写入数据的目标字节数组
        //offset： 从数组的哪个下标开始写 
        //value	要写入的整数

        validate(row); //先校验 row
        Bytes result(width(), 0); //创建一个长度为 width() 的字节数组
        std::size_t offset = 0; //记录当前写入的偏移量
        for (std::size_t i = 0; i < columns_.size(); ++i) {
            if (columns_[i].limit == 0) { // INT 列
                Key value = std::get<Key>(row[i]);
                writeKey(result, offset, value); //写入整数（写在result数组当中）
                offset += sizeof(Key); //更新偏移量
            } 
            
            else { // CHAR(n) 列
                const auto& str = std::get<std::string>(row[i]);
                //写入字符串的长度（2字节）
                std::uint16_t str_len = static_cast<std::uint16_t>(str.size()); // 长度字段固定为 16 位，str.size() 的类型宽度取决于平台。
                //16b = 2B ----> 2个Byte 存储！也就是Bytes两个存储单位（需要消耗两个下标）

                result[offset] = static_cast<Byte>(str_len & 0xFF); //存储低字节

                result[offset + 1] = static_cast<Byte>((str_len >> 8) & 0xFF); //存储高字节
                offset += 2; //更新偏移量（因为存储占用两个存储单位）

                //-----------上面是存储字符串的长度----------------

                //写入字符串内容
                for (std::size_t j = 0; j < str.size(); ++j) {  
                    //字符串的一个元素是1B，相比存储长度很容易！
                    // 字符串内容按原始字节顺序复制，包括 UTF-8 的多字节字符。
                    result[offset + j] = static_cast<Byte>(str[j]);
                }
                // 只复制实际内容，但要跳过整个定长内容区。剩余字节保持初始化时的 0。
                offset += columns_[i].limit;
            }
        }
        return result;
    }
};

} // namespace mini
