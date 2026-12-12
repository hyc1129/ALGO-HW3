#pragma once

#include "dijkstra.hpp"
#include "graph.hpp"
#include "pq.hpp"
#include "pq_extra.hpp"

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <windows.h>
  #include <psapi.h>
  #ifdef _MSC_VER
    #pragma comment(lib, "psapi.lib")
  #endif
#else
  #include <unistd.h>
#endif

// ============================================================================
// OS Process Memory Helper (Windows GetProcessMemoryInfo / Linux /proc)
// ============================================================================

struct MemSnapshot {
    uint64_t private_bytes = 0; // Committed private memory (Windows PrivateUsage; Linux VmRSS)
    uint64_t rss_bytes = 0;     // WorkingSetSize / VmRSS
    uint64_t peak_rss = 0;      // PeakWorkingSetSize / VmHWM
};

inline MemSnapshot GetProcessMemoryBytes() {
    MemSnapshot snap;
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    if (GetProcessMemoryInfo(GetCurrentProcess(),
                             reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc),
                             sizeof(pmc))) {
        snap.private_bytes = static_cast<uint64_t>(pmc.PrivateUsage);
        snap.rss_bytes = static_cast<uint64_t>(pmc.WorkingSetSize);
        snap.peak_rss = static_cast<uint64_t>(pmc.PeakWorkingSetSize);
    }
#else
    std::ifstream f("/proc/self/status");
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("VmRSS:", 0) == 0) {
            uint64_t kb = 0;
            std::istringstream iss(line.substr(6));
            iss >> kb;
            snap.rss_bytes = kb * 1024ULL;
            snap.private_bytes = snap.rss_bytes;
        } else if (line.rfind("VmHWM:", 0) == 0) {
            uint64_t kb = 0;
            std::istringstream iss(line.substr(6));
            iss >> kb;
            snap.peak_rss = kb * 1024ULL;
        }
    }
#endif
    return snap;
}

// ============================================================================
// Single CSV Writer (Deliverable 5: data/results.csv)
// ============================================================================

struct CsvWriter {
    std::string path;

    explicit CsvWriter(const std::string& p) : path(p) {
        std::filesystem::path fp(path);
        if (fp.has_parent_path()) {
            std::filesystem::create_directories(fp.parent_path());
        }
        bool needHeader = !std::filesystem::exists(fp) || std::filesystem::file_size(fp) == 0;
        if (needHeader) {
            std::ofstream ofs(path, std::ios::app);
            ofs << "exp_name,n,k,pq,graph,metric,mean_value,trials,seed_start,checksum,stop_reason\n";
        }
    }

    void WriteRow(const std::string& expName,
                  int n,
                  int k,
                  const std::string& pq,
                  const std::string& graph,
                  const std::string& metric,
                  double meanValue,
                  int trials,
                  uint64_t seedStart,
                  int64_t checksum,
                  const std::string& stopReason = "ok") const {
        std::ofstream ofs(path, std::ios::app);
        ofs << expName << "," << n << "," << k << "," << pq << "," << graph << ","
            << metric << "," << std::fixed << std::setprecision(6) << meanValue << ","
            << trials << "," << seedStart << "," << checksum << "," << stopReason << "\n";
    }
};

struct ExpConfig {
    int trials = 10;
    uint64_t seed = 0;
    double timeLimitSec = 600.0; // Stop scaling a combination when a single run exceeds 10 min
    bool quick = false;
    std::string csvPath = "data/results.csv";
    std::string exePath = "dijkbench.exe";
};

inline double ElapsedMs(std::chrono::steady_clock::time_point a,
                        std::chrono::steady_clock::time_point b) {
    return std::chrono::duration<double, std::milli>(b - a).count();
}

// Timed Dijkstra helper (CountOps = false, zero counter overhead)
template <typename Graph, typename PQ>
inline double TimeDijkstra(const Graph& g, int n, int s, int64_t& checksumOut) {
    PQ pq;
    pq.Init(n);
    std::vector<int64_t> d;
    std::vector<int32_t> parent;
    auto t0 = std::chrono::steady_clock::now();
    Dijkstra<Graph, PQ, false>(g, pq, n, s, d, parent);
    auto t1 = std::chrono::steady_clock::now();
    checksumOut = SumReachableDistances(d);
    return ElapsedMs(t0, t1);
}

// Separate counter run helper (CountOps = true, never mixed with timing)
template <typename Graph, typename PQ>
inline OpCounters CountDijkstra(const Graph& g, int n, int s, int64_t& checksumOut) {
    OpCounters c;
    PQ pq;
    pq.Init(n, &c);
    std::vector<int64_t> d;
    std::vector<int32_t> parent;
    Dijkstra<Graph, PQ, true>(g, pq, n, s, d, parent);
    checksumOut = SumReachableDistances(d);
    return c;
}

// ============================================================================
// Isolated Fresh-Process Memory Measurement (--measure-mem & --exp mem)
// ============================================================================
// Sequence:
//   1. Record baseline OS memory BEFORE GenGraph
//   2. Generate edges = GenGraph(n, k, seed)
//   3. Build List or Hash graph
//   4. Free edges completely
//   5. Record post-graph OS memory -> graph_bytes = after - baseline
//   6. Free graph and check memory release

inline int RunMeasureMemSingle(const std::string& graphType,
                               int n,
                               int k,
                               uint64_t seed,
                               const std::string& csvPath) {
    MemSnapshot before = GetProcessMemoryBytes();

    std::vector<EdgeInput> edges = GenGraph(n, k, seed);
    int64_t m = static_cast<int64_t>(edges.size());
    double buildMs = 0.0;
    MemSnapshot afterGraph{};
    MemSnapshot afterFree{};

    if (graphType == "List") {
        auto t0 = std::chrono::steady_clock::now();
        ListGraph g = BuildList(n, edges);
        auto t1 = std::chrono::steady_clock::now();
        buildMs = ElapsedMs(t0, t1);

        std::vector<EdgeInput>().swap(edges); // Free edge list before reading graph memory
        afterGraph = GetProcessMemoryBytes();

        FreeList(g);
        afterFree = GetProcessMemoryBytes();
    } else if (graphType == "Hash") {
        auto t0 = std::chrono::steady_clock::now();
        HashGraph g = BuildHash(n, edges);
        auto t1 = std::chrono::steady_clock::now();
        buildMs = ElapsedMs(t0, t1);

        std::vector<EdgeInput>().swap(edges); // Free edge list before reading graph memory
        afterGraph = GetProcessMemoryBytes();

        FreeHash(g);
        afterFree = GetProcessMemoryBytes();
    } else {
        std::cerr << "Unknown graph type for --measure-mem: " << graphType << "\n";
        return 1;
    }

    uint64_t graphBytes = (afterGraph.private_bytes > before.private_bytes)
                              ? (afterGraph.private_bytes - before.private_bytes)
                              : 0;
    double bytesPerEdge = (m > 0) ? (static_cast<double>(graphBytes) / static_cast<double>(m)) : 0.0;

    std::cout << "[MEM] graph=" << graphType << " n=" << n << " k=" << k << " m=" << m
              << " baseline=" << (before.private_bytes / 1048576.0) << " MB"
              << " graph_delta=" << (graphBytes / 1048576.0) << " MB"
              << " (" << std::fixed << std::setprecision(2) << bytesPerEdge << " B/edge)"
              << " peak_rss=" << (afterGraph.peak_rss / 1048576.0) << " MB"
              << " after_free=" << (afterFree.private_bytes / 1048576.0) << " MB"
              << " build_ms=" << buildMs << "\n";

    if (!csvPath.empty()) {
        CsvWriter csv(csvPath);
        csv.WriteRow("exp_mem", n, k, "NONE", graphType, "graph_mem_bytes",
                     static_cast<double>(graphBytes), 1, seed, m);
        csv.WriteRow("exp_mem", n, k, "NONE", graphType, "bytes_per_edge",
                     bytesPerEdge, 1, seed, m);
        csv.WriteRow("exp_mem", n, k, "NONE", graphType, "peak_rss_bytes",
                     static_cast<double>(afterGraph.peak_rss), 1, seed, m);
    }
    return 0;
}

inline void RunExpMem(const ExpConfig& cfg) {
    std::cout << "============================================================\n";
    std::cout << "Exp Mem: Isolated Fresh-Process Memory Measurement (Q4d/Q4f)\n";
    std::cout << "============================================================\n";

    struct MemCase { int n; int k; bool runHash; };
    std::vector<MemCase> cases;
    if (cfg.quick) {
        cases = {
            {4096, 5, true},
            {500, 499, true},
            {1000, 999, true}
        };
    } else {
        // Safe for 16 GB RAM host with multitasking (Hash capped at complete n=8000 ~5.4 GB peak)
        cases = {
            {65536, 5, true},
            {262144, 5, true},
            {1000000, 3, true},   // Q5 city road network
            {1048576, 5, true},
            {1000, 999, true},
            {2000, 1999, true},   // Q5 airline network
            {4000, 3999, true},
            {6000, 5999, true},
            {8000, 7999, true},
            {10000, 9999, false}  // List only (~2.0 GB peak); Hash would take ~8.4 GB
        };
    }

    for (const auto& mc : cases) {
        for (const std::string& gType : std::vector<std::string>{"List", "Hash"}) {
            if (gType == "Hash" && !mc.runHash) {
                CsvWriter csv(cfg.csvPath);
                csv.WriteRow("exp_mem", mc.n, mc.k, "NONE", "Hash", "graph_mem_bytes",
                             0.0, 0, cfg.seed, 0, "ram_cap_16gb");
                continue;
            }
            std::ostringstream cmd;
#ifdef _WIN32
            // Windows cmd.exe strips outer quotes when both start and end are quoted
            cmd << "\"\"" << cfg.exePath << "\" --measure-mem --graph " << gType
                << " --n " << mc.n << " --k " << mc.k
                << " --seed " << cfg.seed
                << " --out \"" << cfg.csvPath << "\"\"";
#else
            cmd << "\"" << cfg.exePath << "\" --measure-mem --graph " << gType
                << " --n " << mc.n << " --k " << mc.k
                << " --seed " << cfg.seed
                << " --out \"" << cfg.csvPath << "\"";
#endif
            std::cout << std::flush;
            int rc = std::system(cmd.str().c_str());
            if (rc != 0) {
                std::cerr << "[WARN] --measure-mem failed for " << gType
                          << " n=" << mc.n << " k=" << mc.k << " (rc=" << rc << ")\n";
            }
        }
    }
}

// ============================================================================
// Helper: Run One (n, k) Point Across Active Combinations (Separate Timing & Counter Passes)
// ============================================================================

struct ComboState {
    bool listBHA = true;
    bool listBHT = true;
    bool listLIN = true;
    bool hashBHA = true;
    bool hashBHT = true;
    bool hashLIN = true;
    std::string reasonLBHA = "ok", reasonLBHT = "ok", reasonLLIN = "ok";
    std::string reasonHBHA = "ok", reasonHBHT = "ok", reasonHLIN = "ok";
};

inline void RunPointAllCombos(const std::string& expName,
                              int n,
                              int k,
                              const ExpConfig& cfg,
                              CsvWriter& csv,
                              ComboState& st,
                              bool runCounters) {
    bool needList = st.listBHA || st.listBHT || st.listLIN;
    bool needHash = st.hashBHA || st.hashBHT || st.hashLIN;
    if (!needList && !needHash) return;

    double sumBuildL = 0.0, sumBuildH = 0.0;
    double sumLBHA = 0.0, sumLBHT = 0.0, sumLLIN = 0.0;
    double sumHBHA = 0.0, sumHBHT = 0.0, sumHLIN = 0.0;
    int cntBuildL = 0, cntBuildH = 0;
    int cntLBHA = 0, cntLBHT = 0, cntLLIN = 0;
    int cntHBHA = 0, cntHBHT = 0, cntHLIN = 0;
    int64_t lastChkL = 0, lastChkH = 0;

    // Counter accumulators (populated ONLY in the separate CountOps=true pass)
    double sumExtL = 0, sumDecL = 0, sumSwapL = 0;
    double sumExtH = 0, sumDecH = 0, sumSwapH = 0;
    int cntOpsL = 0, cntOpsH = 0;

    const double limitMs = cfg.timeLimitSec * 1000.0;

    for (int t = 0; t < cfg.trials; ++t) {
        uint64_t seed = cfg.seed + static_cast<uint64_t>(t);
        std::vector<EdgeInput> edges = GenGraph(n, k, seed);

        // --- List representation ---
        if (st.listBHA || st.listBHT || st.listLIN) {
            auto tb0 = std::chrono::steady_clock::now();
            ListGraph gList = BuildList(n, edges);
            auto tb1 = std::chrono::steady_clock::now();
            sumBuildL += ElapsedMs(tb0, tb1);
            cntBuildL++;

            if (st.listBHA) {
                double ms = TimeDijkstra<ListGraph, BHA>(gList, n, 0, lastChkL);
                sumLBHA += ms;
                cntLBHA++;
                if (ms > limitMs) {
                    st.listBHA = false;
                    st.reasonLBHA = "time_limit_600s";
                    std::cout << "  [LIMIT] List+BHA exceeded " << cfg.timeLimitSec
                              << "s at n=" << n << " k=" << k << " (" << ms / 1000.0 << "s)\n";
                }
            }
            if (st.listBHT) {
                double ms = TimeDijkstra<ListGraph, BHT>(gList, n, 0, lastChkL);
                sumLBHT += ms;
                cntLBHT++;
                if (ms > limitMs) {
                    st.listBHT = false;
                    st.reasonLBHT = "time_limit_600s";
                    std::cout << "  [LIMIT] List+BHT exceeded " << cfg.timeLimitSec
                              << "s at n=" << n << " k=" << k << " (" << ms / 1000.0 << "s)\n";
                }
            }
            if (st.listLIN) {
                double ms = TimeDijkstra<ListGraph, LIN>(gList, n, 0, lastChkL);
                sumLLIN += ms;
                cntLLIN++;
                if (ms > limitMs) {
                    st.listLIN = false;
                    st.reasonLLIN = "time_limit_600s";
                    std::cout << "  [LIMIT] List+LIN exceeded " << cfg.timeLimitSec
                              << "s at n=" << n << " k=" << k << " (" << ms / 1000.0 << "s)\n";
                }
            }

            // Separate counter pass (CountOps = true, never inside timing runs)
            if (runCounters && cntLBHA > 0) {
                int64_t chkC = 0;
                OpCounters c = CountDijkstra<ListGraph, BHA>(gList, n, 0, chkC);
                sumExtL += static_cast<double>(c.extract_min);
                sumDecL += static_cast<double>(c.decrease_key);
                sumSwapL += static_cast<double>(c.swaps);
                cntOpsL++;
            }

            FreeList(gList);
        }

        // --- Hash representation (sequential lifetime: List already freed) ---
        if (st.hashBHA || st.hashBHT || st.hashLIN) {
            auto tb0 = std::chrono::steady_clock::now();
            HashGraph gHash = BuildHash(n, edges);
            auto tb1 = std::chrono::steady_clock::now();
            sumBuildH += ElapsedMs(tb0, tb1);
            cntBuildH++;

            if (st.hashBHA) {
                double ms = TimeDijkstra<HashGraph, BHA>(gHash, n, 0, lastChkH);
                sumHBHA += ms;
                cntHBHA++;
                if (ms > limitMs) {
                    st.hashBHA = false;
                    st.reasonHBHA = "time_limit_600s";
                    std::cout << "  [LIMIT] Hash+BHA exceeded " << cfg.timeLimitSec
                              << "s at n=" << n << " k=" << k << " (" << ms / 1000.0 << "s)\n";
                }
            }
            if (st.hashBHT) {
                double ms = TimeDijkstra<HashGraph, BHT>(gHash, n, 0, lastChkH);
                sumHBHT += ms;
                cntHBHT++;
                if (ms > limitMs) {
                    st.hashBHT = false;
                    st.reasonHBHT = "time_limit_600s";
                    std::cout << "  [LIMIT] Hash+BHT exceeded " << cfg.timeLimitSec
                              << "s at n=" << n << " k=" << k << " (" << ms / 1000.0 << "s)\n";
                }
            }
            if (st.hashLIN) {
                double ms = TimeDijkstra<HashGraph, LIN>(gHash, n, 0, lastChkH);
                sumHLIN += ms;
                cntHLIN++;
                if (ms > limitMs) {
                    st.hashLIN = false;
                    st.reasonHLIN = "time_limit_600s";
                    std::cout << "  [LIMIT] Hash+LIN exceeded " << cfg.timeLimitSec
                              << "s at n=" << n << " k=" << k << " (" << ms / 1000.0 << "s)\n";
                }
            }

            if (runCounters && cntHBHA > 0) {
                int64_t chkC = 0;
                OpCounters c = CountDijkstra<HashGraph, BHA>(gHash, n, 0, chkC);
                sumExtH += static_cast<double>(c.extract_min);
                sumDecH += static_cast<double>(c.decrease_key);
                sumSwapH += static_cast<double>(c.swaps);
                cntOpsH++;
            }

            FreeHash(gHash);
        }
    }

    int64_t m = static_cast<int64_t>(n) * k;
    if (cntBuildL > 0) csv.WriteRow(expName, n, k, "NONE", "List", "build_ms", sumBuildL / cntBuildL, cntBuildL, cfg.seed, lastChkL);
    if (cntBuildH > 0) csv.WriteRow(expName, n, k, "NONE", "Hash", "build_ms", sumBuildH / cntBuildH, cntBuildH, cfg.seed, lastChkH);
    if (cntLBHA > 0) csv.WriteRow(expName, n, k, "BHA", "List", "dijkstra_ms", sumLBHA / cntLBHA, cntLBHA, cfg.seed, lastChkL, st.reasonLBHA);
    if (cntLBHT > 0) csv.WriteRow(expName, n, k, "BHT", "List", "dijkstra_ms", sumLBHT / cntLBHT, cntLBHT, cfg.seed, lastChkL, st.reasonLBHT);
    if (cntLLIN > 0) csv.WriteRow(expName, n, k, "LIN", "List", "dijkstra_ms", sumLLIN / cntLLIN, cntLLIN, cfg.seed, lastChkL, st.reasonLLIN);
    if (cntHBHA > 0) csv.WriteRow(expName, n, k, "BHA", "Hash", "dijkstra_ms", sumHBHA / cntHBHA, cntHBHA, cfg.seed, lastChkH, st.reasonHBHA);
    if (cntHBHT > 0) csv.WriteRow(expName, n, k, "BHT", "Hash", "dijkstra_ms", sumHBHT / cntHBHT, cntHBHT, cfg.seed, lastChkH, st.reasonHBHT);
    if (cntHLIN > 0) csv.WriteRow(expName, n, k, "LIN", "Hash", "dijkstra_ms", sumHLIN / cntHLIN, cntHLIN, cfg.seed, lastChkH, st.reasonHLIN);

    if (cntOpsL > 0) {
        double avgDec = sumDecL / cntOpsL;
        csv.WriteRow(expName, n, k, "BHA", "List", "extract_min_count", sumExtL / cntOpsL, cntOpsL, cfg.seed, lastChkL);
        csv.WriteRow(expName, n, k, "BHA", "List", "decrease_key_count", avgDec, cntOpsL, cfg.seed, lastChkL);
        csv.WriteRow(expName, n, k, "BHA", "List", "swap_count", sumSwapL / cntOpsL, cntOpsL, cfg.seed, lastChkL);
        csv.WriteRow(expName, n, k, "BHA", "List", "decrease_key_ratio", m > 0 ? avgDec / m : 0.0, cntOpsL, cfg.seed, lastChkL);
    }
    if (cntOpsH > 0) {
        double avgDec = sumDecH / cntOpsH;
        csv.WriteRow(expName, n, k, "BHA", "Hash", "extract_min_count", sumExtH / cntOpsH, cntOpsH, cfg.seed, lastChkH);
        csv.WriteRow(expName, n, k, "BHA", "Hash", "decrease_key_count", avgDec, cntOpsH, cfg.seed, lastChkH);
        csv.WriteRow(expName, n, k, "BHA", "Hash", "swap_count", sumSwapH / cntOpsH, cntOpsH, cfg.seed, lastChkH);
        csv.WriteRow(expName, n, k, "BHA", "Hash", "decrease_key_ratio", m > 0 ? avgDec / m : 0.0, cntOpsH, cfg.seed, lastChkH);
    }

    std::cout << "[" << expName << "] n=" << n << " k=" << k
              << " | List(ms): BHA=" << (cntLBHA ? sumLBHA / cntLBHA : -1.0)
              << " BHT=" << (cntLBHT ? sumLBHT / cntLBHT : -1.0)
              << " LIN=" << (cntLLIN ? sumLLIN / cntLLIN : -1.0)
              << " | Hash(ms): BHA=" << (cntHBHA ? sumHBHA / cntHBHA : -1.0)
              << " | chk=" << lastChkL << "\n";
}

// ============================================================================
// Exp 1: Sparse Scaling (Fixed k=5 + Q5 Road Network k=3 up to n=10^6)
// ============================================================================

inline void RunExp1(const ExpConfig& cfg) {
    std::cout << "============================================================\n";
    std::cout << "Exp 1: Sparse Graph Scaling (Q2a, Q2c, Q3a, Q4b, Q4c, Q5)\n";
    std::cout << "============================================================\n";
    CsvWriter csv(cfg.csvPath);

    std::vector<int> nsK5 = cfg.quick
        ? std::vector<int>{512, 1024, 2048}
        : std::vector<int>{1024, 2048, 4096, 8192, 16384, 32768, 65536, 131072, 262144, 524288, 1048576};

    ComboState st5;
    for (int n : nsK5) {
        RunPointAllCombos("exp1_sparse_k5", n, 5, cfg, csv, st5, true);
    }

    // Q5 target anchor: city road network (k=3, n up to 1,000,000)
    std::vector<int> nsK3 = cfg.quick
        ? std::vector<int>{1000, 4000}
        : std::vector<int>{1000, 10000, 100000, 1000000};

    ComboState st3;
    for (int n : nsK3) {
        if (n >= 1000000) {
            // LIN at n=10^6 does ~5e11 comparisons (> 10 minutes)
            st3.listLIN = false; st3.reasonLLIN = "time_limit_600s";
            st3.hashLIN = false; st3.reasonHLIN = "time_limit_600s";
        }
        RunPointAllCombos("exp1_road_k3", n, 3, cfg, csv, st3, true);
    }
}

// ============================================================================
// Exp 2: Density Sweep (Fixed n=2000 & n=4000) + Complete Graph Scaling
// ============================================================================

inline void RunExp2(const ExpConfig& cfg) {
    std::cout << "============================================================\n";
    std::cout << "Exp 2: Density Sweep & Complete Graph Scaling (Q2b, Q2c, Q5)\n";
    std::cout << "============================================================\n";
    CsvWriter csv(cfg.csvPath);

    if (cfg.quick) {
        ComboState st;
        for (int k : {1, 8, 64, 499}) {
            RunPointAllCombos("exp2_density_n500", 500, k, cfg, csv, st, true);
        }
        ComboState stC;
        for (int n : {250, 500}) {
            RunPointAllCombos("exp2_complete", n, n - 1, cfg, csv, stC, true);
        }
        return;
    }

    // Fixed n = 2000 (directly covers Q5 airline network complete graph at k=1999)
    ComboState st2000;
    for (int k : {1, 2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 1999}) {
        RunPointAllCombos("exp2_density_n2000", 2000, k, cfg, csv, st2000, true);
    }

    // Fixed n = 4000 (Q2b second n to observe how LIN crossover k shifts)
    ComboState st4000;
    for (int k : {1, 2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 2048, 3999}) {
        RunPointAllCombos("exp2_density_n4000", 4000, k, cfg, csv, st4000, true);
    }

    // Complete graph scaling (Q4f max n on 16 GB RAM host)
    ComboState stComp;
    for (int n : {500, 1000, 2000, 4000, 6000, 8000, 10000}) {
        if (n > 8000) {
            // Hash at n=10000 complete needs ~8.4 GB peak; cap at 8000 for 16 GB multitasking safety
            stComp.hashBHA = stComp.hashBHT = stComp.hashLIN = false;
            stComp.reasonHBHA = stComp.reasonHBHT = stComp.reasonHLIN = "ram_cap_16gb";
        }
        RunPointAllCombos("exp2_complete", n, n - 1, cfg, csv, stComp, true);
    }
}

// ============================================================================
// Exp 3: Operation Breakdown (Q2d) -- Batch-Timed Insert + Sampling Profiler Mode
// ============================================================================

template <typename PQ>
inline void RunExp3Case(const std::string& pqName,
                        int n,
                        int k,
                        const ExpConfig& cfg,
                        CsvWriter& csv) {
    double sumUninst = 0.0, sumBatchTotal = 0.0, sumInsertBatch = 0.0;
    int64_t lastChk = 0;

    for (int t = 0; t < cfg.trials; ++t) {
        std::vector<EdgeInput> edges = GenGraph(n, k, cfg.seed + static_cast<uint64_t>(t));
        ListGraph g = BuildList(n, edges);

        // 1. Uninstrumented baseline total Dijkstra time (0 internal clock calls)
        sumUninst += TimeDijkstra<ListGraph, PQ>(g, n, 0, lastChk);

        // 2. Batch-Insert timed run (only 2 steady_clock reads around the initial Insert loop)
        PQ pq;
        pq.Init(n);
        std::vector<int64_t> d;
        std::vector<int32_t> parent;
        double insertMs = 0.0;
        auto t0 = std::chrono::steady_clock::now();
        Dijkstra<ListGraph, PQ, false, false, true>(g, pq, n, 0, d, parent, nullptr, &insertMs);
        auto t1 = std::chrono::steady_clock::now();
        sumBatchTotal += ElapsedMs(t0, t1);
        sumInsertBatch += insertMs;
        lastChk = SumReachableDistances(d);

        FreeList(g);
    }

    double avgUninst = sumUninst / cfg.trials;
    double avgBatchTotal = sumBatchTotal / cfg.trials;
    double avgInsert = sumInsertBatch / cfg.trials;
    double overheadPct = avgUninst > 0.0 ? ((avgBatchTotal - avgUninst) / avgUninst) * 100.0 : 0.0;

    csv.WriteRow("exp3_breakdown", n, k, pqName, "List", "dijkstra_uninst_ms", avgUninst, cfg.trials, cfg.seed, lastChk);
    csv.WriteRow("exp3_breakdown", n, k, pqName, "List", "dijkstra_batch_total_ms", avgBatchTotal, cfg.trials, cfg.seed, lastChk);
    csv.WriteRow("exp3_breakdown", n, k, pqName, "List", "insert_batch_ms", avgInsert, cfg.trials, cfg.seed, lastChk);
    csv.WriteRow("exp3_breakdown", n, k, pqName, "List", "while_loop_ms", avgBatchTotal - avgInsert, cfg.trials, cfg.seed, lastChk);

    std::cout << "[exp3] n=" << n << " k=" << k << " PQ=" << pqName
              << " uninst=" << avgUninst << "ms"
              << " batch_total=" << avgBatchTotal << "ms (diff=" << std::setprecision(2) << overheadPct << "%)"
              << " insert_batch=" << avgInsert << "ms"
              << " while_loop=" << (avgBatchTotal - avgInsert) << "ms\n";
}

inline void RunExp3(const ExpConfig& cfg) {
    std::cout << "============================================================\n";
    std::cout << "Exp 3: Q2(d) Batch-Insert Timing & Instrumentation Check\n";
    std::cout << "============================================================\n";
    CsvWriter csv(cfg.csvPath);

    int sparseN = cfg.quick ? 8192 : 262144;
    int denseN = cfg.quick ? 500 : 2000;

    RunExp3Case<BHA>("BHA", sparseN, 5, cfg, csv);
    RunExp3Case<BHT>("BHT", sparseN, 5, cfg, csv);
    if (sparseN <= 32768) {
        RunExp3Case<LIN>("LIN", sparseN, 5, cfg, csv);
    } else {
        RunExp3Case<LIN>("LIN", 16384, 5, cfg, csv);
    }

    RunExp3Case<BHA>("BHA", denseN, denseN - 1, cfg, csv);
    RunExp3Case<BHT>("BHT", denseN, denseN - 1, cfg, csv);
    RunExp3Case<LIN>("LIN", denseN, denseN - 1, cfg, csv);
}

// External sampling profiler target (--exp 3 --profile-loop)
inline int RunProfileLoop(const std::string& pqName, int n, int k, int iters, uint64_t seed) {
    std::vector<EdgeInput> edges = GenGraph(n, k, seed);
    ListGraph g = BuildList(n, edges);
    std::vector<EdgeInput>().swap(edges);

    int64_t totalChk = 0;
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < iters; ++i) {
        int64_t chk = 0;
        if (pqName == "BHA") TimeDijkstra<ListGraph, BHA>(g, n, 0, chk);
        else if (pqName == "BHT") TimeDijkstra<ListGraph, BHT>(g, n, 0, chk);
        else if (pqName == "LIN") TimeDijkstra<ListGraph, LIN>(g, n, 0, chk);
        else {
            std::cerr << "Unknown PQ for --profile-loop: " << pqName << "\n";
            return 1;
        }
        totalChk += chk;
    }
    auto t1 = std::chrono::steady_clock::now();
    double totalMs = ElapsedMs(t0, t1);
    std::cout << "[PROFILE-LOOP] PQ=" << pqName << " n=" << n << " k=" << k
              << " iters=" << iters << " total_ms=" << totalMs
              << " avg_ms=" << (totalMs / iters) << " chk=" << totalChk << "\n";
    FreeList(g);
    return 0;
}

// ============================================================================
// Exp 4: Q3(b) 3-Factor Ablation of BHT vs. BHA
// ============================================================================

inline bool RunExp4Case(int n, int k, const ExpConfig& cfg, CsvWriter& csv) {
    // Step A: Verify exact swap-count & distance equivalence across all 5 PQs
    {
        std::vector<EdgeInput> edges = GenGraph(n, k, cfg.seed);
        ListGraph g = BuildList(n, edges);
        int64_t c1, c2, c3, c4, c5;
        OpCounters oBHA = CountDijkstra<ListGraph, BHA>(g, n, 0, c1);
        OpCounters oBHT = CountDijkstra<ListGraph, BHT>(g, n, 0, c2);
        OpCounters oAux = CountDijkstra<ListGraph, BHT_AuxArray>(g, n, 0, c3);
        OpCounters oPad = CountDijkstra<ListGraph, BHA_Padded>(g, n, 0, c4);
        OpCounters oPol = CountDijkstra<ListGraph, BHT_Pool>(g, n, 0, c5);
        FreeList(g);

        bool eq = (c1 == c2 && c1 == c3 && c1 == c4 && c1 == c5) &&
                  (oBHA.swaps == oBHT.swaps && oBHA.swaps == oAux.swaps &&
                   oBHA.swaps == oPad.swaps && oBHA.swaps == oPol.swaps) &&
                  (oBHA.decrease_key == oAux.decrease_key && oBHA.decrease_key == oPad.decrease_key);
        std::cout << "[exp4 verify] n=" << n << " k=" << k
                  << " swaps: BHA=" << oBHA.swaps << " BHT=" << oBHT.swaps
                  << " BHT_AuxArray=" << oAux.swaps << " BHA_Padded=" << oPad.swaps
                  << " BHT_Pool=" << oPol.swaps << " -> " << (eq ? "PASS" : "FAIL") << "\n";
        if (!eq) return false;
    }

    // Step B: Timing pass (CountOps = false)
    double tBHA = 0, tBHT = 0, tAux = 0, tPad = 0, tPol = 0;
    int64_t lastChk = 0;
    for (int t = 0; t < cfg.trials; ++t) {
        std::vector<EdgeInput> edges = GenGraph(n, k, cfg.seed + static_cast<uint64_t>(t));
        ListGraph g = BuildList(n, edges);
        tBHA += TimeDijkstra<ListGraph, BHA>(g, n, 0, lastChk);
        tPad += TimeDijkstra<ListGraph, BHA_Padded>(g, n, 0, lastChk);
        tPol += TimeDijkstra<ListGraph, BHT_Pool>(g, n, 0, lastChk);
        tAux += TimeDijkstra<ListGraph, BHT_AuxArray>(g, n, 0, lastChk);
        tBHT += TimeDijkstra<ListGraph, BHT>(g, n, 0, lastChk);
        FreeList(g);
    }

    auto logPQ = [&](const std::string& name, double sumMs) {
        csv.WriteRow("exp4_ablation", n, k, name, "List", "dijkstra_ms",
                     sumMs / cfg.trials, cfg.trials, cfg.seed, lastChk);
    };
    logPQ("BHA", tBHA);
    logPQ("BHA_Padded", tPad);
    logPQ("BHT_Pool", tPol);
    logPQ("BHT_AuxArray", tAux);
    logPQ("BHT", tBHT);

    std::cout << "[exp4] n=" << n << " k=" << k << " (ms)"
              << " BHA=" << tBHA / cfg.trials
              << " BHA_Padded=" << tPad / cfg.trials
              << " BHT_Pool=" << tPol / cfg.trials
              << " BHT_AuxArray=" << tAux / cfg.trials
              << " BHT=" << tBHT / cfg.trials << "\n";
    return true;
}

inline bool RunExp4(const ExpConfig& cfg) {
    std::cout << "============================================================\n";
    std::cout << "Exp 4: Q3(b) 3-Factor Ablation (BHA vs. BHT)\n";
    std::cout << "============================================================\n";
    CsvWriter csv(cfg.csvPath);

    bool ok = true;
    if (cfg.quick) {
        ok &= RunExp4Case(4096, 5, cfg, csv);
        ok &= RunExp4Case(500, 499, cfg, csv);
    } else {
        ok &= RunExp4Case(65536, 5, cfg, csv);
        ok &= RunExp4Case(262144, 5, cfg, csv);
        ok &= RunExp4Case(2000, 1999, cfg, csv);
    }
    return ok;
}

// ============================================================================
// Exp 5: Q4(e) WeightYYY(g, u, v) Lookup Crossover Benchmark
// ============================================================================

inline void RunExp5(const ExpConfig& cfg) {
    std::cout << "============================================================\n";
    std::cout << "Exp 5: Q4(e) WeightList vs. WeightHash Query Benchmark\n";
    std::cout << "============================================================\n";
    CsvWriter csv(cfg.csvPath);

    int n = cfg.quick ? 500 : 4000;
    int Q = cfg.quick ? 20000 : 100000;
    std::vector<int> ks = cfg.quick
        ? std::vector<int>{1, 8, 64, 499}
        : std::vector<int>{1, 2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 2048, 3999};

    for (int k : ks) {
        double sumListNs = 0.0, sumHashNs = 0.0;
        int64_t lastChk = 0;

        for (int t = 0; t < cfg.trials; ++t) {
            uint64_t seed = cfg.seed + static_cast<uint64_t>(t);
            std::vector<EdgeInput> edges = GenGraph(n, k, seed);

            // Pre-generate Q queries: 50% existing edges + 50% uniform random (u, v)
            std::mt19937_64 qrng(seed + 777777ULL);
            std::vector<std::pair<int32_t, int32_t>> queries;
            queries.reserve(static_cast<size_t>(Q));
            for (int i = 0; i < Q; ++i) {
                if ((i & 1) == 0 && !edges.empty()) {
                    size_t idx = static_cast<size_t>(RandBelow(qrng, static_cast<uint64_t>(edges.size())));
                    queries.push_back({edges[idx].u, edges[idx].v});
                } else {
                    int32_t u = static_cast<int32_t>(RandBelow(qrng, static_cast<uint64_t>(n)));
                    int32_t v = static_cast<int32_t>(RandBelow(qrng, static_cast<uint64_t>(n)));
                    queries.push_back({u, v});
                }
            }

            ListGraph gList = BuildList(n, edges);
            int64_t chkL = 0;
            auto t0 = std::chrono::steady_clock::now();
            for (const auto& [u, v] : queries) chkL += WeightList(gList, u, v);
            auto t1 = std::chrono::steady_clock::now();
            sumListNs += std::chrono::duration<double, std::nano>(t1 - t0).count() / Q;
            FreeList(gList);

            HashGraph gHash = BuildHash(n, edges);
            int64_t chkH = 0;
            auto t2 = std::chrono::steady_clock::now();
            for (const auto& [u, v] : queries) chkH += WeightHash(gHash, u, v);
            auto t3 = std::chrono::steady_clock::now();
            sumHashNs += std::chrono::duration<double, std::nano>(t3 - t2).count() / Q;
            FreeHash(gHash);

            if (chkL != chkH) {
                std::cerr << "[FAIL] Exp 5 WeightList vs WeightHash checksum mismatch!\n";
            }
            lastChk = chkL;
        }

        double avgListNs = sumListNs / cfg.trials;
        double avgHashNs = sumHashNs / cfg.trials;
        csv.WriteRow("exp5_weight_query", n, k, "NONE", "List", "weight_query_ns", avgListNs, cfg.trials, cfg.seed, lastChk);
        csv.WriteRow("exp5_weight_query", n, k, "NONE", "Hash", "weight_query_ns", avgHashNs, cfg.trials, cfg.seed, lastChk);

        std::cout << "[exp5] n=" << n << " k=" << k
                  << " WeightList=" << avgListNs << " ns/q"
                  << " WeightHash=" << avgHashNs << " ns/q\n";
    }
}

// ============================================================================
// Exp 6: Q6 -- Does LIN Win When DecreaseKey Is Called Close to m Times?
// ============================================================================

inline bool RunExp6Case(const std::string& expName,
                        int n,
                        int maxOutDeg,
                        const ExpConfig& cfg,
                        CsvWriter& csv) {
    std::vector<EdgeInput> edges = GenWorstCaseDecreaseKeyGraph(n, maxOutDeg);
    int64_t m = static_cast<int64_t>(edges.size());
    ListGraph g = BuildList(n, edges);
    std::vector<EdgeInput>().swap(edges);

    // 1. Separate counter pass (CountOps = true): confirm DecreaseKey == m and Theta(log n) swaps
    int64_t chkBHA = 0, chkBHT = 0, chkLIN = 0;
    OpCounters cBHA = CountDijkstra<ListGraph, BHA>(g, n, 0, chkBHA);
    OpCounters cBHT = CountDijkstra<ListGraph, BHT>(g, n, 0, chkBHT);
    OpCounters cLIN = CountDijkstra<ListGraph, LIN>(g, n, 0, chkLIN);

    int64_t expectedSum = static_cast<int64_t>(n) * (n - 1) / 2; // D(u) = u
    bool ok = (chkBHA == expectedSum && chkBHT == expectedSum && chkLIN == expectedSum) &&
              (static_cast<int64_t>(cBHA.decrease_key) == m) &&
              (cBHA.swaps == cBHT.swaps);
    double decRatio = m > 0 ? static_cast<double>(cBHA.decrease_key) / static_cast<double>(m) : 0.0;
    double swapsPerDec = cBHA.decrease_key > 0
                             ? static_cast<double>(cBHA.swaps) / static_cast<double>(cBHA.decrease_key)
                             : 0.0;

    // 2. Separate timing pass (CountOps = false)
    double sumBHA = 0.0, sumBHT = 0.0, sumLIN = 0.0;
    for (int t = 0; t < cfg.trials; ++t) {
        sumBHA += TimeDijkstra<ListGraph, BHA>(g, n, 0, chkBHA);
        sumBHT += TimeDijkstra<ListGraph, BHT>(g, n, 0, chkBHT);
        sumLIN += TimeDijkstra<ListGraph, LIN>(g, n, 0, chkLIN);
    }

    double avgBHA = sumBHA / cfg.trials;
    double avgBHT = sumBHT / cfg.trials;
    double avgLIN = sumLIN / cfg.trials;

    csv.WriteRow(expName, n, maxOutDeg, "BHA", "List", "dijkstra_ms", avgBHA, cfg.trials, cfg.seed, chkBHA);
    csv.WriteRow(expName, n, maxOutDeg, "BHT", "List", "dijkstra_ms", avgBHT, cfg.trials, cfg.seed, chkBHT);
    csv.WriteRow(expName, n, maxOutDeg, "LIN", "List", "dijkstra_ms", avgLIN, cfg.trials, cfg.seed, chkLIN);
    csv.WriteRow(expName, n, maxOutDeg, "BHA", "List", "decrease_key_count", static_cast<double>(cBHA.decrease_key), 1, cfg.seed, chkBHA);
    csv.WriteRow(expName, n, maxOutDeg, "BHA", "List", "decrease_key_ratio", decRatio, 1, cfg.seed, chkBHA);
    csv.WriteRow(expName, n, maxOutDeg, "BHA", "List", "swap_count", static_cast<double>(cBHA.swaps), 1, cfg.seed, chkBHA);
    csv.WriteRow(expName, n, maxOutDeg, "BHA", "List", "swaps_per_deckey", swapsPerDec, 1, cfg.seed, chkBHA);

    std::cout << "[" << expName << "] n=" << n << " k=" << maxOutDeg << " m=" << m
              << " DecKey=" << cBHA.decrease_key << " (" << std::fixed << std::setprecision(1) << (decRatio * 100.0) << "%)"
              << " swaps/DecKey=" << std::setprecision(2) << swapsPerDec
              << " | BHA=" << avgBHA << "ms BHT=" << avgBHT << "ms LIN=" << avgLIN << "ms"
              << " -> " << (ok ? "VERIFIED" : "FAIL") << "\n";

    FreeList(g);
    return ok;
}

inline bool RunExp6(const ExpConfig& cfg) {
    std::cout << "============================================================\n";
    std::cout << "Exp 6: Q6 Adversarial Near-m DecreaseKey (LIN vs. Heaps)\n";
    std::cout << "============================================================\n";
    CsvWriter csv(cfg.csvPath);

    bool ok = true;
    if (cfg.quick) {
        for (int n : {250, 500}) {
            ok &= RunExp6Case("exp6_adv_complete", n, n - 1, cfg, csv);
        }
        for (int k : {4, 64, 499}) {
            ok &= RunExp6Case("exp6_adv_density", 500, k, cfg, csv);
        }
    } else {
        for (int n : {500, 1000, 2000, 4000}) {
            ok &= RunExp6Case("exp6_adv_complete", n, n - 1, cfg, csv);
        }
        for (int k : {4, 16, 64, 128, 256, 512, 1024, 1999}) {
            ok &= RunExp6Case("exp6_adv_density", 2000, k, cfg, csv);
        }
    }
    return ok;
}
