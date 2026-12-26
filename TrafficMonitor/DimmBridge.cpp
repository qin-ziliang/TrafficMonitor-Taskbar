// The only /clr translation unit. Reuse TrafficMonitor 1.86's existing
// MonitorGlobal computer. The hardware visitor already updates all enabled
// sensors; no extra Computer, timer, thread or program is created here.
#include "DimmReadings.h"
#using <OpenHardwareMonitorApi.dll>
#using <LibreHardwareMonitorLib.dll>

using namespace System;
using namespace LibreHardwareMonitor::Hardware;
using namespace OpenHardwareMonitorApi;

namespace
{
    bool ConfigureMemory(bool enabled)
    {
        try
        {
            Computer^ pc = MonitorGlobal::Instance()->computer;
            if (pc == nullptr) return false;
            if (pc->IsMemoryEnabled != enabled) pc->IsMemoryEnabled = enabled;
            return true;
        }
        catch (Exception^) { return false; }
    }

    void ReadSensors(DimmReadings* result)
    {
        try
        {
            auto pc = MonitorGlobal::Instance()->computer;
            if (pc == nullptr || !pc->IsMemoryEnabled) return;
            String^ prefix = "/memory/dimm/";
            for each (IHardware^ hw in pc->Hardware)
            {
                if (hw->HardwareType != HardwareType::Memory) continue;
                String^ id = hw->Identifier->ToString();
                if (!id->StartsWith(prefix, StringComparison::Ordinal)) continue;
                int slot;
                if (!Int32::TryParse(id->Substring(prefix->Length), slot) ||
                    slot < 0 || slot >= DimmReadings::Capacity) continue;
                for each (ISensor^ sensor in hw->Sensors)
                {
                    // 1..5 are sensor resolution and limits, not live temperatures.
                    if (sensor->SensorType != SensorType::Temperature || sensor->Index != 0) continue;
                    auto value = sensor->Value;
                    if (!value.HasValue) continue;
                    const float degrees = value.Value;
                    if (!(degrees > 0 && degrees <= 125)) continue;
                    result->centi[slot] = (int)Math::Round(degrees * 100.0, MidpointRounding::AwayFromZero);
                    break;
                }
            }
        }
        catch (Exception^) { *result = DimmReadings{}; }
    }
}

#pragma managed(push, off)
extern "C" bool SetDimmSampling(bool enabled) { return ConfigureMemory(enabled); }
extern "C" void CollectDimmReadings(DimmReadings* result)
{
    *result = DimmReadings{};
    ReadSensors(result);
}
#pragma managed(pop)

