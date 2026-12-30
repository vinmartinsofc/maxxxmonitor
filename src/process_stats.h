// Collects top CPU and RAM processes. Call Update() once per second.
#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include <windows.h>

struct ProcessEntry {
    std::wstring name;
    double cpuPercent = 0.0;
    std::uint64_t memoryBytes = 0;
};

struct ProcessSnapshot {
    std::vector<ProcessEntry> topCpu;  // Up to 5 processes sorted by CPU usage
    std::vector<ProcessEntry> topRam;  // Up to 5 processes sorted by RAM usage
};

class ProcessStats {
public:
    ProcessStats();

    void Update();
    const ProcessSnapshot& Snapshot() const { return snapshot_; }

private:
    struct PrevSample {
        std::uint64_t creationTime = 0;
        std::uint64_t cpuTime100ns = 0;
    };

    DWORD processorCount_ = 1;
    std::uint64_t prevWallTime100ns_ = 0;
    std::unordered_map<DWORD, PrevSample> prevSamples_;
    ProcessSnapshot snapshot_;
};
