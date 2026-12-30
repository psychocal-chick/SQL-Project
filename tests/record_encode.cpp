#include "record.hpp"

#include <iostream>
#include <stdexcept>
#include <string>

int main() {
    using namespace mini;
    const Schema student({{"id", 0}, {"name", 5}, {"score", 0}});
    if (student.width() != 15) {
        throw std::runtime_error("student width");
    }

    // 逐字节比较，避免只检查总长度而漏掉 score 的位置错误。
    auto check = [&](const std::string& name, const Bytes& expected) {
        const auto actual = student.encode({Key(-2), name, Key(408)});
        if (actual != expected) {
            throw std::runtime_error("unexpected layout for name [" + name + "]");
        }
    };
    //             id                  长度   姓名内容和填充               score
    check("",      {0xFE,0xFF,0xFF,0xFF, 0,0, 0,0,0,0,0,                   0x98,1,0,0});
    check("A",     {0xFE,0xFF,0xFF,0xFF, 1,0, 'A',0,0,0,0,                 0x98,1,0,0});
    check("ABCDE", {0xFE,0xFF,0xFF,0xFF, 5,0, 'A','B','C','D','E',         0x98,1,0,0});
    check(u8"张",  {0xFE,0xFF,0xFF,0xFF, 3,0, 0xE5,0xBC,0xA0,0,0,         0x98,1,0,0});

    // 两个相邻的定长字符串都未填满，最后一个整数仍须对齐到约定的偏移。
    const Schema other({{"id", 0}, {"a", 2}, {"b", 3}, {"score", 0}});
    const auto row = other.encode({Key(1), std::string("X"), std::string("Y"), Key(-1)});
    if (row != Bytes{1,0,0,0, 1,0,'X',0, 1,0,'Y',0,0, 0xFF,0xFF,0xFF,0xFF}) {
        throw std::runtime_error("adjacent CHAR fields");
    }

    auto rejected = [&](const Row& invalid, const std::string& reason) {
        try {
            student.encode(invalid);
        } catch (const std::runtime_error& error) {
            if (std::string(error.what()).find(reason) != std::string::npos) return;
            throw;
        }
        throw std::runtime_error("expected rejection for " + reason);
    };
    rejected({Key(1)}, "number of values");
    rejected({Key(1), Key(2), Key(3)}, "wrong type");
    rejected({Key(1), std::string(u8"张三"), Key(3)}, "too long");
    std::cout << "PASS: record encoding and input validation\n";
}
