// System resource collector: CPU, RAM, Disks, Temperature, and Network.
// Call Update() once per second.
#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include <windows.h>
#include <pdh.h>

struct IWbemServices;

struct DriveInfo {
    std::wstring letter;       // e.g. "C:"
    std::wstring mediaType;    // e.g. "NVMe", "SSD", "HDD", "USB"
    std::uint64_t freeBytes = 0;
    std::uint64_t totalBytes = 0;
};

struct SystemSnapshot {
    double cpuPercent = 0.0;        // 0 to 100
    double ramPercent = 0.0;        // 0 to 100
    std::uint64_t ramUsedBytes = 0;
    std::uint64_t ramTotalBytes = 0;
    double diskPercent = 0.0;       // 0 to 100 (active I/O time)
    std::vector<DriveInfo> drives;  // All fixed drives (C:, D:, etc.)
    bool hasCpuTemp = false;
    double cpuTempCelsius = 0.0;
    double downKbps = 0.0;          // kilobits per second (download)
    double upKbps = 0.0;            // kilobits per second (upload)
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
    void UpdateDisk();
    void UpdateTemperature();
    void UpdateNetwork();

    bool TryReadPawnIoTemp(double& outCelsius);
    void EnsurePawnIoLoaded();
    void ReleasePawnIo();
    bool TryReadCoreTemp(double& outCelsius) const;
    bool TryReadHardwareMonitorWmi(double& outCelsius);
    void EnsureWmiConnection();
    void ReleaseWmiConnection();

    // PDH query and counters (same source as Task Manager)
    PDH_HQUERY query_ = nullptr;
    PDH_HCOUNTER cpuCounter_ = nullptr;
    PDH_HCOUNTER diskCounter_ = nullptr;
    PDH_HCOUNTER tempCounter_ = nullptr;
    bool pdhCpuOk_ = false;
    bool pdhDiskOk_ = false;
    bool pdhTempOk_ = false;

    // Fallback CPU tracking via GetSystemTimes if PDH fails
    bool havePrevTimes_ = false;
    ULONGLONG prevIdle_ = 0;
    ULONGLONG prevKernel_ = 0;
    ULONGLONG prevUser_ = 0;

    // Network: previous byte counters per hardware adapter
    struct InterfaceCounters {
        std::uint64_t inOctets = 0;
        std::uint64_t outOctets = 0;
    };
    std::unordered_map<std::uint64_t, InterfaceCounters> previousInterfaces_;
    ULONGLONG previousTickMs_ = 0;

    std::unordered_map<std::wstring, std::wstring> driveMediaCache_;

    // Optional PawnIO kernel driver reader (dynamically loaded, zero hard dependency)
    using PawnIoOpenFn = HRESULT(STDAPICALLTYPE*)(PHANDLE);
    using PawnIoLoadFn = HRESULT(STDAPICALLTYPE*)(HANDLE, const UCHAR*, SIZE_T);
    using PawnIoExecuteFn = HRESULT(STDAPICALLTYPE*)(
        HANDLE, PCSTR, const ULONG64*, SIZE_T, PULONG64, SIZE_T, PSIZE_T);
    using PawnIoCloseFn = HRESULT(STDAPICALLTYPE*)(HANDLE);

    HMODULE pawnioDll_ = nullptr;
    HANDLE pawnioHandle_ = nullptr;
    PawnIoOpenFn pawnioOpen_ = nullptr;
    PawnIoLoadFn pawnioLoad_ = nullptr;
    PawnIoExecuteFn pawnioExecute_ = nullptr;
    PawnIoCloseFn pawnioClose_ = nullptr;
    ULONGLONG lastPawnIoRetryTickMs_ = 0;
    int intelTjMax_ = 0;

    // Optional COM/WMI connection to LibreHardwareMonitor or OpenHardwareMonitor
    bool comInitialized_ = false;
    IWbemServices* wmiServices_ = nullptr;
    ULONGLONG lastWmiRetryTickMs_ = 0;

    SystemSnapshot snapshot_;
};
