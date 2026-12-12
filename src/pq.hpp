#pragma once

#include <algorithm>
#include <bit>
#include <cstdint>
#include <iostream>
#include <limits>
#include <queue>
#include <utility>
#include <vector>

#ifdef DIJKBENCH_PROFILE_NOINLINE
  #if defined(_MSC_VER)
    #define DIJK_PQ_FUNC __declspec(noinline)
  #else
    #define DIJK_PQ_FUNC __attribute__((noinline))
  #endif
#else
  #define DIJK_PQ_FUNC inline
#endif

constexpr int64_t INF = (std::numeric_limits<int64_t>::max)() / 4;

struct OpCounters {
    uint64_t extract_min = 0;
    uint64_t decrease_key = 0;
    uint64_t swaps = 0;

    void Reset() {
        extract_min = 0;
        decrease_key = 0;
        swaps = 0;
    }
};

// ============================================================================
// 1. BHA: Binary Heap (0-indexed Array Implementation)
// ============================================================================

struct HeapItem {
    int32_t v = -1;
    int64_t key = INF;
};

struct BHA {
    std::vector<HeapItem> heap;
    std::vector<int32_t> pos; // pos[v] = index of vertex v in heap (-1 if absent)
    int32_t size = 0;
    OpCounters* counters = nullptr;

    void Init(int n, OpCounters* c = nullptr);
    template <bool CountOps = false>
    void Insert(int v, int64_t key);
    template <bool CountOps = false>
    int ExtractMin(int64_t* key);
    template <bool CountOps = false>
    void DecreaseKey(int v, int64_t newKey);
    int IsEmpty() const;
    void Print(std::ostream& os = std::cout) const;
};

inline void InitBHA(BHA& pq, int n, OpCounters* counters = nullptr) {
    pq.heap.resize(static_cast<size_t>(n));
    pq.pos.assign(static_cast<size_t>(n), -1);
    pq.size = 0;
    pq.counters = counters;
}

template <bool CountOps = false>
inline void SwapBHA(BHA& pq, int i, int j) {
    std::swap(pq.heap[i], pq.heap[j]);
    // [PTR-UPDATE 2] Swap: update pos[] for both moved vertices
    pq.pos[pq.heap[i].v] = i;
    pq.pos[pq.heap[j].v] = j;
    if constexpr (CountOps) {
        if (pq.counters) pq.counters->swaps++;
    }
}

template <bool CountOps = false>
inline void SiftUpBHA(BHA& pq, int i) {
    while (i > 0) {
        int parent = (i - 1) / 2;
        if (pq.heap[i].key < pq.heap[parent].key) { // strict <
            SwapBHA<CountOps>(pq, i, parent);
            i = parent;
        } else {
            break;
        }
    }
}

template <bool CountOps = false>
inline void SiftDownBHA(BHA& pq, int i) {
    while (true) {
        int left = 2 * i + 1;
        if (left >= pq.size) break;
        int right = left + 1;
        int smallest = left;
        // Strict <: when left and right children tie, pick left child
        if (right < pq.size && pq.heap[right].key < pq.heap[left].key) {
            smallest = right;
        }
        if (pq.heap[i].key > pq.heap[smallest].key) { // strict >
            SwapBHA<CountOps>(pq, i, smallest);
            i = smallest;
        } else {
            break;
        }
    }
}

template <bool CountOps = false>
DIJK_PQ_FUNC void InsertBHA(BHA& pq, int v, int64_t key) {
    if (pq.size >= static_cast<int32_t>(pq.heap.size())) {
        pq.heap.resize(static_cast<size_t>(pq.size) + 1);
    }
    if (v >= static_cast<int>(pq.pos.size())) {
        pq.pos.resize(static_cast<size_t>(v) + 1, -1);
    }
    int idx = pq.size++;
    pq.heap[idx] = {v, key};
    // [PTR-UPDATE 1] Insert: record new index of v
    pq.pos[v] = idx;
    SiftUpBHA<CountOps>(pq, idx);
}

template <bool CountOps = false>
DIJK_PQ_FUNC int ExtractMinBHA(BHA& pq, int64_t* key) {
    if constexpr (CountOps) {
        if (pq.counters) pq.counters->extract_min++;
    }
    HeapItem minItem = pq.heap[0];
    if (key) *key = minItem.key;
    // [PTR-UPDATE 3a] ExtractMin: invalidate extracted vertex
    pq.pos[minItem.v] = -1;
    pq.size--;
    if (pq.size > 0) {
        pq.heap[0] = pq.heap[pq.size];
        // [PTR-UPDATE 3b] ExtractMin: update moved last node to root (index 0)
        pq.pos[pq.heap[0].v] = 0;
        SiftDownBHA<CountOps>(pq, 0);
    }
    return minItem.v;
}

template <bool CountOps = false>
DIJK_PQ_FUNC void DecreaseKeyBHA(BHA& pq, int v, int64_t newKey) {
    if constexpr (CountOps) {
        if (pq.counters) pq.counters->decrease_key++;
    }
    int idx = pq.pos[v];
    pq.heap[idx].key = newKey;
    SiftUpBHA<CountOps>(pq, idx);
}

inline int IsEmptyBHA(const BHA& pq) {
    return pq.size == 0 ? 1 : 0;
}

inline void PrintBHA(const BHA& pq, std::ostream& os = std::cout) {
    if (pq.size == 0) {
        os << "  (empty)\n";
        return;
    }
    int level = 0;
    int start = 0;
    int count = 1;
    while (start < pq.size) {
        int end = start + count;
        if (end > pq.size) end = pq.size;
        os << "  Level " << level << ":";
        for (int i = start; i < end; ++i) {
            os << " (" << pq.heap[i].v << ", " << pq.heap[i].key << ")";
            if (i > 0) {
                int p = (i - 1) / 2;
                char side = (i == 2 * p + 1) ? 'L' : 'R';
                os << "[" << pq.heap[p].v << "->" << side << "]";
            }
        }
        os << "\n";
        start = end;
        count *= 2;
        level++;
    }
}

inline bool VerifyPointersBHA(const BHA& pq, int totalVertices, std::ostream* os = nullptr) {
    bool ok = true;
    std::vector<uint8_t> inHeap(static_cast<size_t>(totalVertices), 0);
    for (int i = 0; i < pq.size; ++i) {
        int v = pq.heap[i].v;
        if (v < 0 || v >= totalVertices || pq.pos[v] != i) {
            ok = false;
            if (os) *os << "  [FAIL] BHA pos mismatch at index " << i << " for vertex " << v << "\n";
        } else {
            inHeap[v] = 1;
        }
    }
    for (int v = 0; v < totalVertices; ++v) {
        if (!inHeap[v] && pq.pos[v] != -1) {
            ok = false;
            if (os) *os << "  [FAIL] BHA absent vertex " << v << " has pos=" << pq.pos[v] << "\n";
        }
    }
    if (ok && os) {
        *os << "  [OK] BHA pos[] verified (" << pq.size << " active, "
            << (totalVertices - pq.size) << " invalid/-1)\n";
    }
    return ok;
}

inline void BHA::Init(int n, OpCounters* c) { InitBHA(*this, n, c); }
template <bool CountOps>
inline void BHA::Insert(int v, int64_t key) { InsertBHA<CountOps>(*this, v, key); }
template <bool CountOps>
inline int BHA::ExtractMin(int64_t* key) { return ExtractMinBHA<CountOps>(*this, key); }
template <bool CountOps>
inline void BHA::DecreaseKey(int v, int64_t newKey) { DecreaseKeyBHA<CountOps>(*this, v, newKey); }
inline int BHA::IsEmpty() const { return IsEmptyBHA(*this); }
inline void BHA::Print(std::ostream& os) const { PrintBHA(*this, os); }

// ============================================================================
// 2. BHT: Binary Heap (Pointer-based Binary Tree Implementation)
// ============================================================================

struct BHTNode {
    int32_t v = -1;
    int64_t key = INF;
    BHTNode* left = nullptr;
    BHTNode* right = nullptr;
    BHTNode* parent = nullptr;
};

struct BHT;
inline void FreeBHT(BHT& pq);

struct BHT {
    BHTNode* root = nullptr;
    std::vector<BHTNode*> node; // node[v] = heap node holding vertex v (nullptr if absent)
    int32_t size = 0;
    OpCounters* counters = nullptr;

    BHT() = default;
    ~BHT() { FreeBHT(*this); }

    void Init(int n, OpCounters* c = nullptr);
    template <bool CountOps = false>
    void Insert(int v, int64_t key);
    template <bool CountOps = false>
    int ExtractMin(int64_t* key);
    template <bool CountOps = false>
    void DecreaseKey(int v, int64_t newKey);
    int IsEmpty() const;
    void Print(std::ostream& os = std::cout) const;
};

inline void FreeBHT(BHT& pq) {
    if (pq.root != nullptr) {
        // Iterative deletion (no recursion)
        std::vector<BHTNode*> stk;
        stk.push_back(pq.root);
        while (!stk.empty()) {
            BHTNode* cur = stk.back();
            stk.pop_back();
            if (cur->left) stk.push_back(cur->left);
            if (cur->right) stk.push_back(cur->right);
            delete cur;
        }
        pq.root = nullptr;
    }
    pq.size = 0;
    std::fill(pq.node.begin(), pq.node.end(), nullptr);
}

inline void InitBHT(BHT& pq, int n, OpCounters* counters = nullptr) {
    FreeBHT(pq);
    pq.node.assign(static_cast<size_t>(n), nullptr);
    pq.size = 0;
    pq.counters = counters;
}

// 1-indexed binary bit-path navigation ("How to find the CORRECT node?")
// Strip leading 1 bit of idx, read remaining bits MSB -> LSB: 0 = left, 1 = right.
inline BHTNode* FindNodeBHT(BHTNode* root, int idx) {
    unsigned int u = static_cast<unsigned int>(idx);
    int highestBit = std::bit_width(u) - 1;
    BHTNode* cur = root;
    for (int b = highestBit - 1; b >= 0; --b) {
        cur = ((u >> b) & 1u) ? cur->right : cur->left;
    }
    return cur;
}

template <bool CountOps = false>
inline void SwapBHT(BHT& pq, BHTNode* a, BHTNode* b) {
    // Swap stored data (v, key) only, NOT tree node links
    std::swap(a->v, b->v);
    std::swap(a->key, b->key);
    // [PTR-UPDATE 2] Swap: update node[] for both moved vertices
    pq.node[a->v] = a;
    pq.node[b->v] = b;
    if constexpr (CountOps) {
        if (pq.counters) pq.counters->swaps++;
    }
}

template <bool CountOps = false>
inline void SiftUpBHT(BHT& pq, BHTNode* cur) {
    while (cur->parent != nullptr) {
        if (cur->key < cur->parent->key) { // strict <
            SwapBHT<CountOps>(pq, cur, cur->parent);
            cur = cur->parent;
        } else {
            break;
        }
    }
}

template <bool CountOps = false>
inline void SiftDownBHT(BHT& pq, BHTNode* cur) {
    while (cur->left != nullptr) {
        BHTNode* smallest = cur->left;
        // Strict <: when left and right children tie, pick left child
        if (cur->right != nullptr && cur->right->key < cur->left->key) {
            smallest = cur->right;
        }
        if (cur->key > smallest->key) { // strict >
            SwapBHT<CountOps>(pq, cur, smallest);
            cur = smallest;
        } else {
            break;
        }
    }
}

template <bool CountOps = false>
DIJK_PQ_FUNC void InsertBHT(BHT& pq, int v, int64_t key) {
    if (v >= static_cast<int>(pq.node.size())) {
        pq.node.resize(static_cast<size_t>(v) + 1, nullptr);
    }
    BHTNode* nn = new BHTNode{v, key, nullptr, nullptr, nullptr};
    pq.size++;
    if (pq.size == 1) {
        pq.root = nn;
    } else {
        BHTNode* parent = FindNodeBHT(pq.root, pq.size / 2);
        nn->parent = parent;
        if ((pq.size & 1) == 0) {
            parent->left = nn;
        } else {
            parent->right = nn;
        }
    }
    // [PTR-UPDATE 1] Insert: record heap node pointer for v
    pq.node[v] = nn;
    SiftUpBHT<CountOps>(pq, nn);
}

template <bool CountOps = false>
DIJK_PQ_FUNC int ExtractMinBHT(BHT& pq, int64_t* key) {
    if constexpr (CountOps) {
        if (pq.counters) pq.counters->extract_min++;
    }
    int minV = pq.root->v;
    int64_t minKey = pq.root->key;
    if (key) *key = minKey;
    // [PTR-UPDATE 3a] ExtractMin: invalidate extracted vertex
    pq.node[minV] = nullptr;

    if (pq.size == 1) {
        delete pq.root;
        pq.root = nullptr;
        pq.size = 0;
        return minV;
    }

    BHTNode* last = FindNodeBHT(pq.root, pq.size);
    pq.root->v = last->v;
    pq.root->key = last->key;
    // [PTR-UPDATE 3b] ExtractMin: update moved last node to root
    pq.node[pq.root->v] = pq.root;

    if (last->parent->left == last) {
        last->parent->left = nullptr;
    } else {
        last->parent->right = nullptr;
    }
    delete last;
    pq.size--;
    SiftDownBHT<CountOps>(pq, pq.root);
    return minV;
}

template <bool CountOps = false>
DIJK_PQ_FUNC void DecreaseKeyBHT(BHT& pq, int v, int64_t newKey) {
    if constexpr (CountOps) {
        if (pq.counters) pq.counters->decrease_key++;
    }
    BHTNode* cur = pq.node[v];
    cur->key = newKey;
    SiftUpBHT<CountOps>(pq, cur);
}

inline int IsEmptyBHT(const BHT& pq) {
    return pq.size == 0 ? 1 : 0;
}

inline void PrintBHT(const BHT& pq, std::ostream& os = std::cout) {
    if (pq.root == nullptr) {
        os << "  (empty)\n";
        return;
    }
    std::queue<BHTNode*> q;
    q.push(pq.root);
    int level = 0;
    while (!q.empty()) {
        size_t levelCount = q.size();
        os << "  Level " << level << ":";
        for (size_t i = 0; i < levelCount; ++i) {
            BHTNode* cur = q.front();
            q.pop();
            os << " (" << cur->v << ", " << cur->key << ")";
            if (cur->parent != nullptr) {
                char side = (cur->parent->left == cur) ? 'L' : 'R';
                os << "[" << cur->parent->v << "->" << side << "]";
            }
            if (cur->left) q.push(cur->left);
            if (cur->right) q.push(cur->right);
        }
        os << "\n";
        level++;
    }
}

inline bool VerifyPointersBHT(const BHT& pq, int totalVertices, std::ostream* os = nullptr) {
    bool ok = true;
    std::vector<uint8_t> inHeap(static_cast<size_t>(totalVertices), 0);
    int visited = 0;
    if (pq.root != nullptr) {
        std::queue<BHTNode*> q;
        q.push(pq.root);
        while (!q.empty()) {
            BHTNode* cur = q.front();
            q.pop();
            visited++;
            int v = cur->v;
            if (v < 0 || v >= totalVertices || pq.node[v] != cur) {
                ok = false;
                if (os) *os << "  [FAIL] BHT node[] mismatch for vertex " << v << "\n";
            } else {
                inHeap[v] = 1;
            }
            if (cur->left) q.push(cur->left);
            if (cur->right) q.push(cur->right);
        }
    }
    if (visited != pq.size) {
        ok = false;
        if (os) *os << "  [FAIL] BHT visited=" << visited << " != size=" << pq.size << "\n";
    }
    for (int v = 0; v < totalVertices; ++v) {
        if (!inHeap[v] && pq.node[v] != nullptr) {
            ok = false;
            if (os) *os << "  [FAIL] BHT absent vertex " << v << " has non-null node[]\n";
        }
    }
    if (ok && os) {
        *os << "  [OK] BHT node[] verified (" << pq.size << " active, "
            << (totalVertices - pq.size) << " invalid/NULL)\n";
    }
    return ok;
}

inline void BHT::Init(int n, OpCounters* c) { InitBHT(*this, n, c); }
template <bool CountOps>
inline void BHT::Insert(int v, int64_t key) { InsertBHT<CountOps>(*this, v, key); }
template <bool CountOps>
inline int BHT::ExtractMin(int64_t* key) { return ExtractMinBHT<CountOps>(*this, key); }
template <bool CountOps>
inline void BHT::DecreaseKey(int v, int64_t newKey) { DecreaseKeyBHT<CountOps>(*this, v, newKey); }
inline int BHT::IsEmpty() const { return IsEmptyBHT(*this); }
inline void BHT::Print(std::ostream& os) const { PrintBHT(*this, os); }

// ============================================================================
// 3. LIN: Linear Scan Priority Queue (No Heap)
// ============================================================================

struct LIN {
    std::vector<int64_t> d;
    std::vector<uint8_t> _T; // 1 = settled (in T), 0 = in queue (V - T)
    int32_t n = 0;
    int32_t size = 0;
    OpCounters* counters = nullptr;

    void Init(int numVertices, OpCounters* c = nullptr);
    template <bool CountOps = false>
    void Insert(int v, int64_t key);
    template <bool CountOps = false>
    int ExtractMin(int64_t* key);
    template <bool CountOps = false>
    void DecreaseKey(int v, int64_t newKey);
    int IsEmpty() const;
    void Print(std::ostream& os = std::cout) const;
};

inline void InitLIN(LIN& pq, int n, OpCounters* counters = nullptr) {
    pq.d.assign(static_cast<size_t>(n), INF);
    pq._T.assign(static_cast<size_t>(n), 1); // initially not inserted
    pq.n = n;
    pq.size = 0;
    pq.counters = counters;
}

template <bool CountOps = false>
DIJK_PQ_FUNC void InsertLIN(LIN& pq, int v, int64_t key) {
    pq.d[v] = key;
    pq._T[v] = 0;
    pq.size++;
}

template <bool CountOps = false>
DIJK_PQ_FUNC int ExtractMinLIN(LIN& pq, int64_t* key) {
    if constexpr (CountOps) {
        if (pq.counters) pq.counters->extract_min++;
    }
    int bestV = -1;
    int64_t bestKey = INF;
    // Scan 0..n-1; replace only on strictly smaller d so ties pick smallest vertex ID
    for (int v = 0; v < pq.n; ++v) {
        if (pq._T[v]) continue;
        if (bestV == -1 || pq.d[v] < bestKey) {
            bestV = v;
            bestKey = pq.d[v];
        }
    }
    pq._T[bestV] = 1;
    pq.size--;
    if (key) *key = bestKey;
    return bestV;
}

template <bool CountOps = false>
DIJK_PQ_FUNC void DecreaseKeyLIN(LIN& pq, int v, int64_t newKey) {
    if constexpr (CountOps) {
        if (pq.counters) pq.counters->decrease_key++;
    }
    pq.d[v] = newKey;
}

inline int IsEmptyLIN(const LIN& pq) {
    return pq.size == 0 ? 1 : 0;
}

inline void PrintLIN(const LIN& pq, std::ostream& os = std::cout) {
    if (pq.size == 0) {
        os << "  (empty)\n";
        return;
    }
    os << "  V - T:";
    for (int v = 0; v < pq.n; ++v) {
        if (!pq._T[v]) {
            os << " (" << v << ", " << pq.d[v] << ")";
        }
    }
    os << "\n";
}

inline void LIN::Init(int numVertices, OpCounters* c) { InitLIN(*this, numVertices, c); }
template <bool CountOps>
inline void LIN::Insert(int v, int64_t key) { InsertLIN<CountOps>(*this, v, key); }
template <bool CountOps>
inline int LIN::ExtractMin(int64_t* key) { return ExtractMinLIN<CountOps>(*this, key); }
template <bool CountOps>
inline void LIN::DecreaseKey(int v, int64_t newKey) { DecreaseKeyLIN<CountOps>(*this, v, newKey); }
inline int LIN::IsEmpty() const { return IsEmptyLIN(*this); }
inline void LIN::Print(std::ostream& os) const { PrintLIN(*this, os); }
