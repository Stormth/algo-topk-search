// Top-k feature-overlap search — brute-force baseline.
// Reads reference.tsv / queries.tsv, writes results.tsv (top-k by overlap).
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

struct Ref {
    std::string id;
    std::vector<std::string> feats;  // sorted, deduplicated
};

struct Hit {
    std::string ref_id;
    int overlap;
};

static std::vector<std::string> split(const std::string& s, char delim) {
    std::vector<std::string> out;
    std::string cur;
    std::istringstream is(s);
    while (std::getline(is, cur, delim)) out.push_back(cur);
    return out;
}

// "a,b,c" -> sorted unique {"a","b","c"} (duplicate features count once)
static std::vector<std::string> parseFeatures(const std::string& field) {
    std::vector<std::string> f;
    for (auto& p : split(field, ',')) {
        if (!p.empty()) f.push_back(p);
    }
    std::sort(f.begin(), f.end());
    f.erase(std::unique(f.begin(), f.end()), f.end());
    return f;
}

// both inputs must be sorted; counts distinct common features
static int countOverlap(const std::vector<std::string>& a,
                        const std::vector<std::string>& b) {
    size_t i = 0, j = 0;
    int cnt = 0;
    while (i < a.size() && j < b.size()) {
        if (a[i] == b[j]) { ++cnt; ++i; ++j; }
        else if (a[i] < b[j]) ++i;
        else ++j;
    }
    return cnt;
}

// reads a two-column TSV with header; returns [id, features] pairs
static std::vector<std::pair<std::string, std::string>> readTwoColTsv(
        const std::string& path) {
    std::ifstream in(path);
    if (!in) {
        std::cerr << "error: cannot open " << path << "\n";
        std::exit(1);
    }
    std::string line;
    std::getline(in, line);  // skip header
    std::vector<std::pair<std::string, std::string>> rows;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '\r') continue;
        auto tab = line.find('\t');
        if (tab == std::string::npos) {
            std::cerr << "error: no tab separator in " << path
                      << " line: " << line << "\n";
            std::exit(1);
        }
        std::string id = line.substr(0, tab);
        std::string featField = line.substr(tab + 1);
        if (!featField.empty() && featField.back() == '\r')
            featField.pop_back();
        rows.emplace_back(id, featField);
    }
    return rows;
}

static void usage(const char* prog) {
    std::cerr
        << "usage: " << prog
        << " --db reference.tsv --query queries.tsv --k N [--out results.tsv]\n";
}

int main(int argc, char** argv) {
    std::string dbPath, queryPath, outPath;
    int k = 4;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        auto need = [&](const char* name) -> std::string {
            if (i + 1 >= argc) {
                std::cerr << "error: " << name << " requires a value\n";
                usage(argv[0]);
                std::exit(1);
            }
            return argv[++i];
        };
        if (arg == "--db") dbPath = need("--db");
        else if (arg == "--query") queryPath = need("--query");
        else if (arg == "--out") outPath = need("--out");
        else if (arg == "--k") k = std::stoi(need("--k"));
        else {
            usage(argv[0]);
            return 1;
        }
    }
    if (dbPath.empty() || queryPath.empty() || k <= 0) {
        usage(argv[0]);
        return 1;
    }

    // load database
    std::vector<Ref> refs;
    for (auto& row : readTwoColTsv(dbPath)) {
        refs.push_back({row.first, parseFeatures(row.second)});
    }

    // load queries
    std::vector<std::pair<std::string, std::vector<std::string>>> queries;
    for (auto& row : readTwoColTsv(queryPath)) {
        queries.emplace_back(row.first, parseFeatures(row.second));
    }

    std::ofstream outFile;
    std::ostream* out = &std::cout;
    if (!outPath.empty()) {
        outFile.open(outPath);
        if (!outFile) {
            std::cerr << "error: cannot write " << outPath << "\n";
            return 1;
        }
        out = &outFile;
    }
    *out << "query_id\trank\tref_id\toverlap\n";

    // brute force: every query x every reference
    std::vector<Hit> hits;
    hits.reserve(refs.size());
    for (auto& q : queries) {
        hits.clear();
        for (auto& r : refs) {
            int ov = countOverlap(q.second, r.feats);
            if (ov > 0) hits.push_back({r.id, ov});
        }
        // overlap descending, then ref_id ascending
        std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) {
            if (a.overlap != b.overlap) return a.overlap > b.overlap;
            return a.ref_id < b.ref_id;
        });
        int limit = std::min<int>(k, (int)hits.size());
        for (int rank = 1; rank <= limit; ++rank) {
            const Hit& h = hits[rank - 1];
            *out << q.first << '\t' << rank << '\t' << h.ref_id << '\t'
                 << h.overlap << '\n';
        }
    }

    std::cerr << "done: " << refs.size() << " refs, " << queries.size()
              << " queries, k=" << k << "\n";
    return 0;
}
