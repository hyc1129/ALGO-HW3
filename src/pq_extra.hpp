#pragma once

#include "pq.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

// ============================================================================
// Q3(b) 3-Factor Ablation Priority Queues (BHT vs. BHA Overhead Isolation)
// ============================================================================
// All three variants follow the EXACT same swap rules as BHA and BHT so their
// swap counts are guaranteed identical (verified before timing in Exp 4):
//   1. BHT_AuxArray: removes O(log n) bit-path walk via an auxiliary node array
//   2. BHA_Padded:   pads BHA array entries to sizeof(BHTNode) (cache footprint)
//   3. BHT_Pool:     removes per-op new/delete via a pre-allocated node pool

// ----------------------------------------------------------------------------
// Factor 1: BHT_AuxArray (keeps new/delete & tree pointers, removes bit-path)
// ----------------------------------------------------------------------------

struct BHT_AuxArray;
inline void FreeBHT_AuxArray(BHT_AuxArray& pq);

struct BHT_AuxArray {
    BHTNode* root = nullptr;
    std::vector<BHTNode*> node; // node[v] -> heap node holding vertex v
    std::vector<BHTNode*> slot; // 1-indexed auxiliary array: slot[1..size]
    int32_t size = 0;
    OpCounters* counters = nullptr;

    BHT_AuxArray() = default;
    ~BHT_AuxArray() { FreeBHT_AuxArray(*this); }

    void Init(int n, OpCounters* c = nullptr) {
        FreeBHT_AuxArray(*this);
        node.assign(static_cast<size_t>(n), nullptr);
        slot.assign(static_cast<size_t>(n) + 1, nullptr);
        size = 0;
        counters = c;
    }

    template <bool CountOps = false>
    void SwapNodes(BHTNode* a, BHTNode* b) {
        std::swap(a->v, b->v);
        std::swap(a->key, b->key);
        node[a->v] = a;
        node[b->v] = b;
        if constexpr (CountOps) {
            if (counters) counters->swaps++;
        }
    }

    template <bool CountOps = false>
    void SiftUp(BHTNode* cur) {
        while (cur->parent != nullptr) {
            if (cur->key < cur->parent->key) {
                SwapNodes<CountOps>(cur, cur->parent);
                cur = cur->parent;
            } else {
                break;
            }
        }
    }

    template <bool CountOps = false>
    void SiftDown(BHTNode* cur) {
        while (cur->left != nullptr) {
            BHTNode* smallest = cur->left;
            if (cur->right != nullptr && cur->right->key < cur->left->key) {
                smallest = cur->right;
            }
            if (cur->key > smallest->key) {
                SwapNodes<CountOps>(cur, smallest);
                cur = smallest;
            } else {
                break;
            }
        }
    }

    template <bool CountOps = false>
    void Insert(int v, int64_t key) {
        BHTNode* nn = new BHTNode{v, key, nullptr, nullptr, nullptr};
        size++;
        slot[size] = nn;
        if (size == 1) {
            root = nn;
        } else {
            BHTNode* p = slot[size / 2]; // O(1) lookup instead of bit-path walk
            nn->parent = p;
            if ((size & 1) == 0) p->left = nn;
            else p->right = nn;
        }
        node[v] = nn;
        SiftUp<CountOps>(nn);
    }

    template <bool CountOps = false>
    int ExtractMin(int64_t* key) {
        if constexpr (CountOps) {
            if (counters) counters->extract_min++;
        }
        int minV = root->v;
        int64_t minKey = root->key;
        if (key) *key = minKey;
        node[minV] = nullptr;

        if (size == 1) {
            delete root;
            root = nullptr;
            slot[1] = nullptr;
            size = 0;
            return minV;
        }

        BHTNode* last = slot[size]; // O(1) lookup instead of bit-path walk
        slot[size] = nullptr;
        root->v = last->v;
        root->key = last->key;
        node[root->v] = root;

        if (last->parent->left == last) last->parent->left = nullptr;
        else last->parent->right = nullptr;
        delete last;
        size--;
        SiftDown<CountOps>(root);
        return minV;
    }

    template <bool CountOps = false>
    void DecreaseKey(int v, int64_t newKey) {
        if constexpr (CountOps) {
            if (counters) counters->decrease_key++;
        }
        BHTNode* cur = node[v];
        cur->key = newKey;
        SiftUp<CountOps>(cur);
    }

    int IsEmpty() const { return size == 0 ? 1 : 0; }
};

inline void FreeBHT_AuxArray(BHT_AuxArray& pq) {
    for (int i = 1; i <= pq.size; ++i) {
        delete pq.slot[i];
        pq.slot[i] = nullptr;
    }
    pq.root = nullptr;
    pq.size = 0;
    std::fill(pq.node.begin(), pq.node.end(), nullptr);
}

// ----------------------------------------------------------------------------
// Factor 2: BHA_Padded (exact BHA array, entries padded to sizeof(BHTNode))
// ----------------------------------------------------------------------------

struct PaddedHeapItem {
    int32_t v = -1;
    int64_t key = INF;
    uint8_t pad[sizeof(BHTNode) - sizeof(HeapItem)] = {};
};
static_assert(sizeof(PaddedHeapItem) == sizeof(BHTNode),
              "PaddedHeapItem must match sizeof(BHTNode) to isolate cache footprint");

struct BHA_Padded {
    std::vector<PaddedHeapItem> heap;
    std::vector<int32_t> pos;
    int32_t size = 0;
    OpCounters* counters = nullptr;

    void Init(int n, OpCounters* c = nullptr) {
        heap.resize(static_cast<size_t>(n));
        pos.assign(static_cast<size_t>(n), -1);
        size = 0;
        counters = c;
    }

    template <bool CountOps = false>
    void SwapItems(int i, int j) {
        std::swap(heap[i].v, heap[j].v);
        std::swap(heap[i].key, heap[j].key);
        pos[heap[i].v] = i;
        pos[heap[j].v] = j;
        if constexpr (CountOps) {
            if (counters) counters->swaps++;
        }
    }

    template <bool CountOps = false>
    void SiftUp(int i) {
        while (i > 0) {
            int p = (i - 1) / 2;
            if (heap[i].key < heap[p].key) {
                SwapItems<CountOps>(i, p);
                i = p;
            } else {
                break;
            }
        }
    }

    template <bool CountOps = false>
    void SiftDown(int i) {
        while (true) {
            int left = 2 * i + 1;
            if (left >= size) break;
            int right = left + 1;
            int smallest = left;
            if (right < size && heap[right].key < heap[left].key) {
                smallest = right;
            }
            if (heap[i].key > heap[smallest].key) {
                SwapItems<CountOps>(i, smallest);
                i = smallest;
            } else {
                break;
            }
        }
    }

    template <bool CountOps = false>
    void Insert(int v, int64_t key) {
        int idx = size++;
        heap[idx].v = v;
        heap[idx].key = key;
        pos[v] = idx;
        SiftUp<CountOps>(idx);
    }

    template <bool CountOps = false>
    int ExtractMin(int64_t* key) {
        if constexpr (CountOps) {
            if (counters) counters->extract_min++;
        }
        int minV = heap[0].v;
        if (key) *key = heap[0].key;
        pos[minV] = -1;
        size--;
        if (size > 0) {
            heap[0].v = heap[size].v;
            heap[0].key = heap[size].key;
            pos[heap[0].v] = 0;
            SiftDown<CountOps>(0);
        }
        return minV;
    }

    template <bool CountOps = false>
    void DecreaseKey(int v, int64_t newKey) {
        if constexpr (CountOps) {
            if (counters) counters->decrease_key++;
        }
        int idx = pos[v];
        heap[idx].key = newKey;
        SiftUp<CountOps>(idx);
    }

    int IsEmpty() const { return size == 0 ? 1 : 0; }
};

// ----------------------------------------------------------------------------
// Factor 3: BHT_Pool (keeps tree pointers & bit-path walk, removes new/delete)
// ----------------------------------------------------------------------------

struct BHT_Pool {
    BHTNode* root = nullptr;
    std::vector<BHTNode*> node;
    std::vector<BHTNode> pool; // pre-allocated in Init; zero new/delete during Dijkstra
    int32_t poolUsed = 0;
    int32_t size = 0;
    OpCounters* counters = nullptr;

    void Init(int n, OpCounters* c = nullptr) {
        root = nullptr;
        node.assign(static_cast<size_t>(n), nullptr);
        pool.resize(static_cast<size_t>(n));
        poolUsed = 0;
        size = 0;
        counters = c;
    }

    template <bool CountOps = false>
    void SwapNodes(BHTNode* a, BHTNode* b) {
        std::swap(a->v, b->v);
        std::swap(a->key, b->key);
        node[a->v] = a;
        node[b->v] = b;
        if constexpr (CountOps) {
            if (counters) counters->swaps++;
        }
    }

    template <bool CountOps = false>
    void SiftUp(BHTNode* cur) {
        while (cur->parent != nullptr) {
            if (cur->key < cur->parent->key) {
                SwapNodes<CountOps>(cur, cur->parent);
                cur = cur->parent;
            } else {
                break;
            }
        }
    }

    template <bool CountOps = false>
    void SiftDown(BHTNode* cur) {
        while (cur->left != nullptr) {
            BHTNode* smallest = cur->left;
            if (cur->right != nullptr && cur->right->key < cur->left->key) {
                smallest = cur->right;
            }
            if (cur->key > smallest->key) {
                SwapNodes<CountOps>(cur, smallest);
                cur = smallest;
            } else {
                break;
            }
        }
    }

    template <bool CountOps = false>
    void Insert(int v, int64_t key) {
        BHTNode* nn = &pool[poolUsed++];
        nn->v = v;
        nn->key = key;
        nn->left = nullptr;
        nn->right = nullptr;
        nn->parent = nullptr;

        size++;
        if (size == 1) {
            root = nn;
        } else {
            BHTNode* p = FindNodeBHT(root, size / 2); // keeps bit-path walk
            nn->parent = p;
            if ((size & 1) == 0) p->left = nn;
            else p->right = nn;
        }
        node[v] = nn;
        SiftUp<CountOps>(nn);
    }

    template <bool CountOps = false>
    int ExtractMin(int64_t* key) {
        if constexpr (CountOps) {
            if (counters) counters->extract_min++;
        }
        int minV = root->v;
        int64_t minKey = root->key;
        if (key) *key = minKey;
        node[minV] = nullptr;

        if (size == 1) {
            root = nullptr;
            size = 0;
            return minV;
        }

        BHTNode* last = FindNodeBHT(root, size); // keeps bit-path walk
        root->v = last->v;
        root->key = last->key;
        node[root->v] = root;

        if (last->parent->left == last) last->parent->left = nullptr;
        else last->parent->right = nullptr;
        size--;
        SiftDown<CountOps>(root);
        return minV;
    }

    template <bool CountOps = false>
    void DecreaseKey(int v, int64_t newKey) {
        if constexpr (CountOps) {
            if (counters) counters->decrease_key++;
        }
        BHTNode* cur = node[v];
        cur->key = newKey;
        SiftUp<CountOps>(cur);
    }

    int IsEmpty() const { return size == 0 ? 1 : 0; }
};
