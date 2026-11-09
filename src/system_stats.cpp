#include "system_stats.h"

#include <algorithm>

#include <winsock2.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <pdhmsg.h>
#include <netioapi.h>

namespace {

ULONGLONG FileTimeToUll(const FILETIME& ft)
{
    return (static_cast<ULONGLONG>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
}

}  // namespace

SystemStats::SystemStats()
{
    if (PdhOpenQueryW(nullptr, 0, &query_) != ERROR_SUCCESS) {
        query_ = nullptr;
        return;
    }

    // "AddEnglish" usa os nomes em inglês dos contadores, que funcionam em
    // qualquer idioma do Windows (inclusive português).
    // "Processor Utility" é o que o Gerenciador de Tarefas usa (Windows 10 1709+).
    PDH_STATUS status = PdhAddEnglishCounterW(
        query_, L"\\Processor Information(_Total)\\% Processor Utility", 0, &cpuCounter_);
    if (status != ERROR_SUCCESS) {
        status = PdhAddEnglishCounterW(
            query_, L"\\Processor(_Total)\\% Processor Time", 0, &cpuCounter_);
    }

    if (status == ERROR_SUCCESS) {
        PdhCollectQueryData(query_);  // primeira amostra; valores válidos a partir da segunda
        pdhOk_ = true;
    }
}

SystemStats::~SystemStats()
{
    if (query_ != nullptr) {
        PdhCloseQuery(query_);
    }
}

void SystemStats::Update()
{
    UpdateCpu();
    UpdateRam();
    UpdateNetwork();
}

void SystemStats::UpdateCpu()
{
    if (pdhOk_) {
        if (PdhCollectQueryData(query_) == ERROR_SUCCESS) {
            PDH_FMT_COUNTERVALUE value{};
            if (PdhGetFormattedCounterValue(cpuCounter_, PDH_FMT_DOUBLE, nullptr, &value) == ERROR_SUCCESS &&
                (value.CStatus == PDH_CSTATUS_VALID_DATA || value.CStatus == PDH_CSTATUS_NEW_DATA)) {
                // "Processor Utility" pode passar de 100% com turbo; limitamos a 100.
                snapshot_.cpuPercent = std::clamp(value.doubleValue, 0.0, 100.0);
            }
        }
        return;  // em caso de falha momentânea, mantém o valor anterior
    }

    // Plano B: GetSystemTimes (menos parecido com o Gerenciador de Tarefas, mas funciona sempre)
    FILETIME idleFt{}, kernelFt{}, userFt{};
    if (!GetSystemTimes(&idleFt, &kernelFt, &userFt)) {
        return;
    }
    const ULONGLONG idle = FileTimeToUll(idleFt);
    const ULONGLONG kernel = FileTimeToUll(kernelFt);  // já inclui o tempo ocioso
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

        if (row.Type == IF_TYPE_SOFTWARE_LOOPBACK) continue;           // loopback (127.0.0.1)
        if (row.OperStatus != IfOperStatusUp) continue;                // adaptador desligado
        if (!row.InterfaceAndOperStatusFlags.HardwareInterface) continue;  // ignora virtuais (VirtualBox, VPN...)

        const std::uint64_t key = row.InterfaceLuid.Value;
        current[key] = InterfaceCounters{row.InOctets, row.OutOctets};

        // Adaptador novo (sem leitura anterior) não entra na conta, para não gerar um pico falso.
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
        // bytes -> bits (x8) -> kilobits (/1000), dividido pelos segundos decorridos
        snapshot_.downKbps = static_cast<double>(deltaIn) * 8.0 / 1000.0 / seconds;
        snapshot_.upKbps = static_cast<double>(deltaOut) * 8.0 / 1000.0 / seconds;
    } else {
        snapshot_.downKbps = 0.0;
        snapshot_.upKbps = 0.0;
    }

    previousInterfaces_.swap(current);
    previousTickMs_ = nowMs;
}
