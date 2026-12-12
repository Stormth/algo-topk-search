# 高级算法设计与分析 · 参考题 01：大量数据中的快速检索

Top-k 特征重叠检索工具：给定参考对象数据库与查询特征集合，返回共同特征数最多的前 k 个对象。

仓库提供两个可执行版本，**命令行参数与输出格式完全一致**，可直接对拍：

- **暴力基线（bruteforce，`src/main.cpp`）**：对每个查询扫描全部参考对象并计算特征交集大小，用于验证正确性与记录性能基线。
- **前缀树索引版（trie index，`src/topk_index.cpp`）**：只把查询特征插入字母树，参考库只扫一遍即可给所有查询计分；10 万级数据耗时约 0.77 s，比基线快约 60 倍。

暴力版还提供 `--intersect binary` 的二分求交对照模式（默认 `merge`），用于回答“把内层归并换成二分会不会更快”。实测在课程数据上反而慢 2.2~2.3 倍，见下文实验记录。

## 环境要求

- C++17 编译器（测试环境：g++ 8.1.0 / MinGW-w64，Windows；另在 macOS + Apple clang 上验证）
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
bin\search.exe --db student_data\01_search\medium_10k\reference.tsv --query student_data\01_search\medium_10k\queries.tsv --k 4 --out results_medium.tsv
```

`student_data\` 是仓库内的课程数据目录（`medium_10k`、`large_100k` 两套）。

## 参数说明

```powershell
bin\search.exe --db <reference.tsv> --query <queries.tsv> --k <N> [--out <results.tsv>] [--intersect merge|binary]
```

| 参数 | 说明 |
|---|---|
| `--db` | 参考对象数据库文件（TSV） |
| `--query` | 查询文件（TSV） |
| `--k` | 每个查询返回的最匹配对象数（正整数，默认 4） |
| `--out` | 输出结果文件（省略则打印到标准输出） |
| `--intersect` | 仅暴力版：交集算法，`merge`（默认，双指针归并）或 `binary`（逐元素二分查找，对照实验用） |
| `--rank` | 仅索引版：排名方式，`heap`（默认，大小为 k 的堆）或 `quick`（收集候选 + 自写快排，用于对照实验） |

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
2. 特征无权重；`overlap` 是共同特征的个数。正式数据中每个对象的特征互不重复（已抽检），
   因此实现只对特征排序、不做去重；若换用可能含重复特征的数据，需在解析时补回去重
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

大规模数据由课程提供，现已随仓库提交在 `student_data/01_search/`（提交 `e98f500`）：

| 数据集 | 参考对象 | 查询数 | 每对象特征数 |
|---|---|---|---|
| medium_10k | 10,000 | 200 | 40 |
| large_100k | 100,000 | 500 | 60 |

数据说明（见各目录下 `README.txt`）：每个查询含 45 个目标特征 + 10 个噪声特征，干扰项分别共享 30 / 20 / 10 个特征；按分数降序、同分按 `ref_id` 升序取前 4。

```powershell
bin\search.exe --db student_data\01_search\medium_10k\reference.tsv --query student_data\01_search\medium_10k\queries.tsv --k 4 --out results_medium.tsv
```

## 实验记录

### 暴力基线（Windows + g++ 8.1，见 `experiments/bruteforce_timing.tsv`）

| 数据集 | 规模 | 耗时 |
|---|---|---|
| medium_10k | 10,000 × 200 | 1.78 s |
| large_100k | 100,000 × 500 | **65.45 s** |

正确性抽查：large_100k 上 500 个查询的 rank 1 均为 overlap = 45（与数据包埋入的目标特征数一致）。

### 两个版本对比（同一台机器：macOS arm64 + Apple clang -O2）

| 数据集 | 暴力版 | 索引版 | 加速 | 峰值内存（暴力 / 索引） |
|---|---|---|---|---|
| medium_10k（10,000 × 200） | 1.24 s | **0.050 s** | **25×** | 24 MB / 4.6 MB |
| large_100k（100,000 × 500） | 48.66 s | **0.77 s** | **63×** | 247 MB / 14 MB |

原始数据见 `experiments/indexed_timing.tsv`。Windows 上基线 65.45 s 与本机 48.66 s 同量级，加速比可类比。

### 二分求交对照（负结果）

暴力版的 `--intersect` 选项可以在两种内层交集实现之间切换：

- `merge`（默认）：双指针归并，代价 `O(f_q + f_r)`；
- `binary`：遍历较短数组，在较长数组里 `binary_search`，代价
  `O(min(f_q,f_r) · log max(f_q,f_r))`。

两种实现的候选集完全相同（都扫描全库），所以这是纯粹的“内层比较次数”对照：

| 数据集 | 归并（默认） | 二分 | 倍数 | 峰值内存 |
|---|---|---|---|---|
| medium_10k（10,000 × 200） | 1.25 s | 2.87 s | **2.30× 慢** | 25 MB |
| large_100k（100,000 × 500） | 50.88 s | 112.84 s | **2.22× 慢** | 248 MB |

两种模式输出逐字节一致。原始数据见 `experiments/intersection_timing.tsv`。
本对照不建索引，两种模式的预处理（读文件、解析、排序）完全相同，耗时差异
全部来自查询阶段；表中记录的是端到端总耗时。不同批次耗时有约 5% 的波动
（机器负载、缓存状态），横向比较看倍数即可。

原因：课程数据每个查询有 33（medium）/55（large）个特征，每个对象有
40/60 个特征，两边长度相近。归并每比较一次至少排除一个元素，总共约
`f_q+f_r` 次；二分对每个查询特征都要花 `log₂ f_r` 次，总共约
`f_q·log₂ f_r` 次，比较次数约为归并的 2.7~2.9 倍。

二分只在“查询远短于对象”时占优。用 large_100k 的参考库，从课程查询中
按等距抽取 5/10/20/40/55 个特征，每组 50 条，只计交集、不含 top-k 和输出，实测：

| 查询特征数 | 5 | 10 | 20 | 40 | 55 |
|---|---|---|---|---|---|
| 二分 / 归并 | **0.73×** | 1.13× | 1.59× | 2.11× | 2.37× |

即 `f_q≈5` 时二分快约 27%，到 10 个特征已经变慢，40 个以上慢一倍多。
原始数据见 `experiments/intersection_crossover.tsv`。

结论：二分求交不是“更高级的查找”，用错位置会负优化。它真正有价值的位置
是“排序后定位 posting 区间”这类**缩小候选集**的场景，而不是替换两个
60 元素数组之间的归并——这也正是下一节 trie 索引版能快 50~60 倍的原因。

验证两种交集实现结果一致：

```powershell
bin\search.exe --db student_data\01_search\large_100k\reference.tsv --query student_data\01_search\large_100k\queries.tsv --k 4 --intersect merge  --out results_merge.tsv
bin\search.exe --db student_data\01_search\large_100k\reference.tsv --query student_data\01_search\large_100k\queries.tsv --k 4 --intersect binary --out results_binary.tsv
fc /b results_merge.tsv results_binary.tsv
```

## 索引版：前缀树（trie）

`src/topk_index.cpp` 是索引版实现，命令行参数与输出格式和暴力版完全一致。

### 思路

只索引"查询里出现过的特征"，不给整个参考库建索引：

1. 把 `queries.tsv` 的每个特征插入一棵字母树；字符串走完的那个节点上挂 query_id 列表（表示"该特征被哪些查询需要"）
2. 顺序扫描 `reference.tsv`：每个参考对象的每个特征拿去树上逐字符走，走到终端节点就说明命中了某个查询要的特征 → 给对应查询对该对象计 +1
3. 每个查询用大小为 k 的小顶堆保留前 k 名（分数相同按 `ref_id` 升序）；`--rank quick` 可切换为"收集全部候选 + 自写快速排序"的对照方案

索引规模只和查询特征有关：large_100k 上 500 个查询共 27,500 个特征，插入后 53,479 个树节点。

### 编译与运行

```powershell
g++ -O2 -std=c++17 -o bin\topk_index.exe src\topk_index.cpp

bin\topk_index.exe --db student_data\01_search\large_100k\reference.tsv --query student_data\01_search\large_100k\queries.tsv --k 4 --out results_large.tsv
```

### 与基线对拍

```powershell
bin\search.exe     --db student_data\01_search\large_100k\reference.tsv --query student_data\01_search\large_100k\queries.tsv --k 4 --out results_bf.tsv
bin\topk_index.exe --db student_data\01_search\large_100k\reference.tsv --query student_data\01_search\large_100k\queries.tsv --k 4 --out results_ix.tsv
fc /b results_bf.tsv results_ix.tsv
```

实测两份结果逐字节一致，且与 `data/large_100k_results.tsv`、`data/medium_10k_results.tsv` 也完全一致。

### 性能

与暴力版的耗时、内存对比见上文「实验记录 → 两个版本对比」。

## 目录结构

```
search_tool/
├── src/main.cpp              # 源码（暴力基线）
├── src/topk_index.cpp        # 源码（前缀树索引版）
├── bin/                      # 编译产物（不入库）
├── data/sample/              # 样例输入与标准答案
├── student_data/01_search/   # 课程大规模数据（medium_10k、large_100k）
├── experiments/              # 实验记录（耗时等）
└── README.md
```

## 路线图

- [x] 暴力基线：跑通样例与大规模数据，记录耗时
- [x] 前缀树索引：预处理建索引 + 扫描计票，与基线逐字节对拍一致
- [x] Top-k 优化：大小为 k 的堆选择
- [x] 预处理时间 / 查询时间 / 内存对比实验（见 `experiments/indexed_timing.tsv`）
- [x] 二分求交对照实验：长度相近时比归并慢 2.2~2.3 倍，并测出“短查询才占优”的交叉点（见 `experiments/intersection_*.tsv`）
