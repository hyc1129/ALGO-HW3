#pragma once

#include "dijkstra.hpp"
#include "graph.hpp"
#include "pq.hpp"

#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

// ============================================================================
// Correctness Test 1: Standalone BHA & BHT Test
// ============================================================================
// Exact sequence from HW3_2026.pdf p.6:
//   Insert(0,50), Insert(1,30), Insert(2,40), Insert(3,10),
//   Insert(4,20), Insert(5,60), Insert(6,5),
//   DecreaseKey(5,1), ExtractMin, ExtractMin, ExtractMin
// Checks after every step:
//   - PrintBHA output == PrintBHT output (byte-for-byte)
//   - ExtractMin returns identical (v, key) on both heaps
//   - pos[] (BHA) and node[] (BHT) invariants hold for active & absent nodes

inline bool RunTest1() {
    std::cout << "============================================================\n";
    std::cout << "Correctness Test 1: Standalone BHA & BHT Operations\n";
    std::cout << "============================================================\n";

    constexpr int kNumNodes = 7;
    OpCounters cBHA, cBHT;
    BHA bha;
    BHT bht;
    InitBHA(bha, kNumNodes, &cBHA);
    InitBHT(bht, kNumNodes, &cBHT);

    bool allOk = true;
    int stepNum = 0;

    auto verifyStep = [&](const std::string& label, const std::string& extraInfo = "") {
        stepNum++;
        std::ostringstream osBHA, osBHT;
        PrintBHA(bha, osBHA);
        PrintBHT(bht, osBHT);

        std::cout << "Step " << stepNum << ": " << label;
        if (!extraInfo.empty()) std::cout << " -> " << extraInfo;
        std::cout << "\n";
        std::cout << osBHA.str();

        if (osBHA.str() != osBHT.str()) {
            std::cout << "  [FAIL] PrintBHA != PrintBHT!\n  BHT output:\n" << osBHT.str();
            allOk = false;
        }
        if (!VerifyPointersBHA(bha, kNumNodes, &std::cout)) allOk = false;
        if (!VerifyPointersBHT(bht, kNumNodes, &std::cout)) allOk = false;
        if (cBHA.swaps != cBHT.swaps) {
            std::cout << "  [FAIL] Swap count mismatch: BHA=" << cBHA.swaps
                      << " BHT=" << cBHT.swaps << "\n";
            allOk = false;
        }
    };

    const std::vector<std::pair<int, int64_t>> inserts = {
        {0, 50}, {1, 30}, {2, 40}, {3, 10}, {4, 20}, {5, 60}, {6, 5}
    };
    for (auto [v, k] : inserts) {
        InsertBHA<true>(bha, v, k);
        InsertBHT<true>(bht, v, k);
        verifyStep("Insert(" + std::to_string(v) + ", " + std::to_string(k) + ")");
    }

    DecreaseKeyBHA<true>(bha, 5, 1);
    DecreaseKeyBHT<true>(bht, 5, 1);
    verifyStep("DecreaseKey(5, 1)");

    for (int i = 1; i <= 3; ++i) {
        int64_t kA = -1, kB = -1;
        int vA = ExtractMinBHA<true>(bha, &kA);
        int vB = ExtractMinBHT<true>(bht, &kB);
        if (vA != vB || kA != kB) {
            std::cout << "  [FAIL] ExtractMin mismatch: BHA=(" << vA << "," << kA
                      << ") BHT=(" << vB << "," << kB << ")\n";
            allOk = false;
        }
        verifyStep("ExtractMin #" + std::to_string(i),
                   "returned node=" + std::to_string(vA) + ", priority=" + std::to_string(kA));
    }

    std::cout << "Test 1 Summary: swaps BHA=" << cBHA.swaps << ", BHT=" << cBHT.swaps
              << " -> " << (allOk ? "PASS" : "FAIL") << "\n\n";
    return allOk;
}

// ============================================================================
// Correctness Test 2: 7-Node Hand-Calculable Directed Graph
// ============================================================================
// Source = 0, Node 6 unreachable.
// Hand-calculated expected result:
//   d      = [ 0, 3, 1, 4, 7, 8, INF ]
//   parent = [-1, 2, 0, 1, 3, 4,  -1 ]

template <typename Graph, typename PQ>
inline bool RunTest2Combo(const std::string& name,
                          const Graph& g,
                          int n,
                          int s,
                          const std::vector<int64_t>& expectedD,
                          const std::vector<int32_t>& expectedParent) {
    OpCounters counters;
    PQ pq;
    pq.Init(n, &counters);

    std::vector<int64_t> d;
    std::vector<int32_t> parent;
    std::vector<DijkstraStep> trace;
    Dijkstra<Graph, PQ, true, true>(g, pq, n, s, d, parent, &trace);

    std::cout << "--- " << name << " ---\n";
    for (size_t r = 0; r < trace.size(); ++r) {
        std::cout << "  Round " << (r + 1)
                  << ": newNode=" << trace[r].newNode
                  << ", d=" << trace[r].dist
                  << ", DecreaseKey={";
        for (size_t j = 0; j < trace[r].decreased.size(); ++j) {
            if (j > 0) std::cout << ",";
            std::cout << trace[r].decreased[j];
        }
        std::cout << "}\n";
    }

    std::cout << "  Final d:      [";
    for (int v = 0; v < n; ++v) {
        if (v > 0) std::cout << ", ";
        if (d[v] >= INF) std::cout << "INF";
        else std::cout << d[v];
    }
    std::cout << "]\n";

    std::cout << "  Final parent: [";
    for (int v = 0; v < n; ++v) {
        if (v > 0) std::cout << ", ";
        std::cout << parent[v];
    }
    std::cout << "]\n";

    bool ok = (d == expectedD && parent == expectedParent);
    if (!ok) {
        std::cout << "  [FAIL] Result does not match hand calculation!\n";
    }
    return ok;
}

inline bool RunTest2() {
    std::cout << "============================================================\n";
    std::cout << "Correctness Test 2: 7-Node Hand-Calculable Graph (All 6 Combos)\n";
    std::cout << "============================================================\n";

    constexpr int n = 7;
    constexpr int s = 0;
    const std::vector<EdgeInput> edges = {
        {0, 1, 4}, {0, 2, 1}, {2, 1, 2}, {1, 3, 1}, {2, 3, 5},
        {2, 4, 8}, {3, 4, 3}, {3, 5, 6}, {4, 5, 1}, {5, 1, 2}
    };
    const std::vector<int64_t> expectedD = {0, 3, 1, 4, 7, 8, INF};
    const std::vector<int32_t> expectedParent = {-1, 2, 0, 1, 3, 4, -1};

    ListGraph gList = BuildList(n, edges);
    HashGraph gHash = BuildHash(n, edges);

    bool ok = true;
    ok &= RunTest2Combo<ListGraph, BHA>("List + BHA", gList, n, s, expectedD, expectedParent);
    ok &= RunTest2Combo<ListGraph, BHT>("List + BHT", gList, n, s, expectedD, expectedParent);
    ok &= RunTest2Combo<ListGraph, LIN>("List + LIN", gList, n, s, expectedD, expectedParent);
    ok &= RunTest2Combo<HashGraph, BHA>("Hash + BHA", gHash, n, s, expectedD, expectedParent);
    ok &= RunTest2Combo<HashGraph, BHT>("Hash + BHT", gHash, n, s, expectedD, expectedParent);
    ok &= RunTest2Combo<HashGraph, LIN>("Hash + LIN", gHash, n, s, expectedD, expectedParent);

    FreeList(gList);
    FreeHash(gHash);

    std::cout << "Test 2 Summary: " << (ok ? "PASS" : "FAIL") << "\n\n";
    return ok;
}

// ============================================================================
// Correctness Test 3: Random Graph Cross-Check
// ============================================================================
// 10 graphs of (n=1000, k=5) + 10 graphs of (n=1000, k=999):
//   - All 6 combinations produce identical d[]
//   - Under same graph representation, BHA and BHT have identical 3 counters
//   - WeightList and WeightHash match exact weight for all m edges
//   - WeightList and WeightHash return -1 for 1000 random non-edges

inline uint64_t ComputeEdgeListChecksum(const std::vector<EdgeInput>& edges) {
    // 64-bit FNV-1a hash over the exact ordered (u, v, w) edge list
    uint64_t h = 14695981039346656037ULL;
    auto mix = [&](uint32_t x) {
        h ^= static_cast<uint64_t>(x);
        h *= 1099511628211ULL;
    };
    for (const EdgeInput& e : edges) {
        mix(static_cast<uint32_t>(e.u));
        mix(static_cast<uint32_t>(e.v));
        mix(static_cast<uint32_t>(e.w));
    }
    return h;
}

inline bool RunTest3Batch(int n, int k, int numGraphs, uint64_t baseSeed) {
    std::cout << "--- Random Cross-Check: n=" << n << ", k=" << k
              << " (" << numGraphs << " graphs) ---\n";
    std::cout << std::left
              << std::setw(6) << "Seed"
              << std::setw(18) << "EdgeHash(hex)"
              << std::setw(10) << "Sum(d)"
              << std::setw(8) << "ExtMin"
              << std::setw(10) << "DecKey(L)"
              << std::setw(10) << "Swaps(L)"
              << std::setw(10) << "NonEdge"
              << "Status\n";

    bool batchOk = true;

    for (int t = 0; t < numGraphs; ++t) {
        uint64_t seed = baseSeed + static_cast<uint64_t>(t);
        std::vector<EdgeInput> edges = GenGraph(n, k, seed);
        uint64_t edgeHash = ComputeEdgeListChecksum(edges);

        ListGraph gList = BuildList(n, edges);
        HashGraph gHash = BuildHash(n, edges);

        std::vector<int64_t> dLBHA, dLBHT, dLLIN, dHBHA, dHBHT, dHLIN;
        std::vector<int32_t> pTmp;
        OpCounters cLBHA, cLBHT, cLLIN, cHBHA, cHBHT, cHLIN;

        {
            BHA pq; pq.Init(n, &cLBHA);
            Dijkstra<ListGraph, BHA, true>(gList, pq, n, 0, dLBHA, pTmp);
        }
        {
            BHT pq; pq.Init(n, &cLBHT);
            Dijkstra<ListGraph, BHT, true>(gList, pq, n, 0, dLBHT, pTmp);
        }
        {
            LIN pq; pq.Init(n, &cLLIN);
            Dijkstra<ListGraph, LIN, true>(gList, pq, n, 0, dLLIN, pTmp);
        }
        {
            BHA pq; pq.Init(n, &cHBHA);
            Dijkstra<HashGraph, BHA, true>(gHash, pq, n, 0, dHBHA, pTmp);
        }
        {
            BHT pq; pq.Init(n, &cHBHT);
            Dijkstra<HashGraph, BHT, true>(gHash, pq, n, 0, dHBHT, pTmp);
        }
        {
            LIN pq; pq.Init(n, &cHLIN);
            Dijkstra<HashGraph, LIN, true>(gHash, pq, n, 0, dHLIN, pTmp);
        }

        bool ok = true;
        if (dLBHA != dLBHT || dLBHA != dLLIN || dLBHA != dHBHA || dLBHA != dHBHT || dLBHA != dHLIN) {
            std::cout << "  [FAIL] Distance vector mismatch on seed " << seed << "\n";
            ok = false;
        }
        if (cLBHA.extract_min != cLBHT.extract_min ||
            cLBHA.decrease_key != cLBHT.decrease_key ||
            cLBHA.swaps != cLBHT.swaps) {
            std::cout << "  [FAIL] List BHA vs BHT counter mismatch on seed " << seed << "\n";
            ok = false;
        }
        if (cHBHA.extract_min != cHBHT.extract_min ||
            cHBHA.decrease_key != cHBHT.decrease_key ||
            cHBHA.swaps != cHBHT.swaps) {
            std::cout << "  [FAIL] Hash BHA vs BHT counter mismatch on seed " << seed << "\n";
            ok = false;
        }

        // Verify WeightList and WeightHash on every generated edge
        std::vector<uint8_t> hasEdge(static_cast<size_t>(n) * static_cast<size_t>(n), 0);
        for (const EdgeInput& e : edges) {
            hasEdge[static_cast<size_t>(e.u) * n + e.v] = 1;
            int wL = WeightList(gList, e.u, e.v);
            int wH = WeightHash(gHash, e.u, e.v);
            if (wL != e.w || wH != e.w) {
                std::cout << "  [FAIL] Weight mismatch for (" << e.u << "," << e.v
                          << "): expected=" << e.w << " List=" << wL << " Hash=" << wH << "\n";
                ok = false;
                break;
            }
        }

        // Verify 1000 random non-edges return -1 on both List and Hash.
        // Note: when k == n - 1 (complete directed graph without self-loops), there are
        // zero absent pairs with u != v; the exact 1000 absent pairs in V x V are the
        // self-loops (u, u). When k < n - 1, sample 1000 distinct-vertex non-edges (u != v).
        std::mt19937_64 nonEdgeRng(seed + 1000003ULL);
        int nonEdgeChecked = 0;
        if (k == n - 1) {
            std::vector<int> verts(static_cast<size_t>(n));
            for (int i = 0; i < n; ++i) verts[i] = i;
            for (int i = n - 1; i > 0; --i) {
                int j = static_cast<int>(RandBelow(nonEdgeRng, static_cast<uint64_t>(i + 1)));
                std::swap(verts[i], verts[j]);
            }
            int checks = (n < 1000) ? n : 1000;
            for (int i = 0; i < checks; ++i) {
                int u = verts[i];
                if (WeightList(gList, u, u) != -1 || WeightHash(gHash, u, u) != -1) {
                    std::cout << "  [FAIL] Non-edge (" << u << "," << u << ") did not return -1\n";
                    ok = false;
                    break;
                }
                nonEdgeChecked++;
            }
        } else {
            while (nonEdgeChecked < 1000) {
                int u = static_cast<int>(RandBelow(nonEdgeRng, static_cast<uint64_t>(n)));
                int v = static_cast<int>(RandBelow(nonEdgeRng, static_cast<uint64_t>(n)));
                if (u == v || hasEdge[static_cast<size_t>(u) * n + v]) continue;
                if (WeightList(gList, u, v) != -1 || WeightHash(gHash, u, v) != -1) {
                    std::cout << "  [FAIL] Non-edge (" << u << "," << v << ") did not return -1\n";
                    ok = false;
                    break;
                }
                nonEdgeChecked++;
            }
        }

        int64_t sumD = SumReachableDistances(dLBHA);
        std::ostringstream hexHash;
        hexHash << std::hex << std::setfill('0') << std::setw(16) << edgeHash;
        std::cout << std::left
                  << std::setw(6) << seed
                  << std::setw(18) << hexHash.str()
                  << std::setw(10) << sumD
                  << std::setw(8) << cLBHA.extract_min
                  << std::setw(10) << cLBHA.decrease_key
                  << std::setw(10) << cLBHA.swaps
                  << std::setw(10) << nonEdgeChecked
                  << (ok ? "PASS" : "FAIL") << "\n";

        FreeList(gList);
        FreeHash(gHash);
        batchOk &= ok;
    }

    return batchOk;
}

inline bool RunTest3(uint64_t baseSeed = 0) {
    std::cout << "============================================================\n";
    std::cout << "Correctness Test 3: Random Graph Cross-Check\n";
    std::cout << "============================================================\n";
    bool okSparse = RunTest3Batch(1000, 5, 10, baseSeed);
    bool okDense = RunTest3Batch(1000, 999, 10, baseSeed + 100);
    bool ok = okSparse && okDense;
    std::cout << "Test 3 Summary: " << (ok ? "PASS" : "FAIL") << "\n\n";
    return ok;
}

// ============================================================================
// Correctness Test 4 (Custom): >2^32 Distance Overflow, Equal-Key Ties,
// Repeated DecreaseKey, & Unreachable-Node Early-Exit Cleanup
// ============================================================================
// Bugs targeted:
//   1. 32-bit signed OR unsigned overflow in d[] (d[5] = 4,800,000,000 > 2^32)
//   2. Missing pos[]/node[] updates across repeated DecreaseKeys on the same node
//   3. Equal-priority tie-breaking (nodes 1 & 2 both at 1.6e9)
//   4. INF + w overflow or BHT memory leaks when minD == INF exits early while
//      unreachable vertices (6 and 7) are still inside the heap

inline bool RunTest4() {
    std::cout << "============================================================\n";
    std::cout << "Correctness Test 4 (Custom): >2^32 Distance Overflow, Ties,\n";
    std::cout << "Repeated DecreaseKey, and Unreachable-Node Early-Exit Cleanup\n";
    std::cout << "============================================================\n";

    constexpr int n = 8;
    constexpr int s = 0;

    // Shortest paths from 0 (all edge weights <= 2e9; d[5] = 4,800,000,000 > 2^32 = 4,294,967,296):
    //   - Nodes 1 & 2 tie at d = 1,600,000,000
    //   - Node 4 receives repeated DecreaseKeys: 3.4e9 -> 3.3e9 -> 3.25e9
    //   - Node 5 receives repeated DecreaseKeys > 2^32: 5.1e9 -> 4.8e9
    //   - Nodes 6 & 7 form an unreachable component forcing minD == INF early exit
    const std::vector<EdgeInput> edges = {
        {0, 1, 1600000000},
        {0, 2, 1600000000},
        {1, 3, 1600000000},
        {2, 3, 1500000000},
        {1, 4, 1800000000},
        {2, 4, 1700000000},
        {3, 4,  150000000},
        {3, 5, 2000000000},
        {4, 5, 1550000000},
        {6, 7,  500000000},
        {7, 6,  500000000}
    };

    const std::vector<int64_t> expectedD = {
        0LL,
        1600000000LL,
        1600000000LL,
        3100000000LL,
        3250000000LL,
        4800000000LL, // > 2^32 (4,294,967,296)
        INF,
        INF
    };
    const std::vector<int32_t> expectedParent = {-1, 0, 0, 2, 3, 4, -1, -1};

    ListGraph gList = BuildList(n, edges);
    HashGraph gHash = BuildHash(n, edges);

    bool ok = true;
    OpCounters cLBHA, cLBHT, cHBHA, cHBHT;

    auto checkCombo = [&](const std::string& label, const auto& g, auto& pq, OpCounters* cOut) {
        OpCounters cLocal;
        pq.Init(n, &cLocal);
        std::vector<int64_t> d;
        std::vector<int32_t> parent;
        Dijkstra<std::decay_t<decltype(g)>, std::decay_t<decltype(pq)>, true>(g, pq, n, s, d, parent);
        bool pass = (d == expectedD && parent == expectedParent);
        std::cout << "  " << std::left << std::setw(12) << label
                  << " d[5]=" << d[5]
                  << " d[6]=" << (d[6] >= INF ? "INF" : std::to_string(d[6]))
                  << " ExtractMin=" << cLocal.extract_min
                  << " DecreaseKey=" << cLocal.decrease_key
                  << " Swaps=" << cLocal.swaps
                  << " -> " << (pass ? "PASS" : "FAIL") << "\n";
        if (cOut) *cOut = cLocal;
        return pass;
    };

    { BHA pq; ok &= checkCombo("List + BHA", gList, pq, &cLBHA); }
    { BHT pq; ok &= checkCombo("List + BHT", gList, pq, &cLBHT); }
    { LIN pq; ok &= checkCombo("List + LIN", gList, pq, nullptr); }
    { BHA pq; ok &= checkCombo("Hash + BHA", gHash, pq, &cHBHA); }
    { BHT pq; ok &= checkCombo("Hash + BHT", gHash, pq, &cHBHT); }
    { LIN pq; ok &= checkCombo("Hash + LIN", gHash, pq, nullptr); }

    if (cLBHA.extract_min != cLBHT.extract_min ||
        cLBHA.decrease_key != cLBHT.decrease_key ||
        cLBHA.swaps != cLBHT.swaps) {
        std::cout << "  [FAIL] List BHA vs BHT counter mismatch in Test 4\n";
        ok = false;
    }
    if (cHBHA.extract_min != cHBHT.extract_min ||
        cHBHA.decrease_key != cHBHT.decrease_key ||
        cHBHA.swaps != cHBHT.swaps) {
        std::cout << "  [FAIL] Hash BHA vs BHT counter mismatch in Test 4\n";
        ok = false;
    }

    FreeList(gList);
    FreeHash(gHash);

    std::cout << "Test 4 Summary: " << (ok ? "PASS" : "FAIL") << "\n\n";
    return ok;
}

inline bool RunAllCorrectnessTests(uint64_t seed = 0) {
    bool ok = true;
    ok &= RunTest1();
    ok &= RunTest2();
    ok &= RunTest3(seed);
    ok &= RunTest4();
    std::cout << "============================================================\n";
    std::cout << "ALL CORRECTNESS TESTS (1-4): " << (ok ? "PASSED" : "FAILED") << "\n";
    std::cout << "============================================================\n";
    return ok;
}
