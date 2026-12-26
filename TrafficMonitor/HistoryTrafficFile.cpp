#include "stdafx.h"
#include "HistoryTrafficFile.h"
#include "AtomicFile.h"
#include <charconv>
#include <string_view>

namespace
{
    constexpr ULONGLONG MaxBytes = _I64_MAX;
    constexpr ULONGLONG MaxKiB = MaxBytes / 1024;
    using Records = std::map<Date, HistoryTraffic, decltype(&Date::DateGreater)>;

    ULONGLONG Add(ULONGLONG value, ULONGLONG delta, ULONGLONG limit)
    {
        return value >= limit || delta > limit - value ? limit : value + delta;
    }

    bool ValidDate(const Date& date)
    {
        if (date.year < 1900 || date.year > 3000)
            return false;
        SYSTEMTIME time{};
        time.wYear = static_cast<WORD>(date.year);
        time.wMonth = static_cast<WORD>(date.month);
        time.wDay = static_cast<WORD>(date.day);
        FILETIME ft{};
        return ::SystemTimeToFileTime(&time, &ft) != FALSE;
    }

    template<typename T>
    bool ParseNumber(std::string_view text, T& value)
    {
        if (text.empty() || text.front() < '0' || text.front() > '9')
            return false;
        const auto end = text.data() + text.size();
        const auto result = std::from_chars(text.data(), end, value);
        return result.ec == std::errc{} && result.ptr == end;
    }

    bool ParseLine(std::string_view line, HistoryTraffic& item)
    {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
            line.remove_suffix(1);
        if (line.size() < 12 || line[4] != '/' || line[7] != '/' || line[10] != ' '
            || !ParseNumber(line.substr(0, 4), item.year) || !ParseNumber(line.substr(5, 2), item.month)
            || !ParseNumber(line.substr(8, 2), item.day) || !ValidDate(item))
            return false;

        line.remove_prefix(11);
        const auto slash = line.find('/');
        item.mixed = slash == std::string_view::npos;
        if (!item.mixed)
        {
            if (!ParseNumber(line.substr(0, slash), item.up_kBytes) || item.up_kBytes > MaxKiB)
                return false;
            line.remove_prefix(slash + 1);
        }
        return ParseNumber(line, item.down_kBytes) && item.down_kBytes <= MaxKiB;
    }

    void Insert(Records& records, const HistoryTraffic& item, bool keepExisting = false)
    {
        auto result = records.emplace(item, item);
        if (result.second)
            return;
        auto& current = result.first->second;
        if (keepExisting && (current.up_kBytes || current.down_kBytes))
            return;
        if (!current.up_kBytes && !current.down_kBytes)
            current = item;
        else if (item.up_kBytes || item.down_kBytes)
        {
            current.up_kBytes = Add(current.up_kBytes, item.up_kBytes, MaxKiB);
            current.down_kBytes = Add(current.down_kBytes, item.down_kBytes, MaxKiB);
            current.mixed = current.mixed && item.mixed;
        }
    }

    bool ReadRecords(const wstring& path, Records& records)
    {
        HANDLE file = ::CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            return ::GetLastError() == ERROR_FILE_NOT_FOUND;

        // 即使是 1900 至 3000 年每天一条的 UTF-16 数据也能容纳。异常大文件不截断回写。
        LARGE_INTEGER size{};
        if (!::GetFileSizeEx(file, &size) || size.QuadPart < 0 || size.QuadPart > 64 * 1024 * 1024)
        {
            ::CloseHandle(file);
            return false;
        }
        string bytes(static_cast<size_t>(size.QuadPart), '\0');
        DWORD read{};
        const bool ok = ::ReadFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &read, nullptr) && read == bytes.size();
        ::CloseHandle(file);
        if (!ok)
            return false;

        // 历史格式只含 ASCII。兼容带 BOM 的 UTF-8 和 UTF-16 文本编辑器。
        if (bytes.compare(0, 3, "\xEF\xBB\xBF") == 0)
            bytes.erase(0, 3);
        else if (bytes.compare(0, 2, "\xFF\xFE") == 0 || bytes.compare(0, 2, "\xFE\xFF") == 0)
        {
            if (bytes.size() % 2 != 0)
                return false;
            const size_t low = bytes[0] == '\xFF' ? 0 : 1;
            for (size_t i = 2; i < bytes.size(); i += 2)
                bytes[i / 2 - 1] = bytes[i + 1 - low] == 0 ? bytes[i + low] : '?';
            bytes.resize(bytes.size() / 2 - 1);
        }

        // 从有效记录重新计算日期数，不信任可能过期的 lines 头。
        std::string_view remaining(bytes);
        while (!remaining.empty())
        {
            const auto end = remaining.find('\n');
            HistoryTraffic item{};
            if (ParseLine(remaining.substr(0, end), item))
                Insert(records, item);
            if (end == std::string_view::npos)
                break;
            remaining.remove_prefix(end + 1);
        }
        return true;
    }
}

CHistoryTrafficFile::CHistoryTrafficFile(const wstring& file_path) : m_file_path(file_path)
{
}

bool CHistoryTrafficFile::Save() const
{
    if (m_read_failed || m_history_traffics.empty())
        return false;
    string text = "lines: \"" + std::to_string(m_history_traffics.size()) + "\"\r\n";
    char line[80];
    for (const auto& item : m_history_traffics)
    {
        const int count = item.mixed
            ? sprintf_s(line, "%04d/%02d/%02d %llu\r\n", item.year, item.month, item.day, item.down_kBytes)
            : sprintf_s(line, "%04d/%02d/%02d %llu/%llu\r\n", item.year, item.month, item.day, item.up_kBytes, item.down_kBytes);
        if (count <= 0)
            return false;
        text.append(line, count);
    }
    return AtomicFile::Write(m_file_path, text.data(), text.size());
}

void CHistoryTrafficFile::Load()
{
    Records records(Date::DateGreater);
    m_read_failed = !ReadRecords(m_file_path, records);
    if (m_read_failed && !m_history_traffics.empty())
        return;

    m_history_traffics.clear();
    for (const auto& entry : records)
        m_history_traffics.push_back(entry.second);
    SYSTEMTIME now{};
    ::GetLocalTime(&now);
    SelectDay({ now.wYear, now.wMonth, now.wDay });
}

void CHistoryTrafficFile::LoadSize()
{
    Records records(Date::DateGreater);
    m_size = ReadRecords(m_file_path, records) ? records.size() : 0;
}

void CHistoryTrafficFile::Merge(const CHistoryTrafficFile& other, bool ignore_same_data)
{
    if (&other == this || other.m_read_failed || other.m_history_traffics.empty())
        return;
    Records records(Date::DateGreater);
    for (const auto& item : m_history_traffics)
        Insert(records, item);
    for (const auto& item : other.m_history_traffics)
        Insert(records, item, ignore_same_data);
    m_history_traffics.clear();
    for (const auto& entry : records)
        m_history_traffics.push_back(entry.second);
    // 合并过程中保留尚未累积满 1 KiB 的部分。
    const auto up = m_today_up_traffic % 1024;
    const auto down = m_today_down_traffic % 1024;
    SelectDay(m_today.year ? m_today : other.m_today);
    m_today_up_traffic += up;
    m_today_down_traffic += down;
}

HistoryTraffic& CHistoryTrafficFile::SelectDay(const Date& day, bool reload)
{
    auto it = std::lower_bound(m_history_traffics.begin(), m_history_traffics.end(), day, Date::DateGreater);
    if (it == m_history_traffics.end() || !Date::DateEqual(*it, day))
        it = m_history_traffics.insert(it, HistoryTraffic{ day, 0, 0, false });
    m_size = m_history_traffics.size();
    m_today = day;
    if (reload)
    {
        m_today_up_traffic = static_cast<__int64>(it->up_kBytes * 1024);
        m_today_down_traffic = static_cast<__int64>(it->down_kBytes * 1024);
    }
    return *it;
}

bool CHistoryTrafficFile::Record(ULONGLONG upBytes, ULONGLONG downBytes, const SYSTEMTIME& now)
{
    const Date day{ now.wYear, now.wMonth, now.wDay };
    const bool changed = !Date::DateEqual(m_today, day);
    if ((!m_today.year || changed) && !ValidDate(day))
        return false;
    // 保持日期降序，系统时间回拨时续写已有日期。
    auto& item = SelectDay(day, changed);
    m_today_up_traffic = static_cast<__int64>(Add(m_today_up_traffic, upBytes, MaxBytes));
    m_today_down_traffic = static_cast<__int64>(Add(m_today_down_traffic, downBytes, MaxBytes));
    item.up_kBytes = m_today_up_traffic / 1024;
    item.down_kBytes = m_today_down_traffic / 1024;
    if (upBytes || downBytes)
        item.mixed = false;
    return changed;
}
