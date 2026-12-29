# MiniSQL · 从 408 到可运行的小型数据库

C++17 单进程教学项目。把一条 SQL 从分词、绑定列、选择主键区间，一直跟到磁盘上的 4 KiB 页面。引擎仅依赖 C++ 标准库。它是为自学设计的独立实现，没有绑定特定院校的接口或评分标准。

**先跑参考版，再自己写六个小模块。** 只有 `practice/` 里的 TODO 是练习入口。两版共用 SQL 入口和同一份断言，切换版本只需换头文件搜索路径。建议把练习的修改、补测与实验数据留在自己的 Git 历史里。

## 第一次使用

解压，在含有 Makefile 的 MiniSQL 目录打开终端。需要支持 C++17 和 filesystem 的编译器。以下命令在 Linux 和 GCC 14.2 上验证过。

```sh
make demo
make test
make lab1
```

- `make demo` 编译参考版，生成一万条模拟学生记录，对比同一条点查的两条路径。每次创建新目录 demo-db-N，保留数据供复查。
- `make test` 运行参考版六组测试。应看到六行 PASS。
- `make lab1` 编译练习版。第一次出现 `FAIL lab1: TODO Lab 1` 和 make 非零退出是预期行为。打开 `practice/record.hpp`，找到 `Schema::encode`，用自己的实现替换 TODO 和 throw，再跑一次。只改练习版不会影响参考版。
- 没有 make 也可以用下面的 g++ 命令。

### Windows PowerShell 或只有 g++ 的环境

用支持 C++17 的较新 MinGW-w64 g++，在项目根目录执行。Windows 路径和命令供参考，此包未在 Windows 实机测试。Linux 下将可执行文件前缀换成 `./`。

```powershell
g++ -std=c++17 -O2 -Icommon -Ireference main.cpp -o minisql.exe
.\minisql.exe --demo
g++ -std=c++17 -O2 -Icommon -Ireference tests/labs.cpp -o ref-tests.exe
.\ref-tests.exe
g++ -std=c++17 -g -Icommon -Ipractice tests/labs.cpp -o lab-tests.exe
.\lab-tests.exe 1
```

每次修改头文件后要重新编译对应的程序。用 IDE 时选择 C++17，将 common 和 practice 加入头文件路径。要运行参考版就把 practice 换成 reference。两套头文件不要同时加入搜索路径。main.cpp 与 tests/labs.cpp 各自有一个 main，分成两个可执行目标。

## 练习路线

| 关卡 | 修改位置 | 看得见的验收结果 |
|---|---|---|
| 1 行编码 | practice/record.hpp · encode | 负数、UTF-8、定长槽和补零均正确 |
| 2 页缓存 | practice/pager.hpp · touch、evict | 容量 2，依次访问 A B A C，淘汰 B，重开仍读到写入值 |
| 3 页内二分 | practice/tree.hpp · lower、route | 分隔键相等时向右，范围左端点不会漏掉 |
| 4 叶页分裂 | practice/tree.hpp · splitLeaf | 单缓存页、左右插入、跨页删除后重插，叶链仍有序 |
| 5 内页分裂 | practice/tree.hpp · splitBranch | 宽行触发三层树，重启后逐个点查 3200 个主键 |
| 6 查询规划 | practice/predicate.hpp · plan | 主键范围与全扫结果相同，INT 边界没有溢出 |

按顺序运行 `make lab1` 到 `make lab6`，后面的测试依赖前面的实现。全部写完执行以下命令。

```sh
make labs
make practice
./try-minisql --demo
python3 tests/differential.py ./try-minisql
```

最后一行是可选的独立对照测试，需要带 sqlite3 模块的 Python 3。只测试两种引擎的共同语义。参考版的对应命令是 `make verify`。支持 ASan 和 UBSan 的环境还可用 `make sanitize` 检查参考版。修改源码后如需清理编译产物可运行 `make clean`，它保留数据文件。

## 自己运行 SQL

```sh
./minisql --dir school --file examples/students.sql
./minisql --dir school --file examples/reopen.sql
./minisql --dir school --cache 2
```

第一条用新的目录建表。第二条换进程重开，应该只剩 id 为 87、408 的两行。第三条进入交互模式，输入完整 SQL，以英文分号结尾。用 `EXIT;` 正常退出。以下查询针对 school 目录。

```sql
SHOW TABLES;
DESCRIBE students;
SELECT name, score FROM students WHERE id >= 80 AND score >= 90;
EXPLAIN SELECT * FROM students WHERE id = 408;
EXPLAIN ANALYZE SELECT * FROM students WHERE score >= 80;
CHECK TABLE students;
EXIT;
```

`--file -` 从标准输入按批处理读取，遇错返回非零，前面的语句不会回滚。交互模式每句后主动刷出，脚本在正常退出、切表、淘汰脏页等环节写回。不要让多个进程同时打开同一个表，不要保存敏感数据。演示数据可用 `./minisql --dir demo-db-1 --file examples/interview.sql` 继续查询，目录号以终端实际打印为准。

## 功能边界

- 支持 CREATE TABLE、单行 INSERT、SELECT 列投影、单列 UPDATE、DELETE。首列固定为 INT PRIMARY KEY，禁止修改主键。UPDATE 或 DELETE 省略 WHERE 会影响全部行。
- 条件为列名与字面量比较，用 AND 连接。支持 =、!=、<>、<、<=、>、>=。关键字与标识符忽略 ASCII 大小写。字符串用单引号，连续两个单引号表示原文中的一个单引号。支持 -- 行注释。
- INT 是 32 位有符号数。CHAR(n) 是本项目的定长槽，按 UTF-8 字节计长，保留实际长度，不做标准 SQL 的定长空格填充。全行最多 1022 字节，最多 64 列。标识符用 ASCII 字母、数字或下划线，首字符不能是数字，最长 31 字节。
- 支持多个表文件，一次只缓存一个表。仅主键聚簇索引，按键序扫描。没有 JOIN、聚合、NULL、二级索引、并发控制、WAL 或崩溃恢复。正常重开可读不代表断电安全。删除后保留页，不做合并或文件收缩。

## 继续阅读

- [动手练习与调试记录](docs/labs.md)
- [页格式、执行路径和设计取舍](docs/design.md)
- [复试演示、追问和个人扩展](docs/interview.md)
- [参考版测试记录](docs/results.txt)
