// External Windows Call-Stack Sampling Profiler for HW3 Q2(d)
// Uses native Win32 API + dbghelp.dll (SuspendThread, GetThreadContext, StackWalk64, SymFromAddr).
// Requires NO Visual Studio IDE license, NO Administrator privileges, and ZERO instrumentation inside Dijkstra.
//
// Build (MSVC x64):
//   cl /nologo /O2 /std:c++20 /EHsc scripts\win_sampler.cpp /Fe:build\win_sampler.exe dbghelp.lib
//
// Usage:
//   build\win_sampler.exe --interval-ms 1 -- build\dijkbench_prof.exe --exp 3 --profile-loop --pq BHA --n 262144 --k 5 --iters 30 --seed 0

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dbghelp.h>
#include <timeapi.h>

#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

#pragma comment(lib, "dbghelp.lib")
#pragma comment(lib, "winmm.lib")

static bool Contains(const std::string& s, const char* sub) {
    return s.find(sub) != std::string::npos;
}

int main(int argc, char* argv[]) {
    int intervalMs = 1;
    int cmdStart = -1;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--interval-ms" && i + 1 < argc) {
            intervalMs = std::atoi(argv[++i]);
        } else if (a == "--") {
            cmdStart = i + 1;
            break;
        }
    }
    if (cmdStart < 0 || cmdStart >= argc) {
        std::cerr << "Usage: win_sampler.exe [--interval-ms 1] -- <target_exe> [args...]\n";
        return 1;
    }

    std::string cmdLine;
    for (int i = cmdStart; i < argc; ++i) {
        if (i > cmdStart) cmdLine += " ";
        std::string a = argv[i];
        if (a.find(' ') != std::string::npos) cmdLine += "\"" + a + "\"";
        else cmdLine += a;
    }

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::vector<char> cmdBuf(cmdLine.begin(), cmdLine.end());
    cmdBuf.push_back('\0');

    // Request 1 ms Windows timer resolution for crisp ~1 ms sampling
    timeBeginPeriod(1);

    if (!CreateProcessA(nullptr, cmdBuf.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        std::cerr << "CreateProcess failed (err=" << GetLastError() << ")\n";
        timeEndPeriod(1);
        return 1;
    }

    // Give target process a brief moment to load modules before initializing symbol handler
    Sleep(50);
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
    if (!SymInitialize(pi.hProcess, "build;.", TRUE)) {
        std::cerr << "SymInitialize failed (err=" << GetLastError() << ")\n";
    }

    uint64_t totalSamples = 0;
    uint64_t dijkstraSamples = 0;
    uint64_t cntInsert = 0;
    uint64_t cntExtract = 0;
    uint64_t cntDecrease = 0;
    uint64_t cntOtherDijk = 0;

    alignas(SYMBOL_INFO) char symBuf[sizeof(SYMBOL_INFO) + 512];
    SYMBOL_INFO* sym = reinterpret_cast<SYMBOL_INFO*>(symBuf);
    sym->SizeOfStruct = sizeof(SYMBOL_INFO);
    sym->MaxNameLen = 511;

    while (WaitForSingleObject(pi.hProcess, static_cast<DWORD>(intervalMs)) == WAIT_TIMEOUT) {
        if (SuspendThread(pi.hThread) == static_cast<DWORD>(-1)) continue;

        CONTEXT ctx{};
        ctx.ContextFlags = CONTEXT_FULL;
        bool gotCtx = (GetThreadContext(pi.hThread, &ctx) != 0);

        bool inDijkstra = false;
        bool inInsert = false;
        bool inExtract = false;
        bool inDecrease = false;

        if (gotCtx) {
            totalSamples++;
            STACKFRAME64 frame{};
            frame.AddrPC.Offset = ctx.Rip;
            frame.AddrPC.Mode = AddrModeFlat;
            frame.AddrFrame.Offset = ctx.Rbp;
            frame.AddrFrame.Mode = AddrModeFlat;
            frame.AddrStack.Offset = ctx.Rsp;
            frame.AddrStack.Mode = AddrModeFlat;

            for (int depth = 0; depth < 32; ++depth) {
                if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, pi.hProcess, pi.hThread,
                                 &frame, &ctx, nullptr, SymFunctionTableAccess64,
                                 SymGetModuleBase64, nullptr)) {
                    break;
                }
                if (frame.AddrPC.Offset == 0) break;

                DWORD64 disp = 0;
                if (SymFromAddr(pi.hProcess, frame.AddrPC.Offset, &disp, sym)) {
                    std::string name(sym->Name);
                    if (Contains(name, "Dijkstra")) inDijkstra = true;
                    if (Contains(name, "InsertBHA") || Contains(name, "InsertBHT") || Contains(name, "InsertLIN")) {
                        inInsert = true;
                    }
                    if (Contains(name, "ExtractMinBHA") || Contains(name, "ExtractMinBHT") || Contains(name, "ExtractMinLIN")) {
                        inExtract = true;
                    }
                    if (Contains(name, "DecreaseKeyBHA") || Contains(name, "DecreaseKeyBHT") || Contains(name, "DecreaseKeyLIN")) {
                        inDecrease = true;
                    }
                }
            }
        }

        ResumeThread(pi.hThread);

        if (inDijkstra) {
            dijkstraSamples++;
            if (inExtract) cntExtract++;
            else if (inDecrease) cntDecrease++;
            else if (inInsert) cntInsert++;
            else cntOtherDijk++;
        }
    }

    SymCleanup(pi.hProcess);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    timeEndPeriod(1);

    auto pct = [&](uint64_t x) -> double {
        return dijkstraSamples > 0 ? (100.0 * static_cast<double>(x) / static_cast<double>(dijkstraSamples)) : 0.0;
    };

    std::cout << "[SAMPLER] total_samples=" << totalSamples
              << " dijkstra_samples=" << dijkstraSamples
              << " | Insert=" << std::fixed << std::setprecision(1) << pct(cntInsert) << "% (" << cntInsert << ")"
              << " | ExtractMin=" << pct(cntExtract) << "% (" << cntExtract << ")"
              << " | DecreaseKey=" << pct(cntDecrease) << "% (" << cntDecrease << ")"
              << " | NeighborScan+Relax=" << pct(cntOtherDijk) << "% (" << cntOtherDijk << ")\n";
    return 0;
}
