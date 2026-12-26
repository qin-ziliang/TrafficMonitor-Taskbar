#include "stdafx.h"
#include "IniHelper.h"
#include "Common.h"
#include "AtomicFile.h"
#include "NetworkRate.h"
#include "DimmReadings.h"
#include "AdapterCommon.h"
CString CCommon::GetTextResource(UINT, int){ return {}; } // Not used in file mode.
static string read(const wstring& path) {
    ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}
#define CHECK(s) if(!(s)){ printf("Failed line %d\n",__LINE__); return 1;}else ++tests
int wmain() {
    int tests = 0;
    const wstring f = L"config-" + std::to_wstring(::GetCurrentProcessId()) + L".ini";
    CIniHelper first(f), stale(f);
    CHECK(!first.ReadFailed());
    first.WriteBool(L"config", L"portable_mode", true);
    CHECK(first.Save());
    CHECK(read(f)=="\xEF\xBB\xBF[config]\r\nportable_mode = true\r\n");
    CHECK(CIniHelper(f).GetBool(L"config",L"portable_mode",false));
    stale.WriteBool(L"config", L"portable_mode", false);
    CHECK(!stale.Save());
    CHECK(CIniHelper(f).GetBool(L"config",L"portable_mode",false));
    first.WriteBool(L"config", L"portable_mode", false);
    CHECK(first.Save());
    CHECK(!CIniHelper(f).GetBool(L"config",L"portable_mode",true));
    const string prior = "\xEF\xBB\xBF[config]\r\nskin_selected = oldskin\r\nportable_mode invalid\r\n[task_bar]\r\nposition = 17";
    CHECK(AtomicFile::Write(f,prior.data(),prior.size()));
    CIniHelper parsed(f);
    parsed.WriteBool(L"config",L"portable_mode",true);
    parsed.WriteString(L"task_bar", L"text", L" 网络测速 ");
    CHECK(parsed.Save());
    CIniHelper result(f);
    CHECK(result.GetBool(L"config",L"portable_mode",false));
    CHECK(result.GetInt(L"task_bar",L"position",0)==17);
    CHECK(result.GetString(L"config",L"skin_selected",L"")==L"oldskin");
    CHECK(result.GetString(L"task_bar",L"text",L"")==L" 网络测速 ");
    const string original = read(f);
    auto denied = ::CreateFileW(f.c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,0,nullptr);
    CHECK(denied != INVALID_HANDLE_VALUE);
    CIniHelper failed(f);
    CHECK(failed.ReadFailed());
    result.WriteInt(L"task_bar", L"position", 9);
    CHECK(!result.Save());
    ::CloseHandle(denied);
    failed.WriteBool(L"config",L"portable_mode",false);
    CHECK(!failed.Save());
    CHECK(read(f)==original);
    CHECK(!result.Save(true));
    CHECK(read(f)==original);
    CHECK(AtomicFile::Write(f,"x\0y",3));
    CHECK(CIniHelper(f).ReadFailed());
    CHECK(::DeleteFileW(f.c_str()));
    printf("INI + atomic file: %d checks passed\n",tests);
    tests = 0;
    NetworkRate n;
    auto a=n.Update({0xfffffff0ULL, 105});
    CHECK(!a.received && !a.sent);
    a=n.Update({0x100000010ULL,110});
    CHECK(a.received==32 && a.sent==5);
    a=n.Update({4, 130});
    CHECK(!a.received && a.sent==20);
    a=n.Update({100, 0});
    CHECK(a.received==96 && !a.sent);
    CHECK(NetworkRate::PerSecond(1234,0)==0);
    CHECK(NetworkRate::PerSecond(1234,200)==6170);
    CHECK(NetworkRate::PerSecond(5120123456ULL,2000)==2560061728ULL);
    auto table=CAdapterCommon::ReadTable();
    CHECK(table!=nullptr && table->NumEntries>0);
    const auto& row=table->Table[0];
    CHECK(CAdapterCommon::Find(*table,row.InterfaceIndex)==&row);
    CHECK(!CAdapterCommon::Find(*table,0));
    printf("Network: %d checks passed\n",tests);
    tests=0;
    for(int len : {0,1,1022,1023,1024,1025,70000}) {
        CString tip(L'雪',len);
        CCommon::LimitTooltipText(tip);
        CHECK(len<=1024 ? tip==CString(L'雪',len) : tip==CString(L'雪',1023)+L"\u2026");
    }
    for (const wchar_t* suffix : {L"\r\nxyz", L"\U0001f327xyz"}) {
        CString tip(L'雨',1022);
        tip+=suffix;
        CCommon::LimitTooltipText(tip);
        CHECK(tip==CString(L'雨',1022)+L"\u2026");
    }
    printf("Tooltip: %d checks passed\n",tests);
    tests=0;
    DimmReadings readings;
    CHECK(readings.DisplayDegrees() == -1);
    readings.centi[0]=5000; readings.centi[2]=4925;
    CHECK(readings.Highest()==5000 && readings.DisplayDegrees()==50);
    readings.centi[2]=5125;
    CHECK(readings.Highest()==5125 && readings.DisplayDegrees()==51);
    readings.centi[2]=0;
    CHECK(readings.Highest()==5000);
    readings.centi[0]=4950;
    CHECK(readings.DisplayDegrees()==50);
    readings.centi[0]=-1; readings.centi[2]=25500;
    CHECK(readings.DisplayDegrees()==-1);
    readings.centi[7]=4325;
    CHECK(readings.Highest()==4325 && readings.DisplayDegrees()==43);
    readings=DimmReadings{};
    CHECK(readings.Highest()==0 && readings.DisplayDegrees()==-1);
    printf("DIMM: %d checks passed\n",tests);
    return 0;
}
