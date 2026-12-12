# 高级算法设计与分析 · 参考题 01：大量数据中的快速检索

Top-k 特征重叠检索工具：给定参考对象数据库与查询特征集合，返回共同特征数最多的前 k 个对象。

仓库用**三条路线**实现同一问题，命令行参数与输出格式一致，可以逐字节对拍：

- **归并基线**（`src/main.cpp`，默认）：每个查询扫描全部参考对象，双指针归并求交；作为正确性基准和性能下限。
- **二分求交**（`src/main.cpp --intersect binary`）：同样扫描全库，但把内层交集换成“短数组的每个元素在长数组里二分查找”；用于回答“二分是不是更快”。
- **trie 索引**（`src/topk_index.cpp`）：只把**查询特征**插入前缀树，参考库只扫一遍就能给所有查询计分。

环境要求：C++17 编译器（Windows g++ 8.1 / MinGW-w64，macOS Apple clang 均验证过），无第三方依赖。

## 性能速览

同一台机器顺序运行（macOS arm64 + Apple clang `-O2`），数字为**端到端总耗时**，包含读文件、解析、top-k 和输出：

| 路线 | 运行方式 | medium_10k（10k×200） | large_100k（100k×500） | 峰值内存（medium / large） | 相对归并（medium / large） |
|---|---|---|---|---|---|
| 归并基线 | `search`（默认） | 1.24 s | 48.62 s | 23.5 MB / 237 MB | 1× / 1× |
| 二分求交 | `search --intersect binary` | 2.64 s | 107.44 s | 23.5 MB / 237 MB | **2.13× / 2.21× 慢** |
| trie 索引 | `topk_index` | **0.06 s** | **0.77 s** | **4.4 MB / 14.4 MB** | **21× / 63× 快** |

- 三份输出**逐字节一致**，也都与 `data/medium_10k_results.tsv`、`data/large_100k_results.tsv` 一致。
- 耗时随机器负载有约 5% 波动；主表原始数据见 `experiments/three_way_timing.tsv`。
- 结论先说：**把内层归并换成二分是负优化（约 2.2 倍慢）；真正的数量级提升来自“减少候选对象数”（trie 索引）**。

## 三条路线

### 1. 归并基线（`src/main.cpp`）

对每个查询遍历全部 R 个对象，两个有序特征数组用双指针归并求交，再对命中按“分数降序、`ref_id` 升序”排序取前 k。

```
单查询：O(R·f + h log h)       h = 命中数
整体：  O(Q·R·f + Σ h_q log h_q)
```

- 不建任何索引，预处理只有读文件 + 特征排序；
- 内存主要花在保存全部参考对象的特征字符串上（large_100k 约 237 MB）；
- 优点是正确的基准，缺点是每个查询都要把 R 扫一遍。

### 2. 二分求交（`--intersect binary`）

候选集和归并版完全相同（仍是全库扫描），只把内层交集换成：

> 遍历较短数组的每个元素，在较长数组里做 `binary_search`。

```
单查询：O(R·min(f_q,f_r)·log max(f_q,f_r) + h log h)
```

课程数据是 33 个查询特征对 40 个对象特征（medium）、55 对 60（large），两边长度相近。归并每比较一次至少排除一个元素，约 `f_q+f_r` 次；二分对每个查询特征都要花 `log₂ f_r` 次，比较次数约为归并的 2.7~2.9 倍，实测慢 2.13 倍（medium）/ 2.21 倍（large）。

二分只在“查询远短于对象”时占优。用 large_100k 的参考库，从课程查询中按等距抽取不同数量的特征（每组 50 条，只计交集、不含 top-k 和输出）：

| 查询特征数 | 5 | 10 | 20 | 40 | 55 |
|---|---|---|---|---|---|
| 二分 / 归并 | **0.73×** | 1.13× | 1.59× | 2.11× | 2.37× |

即 5 个特征时二分快约 27%，到 10 个特征已经变慢，40 个以上慢一倍多。原始数据见 `experiments/intersection_crossover.tsv`。

这个实现保留在仓库里，是为了用实验说明：**“更聪明的查找”不能替代“更少的候选”**。它适合查询极短、对象很长的场景，不适合课程数据这种长度相近的集合。

### 3. trie 索引（`src/topk_index.cpp`）

不索引整个参考库，只索引查询特征：

1. 把 `queries.tsv` 的每个特征插入一棵字母树，终端节点挂上“哪些查询需要这个特征”（`qids`）；
2. 顺序扫描 `reference.tsv`，每个参考特征拿去树上逐字符走；走到终端就给对应查询对该对象的得分 +1；
3. 每个查询用大小为 k 的小顶堆保留前 k 名（同分按 `ref_id` 升序）。

```
预处理：O(Q·f) 建树（毫秒级）
查询：  全库扫一遍 O(R·f + 命中数)
```

large_100k 上 500 个查询共 27,500 个查询特征，建树后 53,479 个节点，峰值内存 14.4 MB。

为什么这么快？以 large_100k 为例：**约 50 万个不同特征，平均每个特征只出现 12 次**（medium_10k 更稀疏：9.8 万个特征，平均约 4 次）；查询特征也几乎互不重复（27,500 个里 26,759 个不同）。因此：

- 归并/二分要处理 `Q×R = 5000 万` 个 (查询, 对象) 对；
- trie 只做 `R×f = 600 万` 次特征查树，每个特征通常很快 miss，命中时也只加到少数几个查询上。

这是“查询侧索引”：预处理只和查询有关，所以构建极便宜、内存只随查询特征增长；代价是每次仍要把参考库扫一遍。如果查询集合很大或参考库经常更新，这是需要权衡的地方（见下文）。

## 快速开始

以下命令在仓库根目录执行（Windows PowerShell；macOS/Linux 把 `bin\xxx.exe` 换成 `bin/xxx`、反斜杠换成正斜杠即可）。

### 1. 编译

确保 `bin` 目录存在，然后分别编译两个程序：

```powershell
mkdir bin   # 已存在可跳过（会提示目录已存在）
g++ -O2 -std=c++17 -o bin\search.exe src\main.cpp
g++ -O2 -std=c++17 -o bin\topk_index.exe src\topk_index.cpp
```

### 2. 跑样例

```powershell
bin\search.exe --db data\sample\reference.tsv --query data\sample\queries.tsv --k 4 --out data\sample\results.tsv
```

输出（stderr）：

```
intersect: merge
done: 3 refs, 2 queries, k=4
```

查看 `data\sample\results.tsv`：

```
query_id	rank	ref_id	overlap
Q1	1	R2	3
Q1	2	R1	2
Q2	1	R3	2
Q2	2	R1	1
```

与 `data\sample\expected_results.tsv` 完全一致。

### 3. 跑课程数据（三条路线各一遍）

```powershell
bin\search.exe     --db student_data\01_search\large_100k\reference.tsv --query student_data\01_search\large_100k\queries.tsv --k 4 --intersect merge  --out results_merge.tsv
bin\search.exe     --db student_data\01_search\large_100k\reference.tsv --query student_data\01_search\large_100k\queries.tsv --k 4 --intersect binary --out results_binary.tsv
bin\topk_index.exe --db student_data\01_search\large_100k\reference.tsv --query student_data\01_search\large_100k\queries.tsv --k 4 --out results_trie.tsv
```

### 4. 对拍

```powershell
fc /b results_merge.tsv results_binary.tsv
fc /b results_merge.tsv results_trie.tsv
```

两次都应输出“找不到差异”（或 `FC: no differences encountered`）。macOS/Linux 用：

```bash
diff results_merge.tsv results_binary.tsv && diff results_merge.tsv results_trie.tsv
```

## 参数说明

| 程序 | 参数 | 说明 |
|---|---|---|
| `search` / `topk_index` | `--db` | 参考对象数据库文件（TSV） |
| `search` / `topk_index` | `--query` | 查询文件（TSV） |
| `search` / `topk_index` | `--k` | 每个查询返回的最匹配对象数（正整数，默认 4） |
| `search` / `topk_index` | `--out` | 输出结果文件（省略则打印到标准输出） |
| `search` | `--intersect` | 交集算法：`merge`（默认，双指针归并）或 `binary`（逐元素二分） |
| `topk_index` | `--rank` | 排名方式：`heap`（默认，大小为 k 的堆）或 `quick`（收集候选 + 自写快排，对照实验用） |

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
Q2	c,g,z
```


## 输出格式

```
query_id	rank	ref_id	overlap
Q1	1	R2	3
Q1	2	R1	2
```

排序与输出规则：

1. 每个查询按 `overlap`（共同特征数）降序；分数相同按 `ref_id` 字典序升序；
2. 特征无权重，按集合语义计分（重复特征只计一次）。正式数据已保证无重复；实现只排序、未额外去重，若输入可能重复需先 `unique`。
3. 只输出 `overlap > 0` 的结果，每个查询最多 `k` 条；
4. `rank` 从 1 开始。

## 样例

`data/sample/` 是课程说明中的小样例（3 个参考对象、2 个查询）：

| 文件 | 说明 |
|---|---|
| `data/sample/reference.tsv` | 输入：数据库 |
| `data/sample/queries.tsv` | 输入：查询 |
| `data/sample/expected_results.tsv` | 标准答案（k=4） |

## 测试数据

课程提供的数据已放在 `student_data/01_search/`（随仓库提供）：

| 数据集 | 参考对象 | 查询数 | 每对象特征数 | 每个查询的 top-4 埋入 overlap |
|---|---|---|---|---|
| medium_10k | 10,000 | 200 | 40 | 28 / 20 / 12 / 6 |
| large_100k | 100,000 | 500 | 60 | 45 / 30 / 20 / 10 |

每个查询由目标特征（28 或 45 个）+ 噪声特征（5 或 10 个）组成，干扰项按上表共享特征。正确性抽查：large_100k 的 500 个 rank 1 全部是 overlap = 45，与埋入值一致。

## 取舍：预处理、查询与内存

| 路线 | 预处理 | 查询 | 额外内存 | 适用场景 |
|---|---|---|---|---|
| 归并基线 | 解析 + 特征排序 | 每查询全扫，O(R·f) | 无额外结构 | 基线、对拍、Q 很小 |
| 二分求交 | 解析 + 特征排序 | 每查询全扫，比较更多 | 无额外结构 | 查询远短于对象 |
| trie 索引 | 建查询 trie，O(Q·f) | 全库扫一遍，O(R·f + 命中) | O(Q·f)，约 15 MB | 批量查询、内存紧 |

三点说明：

1. **trie 的预处理很便宜，是因为它只索引查询**。500 个查询只有 2.75 万个特征，建树是毫秒级；换来的代价是查询阶段仍要扫全部 600 万个参考特征。
2. **如果把索引建在参考侧**（每个特征一条 posting list），查询可以只访问命中特征的对象。我们做过一个临时原型：500 个查询的查询阶段约 46 ms（单查询约 0.1 ms），但建表约 1.5 s、峰值内存约 370 MB；Q=500 时总成本仍不如 trie，Q 很大时才值得。这部分未纳入仓库，作为后续方向。
3. **预处理成本与查询效率的取舍**取决于 Q 和内存预算：Q 很小、内存紧时，归并基线最省事；Q 是几百到几千、要求低内存时，trie 是当前最优；Q 上万且内存充足时，参考侧倒排索引可能更合适。

## 实验记录

| 文件 | 内容 |
|---|---|
| `experiments/three_way_timing.tsv` | 本页主表：三条路线在 medium/large 上的耗时与峰值内存（2026-12-12，同机顺序运行） |
| `experiments/intersection_crossover.tsv` | 二分/归并随查询特征数 5→55 的交叉实验 |
| `experiments/bruteforce_timing.tsv` | 早期 Windows + g++ 8.1 的基线耗时 |
| `experiments/indexed_timing.tsv` | 早期 merge vs trie 的对照（2026-12-04） |

不同批次的绝对耗时会有约 5% 波动（机器负载、缓存状态），横向比较看倍数；主表统一用 `three_way_timing.tsv` 的数据。

## 正确性验证

三条路线输出逐字节一致，且与 `data/*_results.tsv` 一致；已在 sample、medium_10k、large_100k 三套数据上验证。除上面的 `fc /b` 外，还可以直接和标准答案比：

```powershell
fc /b results_merge.tsv data\large_100k_results.tsv
fc /b results_trie.tsv  data\large_100k_results.tsv
```

实现细节上，三份代码遵循同一套解析规则：跳过表头、按第一个 Tab 切两列、去掉 `\r`、特征按逗号切分后排序；输出都按“分数降序、同分 `ref_id` 升序”做确定性 tie-break，所以结果可以逐字节比较。

## 目录结构

```
search_tool/
├── src/main.cpp              # 归并基线（--intersect 可切换二分对照）
├── src/topk_index.cpp        # trie 索引版
├── bin/                      # 编译产物（不入库）
├── data/sample/              # 样例输入与标准答案
├── student_data/01_search/   # 课程数据（medium_10k、large_100k）
├── experiments/              # 耗时、内存、交叉实验记录
└── README.md
```

## 路线图

- [x] 归并基线：跑通样例与大规模数据，记录耗时
- [x] 二分求交对照：验证长度相近时反而更慢，并测出“短查询才占优”的交叉点
- [x] trie 索引：预处理建查询树 + 扫描计票，与基线逐字节对拍一致
- [x] Top-k 优化：大小为 k 的小顶堆
- [x] 三条路线的预处理 / 查询 / 内存对比
- [ ] 参考侧倒排索引 / WAND 剪枝 / 多线程（可选，视 Q 与内存预算而定）
