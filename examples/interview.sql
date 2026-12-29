-- 用 --demo 生成的目录。相同进程内后一条可能命中缓存，逻辑页数仍可比较。
CHECK TABLE students;
SELECT * FROM students WHERE id = 4080;
EXPLAIN ANALYZE SELECT * FROM students WHERE id = 4080;
SET FULLSCAN ON;
EXPLAIN ANALYZE SELECT * FROM students WHERE id = 4080;
SET FULLSCAN OFF;
EXPLAIN ANALYZE SELECT * FROM students WHERE id >= 4000 AND id < 4250 AND score >= 80;
EXPLAIN ANALYZE SELECT * FROM students WHERE score >= 80;
