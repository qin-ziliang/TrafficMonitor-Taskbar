#pragma once
#include "CommonData.h"

class CHistoryTrafficFile
{
public:
    CHistoryTrafficFile(const wstring& file_path);
    bool Save() const;
    void Load();
    void LoadSize();
    // 恢复备份时保留主文件已有数据，只填补缺失日期和空的今日占位。
    void Merge(const CHistoryTrafficFile& history_traffic, bool ignore_same_data = false);
    // 按本地日期累计字节，日期改变时返回 true。
    bool Record(ULONGLONG upBytes, ULONGLONG downBytes, const SYSTEMTIME& now);

    const wstring& GetFilePath() const { return m_file_path; }
    void SetFilePath(const wstring& file_path) { m_file_path = file_path; }
    deque<HistoryTraffic>& GetTraffics() { return m_history_traffics; }
    __int64 GetTodayUpTraffic() const { return m_today_up_traffic; }
    __int64 GetTodayDownTraffic() const { return m_today_down_traffic; }
    size_t Size() const { return m_size; }

private:
    HistoryTraffic& SelectDay(const Date& day, bool reload = true);

    wstring m_file_path;
    deque<HistoryTraffic> m_history_traffics;
    Date m_today{};
    __int64 m_today_up_traffic{};
    __int64 m_today_down_traffic{};
    size_t m_size{};
    bool m_read_failed{};
};
