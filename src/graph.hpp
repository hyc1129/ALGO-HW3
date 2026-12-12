#pragma once

#include <cstdint>
#include <random>
#include <unordered_map>
#include <utility>
#include <vector>

struct EdgeInput {
    int32_t u;
    int32_t v;
    int32_t w;
};

// ============================================================================
// Cross-Compiler Deterministic RNG & Shared GenGraph(n, k, seed)
// ============================================================================
// Avoids std::uniform_int_distribution and std::shuffle so identical seeds
// produce bit-identical graphs on both MSVC and GCC/Clang.

inline uint64_t RandBelow(std::mt19937_64& rng, uint64_t bound) {
    uint64_t threshold = (0ULL - bound) % bound;
    while (true) {
        uint64_t r = rng();
        if (r >= threshold) {
            return r % bound;
        }
    }
}

inline int32_t RandWeight(std::mt19937_64& rng) {
    return static_cast<int32_t>(1 + RandBelow(rng, 1000)); // UNI(1, 1000)
}

inline std::vector<EdgeInput> GenGraph(int n, int k, uint64_t seed) {
    std::vector<EdgeInput> edges;
    if (n <= 1 || k <= 0) return edges;

    int64_t m = static_cast<int64_t>(n) * k;
    edges.reserve(static_cast<size_t>(m));

    std::mt19937_64 rng(seed);

    // 1. Random permutation pi[0..n-1] via explicit Fisher-Yates -> Hamiltonian cycle
    std::vector<int32_t> pi(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) pi[i] = i;
    for (int i = n - 1; i > 0; --i) {
        int j = static_cast<int>(RandBelow(rng, static_cast<uint64_t>(i + 1)));
        std::swap(pi[i], pi[j]);
    }

    std::vector<int32_t> cycleNext(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        int32_t u = pi[i];
        int32_t v = pi[(i + 1) % n];
        cycleNext[u] = v;
        edges.push_back({u, v, RandWeight(rng)});
    }

    if (k == 1) return edges;

    // 2. For each vertex u, sample k - 1 distinct targets uniformly from V \ {u, cycleNext[u]}
    //    using a persistent permutation pool[] + inverse index inv[] in O(k) per vertex.
    std::vector<int32_t> pool(static_cast<size_t>(n));
    std::vector<int32_t> inv(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        pool[i] = i;
        inv[i] = i;
    }

    auto swapPool = [&](int a, int b) {
        if (a == b) return;
        std::swap(pool[a], pool[b]);
        inv[pool[a]] = a;
        inv[pool[b]] = b;
    };

    const int avail = n - 2; // indices [0 .. avail - 1] exclude u and cycleNext[u]
    const int extra = k - 1;
    for (int u = 0; u < n; ++u) {
        swapPool(inv[u], n - 1);
        swapPool(inv[cycleNext[u]], n - 2);
        for (int j = 0; j < extra; ++j) {
            int r = j + static_cast<int>(RandBelow(rng, static_cast<uint64_t>(avail - j)));
            swapPool(j, r);
            edges.push_back({u, pool[j], RandWeight(rng)});
        }
    }

    return edges;
}

// ============================================================================
// 1. List: Adjacency List (std::vector<std::vector<AdjEdge>>)
// ============================================================================

struct AdjEdge {
    int32_t to;
    int32_t weight;
};

struct ListGraph {
    std::vector<std::vector<AdjEdge>> adj;

    template <typename Fn>
    void ForEachNeighbor(int u, Fn&& fn) const;
};

inline ListGraph BuildList(int n, const std::vector<EdgeInput>& edges) {
    ListGraph g;
    std::vector<int32_t> deg(static_cast<size_t>(n), 0);
    for (const EdgeInput& e : edges) {
        deg[e.u]++;
    }
    g.adj.resize(static_cast<size_t>(n));
    for (int u = 0; u < n; ++u) {
        if (deg[u] > 0) {
            g.adj[u].reserve(static_cast<size_t>(deg[u]));
        }
    }
    for (const EdgeInput& e : edges) {
        g.adj[e.u].push_back({e.v, e.w});
    }
    return g;
}

inline int WeightList(const ListGraph& g, int u, int v) {
    if (u < 0 || u >= static_cast<int>(g.adj.size())) return -1;
    for (const AdjEdge& e : g.adj[u]) {
        if (e.to == v) return e.weight;
    }
    return -1;
}

template <typename Fn>
inline void ForEachNeighborList(const ListGraph& g, int u, Fn&& fn) {
    for (const AdjEdge& e : g.adj[u]) {
        fn(e.to, e.weight);
    }
}

inline void FreeList(ListGraph& g) {
    std::vector<std::vector<AdjEdge>>().swap(g.adj);
}

template <typename Fn>
inline void ListGraph::ForEachNeighbor(int u, Fn&& fn) const {
    ForEachNeighborList(*this, u, std::forward<Fn>(fn));
}

// ============================================================================
// 2. Hash: 2-Layer Hash Table (std::unordered_map<int, std::unordered_map<int, int>>)
// ============================================================================

struct HashGraph {
    std::unordered_map<int32_t, std::unordered_map<int32_t, int32_t>> H;

    template <typename Fn>
    void ForEachNeighbor(int u, Fn&& fn) const;
};

inline HashGraph BuildHash(int n, const std::vector<EdgeInput>& edges) {
    HashGraph g;
    std::vector<int32_t> deg(static_cast<size_t>(n), 0);
    for (const EdgeInput& e : edges) {
        deg[e.u]++;
    }
    // Fair degree pre-reservation matching BuildList: reserve top-level H and every H_u
    g.H.reserve(static_cast<size_t>(n));
    for (int u = 0; u < n; ++u) {
        if (deg[u] > 0) {
            g.H[u].reserve(static_cast<size_t>(deg[u]));
        }
    }
    for (const EdgeInput& e : edges) {
        g.H[e.u].emplace(e.v, e.w);
    }
    return g;
}

inline int WeightHash(const HashGraph& g, int u, int v) {
    auto it = g.H.find(u);
    if (it == g.H.end()) return -1;
    auto it2 = it->second.find(v);
    if (it2 == it->second.end()) return -1;
    return it2->second;
}

template <typename Fn>
inline void ForEachNeighborHash(const HashGraph& g, int u, Fn&& fn) {
    auto it = g.H.find(u);
    if (it == g.H.end()) return;
    for (const auto& kv : it->second) {
        fn(kv.first, kv.second);
    }
}

inline void FreeHash(HashGraph& g) {
    std::unordered_map<int32_t, std::unordered_map<int32_t, int32_t>>().swap(g.H);
}

template <typename Fn>
inline void HashGraph::ForEachNeighbor(int u, Fn&& fn) const {
    ForEachNeighborHash(*this, u, std::forward<Fn>(fn));
}

// ============================================================================
// Q6 Adversarial Graph: Near-100% DecreaseKey Relaxation DAG
// ============================================================================
// Vertices 0..n-1 settle strictly in order 0, 1, ..., n-1 with final D(u) = u:
//   - Spine edge (u, u+1): w = 1
//   - Forward chord (u, v) for v > u + 1: w = (n - u) * n + (v - u)
//     so tentative distance T(u, v) = D(u) + w = (n - u) * n + v strictly
//     decreases as u increases -> EVERY edge triggers DecreaseKey!
// Emitted in descending v order per u so each newly relaxed vertex bubbles
// past unrelaxed vertices in the heap, approaching Theta(m log n) swaps.

inline std::vector<EdgeInput> GenWorstCaseDecreaseKeyGraph(int n, int maxOutDeg) {
    std::vector<EdgeInput> edges;
    if (n <= 1 || maxOutDeg <= 0) return edges;

    int64_t approxM = static_cast<int64_t>(n) * maxOutDeg;
    int64_t maxDagM = static_cast<int64_t>(n) * (n - 1) / 2;
    edges.reserve(static_cast<size_t>(approxM < maxDagM ? approxM : maxDagM));

    for (int u = 0; u < n - 1; ++u) {
        int remaining = n - 1 - u; // candidates: u+1 .. n-1
        int take = (maxOutDeg < remaining) ? maxOutDeg : remaining;
        int chords = take - 1;     // reserve 1 slot for spine edge (u, u+1)

        // Emit forward chords in descending v order: v = n-1 down to n-chords
        for (int i = 0; i < chords; ++i) {
            int v = (n - 1) - i;
            int64_t w64 = static_cast<int64_t>(n - u) * n + (v - u);
            edges.push_back({u, v, static_cast<int32_t>(w64)});
        }
        // Emit spine edge (u, u+1) with weight 1 last
        edges.push_back({u, u + 1, 1});
    }
    return edges;
}
