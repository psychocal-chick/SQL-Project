"""可选外部对照。引擎不链接 SQLite，只有这个测试用 Python 标准库 sqlite3。"""
import difflib
import random
import sqlite3
import subprocess
import sys
import tempfile
from pathlib import Path

exe = Path(sys.argv[1] if len(sys.argv) > 1 else "./minisql").resolve()
rng = random.Random(408)
oracle = sqlite3.connect(":memory:")
sql_lines, expected = [], []
live = set()
totals = dict(select=0, insert=0, update=0, delete=0)


def issue(sql):
    op = sql.split()[0].lower()
    sql_lines.append(sql + ";")
    if op in totals:
        totals[op] += 1
    if op == "select":
        # MiniSQL 以主键升序扫描。给对照查询显式指定 ORDER BY。
        cur = oracle.execute(sql + " order by id")
        expected.append("\t".join(col[0] for col in cur.description))
        rows = cur.fetchall()
        expected.extend("\t".join(str(x) for x in row) for row in rows)
        expected.append(f"{len(rows)} row(s)")
    elif op == "create":
        oracle.execute(sql)
        expected.append("created t")
    elif op == "set":
        expected.append("fullscan=" + sql.split()[-1])
    else:
        cur = oracle.execute(sql)
        expected.append(f"{cur.rowcount} row(s)")


def insert(k):
    label = rng.choice(["甲", "beta", "C''s;note", "foo--bar", ""])
    issue(f"insert into t values ({k},'{label}',{rng.randint(-5,100)})")
    live.add(k)


def compare(folder, cache, batch):
    proc = subprocess.run([str(exe), "--dir", folder, "--cache", str(cache), "--file", "-"],
                          input="\n".join(sql_lines), text=True, encoding="utf-8",
                          capture_output=True, timeout=40)
    if proc.returncode:
        raise RuntimeError(proc.stderr)
    got = proc.stdout.splitlines()
    if got != expected:
        delta = difflib.unified_diff(expected, got, fromfile="sqlite", tofile="minisql", n=2)
        raise AssertionError("batch " + str(batch) + "\n" + "\n".join(list(delta)[:25]))
    sql_lines.clear()
    expected.clear()


with tempfile.TemporaryDirectory() as folder:
    issue("create table t (id int primary key, label char(150), score int)")
    initial = list(range(-350,351)) + [-2147483648, 2147483647]
    rng.shuffle(initial)
    for k in initial:
        insert(k)
    for batch, cache in enumerate([1, 3, 16, 2, 1, 64]):
        # 每批调用新进程，验证跨进程重开与不同缓存容量。
        issue("select * from t")
        issue("set fullscan " + ("on" if batch == 2 else "off"))
        for _ in range(250):
            lo = rng.randint(-420,420)
            hi = lo + rng.randint(0,70)
            k = rng.choice([lo, 2147483647, -2147483648, 0])
            pred = rng.choice([
                f"id >= {lo} and id <= {hi} and score <> 10",
                f"id > {lo} and id < {hi} and score >= 17",
                f"id = {k}", f"id < {k} and id >= {k}",
                f"id >= {lo} and id <= {hi} and label != '甲'",
                f"id >= {lo} and id <= {hi} and id != {lo+1}",
                "score = 42", "label = 'C''s;note' and score > 89"])
            action = rng.randrange(10)
            if action <= 4:
                issue("select id, label, score from t where " + pred)
            elif action <= 6:
                issue(f"update t set score = {rng.randint(0,100)} where " + pred)
            elif action == 7:
                issue("delete from t where " + pred)
                live = {r[0] for r in oracle.execute("select id from t")}
            else:
                if lo not in live:
                    insert(lo)
                else:
                    issue(f"select label from t where id = {lo}")
        issue("select * from t")
        compare(folder, cache, batch)
    # 直接重启后检查结构，防止最后一批只在缓存中正确。
    result = subprocess.run([str(exe), "--dir", folder, "--file", "-"], input="check table t;",
                            capture_output=True, text=True, check=True, timeout=20)
    if not result.stdout.rstrip().endswith(f"rows={len(live)}"):
        raise AssertionError(result.stdout)
    print("PASS SQLite differential, seed=408, 6 batches,", totals)
    print(result.stdout.strip())
