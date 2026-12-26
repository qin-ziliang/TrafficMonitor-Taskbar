#pragma once

// A value of 0 indicates no usable sensor reading. Store hundredths to avoid
// rounding either stick before selecting the warmer one.
struct DimmReadings
{
    static constexpr int Capacity = 8;
    int centi[Capacity]{};

    int Highest() const
    {
        int high = 0;
        for (int value : centi)
            if (value > high && value <= 12500) high = value;
        return high;
    }

    int DisplayDegrees() const
    {
        const auto high = Highest();
        return high ? (high + 50) / 100 : -1;
    }
};

#ifndef WITHOUT_TEMPERATURE
extern "C" bool SetDimmSampling(bool enabled);
extern "C" void CollectDimmReadings(DimmReadings* result);
#endif

