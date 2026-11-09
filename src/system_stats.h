// Coleta de CPU, RAM e rede. Chame Update() uma vez por segundo.
#pragma once

#include <cstdint>
#include <unordered_map>

#include <windows.h>
#include <pdh.h>

struct SystemSnapshot {
    double cpuPercent = 0.0;       // 0 a 100
    double ramPercent = 0.0;       // 0 a 100
    std::uint64_t ramUsedBytes = 0;
    std::uint64_t ramTotalBytes = 0;
    double downKbps = 0.0;         // kilobits por segundo (download)
    double upKbps = 0.0;           // kilobits por segundo (upload)
};

class SystemStats {
public:
    SystemStats();
    ~SystemStats();
    SystemStats(const SystemStats&) = delete;
    SystemStats& operator=(const SystemStats&) = delete;

    void Update();
    const SystemSnapshot& Snapshot() const { return snapshot_; }

private:
    void UpdateCpu();
    void UpdateRam();
    void UpdateNetwork();

    // CPU via PDH (mesma fonte do Gerenciador de Tarefas)
    PDH_HQUERY query_ = nullptr;
    PDH_HCOUNTER cpuCounter_ = nullptr;
    bool pdhOk_ = false;

    // CPU de reserva (GetSystemTimes), usada só se o PDH falhar
    bool havePrevTimes_ = false;
    ULONGLONG prevIdle_ = 0;
    ULONGLONG prevKernel_ = 0;
    ULONGLONG prevUser_ = 0;

    // Rede: últimos contadores de cada adaptador, para calcular a diferença
    struct InterfaceCounters {
        std::uint64_t inOctets = 0;
        std::uint64_t outOctets = 0;
    };
    std::unordered_map<std::uint64_t, InterfaceCounters> previousInterfaces_;
    ULONGLONG previousTickMs_ = 0;

    SystemSnapshot snapshot_;
};
