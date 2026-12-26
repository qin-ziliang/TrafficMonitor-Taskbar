#pragma once
#include "TaskBarDlg.h"
#include "HistoryTrafficFile.h"
#include "MonitorWorker.h"

class COptionsDlg;

class CTrafficMonitorDlg : public CDialog
{
public:
    explicit CTrafficMonitorDlg(CWnd* parent = nullptr);
    static CTrafficMonitorDlg* Instance();
    CTaskBarDlg* GetTaskbarWindow() const;
    bool IsTaskbarWndValid() const;
    bool IsTemperatureNeeded() const;
    CPdhDiskUsage& GetPdhDiskUsageHelper() { return m_worker.Disks(); }
    bool IsGetDiskUsageByPdh() const { return m_get_disk_usage_by_pdh; }
    void ShowNotifyTip(const wchar_t* title, const wchar_t* message);

protected:
    BOOL OnInitDialog() override;
    BOOL OnCommand(WPARAM wParam, LPARAM lParam) override;
    DECLARE_MESSAGE_MAP()
    afx_msg void OnWindowPosChanging(WINDOWPOS* pos);
    afx_msg void OnRefreshConnectionList();
    afx_msg void OnOptions();
    afx_msg void OnTimer(UINT_PTR timer);
    afx_msg void OnNetworkInfo();
    afx_msg void OnClose();
    afx_msg void OnInitMenu(CMenu* pMenu);
    afx_msg LRESULT OnNotifyIcon(WPARAM, LPARAM message);
    afx_msg void OnDestroy();
    afx_msg void OnShowCpuMemory2();
    afx_msg void OnAppAbout();
    afx_msg LRESULT OnTaskBarCreated(WPARAM, LPARAM);
    afx_msg void OnTrafficHistory();
    afx_msg void OnChangeNotifyIcon();
    afx_msg void OnCheckUpdate();
    afx_msg LRESULT OnTaskbarMenuPopedUp(WPARAM wParam, LPARAM lParam);
    afx_msg BOOL OnQueryEndSession();
    afx_msg LRESULT OnMonitorInfoUpdated(WPARAM, LPARAM);
    afx_msg LRESULT OnDisplaychange(WPARAM, LPARAM);
    afx_msg void OnPluginManage();
    afx_msg LRESULT OnReopenTaksbarWnd(WPARAM wParam, LPARAM lParam);
    afx_msg void OnOpenTaskManager();
    afx_msg LRESULT OnSettingsApplied(WPARAM wParam, LPARAM lParam);
    afx_msg void OnDisplaySettings();
    afx_msg void OnPluginOptionsTaksbar();
    afx_msg void OnPluginDetailTaksbar();
    afx_msg UINT OnPowerBroadcast(UINT event, LPARAM data);
    afx_msg void OnColorizationColorChanged(DWORD dwColorizationColor, BOOL bOpacity);

private:
    void OpenTaskBarWnd();
    void CloseTaskBarWnd();
    void SyncNotifyIcon();
    void UpdateNotifyIconTip();
    void ApplySettings(COptionsDlg& optionsDlg);
    void CheckAlerts();
    void UpdateTheme();
    void AutoSelect();
    void RefreshConnections(const MIB_IF_TABLE2& table, ULONGLONG ticks);
    void UpdateTraffic(const MIB_IF_TABLE2* table, ULONGLONG ticks);
    void IniConnectionMenu(CMenu* pMenu);
    void SetConnectionMenuState(CMenu* pMenu);
    void LoadHistoryTraffic();
    void SaveHistoryTraffic(bool backup);

    static unsigned int m_WM_TASKBARCREATED;
    std::unique_ptr<CTaskBarDlg> m_tBarDlg;
    NOTIFYICONDATA m_ntIcon{};
    bool m_history_save_failed{};
    bool m_icon_added{}, m_balloon{}, m_closing{}, m_get_disk_usage_by_pdh{};
    unsigned int m_timer_cnt{}, m_taskbar_timer_cnt{};
    SYSTEMTIME m_start_time{};
    MonitorWorker m_worker;
    wstring m_last_sample_error;
    vector<NetworkAdapter> m_connections;
    int m_connection_selected{};
    ULONG m_interface_count{};
    ULONGLONG m_last_ticks{}, m_idle_since{}, m_saved_kb{}, m_last_save_ticks{};
    CHistoryTrafficFile m_history_traffic{ theApp.m_history_traffic_path };
};
