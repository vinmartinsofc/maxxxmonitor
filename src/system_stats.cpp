#include "system_stats.h"
#include "pawnio_intel_msr.h"

#include <algorithm>
#include <cwctype>

#include <winsock2.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <pdhmsg.h>
#include <netioapi.h>
#include <winioctl.h>
#include <comdef.h>
#include <wbemidl.h>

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

// Shared memory layout published by Core Temp ("CoreTempMappingObject").
struct CoreTempSharedData {
    unsigned int uiLoad[256];
    unsigned int uiTjMax[128];
    unsigned int uiCoreCnt;
    unsigned int uiCPUCnt;
    float fTemp[256];
    float fVID;
    float fCPUSpeed;
    float fFSBSpeed;
    float fMultiplier;
    char sCPUName[100];
    unsigned char ucFahrenheit;
    unsigned char ucDeltaToTjMax;
};

bool ContainsCaseInsensitive(const std::wstring& haystack, const wchar_t* needle)
{
    auto toLower = [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); };
    std::wstring h = haystack;
    std::wstring n(needle);
    std::transform(h.begin(), h.end(), h.begin(), toLower);
    std::transform(n.begin(), n.end(), n.begin(), toLower);
    return h.find(n) != std::wstring::npos;
}

}  // namespace

SystemStats::SystemStats()
{
    const HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    comInitialized_ = (comHr == S_OK || comHr == S_FALSE);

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
    ReleasePawnIo();
    ReleaseWmiConnection();
    if (comInitialized_) {
        CoUninitialize();
        comInitialized_ = false;
    }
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

void SystemStats::EnsurePawnIoLoaded()
{
    if (pawnioHandle_ != nullptr) {
        return;
    }

    const ULONGLONG now = GetTickCount64();
    if (lastPawnIoRetryTickMs_ != 0 && (now - lastPawnIoRetryTickMs_) < 5000ULL) {
        return;
    }
    lastPawnIoRetryTickMs_ = now;

    pawnioDll_ = LoadLibraryW(L"PawnIOLib.dll");
    if (pawnioDll_ == nullptr) {
        wchar_t defaultPath[MAX_PATH]{};
        if (ExpandEnvironmentStringsW(L"%ProgramFiles%\\PawnIO\\PawnIOLib.dll", defaultPath, MAX_PATH) > 0) {
            pawnioDll_ = LoadLibraryW(defaultPath);
        }
    }
    if (pawnioDll_ == nullptr) {
        return;
    }

    pawnioOpen_ = reinterpret_cast<PawnIoOpenFn>(GetProcAddress(pawnioDll_, "pawnio_open"));
    pawnioLoad_ = reinterpret_cast<PawnIoLoadFn>(GetProcAddress(pawnioDll_, "pawnio_load"));
    pawnioExecute_ = reinterpret_cast<PawnIoExecuteFn>(GetProcAddress(pawnioDll_, "pawnio_execute"));
    pawnioClose_ = reinterpret_cast<PawnIoCloseFn>(GetProcAddress(pawnioDll_, "pawnio_close"));

    if (pawnioOpen_ == nullptr || pawnioLoad_ == nullptr ||
        pawnioExecute_ == nullptr || pawnioClose_ == nullptr) {
        ReleasePawnIo();
        return;
    }

    if (FAILED(pawnioOpen_(&pawnioHandle_)) || pawnioHandle_ == nullptr) {
        pawnioHandle_ = nullptr;
        ReleasePawnIo();
        return;
    }

    if (FAILED(pawnioLoad_(pawnioHandle_, kPawnIoIntelMsrBlob, kPawnIoIntelMsrBlobSize))) {
        ReleasePawnIo();
        return;
    }
}

void SystemStats::ReleasePawnIo()
{
    if (pawnioHandle_ != nullptr && pawnioClose_ != nullptr) {
        pawnioClose_(pawnioHandle_);
    }
    pawnioHandle_ = nullptr;
    pawnioOpen_ = nullptr;
    pawnioLoad_ = nullptr;
    pawnioExecute_ = nullptr;
    pawnioClose_ = nullptr;
    intelTjMax_ = 0;
    if (pawnioDll_ != nullptr) {
        FreeLibrary(pawnioDll_);
        pawnioDll_ = nullptr;
    }
}

bool SystemStats::TryReadPawnIoTemp(double& outCelsius)
{
    EnsurePawnIoLoaded();
    if (pawnioHandle_ == nullptr || pawnioExecute_ == nullptr) {
        return false;
    }

    auto readMsr = [this](ULONG64 msr, ULONG64& value) -> bool {
        SIZE_T retSize = 0;
        const HRESULT hr = pawnioExecute_(
            pawnioHandle_, "ioctl_read_msr", &msr, 1, &value, 1, &retSize);
        return SUCCEEDED(hr) && retSize == 1;
    };

    if (intelTjMax_ == 0) {
        ULONG64 targetVal = 0;
        if (readMsr(0x1A2ULL, targetVal)) {
            const int tj = static_cast<int>((targetVal >> 16) & 0xFFULL);
            intelTjMax_ = (tj >= 50 && tj <= 130) ? tj : 100;
        } else {
            intelTjMax_ = 100;
        }
    }

    ULONG64 thermVal = 0;
    // Try IA32_PACKAGE_THERM_STATUS (0x1B1) first, then IA32_THERM_STATUS (0x19C).
    bool ok = readMsr(0x1B1ULL, thermVal) && ((thermVal & (1ULL << 31)) != 0);
    if (!ok) {
        ok = readMsr(0x19CULL, thermVal) && ((thermVal & (1ULL << 31)) != 0);
    }
    if (!ok) {
        return false;
    }

    const int digitalReadout = static_cast<int>((thermVal >> 16) & 0x7FULL);
    const double celsius = static_cast<double>(intelTjMax_ - digitalReadout);
    if (celsius <= 0.0 || celsius >= 150.0) {
        return false;
    }

    outCelsius = celsius;
    return true;
}

bool SystemStats::TryReadCoreTemp(double& outCelsius) const
{
    HANDLE mapping = OpenFileMappingW(FILE_MAP_READ, FALSE, L"CoreTempMappingObject");
    if (mapping == nullptr) {
        return false;
    }

    const auto* data = static_cast<const CoreTempSharedData*>(
        MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, sizeof(CoreTempSharedData)));
    if (data == nullptr) {
        CloseHandle(mapping);
        return false;
    }

    const unsigned int coreCount = std::min(data->uiCoreCnt, 256u);
    double maxCelsius = -100.0;
    bool found = false;

    for (unsigned int i = 0; i < coreCount; ++i) {
        double temp = static_cast<double>(data->fTemp[i]);
        if (data->ucDeltaToTjMax != 0 && i < 128u && data->uiTjMax[i] > 0) {
            temp = static_cast<double>(data->uiTjMax[i]) - temp;
        } else if (data->ucFahrenheit != 0) {
            temp = (temp - 32.0) * 5.0 / 9.0;
        }
        if (temp > 0.0 && temp < 150.0) {
            maxCelsius = std::max(maxCelsius, temp);
            found = true;
        }
    }

    UnmapViewOfFile(data);
    CloseHandle(mapping);

    if (found) {
        outCelsius = maxCelsius;
    }
    return found;
}

void SystemStats::EnsureWmiConnection()
{
    if (wmiServices_ != nullptr) {
        return;
    }

    const ULONGLONG now = GetTickCount64();
    if (lastWmiRetryTickMs_ != 0 && (now - lastWmiRetryTickMs_) < 10000ULL) {
        return;
    }
    lastWmiRetryTickMs_ = now;

    IWbemLocator* locator = nullptr;
    HRESULT hr = CoCreateInstance(
        CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER,
        IID_IWbemLocator, reinterpret_cast<void**>(&locator));
    if (FAILED(hr) || locator == nullptr) {
        return;
    }

    const wchar_t* namespaces[] = {
        L"ROOT\\LibreHardwareMonitor",
        L"ROOT\\OpenHardwareMonitor"
    };

    for (const wchar_t* ns : namespaces) {
        BSTR bstrNs = SysAllocString(ns);
        if (bstrNs == nullptr) {
            continue;
        }
        IWbemServices* services = nullptr;
        hr = locator->ConnectServer(bstrNs, nullptr, nullptr, nullptr, 0, nullptr, nullptr, &services);
        SysFreeString(bstrNs);
        if (SUCCEEDED(hr) && services != nullptr) {
            CoSetProxyBlanket(
                services, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr,
                RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);
            wmiServices_ = services;
            break;
        }
    }

    locator->Release();
}

void SystemStats::ReleaseWmiConnection()
{
    if (wmiServices_ != nullptr) {
        wmiServices_->Release();
        wmiServices_ = nullptr;
    }
}

bool SystemStats::TryReadHardwareMonitorWmi(double& outCelsius)
{
    EnsureWmiConnection();
    if (wmiServices_ == nullptr) {
        return false;
    }

    BSTR wql = SysAllocString(L"WQL");
    BSTR query = SysAllocString(
        L"SELECT Name, Identifier, Value FROM Sensor WHERE SensorType = 'Temperature'");
    if (wql == nullptr || query == nullptr) {
        SysFreeString(wql);
        SysFreeString(query);
        return false;
    }

    IEnumWbemClassObject* enumerator = nullptr;
    HRESULT hr = wmiServices_->ExecQuery(
        wql, query, WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY,
        nullptr, &enumerator);
    SysFreeString(wql);
    SysFreeString(query);

    if (FAILED(hr) || enumerator == nullptr) {
        ReleaseWmiConnection();
        return false;
    }

    double packageCelsius = -100.0;
    bool foundPackage = false;
    double maxCoreCelsius = -100.0;
    bool foundCore = false;

    while (true) {
        IWbemClassObject* obj = nullptr;
        ULONG returned = 0;
        hr = enumerator->Next(WBEM_INFINITE, 1, &obj, &returned);
        if (FAILED(hr) || returned == 0 || obj == nullptr) {
            break;
        }

        VARIANT vtName{}, vtIdent{}, vtVal{};
        VariantInit(&vtName);
        VariantInit(&vtIdent);
        VariantInit(&vtVal);

        obj->Get(L"Name", 0, &vtName, nullptr, nullptr);
        obj->Get(L"Identifier", 0, &vtIdent, nullptr, nullptr);
        obj->Get(L"Value", 0, &vtVal, nullptr, nullptr);

        double celsius = 0.0;
        bool validVal = false;
        if (vtVal.vt == VT_R4) {
            celsius = static_cast<double>(vtVal.fltVal);
            validVal = true;
        } else if (vtVal.vt == VT_R8) {
            celsius = vtVal.dblVal;
            validVal = true;
        }

        if (validVal && celsius > 0.0 && celsius < 150.0) {
            const std::wstring name = (vtName.vt == VT_BSTR && vtName.bstrVal != nullptr)
                                          ? vtName.bstrVal
                                          : L"";
            const std::wstring ident = (vtIdent.vt == VT_BSTR && vtIdent.bstrVal != nullptr)
                                           ? vtIdent.bstrVal
                                           : L"";

            const bool isCpuSensor =
                ContainsCaseInsensitive(ident, L"/intelcpu/") ||
                ContainsCaseInsensitive(ident, L"/amdcpu/") ||
                (ident.empty() && (ContainsCaseInsensitive(name, L"cpu") ||
                                   ContainsCaseInsensitive(name, L"core")));

            if (isCpuSensor) {
                if (ContainsCaseInsensitive(name, L"cpu package") ||
                    ContainsCaseInsensitive(name, L"core max") ||
                    ContainsCaseInsensitive(name, L"tctl") ||
                    ContainsCaseInsensitive(name, L"tdie")) {
                    packageCelsius = std::max(packageCelsius, celsius);
                    foundPackage = true;
                } else {
                    maxCoreCelsius = std::max(maxCoreCelsius, celsius);
                    foundCore = true;
                }
            }
        }

        VariantClear(&vtName);
        VariantClear(&vtIdent);
        VariantClear(&vtVal);
        obj->Release();
    }

    enumerator->Release();

    if (foundPackage) {
        outCelsius = packageCelsius;
        return true;
    }
    if (foundCore) {
        outCelsius = maxCoreCelsius;
        return true;
    }
    return false;
}

void SystemStats::UpdateTemperature()
{
    double realTemp = 0.0;
    if (TryReadPawnIoTemp(realTemp) ||
        TryReadCoreTemp(realTemp) ||
        TryReadHardwareMonitorWmi(realTemp)) {
        snapshot_.hasCpuTemp = true;
        snapshot_.cpuTempCelsius = realTemp;
        return;
    }

    if (!pdhTempOk_ && query_ != nullptr) {
        pdhTempOk_ = (PdhAddEnglishCounterW(
                          query_, L"\\Thermal Zone Information(*)\\Temperature", 0, &tempCounter_) == ERROR_SUCCESS);
        if (pdhTempOk_) {
            PdhCollectQueryData(query_);
        }
    }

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
