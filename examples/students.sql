-- 在一个新目录运行。重复建表会报 table exists，不会覆盖旧数据。
CREATE TABLE students (
    id INT PRIMARY KEY,
    name CHAR(24),
    score INT
);
INSERT INTO students VALUES (408, '林晓', 85);
INSERT INTO students VALUES (12, 'Sam''s;Note', 76);
INSERT INTO students VALUES (87, '小鹿', 91);
SHOW TABLES;
DESCRIBE students;
SELECT * FROM students;
UPDATE students SET score = 90 WHERE id = 408;
SELECT name, score FROM students WHERE id >= 80 AND score >= 90;
EXPLAIN ANALYZE SELECT * FROM students WHERE id = 408;
DELETE FROM students WHERE id = 12;
CHECK TABLE students;
