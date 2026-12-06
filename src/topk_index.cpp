// ============================================================================
// Top-k 特征重叠检索 —— 前缀树（trie）索引版
//
// 【思路】只索引"查询里出现过的特征"，而不是整个参考库：
//   1) 把 queries.tsv 里每个特征字符串插入一棵字母树；字符串走完的那个节点
//      上挂着 query_id 列表 —— 表示"这个特征被哪些查询需要"。
//   2) 顺序扫描 reference.tsv：把每个参考对象的每个特征拿去树上逐字符走，
//      走到终端就说明命中了某个查询要的特征 → 给对应查询对该对象的得分 +1。
//   3) 每个查询取 top-k（overlap 降序，并列时 ref_id 升序）。
//
// 【与原暴力版的区别】
//   暴力版：每个查询 × 整个库，O(Q·R·f)，10 万×500 约 65 秒。
//   本版：库只扫一遍，O(总特征字符数) 次字符比较 + 命中计分。
//
// 【结构】
//   每个节点 = { 字符 → 子节点 的哈希表 } + { 终结于此的 query_id 列表 }
//   节点用数组存、子节点存下标，避免指针和递归析构。
//
// 【用法】与暴力版完全一致：
//   ./topk_index --db reference.tsv --query queries.tsv --k N [--out results.tsv]
// ============================================================================
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <queue>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

using namespace std;

// ============================================================================
// 自写快速排序：三数取中 + 小区间插入排序 + 先递归较小区间
//   模板实现，既用于特征字符串排序，也用于候选结果排序
// ============================================================================
template <class T, class Cmp>
static void insertionSort(vector<T>& v, int lo, int hi, const Cmp& cmp) {
    for (int i = lo + 1; i < hi; ++i) {
        T key = std::move(v[i]);
        int j = i - 1;
        while (j >= lo && cmp(key, v[j])) {
            v[j + 1] = std::move(v[j]);
            --j;
        }
        v[j + 1] = std::move(key);
    }
}

template <class T, class Cmp>
static void quickSortRange(vector<T>& v, int lo, int hi, const Cmp& cmp) {
    while (hi - lo > 16) {
        // 三数取中：v[lo]、v[mid]、v[hi-1] 的中位数当枢轴
        int mid = lo + (hi - lo) / 2;
        if (cmp(v[mid], v[lo])) std::swap(v[mid], v[lo]);
        if (cmp(v[hi - 1], v[lo])) std::swap(v[hi - 1], v[lo]);
        if (cmp(v[hi - 1], v[mid])) std::swap(v[hi - 1], v[mid]);
        const T pivot = v[mid];

        int i = lo, j = hi - 1;
        while (i <= j) {
            while (cmp(v[i], pivot)) ++i;
            while (cmp(pivot, v[j])) --j;
            if (i <= j) {
                std::swap(v[i], v[j]);
                ++i;
                --j;
            }
        }
        // 先递归较小区间，栈深度保持 O(log n)
        if (j - lo < hi - i) {
            quickSortRange(v, lo, j + 1, cmp);
            lo = i;
        } else {
            quickSortRange(v, i, hi, cmp);
            hi = j + 1;
        }
    }
    insertionSort(v, lo, hi, cmp);
}

template <class T, class Cmp>
static void quickSort(vector<T>& v, const Cmp& cmp) {
    if (v.size() > 1) quickSortRange(v, 0, static_cast<int>(v.size()), cmp);
}

// ============================================================================
// 前缀树
// ============================================================================

// 树节点：
//   child —— 每个字符下挂的哈希表（对应"每层下挂字母表"），值是子节点下标
//   qids  —— 走到这个节点正好走完一个特征字符串时，记录"哪些查询包含该特征"
struct Node {
    unordered_map<char, int> child;
    vector<int> qids;
};

class Trie {
public:
    Trie() { nodes_.emplace_back(); }  // 下标 0 是根

    // 插入一个特征字符串；qid 被记录到该字符串终结的节点上
    void insert(const string& s, int qid) {
        int cur = 0;
        for (char c : s) {
            auto it = nodes_[cur].child.find(c);
            if (it == nodes_[cur].child.end()) {
                nodes_.emplace_back();
                int nid = static_cast<int>(nodes_.size()) - 1;
                nodes_[cur].child.emplace(c, nid);
                cur = nid;
            } else {
                cur = it->second;
            }
        }
        nodes_[cur].qids.push_back(qid);
    }

    // 查一个完整特征字符串：
    //   走完所有字符，且落点节点确实终结过某个查询特征才命中；
    //   只是"某条路径的前缀"不算命中（例如 ref 的 "ab" 对上查询的 "abc"）。
    //   返回命中节点的 qids，未命中返回 nullptr。
    const vector<int>* match(const string& s) const {
        int cur = 0;
        for (char c : s) {
            auto it = nodes_[cur].child.find(c);
            if (it == nodes_[cur].child.end()) return nullptr;
            cur = it->second;
        }
        if (nodes_[cur].qids.empty()) return nullptr;
        return &nodes_[cur].qids;
    }

    size_t nodeCount() const { return nodes_.size(); }

private:
    vector<Node> nodes_;
};

// ============================================================================
// 文本处理（与暴力版同一套规则，保证结果可以逐字节对拍）
// ============================================================================

// 按分隔符切分字符串；连续分隔符会产生空串，由调用方过滤
static vector<string> split(const string& s, char delim) {
    vector<string> out;
    string cur;
    istringstream is(s);
    while (getline(is, cur, delim)) out.push_back(cur);
    return out;
}

// "a,b,c" -> {"a","b","c"}：只排序、不去重
// 正式数据中每个对象的特征互不重复（已抽检），排序后即为严格递增序列；
// 若将来数据可能有重复特征，需要在这里补回去重，否则计分会重复累加。
static vector<string> parseFeatures(const string& field) {
    vector<string> f;
    for (auto& p : split(field, ',')) {
        if (!p.empty()) f.push_back(p);
    }
    sort(f.begin(), f.end());
    return f;
}

// 打开 TSV 并跳过表头；失败直接报错退出（与暴力版行为一致）
static ifstream openTsv(const string& path) {
    ifstream in(path);
    if (!in) {
        cerr << "error: cannot open " << path << "\n";
        exit(1);
    }
    string header;
    getline(in, header);  // 跳过表头
    return in;
}

// 把一行拆成 [id, 特征字段]；拆不开就报错退出
static void splitLine(const string& path, const string& line,
                      string& id, string& field) {
    if (line.empty() || line[0] == '\r') {  // 空行（含 CRLF 残留）
        id.clear();
        return;
    }
    auto tab = line.find('\t');
    if (tab == string::npos) {
        cerr << "error: no tab separator in " << path
             << " line: " << line << "\n";
        exit(1);
    }
    id = line.substr(0, tab);
    field = line.substr(tab + 1);
    if (!field.empty() && field.back() == '\r') field.pop_back();
}

// ============================================================================
// 主程序
// ============================================================================

// 候选：某个查询下的一个参考对象及其重叠分
struct Cand {
    int overlap;
    int ref;
};

// 优先队列的比较器：让"更差"的候选浮到堆顶，超过 k 个时弹掉堆顶即可
//   分数低更差；同分时 ref_id 字典序大的更差（与暴力版排序规则一致）
struct Worse {
    const vector<string>* ids;
    bool operator()(const Cand& a, const Cand& b) const {
        if (a.overlap != b.overlap) return a.overlap > b.overlap;  // 分高者更优
        return (*ids)[a.ref] < (*ids)[b.ref];  // 同分时 id 小者更优
    }
};

static void usage(const char* prog) {
    cerr
        << "usage: " << prog
        << " --db reference.tsv --query queries.tsv --k N [--out results.tsv]"
        << " [--rank quick|heap]\n";
}

int main(int argc, char** argv) {
    auto t0 = chrono::steady_clock::now();

    string dbPath, queryPath, outPath;
    int k = 4;
    bool quickRank = false;  // 排名方式：false=堆（默认，内存 O(k)），true=快排

    // ---- 1) 解析命令行参数（与暴力版一致）--------------------------------
    for (int i = 1; i < argc; ++i) {
        string arg = argv[i];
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
        else if (arg == "--k") k = stoi(need("--k"));
        else if (arg == "--rank") {  // quick（默认）或 heap
            string v = need("--rank");
            if (v == "quick") quickRank = true;
            else if (v == "heap") quickRank = false;
            else { usage(argv[0]); return 1; }
        }
        else {
            usage(argv[0]);
            return 1;
        }
    }
    if (dbPath.empty() || queryPath.empty() || k <= 0) {
        usage(argv[0]);
        return 1;
    }

    // ---- 2) 读查询，建树 --------------------------------------------------
    // 树里只有查询特征；终端节点记录"哪些查询需要它"
    vector<string> queryIds;
    Trie trie;
    size_t queryFeatureCount = 0;
    {
        ifstream in = openTsv(queryPath);
        string line;
        while (getline(in, line)) {
            string id, field;
            splitLine(queryPath, line, id, field);
            if (id.empty()) continue;  // 空行
            int qid = static_cast<int>(queryIds.size());
            queryIds.push_back(id);
            for (auto& f : parseFeatures(field)) {
                trie.insert(f, qid);
                ++queryFeatureCount;
            }
        }
    }
    const int nQuery = static_cast<int>(queryIds.size());

    // ---- 3) 扫描参考库，计分 ----------------------------------------------
    // 一个参考对象的得分先记在 cnt[qid] 里，这个对象处理完再交给各查询的
    // top-k 堆；这样不需要保存 "全部 (查询, 对象) 对" 的分数表，省内存。
    vector<string> refIds;
    // 两种排名方式，只启用其中一种：
    //   quick —— 收集全部候选，最后用自写快排排序取前 k（内存 O(候选数)）
    //   heap  —— 边扫边维护大小为 k 的堆（内存 O(k)）
    vector<vector<Cand>> cands;
    vector<priority_queue<Cand, vector<Cand>, Worse>> topk;
    if (quickRank) cands.resize(nQuery);
    else topk.assign(nQuery,
                     priority_queue<Cand, vector<Cand>, Worse>(Worse{&refIds}));
    long long totalCands = 0;

    vector<int> cnt(nQuery, 0);  // 当前参考对象对各查询的得分
    vector<int> touched;         // 本轮被加过分、需要清零的查询编号
    {
        ifstream in = openTsv(dbPath);
        string line;
        while (getline(in, line)) {
            string id, field;
            splitLine(dbPath, line, id, field);
            if (id.empty()) continue;
            int ref = static_cast<int>(refIds.size());
            refIds.push_back(id);

            touched.clear();
            for (auto& f : parseFeatures(field)) {
                const vector<int>* qs = trie.match(f);
                if (!qs) continue;  // 这个特征没有任何查询需要
                for (int q : *qs) {
                    if (cnt[q] == 0) touched.push_back(q);
                    ++cnt[q];
                }
            }
            // 这个参考对象处理完了，它的最终得分已经确定，交给各查询的堆
            for (int q : touched) {
                if (quickRank) {
                    cands[q].push_back(Cand{cnt[q], ref});
                    ++totalCands;
                } else {
                    topk[q].push(Cand{cnt[q], ref});
                    if (static_cast<int>(topk[q].size()) > k) topk[q].pop();
                }
                cnt[q] = 0;
            }
        }
    }

    // ---- 4) 输出 ----------------------------------------------------------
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
    *out << "query_id\trank\tref_id\toverlap\n";

    auto better = [&refIds](const Cand& a, const Cand& b) {
        if (a.overlap != b.overlap) return a.overlap > b.overlap;
        return refIds[a.ref] < refIds[b.ref];
    };
    for (int q = 0; q < nQuery; ++q) {
        vector<Cand> hits;
        if (quickRank) {
            hits.swap(cands[q]);  // 直接接管收集到的候选
        } else {
            hits.reserve(topk[q].size());
            while (!topk[q].empty()) {
                hits.push_back(topk[q].top());
                topk[q].pop();
            }
        }
        quickSort(hits, better);  // 自写快排，按"更优在前"排
        int limit = min<int>(k, static_cast<int>(hits.size()));
        for (int rank = 1; rank <= limit; ++rank) {
            *out << queryIds[q] << '\t' << rank << '\t'
                 << refIds[hits[rank - 1].ref] << '\t'
                 << hits[rank - 1].overlap << '\n';
        }
    }

    // ---- 5) 收尾 ----------------------------------------------------------
    auto t1 = chrono::steady_clock::now();
    double ms = chrono::duration<double, milli>(t1 - t0).count();
    cerr << "done: " << refIds.size() << " refs, " << queryIds.size()
         << " queries, k=" << k << "\n";
    cerr << "index: " << trie.nodeCount() << " trie nodes, "
         << queryFeatureCount << " query features\n";
    if (quickRank) cerr << "rank: quicksort, candidates: " << totalCands << "\n";
    else           cerr << "rank: heap (size k)\n";
    cerr << "elapsed: " << ms << " ms\n";
    return 0;
}
