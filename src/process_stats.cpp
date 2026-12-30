#include "process_stats.h"

#include <algorithm>
#include <psapi.h>
#include <tlhelp32.h>

namespace {

constexpr std::size_t kTopCount = 5;

std::uint64_t FileTimeToUll(const FILETIME& ft)
{
    return (static_cast<std::uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
}

std::uint64_t CurrentSystemTime100ns()
{
    FILETIME ft{};
    GetSystemTimeAsFileTime(&ft);
    return FileTimeToUll(ft);
}

}  // namespace

ProcessStats::ProcessStats()
{
    DWORD count = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    processorCount_ = (count > 0) ? count : 1;
}

void ProcessStats::Update()
{
    const std::uint64_t now100ns = CurrentSystemTime100ns();
    const std::uint64_t wallDelta = (prevWallTime100ns_ > 0 && now100ns > prevWallTime100ns_)
                                        ? (now100ns - prevWallTime100ns_)
                                        : 0;

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        return;
    }

    std::unordered_map<DWORD, PrevSample> nextSamples;
    std::unordered_map<std::wstring, ProcessEntry> byName;

    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (pe.th32ProcessID == 0) {
                continue;  // System Idle Process
            }

            HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
            if (proc == nullptr) {
                continue;
            }

            FILETIME createFt{}, exitFt{}, kernelFt{}, userFt{};
            double cpuPct = 0.0;

            if (GetProcessTimes(proc, &createFt, &exitFt, &kernelFt, &userFt)) {
                const std::uint64_t creation = FileTimeToUll(createFt);
                const std::uint64_t totalCpu = FileTimeToUll(kernelFt) + FileTimeToUll(userFt);
                nextSamples[pe.th32ProcessID] = PrevSample{creation, totalCpu};

                const auto prev = prevSamples_.find(pe.th32ProcessID);
                if (prev != prevSamples_.end() &&
                    prev->second.creationTime == creation &&
                    wallDelta > 0 &&
                    totalCpu >= prev->second.cpuTime100ns) {
                    const std::uint64_t cpuDelta = totalCpu - prev->second.cpuTime100ns;
                    const double denom = static_cast<double>(wallDelta) * static_cast<double>(processorCount_);
                    cpuPct = std::clamp((static_cast<double>(cpuDelta) / denom) * 100.0, 0.0, 100.0);
                }
            }

            std::uint64_t memBytes = 0;
            PROCESS_MEMORY_COUNTERS_EX pmc{};
            pmc.cb = sizeof(pmc);
            if (GetProcessMemoryInfo(proc, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc))) {
                memBytes = (pmc.PrivateUsage > 0) ? pmc.PrivateUsage : pmc.WorkingSetSize;
            }

            CloseHandle(proc);

            // Group by executable name so multi-process apps (e.g., browsers)
            // don't fill up the entire Top 5 list.
            auto& agg = byName[pe.szExeFile];
            if (agg.name.empty()) {
                agg.name = pe.szExeFile;
            }
            agg.cpuPercent += cpuPct;
            agg.memoryBytes += memBytes;
        } while (Process32NextW(snap, &pe));
    }

    CloseHandle(snap);

    prevSamples_.swap(nextSamples);
    prevWallTime100ns_ = now100ns;

    std::vector<ProcessEntry> all;
    all.reserve(byName.size());
    for (auto& [_, entry] : byName) {
        entry.cpuPercent = std::clamp(entry.cpuPercent, 0.0, 100.0);
        all.push_back(std::move(entry));
    }

    snapshot_.topCpu = all;
    std::sort(snapshot_.topCpu.begin(), snapshot_.topCpu.end(),
              [](const ProcessEntry& a, const ProcessEntry& b) {
                  return a.cpuPercent > b.cpuPercent;
              });
    if (snapshot_.topCpu.size() > kTopCount) {
        snapshot_.topCpu.resize(kTopCount);
    }

    snapshot_.topRam = std::move(all);
    std::sort(snapshot_.topRam.begin(), snapshot_.topRam.end(),
              [](const ProcessEntry& a, const ProcessEntry& b) {
                  return a.memoryBytes > b.memoryBytes;
              });
    if (snapshot_.topRam.size() > kTopCount) {
        snapshot_.topRam.resize(kTopCount);
    }
}
