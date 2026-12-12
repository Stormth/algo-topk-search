// ============================================================================
// Top-k 特征重叠检索 —— 暴力基线（brute-force baseline）
//
// 【功能】
//   给定参考对象库（reference.tsv）和查询集合（queries.tsv），对每个查询找出
//   与其"共同特征个数"最多的前 k 个参考对象。
//
// 【输入格式】TSV，两列，第一行是表头：
//   reference.tsv :  ref_id      <Tab>  f1,f2,f3
//   queries.tsv   :  query_id    <Tab>  f1,f2,f3
//
// 【输出格式】TSV，四列，第一行是表头：
//   query_id <Tab> rank <Tab> ref_id <Tab> overlap
//   rank 从 1 开始；overlap 降序，并列时按 ref_id 升序（保证结果可复现）。
//
// 【运行示例】
//   ./search --db data/sample/reference.tsv --query data/sample/queries.tsv \
//            --k 4 --out results.tsv
//
//   默认用归并求交；加 --intersect binary 可切换到"逐元素二分查找"的
//   对照实现（用于实验，不推荐作为默认路径）。
//
// 【说明】
//   本版本不建索引：对每个查询都要扫描全部参考对象，用作正确性基准和性能
//   下限。后续的倒排索引版（inverted index）与它对比。
//   内层交集有两种实现：
//     merge  —— 双指针归并，O(|a|+|b|)，两个集合长度相近时最快（默认）；
//     binary —— 对较短数组的每个元素在较长数组里二分查找，
//               O(min(|a|,|b|)·log max(|a|,|b|))，只在长度悬殊时占优。
//   课程数据查询/对象特征数为 33/40、55/60，长度相近，实测 binary 反而
//   慢 2.2~2.3 倍；保留它是为了让实验数据说话，而不是凭直觉选算法。
//   复杂度：O((R+Q)·f·log f + Q·R·f + Q·R·log R)（merge），其中
//           R = 参考对象数，Q = 查询数，f = 平均特征数。
// ============================================================================
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

// 单文件 .cpp 里使用；若以后拆出头文件，不要在 .h 中这样写。
using namespace std;

// ============================================================================
// 数据结构
// ============================================================================

// 参考对象：id + 特征集合
struct Ref {
    string id;
    vector<string> feats;  // 已排序（由 parseFeatures 保证）
};

// 一次"命中"：某个参考对象对某个查询的得分
// 单独抽出来是因为排序阶段只需要"id + 分数"，不必带着整个特征表；
// 排完序直接输出，也不用回查 refs 数组。
struct Hit {
    string ref_id;
    int overlap;  // 共同特征个数（即两个特征集合的交集大小）
};

// ============================================================================
// 工具函数
// ============================================================================

// 按分隔符 delim 切分字符串。
//
// 使用 istringstream + getline 的惯用法：把字符串接到流上，以 delim 为界
// 逐段取出。两个容易忽略的边界行为：
//   "a,b,,c" -> {"a","b","","c"}   连续分隔符会产生空串（由调用方过滤）
//   "a,b,"   -> {"a","b"}          末尾分隔符不产生空 token
static vector<string> split(const string& s, char delim) {
    vector<string> out;
    string cur;
    istringstream is(s);
    while (getline(is, cur, delim)) out.push_back(cur);
    return out;
}

// 把 TSV 里的特征字段（"a,b,c"）解析成排序后的特征数组。
//
// 只排序、不去重：正式数据中每个对象的特征互不重复（已抽检 100% 无重复），
// 排序后即为严格递增序列，正好满足 countOverlapMerge 双指针的前提。
// 若将来数据可能出现重复特征，要在这里补回去重，否则重叠数会被重复计算。
//
// 例："a,b,c" -> {"a","b","c"}
// 时间复杂度 O(f·log f)，f 为该对象的特征个数。
static vector<string> parseFeatures(const string& field) {
    vector<string> f;
    for (auto& p : split(field, ',')) {
        if (!p.empty()) f.push_back(p);
        // 过滤空串，如 "a,,b" 中间那个
    }
    sort(f.begin(), f.end());
    return f;
}

// 计算两个有序特征数组的交集大小（共同特征个数）。
//
// 前置条件：a、b 均已排序（由 parseFeatures 保证）。
// 经典双指针归并：每比较一次就能排除一个元素，因此是线性的：
//   a[i] == b[j]  -> 找到一个共同特征，计数 +1，两个指针都前进
//   a[i] <  b[j]  -> a[i] 不可能出现在 b 里（b 剩下的元素都更大），i 前进
//   否则          -> b[j] 不可能出现在 a 里，j 前进
//
// 时间复杂度 O(|a| + |b|)，额外空间 O(1)。
// 例：{a,b,f,x} ∩ {a,b,c,d} = {a,b}，返回 2
static int countOverlapMerge(const vector<string>& a,
                             const vector<string>& b) {
    size_t i = 0, j = 0;
    int cnt = 0;
    while (i < a.size() && j < b.size()) {       // 任一数组走完即结束
        if (a[i] == b[j]) { ++cnt; ++i; ++j; }   // 共同特征
        else if (a[i] < b[j]) ++i;               // a 落后，追一个
        else ++j;                                // b 落后，追一个
    }
    return cnt;
}

// 二分查找求交（对照实验用）。
//
// 遍历较短数组的每个元素，在较长数组里做 binary_search；两个数组都必须
// 已排序（parseFeatures 保证）。代价 O(min(|a|,|b|) · log max(|a|,|b|))。
//
// 为什么默认不用它：
//   当 |a| ≈ |b| 时，归并每比较一次至少排除一个元素，总比较次数约
//   |a|+|b|；二分则对每个元素都花 log 次比较，总次数反而更多。
//   以课程数据为例：33 个查询特征 × log2(40) ≈ 198 次，而归并约 72 次；
//   55 × log2(60) ≈ 330 次，而归并约 114 次。
//   它只在"查询远短于对象"（如 5 vs 60）时才可能更快。
static int countOverlapBinary(const vector<string>& a,
                              const vector<string>& b) {
    // 让 small 指向较短的那个，减少二分次数
    const vector<string>* small = &a;
    const vector<string>* large = &b;
    if (small->size() > large->size()) swap(small, large);

    int cnt = 0;
    for (const auto& x : *small) {
        // binary_search 只回答"在不在"；特征无重复，命中一次计 1 分
        if (binary_search(large->begin(), large->end(), x)) ++cnt;
    }
    return cnt;
}

// 读取一个两列 TSV 文件（第一行为表头），返回 [id, 特征字段] 的列表。
//
// 解析规则：
//   - 第一行无条件当表头跳过
//   - 空行、以及以 '\r' 开头的行跳过（兼容 Windows 换行文件在 POSIX 下的残留）
//   - 用"第一个" Tab 切成两半：左半边是 id，右半边整个是特征字段
//     （特征之间用逗号分隔，所以正常情况下 Tab 只有一个）
//   - 特征字段末尾的 '\r' 去掉
//   - 找不到 Tab 视为坏数据：报错并以退出码 1 终止（不猜测格式）
//
// 注意：整个文件一次性读入内存返回，main 里还会复制一份到 refs/queries，
//       峰值内存约两倍；数据量更大时可改成边读边解析。
static vector<pair<string, string>> readTwoColTsv(
        const string& path) {
    ifstream in(path);
    if (!in) {  // 打开失败（文件不存在 / 无权限）
        cerr << "error: cannot open " << path << "\n";
        exit(1);
    }
    string line;
    getline(in, line);  // 跳过表头（第一行）
    vector<pair<string, string>> rows;
    while (getline(in, line)) {
        if (line.empty() || line[0] == '\r') continue;  // 跳过空行
        auto tab = line.find('\t');
        if (tab == string::npos) {  // 整行没有 Tab，格式不对
            cerr << "error: no tab separator in " << path
                 << " line: " << line << "\n";
            exit(1);
        }
        string id = line.substr(0, tab);         // Tab 左边：id
        string featField = line.substr(tab + 1); // Tab 右边：特征字段
        if (!featField.empty() && featField.back() == '\r')
            featField.pop_back();                // 去掉行尾的 '\r'
        rows.emplace_back(id, featField);        // 原地构造 pair，避免拷贝
    }
    return rows;
}

// 打印用法。输出到 stderr 而不是 stdout：因为不传 --out 时结果走 stdout，
// 提示信息不能混进结果流里。
static void usage(const char* prog) {
    cerr
        << "usage: " << prog
        << " --db reference.tsv --query queries.tsv --k N [--out results.tsv]"
        << " [--intersect merge|binary]\n";
}

// ============================================================================
// 主程序
// ============================================================================

int main(int argc, char** argv) {
    string dbPath, queryPath, outPath;
    string intersectName = "merge";  // 交集算法：merge（默认）或 binary
    int k = 4;  // 每个查询默认取前 4 名

    // ---- 1) 解析命令行参数 -------------------------------------------------
    for (int i = 1; i < argc; ++i) {
        string arg = argv[i];
        // 取出当前选项后面的那个值；取不到就报错退出。
        // [&] 按引用捕获 i：这里的 ++i 会真的推进外层循环变量，
        // 从而跳过已经消费掉的值。
        auto need = [&](const char* name) -> string {
            if (i + 1 >= argc) {
                cerr << "error: " << name << " requires a value\n";
                usage(argv[0]);
                exit(1);
            }
            return argv[++i];
        };
        if (arg == "--db") dbPath = need("--db");
        else if (arg == "--query") queryPath = need("--query");
        else if (arg == "--out") outPath = need("--out");
        else if (arg == "--k") k = stoi(need("--k"));  // 注意：非数字会抛异常
        else if (arg == "--intersect") intersectName = need("--intersect");
        else {  // 不认识的选项
            usage(argv[0]);
            return 1;
        }
    }
    // 必填项检查：库和查询必须有，k 必须为正
    if (dbPath.empty() || queryPath.empty() || k <= 0) {
        usage(argv[0]);
        return 1;
    }

    // 交集算法只接受两种取值；拼错时尽早报错，避免跑到一半才发现
    bool useBinary = false;
    if (intersectName == "merge") {
        useBinary = false;
    } else if (intersectName == "binary") {
        useBinary = true;
    } else {
        cerr << "error: --intersect must be merge or binary\n";
        usage(argv[0]);
        return 1;
    }

    // ---- 2) 载入参考库 -----------------------------------------------------
    // 直接遍历 readTwoColTsv 返回的临时 vector（C++ 会把它的生命周期延长到
    // 循环结束）。每读一行就立刻解析特征，所以 refs 里的 feats 已经是排好序的。
    vector<Ref> refs;
    for (auto& row : readTwoColTsv(dbPath)) {
        // {id, feats} 是聚合初始化，直接构造一个 Ref
        refs.push_back({row.first, parseFeatures(row.second)});
    }

    // ---- 3) 载入查询 -------------------------------------------------------
    // 查询对象的结构和 Ref 一样，这里图省事用 pair 表示
    vector<pair<string, vector<string>>> queries;
    for (auto& row : readTwoColTsv(queryPath)) {
        queries.emplace_back(row.first, parseFeatures(row.second));
    }

    // ---- 4) 确定输出目标 ---------------------------------------------------
    // 用一个 ostream* 把"写屏幕"和"写文件"统一成一条路径（运行期多态），
    // 后面的输出代码只需写一套。
    ofstream outFile;
    ostream* out = &cout;
    if (!outPath.empty()) {
        outFile.open(outPath);
        if (!outFile) {
            cerr << "error: cannot write " << outPath << "\n";
            return 1;
        }
        out = &outFile;
    }
    *out << "query_id\trank\tref_id\toverlap\n";  // 结果表头只写一次

    // ---- 5) 暴力检索：每个查询 × 每个参考对象 ------------------------------
    // 复杂度：每个查询 O(R·f + h·log h)，整体 O(Q·R·f + Q·R·log R)。
    // 这就是暴力版慢的根源（10 万 × 500 大约 65 秒），也是后续倒排索引
    // 要解决的问题：把候选集从"所有对象"缩到"至少共享一个特征的对象"。
    vector<Hit> hits;
    hits.reserve(refs.size());  // 命中数最多等于库大小；预留后每轮不再重新分配
    for (auto& q : queries) {
        hits.clear();  // 只清元素、保留已分配的容量，避免 Q 次重复申请内存
        // 两种内层实现的候选集完全相同（都是全库），区别只在每次交集花
        // 多少次比较。按查询分支而不是按对象分支：每个查询只判断一次，
        // 内层循环保持紧凑，默认 merge 路径的性能不受影响。
        if (useBinary) {
            for (auto& r : refs) {  // 全库扫描 O(R)
                int ov = countOverlapBinary(q.second, r.feats);
                if (ov > 0) hits.push_back({r.id, ov});
            }
        } else {
            for (auto& r : refs) {  // 全库扫描 O(R)
                int ov = countOverlapMerge(q.second, r.feats);
                if (ov > 0) hits.push_back({r.id, ov});
            }
        }
        // 排序规则：overlap 降序；并列时 ref_id 升序。
        // 必须有确定的 tie-break，否则同分对象的先后顺序会依赖排序实现细节，
        // 结果无法逐字节复现，也就没法跟 expected_results.tsv 对拍。
        sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) {
            if (a.overlap != b.overlap) return a.overlap > b.overlap;
            return a.ref_id < b.ref_id;
        });
        // 命中数可能不足 k，取较小值。min<int> 的 <int> 是显式模板实参，
        // 强制按 int 比较，避免 k(int) 与 size()(unsigned) 混比产生告警。
        int limit = min<int>(k, (int)hits.size());
        for (int rank = 1; rank <= limit; ++rank) {  // 名次从 1 开始
            const Hit& h = hits[rank - 1];
            *out << q.first << '\t' << rank << '\t' << h.ref_id << '\t'
                 << h.overlap << '\n';
        }
    }

    // ---- 6) 收尾 -----------------------------------------------------------
    // 统计信息走 stderr，不污染结果流
    cerr << "intersect: " << intersectName << "\n";
    cerr << "done: " << refs.size() << " refs, " << queries.size()
         << " queries, k=" << k << "\n";
    return 0;
}
