// From a VS 2022 x64 developer PowerShell in the source root, isolate the original date
// helpers from CommonData.cpp without pulling in the desktop application's global state.
// $c = Get-Content TrafficMonitor\CommonData.cpp -Raw -Encoding UTF8
// $begin = $c.IndexOf('bool Date::DateGreater(')
// @('#include "CommonData.h"', $c.Substring($begin, $c.IndexOf('wstring& DispStrings::Get(') - $begin)) | Set-Content HistoryDateHelpers.cpp -Encoding UTF8
// cl /nologo /O2 /MD /EHsc /std:c++20 /source-charset:.936 /D_AFXDLL /DUNICODE /D_UNICODE /DNDEBUG /ITrafficMonitor /Iinclude tests\HistoryTrafficFileTests.cpp HistoryDateHelpers.cpp TrafficMonitor\HistoryTrafficFile.cpp /link /subsystem:console
// .\HistoryTrafficFileTests.exe
#include "stdafx.h"
#include "HistoryTrafficFile.h"
#include <filesystem>

namespace fs = std::filesystem;
namespace
{
    int checks{};
    void Check(bool ok, const char* name)
    {
        if (!ok)
        {
            std::cerr << "FAIL " << name << std::endl;
            std::exit(1);
        }
        ++checks;
    }

    string Read(const fs::path& path)
    {
        ifstream input(path, std::ios::binary);
        return { std::istreambuf_iterator<char>(input), {} };
    }

    void Write(const fs::path& path, const string& text)
    {
        ofstream output(path, std::ios::binary);
        output.exceptions(std::ios::badbit | std::ios::failbit);
        output << text;
        output.close();
    }

    SYSTEMTIME Day(WORD y, WORD m, WORD d)
    {
        SYSTEMTIME t{};
        t.wYear = y;
        t.wMonth = m;
        t.wDay = d;
        return t;
    }
}

int wmain()
{
    const fs::path dir = fs::temp_directory_path() / (L"tm-history-" + std::to_wstring(::GetCurrentProcessId()));
    Check(fs::create_directory(dir), "isolated directory");
    const auto path = dir / L"测试.dat";
    const auto bak = dir / L"测试.dat.bak";
    CHistoryTrafficFile main(path.wstring()), backup(bak.wstring());
    Check(!main.Record(1000, 0, {}), "reject invalid date");
    main.Load();
    Check(main.Size() == 1 && !fs::exists(path), "missing file creates only in-memory placeholder");
    SYSTEMTIME now{};
    ::GetLocalTime(&now);
    char today[32];
    sprintf_s(today, "%04u/%02u/%02u ", now.wYear, now.wMonth, now.wDay);
    Write(path, "\xEF\xBB\xBF" "2000/02/29 11/13\r\n2000/01/01 12\n2000/02/29 1/2\n2000/02/29 5/7\n"
        "1900/02/29 100\n2000/02/30 100\n2000/02/28 1/\n2000/02/27 10abc\n2000/02/26 -1/1\n"
        "2000/02/25 1/2/3\n2000/02/24 999999999999999999999\n2000/02/23 9007199254740992\n"
        "2000-02-22 3/4\n2000/02/21 1/9223372036854775807\n2000/01/01 4/3");
    main.Load();
    main.Load();
    auto& entries = main.GetTraffics();
    Check(main.Size() == 3 && entries.size() == 3, "duplicate load and bad lines");
    Check(entries[1].up_kBytes == 17 && entries[1].down_kBytes == 22, "three duplicate dates");
    Check(!entries[2].mixed && entries[2].up_kBytes == 4 && entries[2].down_kBytes == 15, "legacy mixed and split merge");
    Check(!main.Record(513, 0, now) && main.GetTodayUpTraffic() == 513, "sub-KiB precision");
    Write(bak, string("lines: \"1000000\"\r\n") + today + "3/4\r\n2000/02/29 42/42\n2000/01/02 17\n");
    backup.LoadSize();
    Check(backup.Size() == 3, "ignore incorrect count");
    backup.Load();
    main.Merge(backup, true);
    main.Merge(backup, true);
    Check(main.Size() == 4 && entries[1].up_kBytes == 17 && entries[2].mixed, "same-count backup, idempotent restoration");
    Check(main.GetTodayUpTraffic() == 3585 && main.GetTodayDownTraffic() == 4096, "today placeholder and fractional bytes");
    main.Merge(backup);
    Check(main.GetTodayUpTraffic() == 6657 && entries[1].up_kBytes == 59, "additive merge");
    Check(main.Save() && Read(path).find("lines: \"4\"\r\n") == 0 && Read(path).find("2000/01/02 34\r\n") != string::npos,
        "preserve mixed format and header");
    const auto first = Day(2001, 11, 30);
    Check(main.Record(1000, 511, first), "date change");
    Check(!main.Record(24, 513, first) && main.GetTodayUpTraffic() == 1024 && main.GetTodayDownTraffic() == 1024, "accumulate fragments");
    Check(main.Record(2048, 64, Day(2001, 12, 30)) && main.GetTodayUpTraffic() == 2048, "same day next month");
    Check(main.Record(1024, 0, Day(2002, 12, 30)) && main.GetTodayUpTraffic() == 1024, "same day next year");
    Check(main.Record(4, 0, first) && main.GetTodayUpTraffic() == 1028 && main.Size() == 7, "clock rollback resumes previous day");
    Check(std::is_sorted(entries.begin(), entries.end(), Date::DateGreater), "calendar order");
    Check(!main.Record(1, 1, Day(2002, 2, 29)) && main.GetTodayUpTraffic() == 1028, "invalid day does not affect totals");
    main.Record(ULLONG_MAX, 0, first);
    Check(main.GetTodayUpTraffic() == _I64_MAX, "saturate instead of wrap");
    Check(main.Save() && Read(path).find("lines: \"7\"\r\n") == 0, "count updated across midnight");
    const auto before = Read(path);
    HANDLE lock = ::CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    Check(lock != INVALID_HANDLE_VALUE, "lock file");
    CHistoryTrafficFile unavailable(path.wstring());
    unavailable.Load();
    Check(!main.Save(), "locked write fails");
    ::CloseHandle(lock);
    Check(!unavailable.Save() && Read(path) == before, "read failure never clobbers original");
    unavailable.Load();
    Check(unavailable.Size() == 7 && unavailable.Save(), "load retry succeeds");
    for (bool bigEndian : {false, true})
    {
        string bytes = bigEndian ? "\xFE\xFF" : "\xFF\xFE";
        for (char c : string("2004/02/29 7/8\r\n"))
        {
            bytes.push_back(bigEndian ? 0 : c);
            bytes.push_back(bigEndian ? c : 0);
        }
        Write(path, bytes);
        main.Load();
        Check(main.Size() == 2 && entries.back().up_kBytes == 7 && entries.back().down_kBytes == 8, "UTF-16 BOM");
    }
    Write(path, "");
    main.Load();
    Check(main.Size() == 1 && main.GetTodayUpTraffic() == 0, "empty file resets totals");
    Check(fs::remove(path) && fs::remove(bak) && fs::remove(dir), "no temp file leftovers");
    std::cout << checks << " checks passed\n";
}
