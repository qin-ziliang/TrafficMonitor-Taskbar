#pragma once
#include "Common.h"
#include "NetworkRate.h"
#include <iphlpapi.h>
#include <memory>
#pragma comment(lib, "iphlpapi.lib")

struct NetworkAdapter
{
    ULONG index{};
    ULONG64 luid{};
    string description;
    wstring ip_address, subnet_mask, default_gateway;
    NetworkRate::Counters initial{};
    NetworkRate rate;
    bool connected{};
};

class CAdapterCommon
{
public:
    using Table = std::unique_ptr<MIB_IF_TABLE2, decltype(&FreeMibTable)>;
    static Table ReadTable();
    static void GetAdapterInfo(vector<NetworkAdapter>& adapters);
    static vector<NetworkAdapter> List(const MIB_IF_TABLE2& table, const GeneralSettingData& settings);
    static const MIB_IF_ROW2* Find(const MIB_IF_TABLE2& table, ULONG index);
};
