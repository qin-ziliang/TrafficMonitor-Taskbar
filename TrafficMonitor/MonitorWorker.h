#pragma once
#include "AdapterCommon.h"
#include "DimmReadings.h"
#include "PdhHardwareQuery/CPUUsage.h"
#include "PdhHardwareQuery/CpuFreq.h"
#include "PdhHardwareQuery/GpuUsage.h"
#include "PdhHardwareQuery/DiskUsage.h"

// One result in flight. The UI owns all history, menus, windows and live settings.
class MonitorWorker
{
public:
    struct Sample
    {
        CAdapterCommon::Table interfaces{nullptr, &FreeMibTable};
        ULONGLONG ticks{};
        int cpu_usage{-1}, gpu_usage{-1}, hdd_usage{-1};
        int memory_usage{-1}, used_memory{}, total_memory{};
        float cpu_temperature{-1}, gpu_temperature{-1}, hdd_temperature{-1}, main_board_temperature{-1}, cpu_freq{-1};
        DimmReadings dimms{};
        bool disk_by_pdh{};
        wstring error;
    };

    bool Start(HWND target);
    void Request(const GeneralSettingData& settings);
    bool Take(Sample& sample);
    void Stop();
    ~MonitorWorker() { Stop(); }
    CPdhDiskUsage& Disks() { return m_disk_usage_helper; }
private:
    static UINT Run(LPVOID arg);
    void Acquire();
    CCPUUsage m_cpu_usage_helper;
    CPdhCpuFreq m_cpu_freq_helper;
    CPdhGPUUsage m_gpu_usage_helper;
    CPdhDiskUsage m_disk_usage_helper;
    CEvent m_request, m_ready;
    CEvent m_stop{FALSE, TRUE};
    CWinThread* m_thread{};
    HWND m_target{};
    bool m_busy{};
    GeneralSettingData m_settings{};
    Sample m_sample;
};
