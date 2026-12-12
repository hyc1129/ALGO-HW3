#pragma once

#include "pq.hpp"

#include <chrono>
#include <cstdint>
#include <vector>

struct DijkstraStep {
    int32_t newNode = -1;
    int64_t dist = INF;
    std::vector<int32_t> decreased;
};

// ============================================================================
// Single Shared Dijkstra Main Loop (Used by All 6 Graph x PQ Combinations)
// ============================================================================
// - CountOps        = false: zero counter instructions (used for timing runs)
// - CountOps        = true:  counts ExtractMin, DecreaseKey, and heap swaps
// - Trace           = true:  records per-round (newNode, dist, decreased[])
// - TimeInsertBatch = true:  times the n Inserts as ONE batch (2 clock reads)

template <typename Graph,
          typename PQ,
          bool CountOps = false,
          bool Trace = false,
          bool TimeInsertBatch = false>
void Dijkstra(const Graph& g,
              PQ& pq,
              int n,
              int s,
              std::vector<int64_t>& d,
              std::vector<int32_t>& parent,
              std::vector<DijkstraStep>* trace = nullptr,
              double* insertBatchMs = nullptr) {
    d.assign(static_cast<size_t>(n), INF);
    parent.assign(static_cast<size_t>(n), -1);
    if constexpr (Trace) {
        if (trace) trace->clear();
    }

    std::chrono::steady_clock::time_point tInsertStart;
    if constexpr (TimeInsertBatch) {
        tInsertStart = std::chrono::steady_clock::now();
    }
    for (int v = 0; v < n; ++v) {
        d[v] = (v == s) ? 0 : INF;
        parent[v] = -1;
        pq.template Insert<CountOps>(v, d[v]);
    }
    if constexpr (TimeInsertBatch) {
        auto tInsertEnd = std::chrono::steady_clock::now();
        if (insertBatchMs) {
            *insertBatchMs = std::chrono::duration<double, std::milli>(tInsertEnd - tInsertStart).count();
        }
    }

    while (!pq.IsEmpty()) {
        int64_t minD = INF;
        int newNode = pq.template ExtractMin<CountOps>(&minD);
        if (minD == INF) break; // remaining vertices are unreachable

        DijkstraStep* step = nullptr;
        if constexpr (Trace) {
            if (trace) {
                trace->push_back({newNode, minD, {}});
                step = &trace->back();
            }
        }

        g.ForEachNeighbor(newNode, [&](int v, int w) {
            int64_t cand = static_cast<int64_t>(w) + d[newNode];
            if (cand < d[v]) {
                d[v] = cand;
                pq.template DecreaseKey<CountOps>(v, d[v]);
                parent[v] = newNode;
                if constexpr (Trace) {
                    if (step) step->decreased.push_back(v);
                }
            }
        });
    }
}

inline int64_t SumReachableDistances(const std::vector<int64_t>& d) {
    int64_t total = 0;
    for (int64_t x : d) {
        if (x < INF) total += x;
    }
    return total;
}
