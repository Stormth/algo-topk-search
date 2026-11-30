# 高级算法设计与分析 · 参考题 01：大量数据中的快速检索

Top-k 特征重叠检索工具：给定参考对象数据库与查询特征集合，返回共同特征数最多的前 k 个对象。

当前版本为**暴力基线（bruteforce）**：对每个查询扫描全部参考对象并计算特征交集大小，用于验证正确性与记录性能基线，后续将加入倒排索引优化版。

## 环境要求

- C++17 编译器（测试环境：g++ 8.1.0 / MinGW-w64，Windows）
- 无第三方依赖

## 快速开始（分步操作）

以下命令均在 **PowerShell** 中执行（按 `Win + R`，输入 `powershell`，回车打开）。

### 第 1 步：进入项目文件夹

```powershell
cd "D:\Study\高级算法设计与分析\大作业\search_tool"
```

`cd` 即"进入该文件夹"。回车后提示符显示 `search_tool` 即成功。

### 第 2 步：编译（生成可运行的程序）

```powershell
g++ -O2 -std=c++17 -o bin\search.exe src\main.cpp
```

含义：用 g++ 把源代码 `src\main.cpp` 编译成程序 `bin\search.exe`。

- 什么都不显示 = 成功
- **只有改过代码后**才需要重新执行；`bin\search.exe` 已编译好时可跳过

### 第 3 步：运行小样例

```powershell
bin\search.exe --db data\sample\reference.tsv --query data\sample\queries.tsv --k 4 --out data\sample\results.tsv
```

含义：运行程序——`--db` 指定数据库文件，`--query` 指定查询文件，`--k 4` 每个查询取前 4 名，`--out` 指定结果输出到哪。

回车后输出：

```
done: 3 refs, 2 queries, k=4
```

### 第 4 步：查看结果

```powershell
Get-Content data\sample\results.tsv
```

```
query_id	rank	ref_id	overlap
Q1	1	R2	3
Q1	2	R1	2
Q2	1	R3	2
Q2	2	R1	1
```

即：查询 Q1 与对象 R2 共有 3 个特征排第 1，与 R1 共有 2 个特征排第 2……

### 第 5 步（可选）：跑课程大数据

```powershell
bin\search.exe --db ..\student_data\01_search\medium_10k\reference.tsv --query ..\student_data\01_search\medium_10k\queries.tsv --k 4 --out results_medium.tsv
```

`..\` 表示上一级目录（课程数据包 `student_data` 与本项目同级）。

## 参数说明

```powershell
bin\search.exe --db <reference.tsv> --query <queries.tsv> --k <N> --out <results.tsv>
```

| 参数 | 说明 |
|---|---|
| `--db` | 参考对象数据库文件（TSV） |
| `--query` | 查询文件（TSV） |
| `--k` | 每个查询返回的最匹配对象数（正整数，默认 4） |
| `--out` | 输出结果文件（省略则打印到标准输出） |

## 输入格式

两列 TSV，首行为表头，特征以英文逗号分隔：

**reference.tsv**

```
ref_id	features
R1	a,b,c,d
R2	a,b,f
```

**queries.tsv**

```
query_id	features
Q1	a,b,f,x
```

## 输出格式

```
query_id	rank	ref_id	overlap
Q1	1	R2	3
Q1	2	R1	2
```

排序与输出规则：

1. 每个查询按 `overlap`（共同特征数）降序；分数相同按 `ref_id` 字典序升序
2. 重复特征只计一次；特征无权重
3. 仅输出 `overlap > 0` 的结果，每个查询最多 `k` 条
4. `rank` 从 1 开始

## 样例

`data/sample/` 为课程说明中的小样例（3 个参考对象、2 个查询）：

| 文件 | 说明 |
|---|---|
| `data/sample/reference.tsv` | 输入：数据库 |
| `data/sample/queries.tsv` | 输入：查询 |
| `data/sample/expected_results.tsv` | 标准答案（k=4） |
| `data/sample/results.tsv` | 程序输出 |

验证：

```powershell
bin\search.exe --db data\sample\reference.tsv --query data\sample\queries.tsv --k 4 --out data\sample\results.tsv
# results.tsv 与 expected_results.tsv 逐行一致
```

## 测试数据

大规模数据由课程提供（`student_data/01_search/`，不入库）：

| 数据集 | 参考对象 | 查询数 | 每对象特征数 |
|---|---|---|---|
| medium_10k | 10,000 | 200 | 40 |
| large_100k | 100,000 | 500 | 60 |

```powershell
bin\search.exe --db ..\student_data\01_search\medium_10k\reference.tsv --query ..\student_data\01_search\medium_10k\queries.tsv --k 4 --out results_medium.tsv
```

## 实验记录：暴力基线耗时

见 `experiments/bruteforce_timing.tsv`（g++ -O2，本机）：

| 数据集 | 规模 | 耗时 |
|---|---|---|
| medium_10k | 10,000 × 200 | 1.78 s |
| large_100k | 100,000 × 500 | **65.45 s** |

正确性抽查：large_100k 上 500 个查询的 rank 1 均为 overlap = 45（与数据包埋入的目标特征数一致）。

## 目录结构

```
search_tool/
├── src/main.cpp              # 源码（暴力基线）
├── bin/search.exe            # 编译产物（不入库）
├── data/sample/              # 样例输入与标准答案
├── experiments/              # 实验记录（耗时等）
└── README.md
```

## 路线图

- [x] 暴力基线：跑通样例与大规模数据，记录耗时
- [ ] 倒排索引：预处理建索引 + 查询计票，与基线对拍正确性
- [ ] Top-k 优化（阈值剪枝 / 堆选择）
- [ ] 预处理时间 / 查询时间 / 内存对比实验与报告
