# 程式作業 3：Dijkstra 演算法的 Priority Queue 與圖的儲存方式
# HW3: Dijkstra's Algorithm — Priority Queues & Graph Representations

---

## 環境與語言 / Environment & Language

- **程式語言 / Language**：C++20（僅使用標準函式庫，無外部相依套件 / Standard library only, zero external dependencies）
- **測試編譯器 / Tested Compiler**：MSVC 14.44 (Visual Studio 2022 Professional, x64)；亦相容 GCC 11+ 與 Clang 14+（`-std=c++20`） / Compatible with GCC 11+ & Clang 14+ (`-std=c++20`)
- **Hash Table 實作 / Hash Table Implementation**：使用 C++ 內建 `std::unordered_map` 構成兩層雜湊表（`unordered_map<int32_t, unordered_map<int32_t, int32_t>>`）。在 MSVC STL 與 GCC libstdc++ 中，元素皆串接於內部串列，因此走訪 $H_u$ 列出所有鄰居的時間與元素個數（degree）成正比，即 $O(\text{degree})$，而非與 bucket 個數成正比。
  / Built-in 2-layer `std::unordered_map<int32_t, unordered_map<int32_t, int32_t>>`; both MSVC STL and GCC libstdc++ traverse `H_u` in $O(\text{degree})$ time via an internal linked list of elements (not bucket count).
- **繪圖工具 / Plotting**：Python 3 + `matplotlib`（需執行 `pip install matplotlib`；僅使用標準庫 `csv` 讀取 `data/results.csv`）
  / Python 3 + `matplotlib` (`pip install matplotlib`; reads `data/results.csv` using stdlib `csv`).

---

## 檔案架構 / Source Layout

- `src/pq.hpp` — 三種優先佇列 `BHA`、`BHT`、`LIN` 與五個必要操作（`InsertXXX`、`ExtractMinXXX`、`DecreaseKeyXXX`、`IsEmptyXXX`、`PrintXXX`）
  / Implements `BHA`, `BHT`, and `LIN` (`InsertXXX`, `ExtractMinXXX`, `DecreaseKeyXXX`, `IsEmptyXXX`, `PrintXXX`)
- `src/pq_extra.hpp` — 問題 3(b) 三因子消融實驗用之 heap 變體（`BHT_AuxArray`、`BHA_Padded`、`BHT_Pool`）
  / Q3(b) 3-factor ablation heaps (`BHT_AuxArray`, `BHA_Padded`, `BHT_Pool`)
- `src/graph.hpp` — 跨編譯器確定性隨機圖產生器 `GenGraph(n, k, seed)`、`ListGraph`、`HashGraph`，以及問題 6 專用對抗圖 `GenWorstCaseDecreaseKeyGraph`
  / Cross-compiler deterministic `GenGraph(n, k, seed)`, `ListGraph`, `HashGraph`, and Q6's `GenWorstCaseDecreaseKeyGraph`
- `src/dijkstra.hpp` — 六種組合共用的單一 `Dijkstra` 樣板主迴圈
  / Single template `Dijkstra` main loop shared across all 6 combinations
- `src/tests.hpp` — 正確性測試 1–3 與自訂測試 4
  / Correctness Tests 1–3 + custom Test 4
- `src/experiments.hpp` — 實驗 1–6、獨立行程記憶體量測（`--measure-mem`）與 CSV 輸出（`data/results.csv`）
  / Experiments 1–6, isolated `--measure-mem`, and CSV exporter (`data/results.csv`)
- `src/main.cpp` — 命令列介面（CLI）入口程式
  / CLI entrypoint
- `scripts/plot_results.py` — 讀取 `data/results.csv` 並輸出所有報告圖表至 `plots/`
  / Generates all report figures into `plots/`
- `scripts/win_sampler.cpp` — 問題 2(d) 用之 Windows 外部呼叫堆疊取樣分析器（使用 `dbghelp.dll`，免 VS IDE 授權與管理員權限）
  / External Windows call-stack sampling profiler for Q2(d) (uses `dbghelp.dll`, no VS IDE license or Admin needed)

---

## 編譯方式 / Build Instructions

### Windows（x64 Native Tools Command Prompt for VS 2022）
以下所有 Windows 指令（編譯、測試、實驗）都在「x64 Native Tools Command Prompt for VS 2022」執行，先用 `cd` 切到專案資料夾。
Run every Windows command (build, test, experiments) in the "x64 Native Tools Command Prompt for VS 2022", from the project folder.

```bat
:: 建立輸出資料夾 / Create output folders
if not exist build mkdir build
if not exist data mkdir data

:: Release 最佳化編譯 / Release build (-O2 equivalent)
cl /nologo /O2 /std:c++20 /W4 /EHsc src\main.cpp /Fo:build\ /Fe:build\dijkbench.exe

:: 問題 2(d) 取樣分析器專用編譯 / Sampling-profiler build for Q2(d)
cl /nologo /O2 /Zi /DDIJKBENCH_PROFILE_NOINLINE /std:c++20 /W4 /EHsc src\main.cpp /Fo:build\ /Fd:build\ /Fe:build\dijkbench_prof.exe

:: AddressSanitizer 編譯 / AddressSanitizer build
cl /nologo /O1 /Zi /std:c++20 /W4 /EHsc /fsanitize=address src\main.cpp /Fo:build\ /Fd:build\ /Fe:build\dijkbench_asan.exe

:: Debug 編譯（CRT Debug Heap 洩漏偵測）/ Debug build with CRT leak detection
cl /nologo /Od /Zi /MDd /D_DEBUG /std:c++20 /W4 /EHsc src\main.cpp /Fo:build\ /Fd:build\ /Fe:build\dijkbench_dbg.exe
```

### Linux / WSL（GCC / Clang）
```bash
# 建立輸出資料夾 / Create build directory
mkdir -p build

# Release 最佳化編譯 / Release build
g++ -O2 -std=c++20 -Wall -Wextra src/main.cpp -o build/dijkbench

# 問題 2(d) 取樣分析器專用編譯（供 perf record -g 使用，保留 frame pointer）
# Sampling-profiler build for Q2(d) (for perf record -g, keeping frame pointers)
g++ -O2 -g -fno-omit-frame-pointer -DDIJKBENCH_PROFILE_NOINLINE -std=c++20 src/main.cpp -o build/dijkbench_prof

# AddressSanitizer + LeakSanitizer + UBSan
g++ -O1 -g -std=c++20 -fsanitize=address,undefined -fno-omit-frame-pointer src/main.cpp -o build/dijkbench_asan
```

---

## 重現正確性測試與所有實驗 / Reproducing Correctness Tests & Experiments

### 1. 正確性測試（測試 1–4）/ Correctness Tests (Tests 1–4)
```bat
.\build\dijkbench.exe --test --seed 0
```

### 2. 完整實驗組（每組設定 10 次取平均、續跑支援、單點預估上限 15 分鐘）/ Full Benchmark Suite (10 Trials per Setting, Resume Support, 15-Min Point Budget)
- **續跑支援（助教重測注意）/ Resume Support (Note for TA Re-runs)**：程式預設自動跳過已存在於目標 CSV 的資料點（不重新建圖或計時）。由於繳交壓縮檔已附原始數據 `data/results.csv`，**若助教要實際重新量測，請加上 `--overwrite` 或指定新輸出檔（例如 `--out data\repro.csv`）**。
  / By default, points already present in the target CSV are skipped. Because the archive includes `data/results.csv`, **pass `--overwrite` or specify a new output file (e.g. `--out data\repro.csv`) to actually re-run measurements**.
- **時間上限 / Time Budget**：實驗 1（$k=5$）於 $n > 131072$ 停用 `List+LIN` 與 `Hash+LIN`（`stop_reason=time_budget`）；每個資料點開始前會依上一點預估整點時間（`LIN` 以 $n^2$ 推估），超過 15 分鐘（`--point-budget-sec 900`）即自動跳過並記錄原因；實驗 2 完全圖計時上限為 $n = 6000$（因時間考量，記憶體上限仍由 `--exp mem` 回答）。
- **獨立行程記憶體量測 / Isolated Memory Measurement**：`--exp mem` 會為每個 `(graph, n, k)` 啟動全新行程執行 `--measure-mem`，於呼叫 `GenGraph` 前讀取基準記憶體（Windows `GetProcessMemoryInfo` 的 `PrivateUsage`；Linux `/proc/self/status` 的 `VmRSS`），建圖並釋放 `edges` 後再次讀取並相減，取得純圖記憶體與每邊 byte 數。
- **嚴格單執行緒依序執行 / Strictly Single-Threaded & Sequential**：不使用多執行緒、不同時跑多個實驗，以免干擾計時。

```bat
:: 逐一執行各項實驗（若要重測而非續跑，請加 --overwrite 或改用 --out data\repro.csv）
:: Individual experiments (add --overwrite or use --out data\repro.csv to force re-measurement)
.\build\dijkbench.exe --exp 1 --trials 10 --seed 0 --time-limit-sec 600 --point-budget-sec 900 --out data\repro.csv
.\build\dijkbench.exe --exp 2 --trials 10 --seed 0 --time-limit-sec 600 --point-budget-sec 900 --out data\repro.csv
.\build\dijkbench.exe --exp 3 --trials 10 --seed 0 --out data\repro.csv
.\build\dijkbench.exe --exp 4 --trials 10 --seed 0 --out data\repro.csv
.\build\dijkbench.exe --exp 5 --trials 10 --seed 0 --out data\repro.csv
.\build\dijkbench.exe --exp 6 --trials 10 --seed 0 --out data\repro.csv
.\build\dijkbench.exe --exp mem --seed 0 --out data\repro.csv

:: 單點記憶體量測範例 / Single-point isolated memory measurement example:
.\build\dijkbench.exe --measure-mem --graph List --n 2000 --k 1999 --seed 0
.\build\dijkbench.exe --measure-mem --graph Hash --n 2000 --k 1999 --seed 0

:: 或以單一指令依序執行全部實驗 / Or run everything sequentially in one command:
.\build\dijkbench.exe --exp all --trials 10 --seed 0 --time-limit-sec 600 --point-budget-sec 900 --out data\repro.csv

:: 加上 --overwrite 直接覆寫重跑既有 CSV 中指定實驗 / Force rerun in-place with --overwrite:
.\build\dijkbench.exe --exp 2 --trials 10 --seed 0 --overwrite --out data\results.csv

:: 快速冒煙測試（輸出至獨立檔案，不覆動 data\results.csv）/ Fast smoke test into separate CSV:
.\build\dijkbench.exe --exp all --trials 2 --seed 0 --quick --overwrite --out data\results_quick.csv
```

### 3. 問題 2(d) 取樣分析器執行方式（避免每次呼叫計時失真）/ Q2(d) Sampling Profiler Run (No Per-Call Clock Distortion)
```bat
:: 編譯外部 Windows 呼叫堆疊取樣分析器（使用 dbghelp.dll，免 VS IDE 授權與管理員權限）
:: Build external Windows call-stack sampler (uses dbghelp.dll, no VS license or Admin needed)
cl /nologo /O2 /std:c++20 /W4 /EHsc scripts\win_sampler.cpp /Fo:build\ /Fe:build\win_sampler.exe dbghelp.lib winmm.lib

:: 執行 6 組取樣分析（稀疏與完全圖 × BHA/BHT/LIN）；可將 avg_ms 與 build\dijkbench.exe 基準比對確認無偏差
:: Run all 6 Q2(d) sampling profiles; compare avg_ms against build\dijkbench.exe baseline to verify low overhead
.\build\win_sampler.exe --interval-ms 1 -- .\build\dijkbench_prof.exe --exp 3 --profile-loop --pq BHA --n 262144 --k 5 --iters 25 --seed 0
.\build\win_sampler.exe --interval-ms 1 -- .\build\dijkbench_prof.exe --exp 3 --profile-loop --pq BHT --n 262144 --k 5 --iters 15 --seed 0
.\build\win_sampler.exe --interval-ms 1 -- .\build\dijkbench_prof.exe --exp 3 --profile-loop --pq LIN --n 16384 --k 5 --iters 8 --seed 0
.\build\win_sampler.exe --interval-ms 1 -- .\build\dijkbench_prof.exe --exp 3 --profile-loop --pq BHA --n 2000 --k 1999 --iters 800 --seed 0
.\build\win_sampler.exe --interval-ms 1 -- .\build\dijkbench_prof.exe --exp 3 --profile-loop --pq BHT --n 2000 --k 1999 --iters 800 --seed 0
.\build\win_sampler.exe --interval-ms 1 -- .\build\dijkbench_prof.exe --exp 3 --profile-loop --pq LIN --n 2000 --k 1999 --iters 500 --seed 0
```
*(Linux/WSL 環境可用 `perf` 取得相同之 6 組函式取樣佔比 / On Linux/WSL, use `perf` with the same 6 settings):*
```bash
# 範例（稀疏 BHA 與完全 BHA；其餘 BHT/LIN 依同組 --iters 替換即可）
perf record -F 1000 -g -- ./build/dijkbench_prof --exp 3 --profile-loop --pq BHA --n 262144 --k 5 --iters 25 --seed 0
perf report --stdio --no-children
perf record -F 1000 -g -- ./build/dijkbench_prof --exp 3 --profile-loop --pq BHA --n 2000 --k 1999 --iters 800 --seed 0
perf report --stdio --no-children
```

### 4. 產生所有報告圖表 / Generate All Report Figures
```bat
pip install matplotlib
python scripts\plot_results.py data\results.csv plots
```

---

## 各圖規模記憶體預估表（x64 Release，16 GB RAM 環境）
## Estimated Memory per Graph Size (x64 Release, 16 GB RAM Host)

決定每個實驗的 $n$ 上限前請先對照下表（於 16 GB RAM 機器且同時使用其他程式時，建議將峰值控制在 ~10 GB 以內）：  
Always check this table before choosing upper bounds for experiments (keeping total peak well below ~10 GB when other apps are open on a 16 GB machine):

| 圖規模設定 / Graph Setting | 邊數 $m = nk$ / Edges | 邊清單 / Edge List (12 B/edge) | `List` (~8 B/edge + $24n$) | `Hash` (MSVC ~64–80 B/edge) | 峰值 / Peak (`edges` + `List`) | 峰值 / Peak (`edges` + `Hash`) |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: |
| 稀疏圖 / Sparse: $n = 2^{18}, k = 5$ | $1.31 \times 10^6$ | ~16 MB | ~17 MB | ~125 MB | ~33 MB | ~141 MB |
| 稀疏圖 / Sparse: $n = 10^6, k = 3$ | $3.00 \times 10^6$ | ~36 MB | ~48 MB | ~340 MB | ~84 MB | ~376 MB |
| 稀疏圖 / Sparse: $n = 2^{20}, k = 5$ | $5.24 \times 10^6$ | ~63 MB | ~67 MB | ~500 MB | ~130 MB | ~563 MB |
| 完全圖 / Complete: $n = 2000$ | $4.00 \times 10^6$ | ~48 MB | ~32 MB | ~290 MB | ~80 MB | ~338 MB |
| 完全圖 / Complete: $n = 4000$ | $1.60 \times 10^7$ | ~192 MB | ~128 MB | ~1.15 GB | ~320 MB | ~1.34 GB |
| 完全圖 / Complete: $n = 6000$ | $3.60 \times 10^7$ | ~432 MB | ~288 MB | ~2.60 GB | ~720 MB | ~3.03 GB |
| 完全圖 / Complete: $n = 8000$ | $6.40 \times 10^7$ | ~768 MB | ~512 MB | ~4.60 GB | ~1.28 GB | ~5.37 GB |
| 完全圖 / Complete: $n = 10000$ | $1.00 \times 10^8$ | ~1.20 GB | ~800 MB | ~7.20 GB | ~2.00 GB | ~8.40 GB |
| 完全圖 / Complete: $n = 16384$ | $2.68 \times 10^8$ | ~3.22 GB | ~2.15 GB | ~19.3 GB (OOM) | ~5.37 GB | >16 GB（略過 / skip `Hash`） |

*（註：上表為實驗前之保守記憶體估算；MSVC 實測數值為完全圖 `List` ≈ 8.06 B/edge、`Hash` ≈ 50.8 B/edge，稀疏圖 $k=5$ `List` ≈ 15.1 B/edge、`Hash` ≈ 93.7 B/edge，詳見報告與 `data/results.csv`。Priority Queue 僅佔用 $O(n)$ 記憶體：`BHA` 約 20 B/節點、`BHT` 約 64 B/節點、`LIN` 約 9 B/節點。 / Note: The table above gives conservative pre-experiment estimates; actual MSVC measurements are ~8.06 B/edge (`List`) and ~50.8 B/edge (`Hash`) on complete graphs, and ~15.1 / ~93.7 B/edge on sparse $k=5$ graphs—see report and `data/results.csv`. Priority queues use only $O(n)$ memory: `BHA` ~20 B/node, `BHT` ~64 B/node, `LIN` ~9 B/node.）*
