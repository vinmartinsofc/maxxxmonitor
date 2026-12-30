#include "system_stats.h"

#include <algorithm>

#include <winsock2.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <pdhmsg.h>
#include <netioapi.h>
#include <winioctl.h>

namespace {

ULONGLONG FileTimeToUll(const FILETIME& ft)
{
    return (static_cast<ULONGLONG>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
}

std::wstring QueryDriveMediaType(const std::wstring& letter, UINT driveType)
{
    if (driveType == DRIVE_REMOVABLE) {
        return L"USB";
    }

    const std::wstring volumePath = L"\\\\.\\" + letter;
    HANDLE vol = CreateFileW(volumePath.c_str(), 0,
                             FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                             OPEN_EXISTING, 0, nullptr);
    if (vol == INVALID_HANDLE_VALUE) {
        return L"";
    }

    STORAGE_PROPERTY_QUERY query{};
    query.PropertyId = StorageDeviceProperty;
    query.QueryType = PropertyStandardQuery;

    std::uint8_t devBuf[512]{};
    DWORD bytesReturned = 0;
    STORAGE_BUS_TYPE busType = BusTypeUnknown;
    if (DeviceIoControl(vol, IOCTL_STORAGE_QUERY_PROPERTY,
                        &query, sizeof(query),
                        devBuf, sizeof(devBuf),
                        &bytesReturned, nullptr) &&
        bytesReturned >= sizeof(STORAGE_DEVICE_DESCRIPTOR)) {
        const auto* desc = reinterpret_cast<const STORAGE_DEVICE_DESCRIPTOR*>(devBuf);
        busType = desc->BusType;
    }

    if (busType == BusTypeNvme) {
        CloseHandle(vol);
        return L"NVMe";
    }
    if (busType == BusTypeUsb) {
        CloseHandle(vol);
        return L"USB";
    }

    query.PropertyId = StorageDeviceSeekPenaltyProperty;
    DEVICE_SEEK_PENALTY_DESCRIPTOR seekDesc{};
    if (DeviceIoControl(vol, IOCTL_STORAGE_QUERY_PROPERTY,
                        &query, sizeof(query),
                        &seekDesc, sizeof(seekDesc),
                        &bytesReturned, nullptr) &&
        bytesReturned >= sizeof(DEVICE_SEEK_PENALTY_DESCRIPTOR)) {
        CloseHandle(vol);
        return seekDesc.IncursSeekPenalty ? L"HDD" : L"SSD";
    }

    CloseHandle(vol);
    return L"";
}

}  // namespace

SystemStats::SystemStats()
{
    if (PdhOpenQueryW(nullptr, 0, &query_) != ERROR_SUCCESS) {
        query_ = nullptr;
        return;
    }

    // English counter names work across all Windows display languages.
    PDH_STATUS status = PdhAddEnglishCounterW(
        query_, L"\\Processor Information(_Total)\\% Processor Utility", 0, &cpuCounter_);
    if (status != ERROR_SUCCESS) {
        status = PdhAddEnglishCounterW(
            query_, L"\\Processor(_Total)\\% Processor Time", 0, &cpuCounter_);
    }
    pdhCpuOk_ = (status == ERROR_SUCCESS);

    pdhDiskOk_ = (PdhAddEnglishCounterW(
                      query_, L"\\PhysicalDisk(_Total)\\% Disk Time", 0, &diskCounter_) == ERROR_SUCCESS);

    pdhTempOk_ = (PdhAddEnglishCounterW(
                      query_, L"\\Thermal Zone Information(*)\\Temperature", 0, &tempCounter_) == ERROR_SUCCESS);

    PdhCollectQueryData(query_);  // Prime counters; valid deltas start on the second sample.
}

SystemStats::~SystemStats()
{
    if (query_ != nullptr) {
        PdhCloseQuery(query_);
    }
}

void SystemStats::Update()
{
    if (query_ != nullptr) {
        PdhCollectQueryData(query_);
    }
    UpdateCpu();
    UpdateRam();
    UpdateDisk();
    UpdateTemperature();
    UpdateNetwork();
}

void SystemStats::UpdateCpu()
{
    if (pdhCpuOk_) {
        PDH_FMT_COUNTERVALUE value{};
        if (PdhGetFormattedCounterValue(cpuCounter_, PDH_FMT_DOUBLE, nullptr, &value) == ERROR_SUCCESS &&
            (value.CStatus == PDH_CSTATUS_VALID_DATA || value.CStatus == PDH_CSTATUS_NEW_DATA)) {
            snapshot_.cpuPercent = std::clamp(value.doubleValue, 0.0, 100.0);
        }
        return;
    }

    FILETIME idleFt{}, kernelFt{}, userFt{};
    if (!GetSystemTimes(&idleFt, &kernelFt, &userFt)) {
        return;
    }
    const ULONGLONG idle = FileTimeToUll(idleFt);
    const ULONGLONG kernel = FileTimeToUll(kernelFt);
    const ULONGLONG user = FileTimeToUll(userFt);

    if (havePrevTimes_) {
        const ULONGLONG total = (kernel - prevKernel_) + (user - prevUser_);
        const ULONGLONG idleDelta = idle - prevIdle_;
        if (total > 0) {
            const double busy = static_cast<double>(total - idleDelta) / static_cast<double>(total);
            snapshot_.cpuPercent = std::clamp(busy * 100.0, 0.0, 100.0);
        }
    }
    prevIdle_ = idle;
    prevKernel_ = kernel;
    prevUser_ = user;
    havePrevTimes_ = true;
}

void SystemStats::UpdateRam()
{
    MEMORYSTATUSEX mem{};
    mem.dwLength = sizeof(mem);
    if (!GlobalMemoryStatusEx(&mem) || mem.ullTotalPhys == 0) {
        return;
    }
    snapshot_.ramTotalBytes = mem.ullTotalPhys;
    snapshot_.ramUsedBytes = mem.ullTotalPhys - mem.ullAvailPhys;
    snapshot_.ramPercent = static_cast<double>(snapshot_.ramUsedBytes) * 100.0 /
                           static_cast<double>(snapshot_.ramTotalBytes);
}

void SystemStats::UpdateDisk()
{
    if (pdhDiskOk_) {
        PDH_FMT_COUNTERVALUE value{};
        if (PdhGetFormattedCounterValue(diskCounter_, PDH_FMT_DOUBLE, nullptr, &value) == ERROR_SUCCESS &&
            (value.CStatus == PDH_CSTATUS_VALID_DATA || value.CStatus == PDH_CSTATUS_NEW_DATA)) {
            snapshot_.diskPercent = std::clamp(value.doubleValue, 0.0, 100.0);
        }
    }

    snapshot_.drives.clear();
    wchar_t drivesBuf[256]{};
    const DWORD len = GetLogicalDriveStringsW(255, drivesBuf);
    if (len == 0 || len >= 255) {
        return;
    }

    for (const wchar_t* p = drivesBuf; *p != L'\0'; p += wcslen(p) + 1) {
        const UINT driveType = GetDriveTypeW(p);
        if (driveType != DRIVE_FIXED && driveType != DRIVE_REMOVABLE) {
            continue;
        }
        ULARGE_INTEGER freeToCaller{}, totalBytes{}, freeBytes{};
        if (GetDiskFreeSpaceExW(p, &freeToCaller, &totalBytes, &freeBytes) && totalBytes.QuadPart > 0) {
            DriveInfo di;
            di.letter = std::wstring(p, 2);  // e.g. "C:"
            auto cached = driveMediaCache_.find(di.letter);
            if (cached == driveMediaCache_.end()) {
                std::wstring mt = QueryDriveMediaType(di.letter, driveType);
                cached = driveMediaCache_.emplace(di.letter, std::move(mt)).first;
            }
            di.mediaType = cached->second;
            di.freeBytes = freeBytes.QuadPart;
            di.totalBytes = totalBytes.QuadPart;
            snapshot_.drives.push_back(std::move(di));
        }
    }
}

void SystemStats::UpdateTemperature()
{
    if (!pdhTempOk_) {
        snapshot_.hasCpuTemp = false;
        return;
    }

    DWORD bufSize = 0;
    DWORD itemCount = 0;
    PDH_STATUS status = PdhGetFormattedCounterArrayW(
        tempCounter_, PDH_FMT_DOUBLE, &bufSize, &itemCount, nullptr);
    if (status != static_cast<PDH_STATUS>(PDH_MORE_DATA) || bufSize == 0 || itemCount == 0) {
        snapshot_.hasCpuTemp = false;
        return;
    }

    std::vector<std::uint8_t> buffer(bufSize);
    auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.data());
    status = PdhGetFormattedCounterArrayW(
        tempCounter_, PDH_FMT_DOUBLE, &bufSize, &itemCount, items);
    if (status != ERROR_SUCCESS) {
        snapshot_.hasCpuTemp = false;
        return;
    }

    double maxCelsius = -100.0;
    bool found = false;
    for (DWORD i = 0; i < itemCount; ++i) {
        const auto& val = items[i].FmtValue;
        if (val.CStatus == PDH_CSTATUS_VALID_DATA || val.CStatus == PDH_CSTATUS_NEW_DATA) {
            double kelvin = val.doubleValue;
            if (kelvin > 1000.0) {
                kelvin /= 10.0;
            }
            const double celsius = kelvin - 273.15;
            if (celsius > 0.0 && celsius < 150.0) {
                maxCelsius = std::max(maxCelsius, celsius);
                found = true;
            }
        }
    }

    snapshot_.hasCpuTemp = found;
    if (found) {
        snapshot_.cpuTempCelsius = maxCelsius;
    }
}

void SystemStats::UpdateNetwork()
{
    PMIB_IF_TABLE2 table = nullptr;
    if (GetIfTable2(&table) != NO_ERROR || table == nullptr) {
        return;
    }

    const ULONGLONG nowMs = GetTickCount64();
    const double seconds = static_cast<double>(nowMs - previousTickMs_) / 1000.0;

    std::unordered_map<std::uint64_t, InterfaceCounters> current;
    std::uint64_t deltaIn = 0;
    std::uint64_t deltaOut = 0;

    for (ULONG i = 0; i < table->NumEntries; ++i) {
        const MIB_IF_ROW2& row = table->Table[i];

        if (row.Type == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        if (row.OperStatus != IfOperStatusUp) continue;
        if (!row.InterfaceAndOperStatusFlags.HardwareInterface) continue;

        const std::uint64_t key = row.InterfaceLuid.Value;
        current[key] = InterfaceCounters{row.InOctets, row.OutOctets};

        const auto previous = previousInterfaces_.find(key);
        if (previous != previousInterfaces_.end()) {
            if (row.InOctets >= previous->second.inOctets) {
                deltaIn += row.InOctets - previous->second.inOctets;
            }
            if (row.OutOctets >= previous->second.outOctets) {
                deltaOut += row.OutOctets - previous->second.outOctets;
            }
        }
    }
    FreeMibTable(table);

    if (previousTickMs_ != 0 && seconds > 0.2) {
        snapshot_.downKbps = static_cast<double>(deltaIn) * 8.0 / 1000.0 / seconds;
        snapshot_.upKbps = static_cast<double>(deltaOut) * 8.0 / 1000.0 / seconds;
    } else {
        snapshot_.downKbps = 0.0;
        snapshot_.upKbps = 0.0;
    }

    previousInterfaces_.swap(current);
    previousTickMs_ = nowMs;
}
