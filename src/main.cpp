#include "experiments.hpp"
#include "tests.hpp"

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>

#if defined(_MSC_VER) && defined(_DEBUG)
#define _CRTDBG_MAP_ALLOC
#include <crtdbg.h>
#endif

static void PrintUsage(const char* prog) {
    std::cout
        << "Usage:\n"
        << "  " << prog << " --test [--seed S]\n"
        << "  " << prog << " --exp <1|2|3|4|5|6|mem|all> [--trials T] [--seed S] [--time-limit-sec SEC] [--point-budget-sec SEC] [--out PATH] [--overwrite] [--quick]\n"
        << "  " << prog << " --exp 3 --profile-loop --pq <BHA|BHT|LIN> --n N --k K [--iters R] [--seed S]\n"
        << "  " << prog << " --measure-mem --graph <List|Hash> --n N --k K [--seed S] [--out PATH]\n";
}

int main(int argc, char* argv[]) {
    bool runTest = false;
    bool measureMem = false;
    bool profileLoop = false;
    std::string expArg;
    std::string graphArg = "List";
    std::string pqArg = "BHA";
    int nArg = 2000;
    int kArg = 5;
    int itersArg = 20;

    ExpConfig cfg;
    cfg.exePath = (argc > 0 && argv[0]) ? argv[0] : "dijkbench.exe";

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--test") {
            runTest = true;
        } else if (arg == "--measure-mem") {
            measureMem = true;
        } else if (arg == "--profile-loop") {
            profileLoop = true;
        } else if (arg == "--quick") {
            cfg.quick = true;
        } else if (arg == "--overwrite") {
            cfg.overwrite = true;
        } else if (arg == "--exp" && i + 1 < argc) {
            expArg = argv[++i];
        } else if (arg == "--trials" && i + 1 < argc) {
            cfg.trials = std::atoi(argv[++i]);
        } else if (arg == "--seed" && i + 1 < argc) {
            cfg.seed = std::strtoull(argv[++i], nullptr, 10);
        } else if (arg == "--time-limit-sec" && i + 1 < argc) {
            cfg.timeLimitSec = std::atof(argv[++i]);
        } else if (arg == "--point-budget-sec" && i + 1 < argc) {
            cfg.pointBudgetSec = std::atof(argv[++i]);
        } else if (arg == "--out" && i + 1 < argc) {
            cfg.csvPath = argv[++i];
        } else if (arg == "--graph" && i + 1 < argc) {
            graphArg = argv[++i];
        } else if (arg == "--pq" && i + 1 < argc) {
            pqArg = argv[++i];
        } else if (arg == "--n" && i + 1 < argc) {
            nArg = std::atoi(argv[++i]);
        } else if (arg == "--k" && i + 1 < argc) {
            kArg = std::atoi(argv[++i]);
        } else if (arg == "--iters" && i + 1 < argc) {
            itersArg = std::atoi(argv[++i]);
        } else {
            PrintUsage(argv[0]);
            return 1;
        }
    }

    if (measureMem) {
        return RunMeasureMemSingle(graphArg, nArg, kArg, cfg.seed, cfg.csvPath);
    }

    if (profileLoop) {
        return RunProfileLoop(pqArg, nArg, kArg, itersArg, cfg.seed);
    }

    if (runTest) {
        bool ok = false;
#if defined(_MSC_VER) && defined(_DEBUG)
        _CrtSetReportMode(_CRT_WARN, _CRTDBG_MODE_FILE);
        _CrtSetReportFile(_CRT_WARN, _CRTDBG_FILE_STDERR);
        _CrtMemState sBefore, sAfter, sDiff;
        _CrtMemCheckpoint(&sBefore);
        {
            ok = RunAllCorrectnessTests(cfg.seed);
        }
        _CrtMemCheckpoint(&sAfter);
        if (_CrtMemDifference(&sDiff, &sBefore, &sAfter)) {
            std::cerr << "[FAIL] MSVC CRT Debug Heap detected memory leaks!\n";
            _CrtMemDumpStatistics(&sDiff);
            _CrtMemDumpAllObjectsSince(&sBefore);
            return 1;
        }
        std::cout << "[OK] MSVC CRT Debug Heap: 0 memory leaks detected.\n";
#else
        ok = RunAllCorrectnessTests(cfg.seed);
#endif
        return ok ? 0 : 1;
    }

    if (!expArg.empty()) {
        if (cfg.overwrite) {
            PruneCsvForOverwrite(cfg.csvPath, expArg);
        }
        bool ok = true;
        if (expArg == "1") {
            RunExp1(cfg);
        } else if (expArg == "2") {
            RunExp2(cfg);
        } else if (expArg == "3") {
            RunExp3(cfg);
        } else if (expArg == "4") {
            ok = RunExp4(cfg);
        } else if (expArg == "5") {
            RunExp5(cfg);
        } else if (expArg == "6") {
            ok = RunExp6(cfg);
        } else if (expArg == "mem") {
            RunExpMem(cfg);
        } else if (expArg == "all") {
            RunExp1(cfg);
            RunExp2(cfg);
            RunExp3(cfg);
            ok &= RunExp4(cfg);
            RunExp5(cfg);
            ok &= RunExp6(cfg);
            RunExpMem(cfg);
        } else {
            PrintUsage(argv[0]);
            return 1;
        }
        return ok ? 0 : 1;
    }

    PrintUsage(argv[0]);
    return 1;
}
