#pragma once
#include <cstdint>

// A reset/reconnect in one direction must not erase bytes from the other.
struct NetworkRate
{
    using Count = std::uint64_t;
    struct Counters { Count received{}, sent{}; };
    Counters last{};
    bool initialized{};

    Counters Update(Counters now)
    {
        Counters delta{};
        if (initialized)
        {
            if (now.received >= last.received) delta.received = now.received - last.received;
            if (now.sent >= last.sent) delta.sent = now.sent - last.sent;
        }
        initialized = true;
        last = now;
        return delta;
    }

    static Count PerSecond(Count bytes, Count milliseconds)
    {
        if (!milliseconds) return 0;
        return (bytes / milliseconds) * 1000 + (bytes % milliseconds) * 1000 / milliseconds;
    }
};
