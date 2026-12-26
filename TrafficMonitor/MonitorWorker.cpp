#include "stdafx.h"
#include "TrafficMonitor.h"
#include "MonitorWorker.h"

bool MonitorWorker::Start(HWND target)
{
    m_target = target;
    m_thread = AfxBeginThread(Run, this, THREAD_PRIORITY_NORMAL, 0, CREATE_SUSPENDED);
    if (!m_thread) return false;
    m_thread->m_bAutoDelete = FALSE;
    m_thread->ResumeThread();
    return true;
}

void MonitorWorker::Request(const GeneralSettingData& settings)
{
    if (m_busy || !m_thread) return;
    m_settings = settings;
    // Only the existing worker may access hardware. The UI sends a value snapshot.
    m_settings.SetHardwareEnable(HI_DIMM, theApp.m_taskbar_data.display_item.Contains(TDI_MEMORY_TEMP));
    m_busy = true;
    m_request.SetEvent();
}

bool MonitorWorker::Take(Sample& sample)
{
    if (!m_busy || !m_ready.Lock(0)) return false;
    sample = std::move(m_sample);
    m_busy = false;
    return true;
}

void MonitorWorker::Stop()
{
    if (!m_thread) return;
    m_stop.SetEvent();
    ::WaitForSingleObject(m_thread->m_hThread, INFINITE);
    delete m_thread;
    m_thread = nullptr;
}

UINT MonitorWorker::Run(LPVOID arg)
{
    auto& worker = *static_cast<MonitorWorker*>(arg);
    HANDLE events[]{worker.m_stop.m_hObject, worker.m_request.m_hObject};
    while (::WaitForMultipleObjects(2, events, FALSE, INFINITE) == WAIT_OBJECT_0 + 1)
    {
        worker.m_sample = Sample{};
        try
        {
            worker.Acquire();
        }
        catch (CException* error)
        {
            error->Delete();
            worker.m_sample.error = L"Monitor sampling failed (MFC).";
        }
        catch (const std::exception&)
        {
            worker.m_sample.error = L"Monitor sampling failed.";
        }
        worker.m_ready.SetEvent();
        ::PostMessage(worker.m_target, WM_MONITOR_INFO_UPDATED, 0, 0);
    }
    return 0;
}

void MonitorWorker::Acquire()
{
    m_sample.interfaces = CAdapterCommon::ReadTable();
    m_sample.ticks = ::GetTickCount64();
    m_cpu_usage_helper.SetUseCPUTimes(m_settings.cpu_usage_acquire_method != GeneralSettingData::CA_PDH);
    bool lite_version = false;
#ifdef WITHOUT_TEMPERATURE
    lite_version = true;
#endif

    bool cpu_usage_acquired = false;
    bool cpu_freq_acquired = false;
    bool gpu_usage_acquired = false;
    m_sample.disk_by_pdh = false;

    if (lite_version || m_settings.cpu_usage_acquire_method != GeneralSettingData::CA_HARDWARE_MONITOR || !m_settings.IsHardwareEnable(HI_CPU))
    {
        m_sample.cpu_usage = m_cpu_usage_helper.GetCpuUsage();
        cpu_usage_acquired = true;
    }

    if (m_cpu_freq_helper.GetCpuFreq(m_sample.cpu_freq))
        cpu_freq_acquired = true;

    if (lite_version || !m_settings.IsHardwareEnable(HI_GPU))
    {
        if (m_gpu_usage_helper.GetGpuUsage(m_sample.gpu_usage))
            gpu_usage_acquired = true;
        else
            m_sample.gpu_usage = -1;
    }

    if (lite_version || !m_settings.IsHardwareEnable(HI_HDD))
    {
        int disk_index = m_disk_usage_helper.FindDiskIndex(m_settings.hard_disk_name);
        if (disk_index < 0)
        {
            disk_index = m_disk_usage_helper.FindDiskIndex(L"_Total");
            if (disk_index >= 0)
            {
                m_settings.hard_disk_name = L"_Total";
            }
            else
            {
                const auto& disk_names = m_disk_usage_helper.GetDiskNames();
                if (!disk_names.empty())
                {
                    disk_index = 0;
                    m_settings.hard_disk_name = disk_names.front().GetString();
                }
            }
        }
        if (m_disk_usage_helper.GetDiskUsage(disk_index, m_sample.hdd_usage))
            m_sample.disk_by_pdh = true;
        else
            m_sample.hdd_usage = -1;
    }

    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof(memory);
    if (::GlobalMemoryStatusEx(&memory))
    {
        m_sample.memory_usage = memory.dwMemoryLoad;
        m_sample.used_memory = static_cast<int>((memory.ullTotalPhys - memory.ullAvailPhys) / 1024);
        m_sample.total_memory = static_cast<int>(memory.ullTotalPhys / 1024);
    }

#ifndef WITHOUT_TEMPERATURE
    theApp.PrepareHardwareMonitor(m_settings);
    if (m_settings.hardware_monitor_item != 0)
    {
        CSingleLock sync(&theApp.m_minitor_lib_critical, TRUE);
        if (!theApp.m_pMonitor) return;
        auto getHardwareInfo = []() {
            __try { theApp.m_pMonitor->GetHardwareInfo(); return true; }
            __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
        };
        if (!getHardwareInfo())
        {
            m_sample.error = CCommon::LoadText(IDS_HARDWARE_INFO_ACQUIRE_FAILED_ERROR).GetString();
            return;
        }
        m_sample.error = OpenHardwareMonitorApi::GetErrorMessage();
        if (m_settings.IsHardwareEnable(HI_DIMM) && m_sample.error.empty())
            CollectDimmReadings(&m_sample.dimms);
        m_sample.gpu_temperature = theApp.m_pMonitor->GpuTemperature();
        m_sample.main_board_temperature = theApp.m_pMonitor->MainboardTemperature();
        if (!gpu_usage_acquired)
            m_sample.gpu_usage = static_cast<int>(theApp.m_pMonitor->GpuUsage());
        if (!cpu_freq_acquired)
            m_sample.cpu_freq = theApp.m_pMonitor->CpuFreq();
        if (!cpu_usage_acquired)
            m_sample.cpu_usage = static_cast<int>(theApp.m_pMonitor->CpuUsage());
        if (!theApp.m_pMonitor->AllCpuTemperature().empty())
        {
            if (m_settings.cpu_core_name == CCommon::LoadText(IDS_AVREAGE_TEMPERATURE).GetString())  //如果选择了平均温度
            {
                m_sample.cpu_temperature = theApp.m_pMonitor->CpuTemperature();
            }
            else
            {
                auto iter = theApp.m_pMonitor->AllCpuTemperature().find(m_settings.cpu_core_name);
                if (iter == theApp.m_pMonitor->AllCpuTemperature().end())
                {
                    iter = theApp.m_pMonitor->AllCpuTemperature().begin();
                    m_settings.cpu_core_name = iter->first;
                }
                m_sample.cpu_temperature = iter->second;
            }
        }
        else
        {
            m_sample.cpu_temperature = -1;
        }
        if (!theApp.m_pMonitor->AllHDDTemperature().empty())
        {
            auto iter = theApp.m_pMonitor->AllHDDTemperature().find(m_settings.hard_disk_name);
            if (iter == theApp.m_pMonitor->AllHDDTemperature().end())
            {
                iter = theApp.m_pMonitor->AllHDDTemperature().begin();
                m_settings.hard_disk_name = iter->first;
            }
            m_sample.hdd_temperature = iter->second;
        }
        else
        {
            m_sample.hdd_temperature = -1;
        }
        if (!m_sample.disk_by_pdh)
        {
            if (!theApp.m_pMonitor->AllHDDUsage().empty())
            {
                auto iter = theApp.m_pMonitor->AllHDDUsage().find(m_settings.hard_disk_name);
                if (iter == theApp.m_pMonitor->AllHDDUsage().end())
                {
                    iter = theApp.m_pMonitor->AllHDDUsage().begin();
                    m_settings.hard_disk_name = iter->first;
                }
                m_sample.hdd_usage = static_cast<int>(iter->second);
            }
            else
            {
                m_sample.hdd_usage = -1;
            }
        }
    }
#endif
}
