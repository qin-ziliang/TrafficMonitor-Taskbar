#include "stdafx.h"
#include "AdapterCommon.h"

CAdapterCommon::Table CAdapterCommon::ReadTable()
{
    PMIB_IF_TABLE2 table = nullptr;
    if (::GetIfTable2(&table) != NO_ERROR)
        table = nullptr;
    return Table(table, &FreeMibTable);
}

const MIB_IF_ROW2* CAdapterCommon::Find(const MIB_IF_TABLE2& table, ULONG index)
{
    for (ULONG i = 0; i < table.NumEntries; ++i)
        if (table.Table[i].InterfaceIndex == index)
            return &table.Table[i];
    return nullptr;
}

void CAdapterCommon::GetAdapterInfo(vector<NetworkAdapter>& adapters)
{
    adapters.clear();
    ULONG size = 0;
    if (::GetAdaptersInfo(nullptr, &size) != ERROR_BUFFER_OVERFLOW) return;
    vector<BYTE> data(size);
    auto info = reinterpret_cast<PIP_ADAPTER_INFO>(data.data());
    if (::GetAdaptersInfo(info, &size) != NO_ERROR) return;
    for (; info; info = info->Next)
    {
        NetworkAdapter item;
        item.index = info->Index;
        item.description = info->Description;
        item.ip_address = CCommon::StrToUnicode(info->IpAddressList.IpAddress.String);
        item.subnet_mask = CCommon::StrToUnicode(info->IpAddressList.IpMask.String);
        item.default_gateway = CCommon::StrToUnicode(info->GatewayList.IpAddress.String);
        adapters.push_back(std::move(item));
    }
}

vector<NetworkAdapter> CAdapterCommon::List(const MIB_IF_TABLE2& table, const GeneralSettingData& settings)
{
    vector<NetworkAdapter> ipv4, result;
    GetAdapterInfo(ipv4);
    // Match by OS interface identity. Descriptions can be duplicated or localized.
    auto add = [&](const MIB_IF_ROW2& row, NetworkAdapter item) {
        item.index = row.InterfaceIndex;
        item.luid = row.InterfaceLuid.Value;
        if (item.description.empty()) item.description = CCommon::UnicodeToStr(row.Description);
        item.connected = row.OperStatus == IfOperStatusUp;
        item.initial = {row.InOctets, row.OutOctets};
        item.rate.Update(item.initial);
        result.push_back(std::move(item));
    };
    if (settings.show_all_interface)
    {
        for (ULONG i = 0; i < table.NumEntries; ++i)
        {
            const auto& row = table.Table[i];
            auto found = std::find_if(ipv4.begin(), ipv4.end(), [&](const NetworkAdapter& a) { return a.index == row.InterfaceIndex; });
            add(row, found == ipv4.end() ? NetworkAdapter{} : *found);
        }
    }
    else
    {
        for (auto& item : ipv4)
        {
            if (settings.connections_hide.Contains(CCommon::StrToUnicode(item.description.c_str()))) continue;
            if (const auto* row = Find(table, item.index))
                add(*row, std::move(item));
        }
    }
    return result;
}
