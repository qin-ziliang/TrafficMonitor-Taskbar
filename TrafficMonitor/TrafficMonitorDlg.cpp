#include "stdafx.h"
#include "TrafficMonitor.h"
#include "TrafficMonitorDlg.h"
#include "afxdialogex.h"
#include "PluginManagerDlg.h"
#include "SetItemOrderDlg.h"
#include "WindowsSettingHelper.h"
#include "PluginInfoDlg.h"
#include "SupportedRenderEnums.h"
#include "ClassicalTaskbarDlg.h"
#include "Win11TaskbarDlg.h"
#include "WineTaskbarDlg.h"
#include "NetworkInfoDlg.h"
#include "HistoryTrafficDlg.h"
#include "OptionsDlg.h"
#include "IconSelectDlg.h"
#include "AboutDlg.h"

// This hidden owner receives shell broadcasts and dialog commands only.
unsigned int CTrafficMonitorDlg::m_WM_TASKBARCREATED{::RegisterWindowMessage(L"TaskbarCreated")};

CTrafficMonitorDlg::CTrafficMonitorDlg(CWnd* parent)
    : CDialog(IDD_TRAFFICMONITOR_DIALOG, parent)
{
}

void CTrafficMonitorDlg::OnWindowPosChanging(WINDOWPOS* pos)
{
    CDialog::OnWindowPosChanging(pos);
    pos->flags &= ~SWP_SHOWWINDOW;
}

CTaskBarDlg* CTrafficMonitorDlg::GetTaskbarWindow() const
{
    return IsTaskbarWndValid() ? m_tBarDlg.get() : nullptr;
}

CTrafficMonitorDlg* CTrafficMonitorDlg::Instance()
{
    return dynamic_cast<CTrafficMonitorDlg*>(theApp.m_pMainWnd);
}

BEGIN_MESSAGE_MAP(CTrafficMonitorDlg, CDialog)
    ON_WM_WINDOWPOSCHANGING()
    ON_WM_TIMER()
    ON_WM_INITMENU()
    ON_WM_CLOSE()
    ON_WM_DESTROY()
    ON_WM_QUERYENDSESSION()
    ON_WM_POWERBROADCAST()
    ON_WM_DWMCOLORIZATIONCOLORCHANGED()
    ON_COMMAND(ID_NETWORK_INFO, &CTrafficMonitorDlg::OnNetworkInfo)
    ON_COMMAND(ID_APP_ABOUT, &CTrafficMonitorDlg::OnAppAbout)
    ON_COMMAND(ID_SHOW_CPU_MEMORY2, &CTrafficMonitorDlg::OnShowCpuMemory2)
    ON_COMMAND(ID_TRAFFIC_HISTORY, &CTrafficMonitorDlg::OnTrafficHistory)
    ON_COMMAND(ID_OPTIONS, &CTrafficMonitorDlg::OnOptions)
    ON_COMMAND(ID_OPTIONS2, &CTrafficMonitorDlg::OnOptions)
    ON_COMMAND(ID_CHANGE_NOTIFY_ICON, &CTrafficMonitorDlg::OnChangeNotifyIcon)
    ON_COMMAND(ID_CHECK_UPDATE, &CTrafficMonitorDlg::OnCheckUpdate)
    ON_COMMAND(ID_PLUGIN_MANAGE, &CTrafficMonitorDlg::OnPluginManage)
    ON_COMMAND(ID_OPEN_TASK_MANAGER, &CTrafficMonitorDlg::OnOpenTaskManager)
    ON_COMMAND(ID_DISPLAY_SETTINGS, &CTrafficMonitorDlg::OnDisplaySettings)
    ON_COMMAND(ID_REFRESH_CONNECTION_LIST, &CTrafficMonitorDlg::OnRefreshConnectionList)
    ON_COMMAND(ID_PLUGIN_OPTIONS_TASKBAR, &CTrafficMonitorDlg::OnPluginOptionsTaksbar)
    ON_COMMAND(ID_PLUGIN_DETAIL_TASKBAR, &CTrafficMonitorDlg::OnPluginDetailTaksbar)
    ON_REGISTERED_MESSAGE(m_WM_TASKBARCREATED, &CTrafficMonitorDlg::OnTaskBarCreated)
    ON_MESSAGE(MY_WM_NOTIFYICON, &CTrafficMonitorDlg::OnNotifyIcon)
    ON_MESSAGE(WM_TASKBAR_MENU_POPED_UP, &CTrafficMonitorDlg::OnTaskbarMenuPopedUp)
    ON_MESSAGE(WM_MONITOR_INFO_UPDATED, &CTrafficMonitorDlg::OnMonitorInfoUpdated)
    ON_MESSAGE(WM_DISPLAYCHANGE, &CTrafficMonitorDlg::OnDisplaychange)
    ON_MESSAGE(WM_REOPEN_TASKBAR_WND, &CTrafficMonitorDlg::OnReopenTaksbarWnd)
    ON_MESSAGE(WM_SETTINGS_APPLIED, &CTrafficMonitorDlg::OnSettingsApplied)
END_MESSAGE_MAP()

BOOL CTrafficMonitorDlg::OnInitDialog()
{
    CDialog::OnInitDialog();
    SetWindowText(APP_NAME);
    theApp.DPIFromWindow(this);
    theApp.InitMenuResourse();
    GetLocalTime(&m_start_time);
    LoadHistoryTraffic();

    const UINT icons[]{IDI_NOFITY_ICON, IDI_NOFITY_ICON2, IDI_NOFITY_ICON3, IDR_MAINFRAME, IDI_NOFITY_ICON4, IDI_NOTIFY_ICON5};
    static_assert(_countof(icons) == MAX_NOTIFY_ICON);
    for (int i = 0; i < MAX_NOTIFY_ICON; ++i)
        theApp.m_notify_icons[i] = (HICON)LoadImage(AfxGetInstanceHandle(), MAKEINTRESOURCE(icons[i]),
            IMAGE_ICON, theApp.DPI(16), theApp.DPI(16), LR_DEFAULTCOLOR);
    m_ntIcon.cbSize = sizeof(NOTIFYICONDATA);   //该结构体变量的大小
    if (theApp.m_cfg_data.m_notify_icon_selected < 0 || theApp.m_cfg_data.m_notify_icon_selected >= MAX_NOTIFY_ICON)
        theApp.m_cfg_data.m_notify_icon_selected = 0;
    m_ntIcon.hIcon = theApp.m_notify_icons[theApp.m_cfg_data.m_notify_icon_selected];       //设置图标
    m_ntIcon.hWnd = this->m_hWnd;               //接收托盘图标通知消息的窗口句柄
    CString atip;           //鼠标指向图标时显示的提示
#ifdef _DEBUG
    atip = CCommon::LoadText(IDS_TRAFFICMONITOR, _T(" (Debug)"));
#else
    atip = CCommon::LoadText(IDS_TRAFFICMONITOR);
#endif
    CCommon::WStringCopy(m_ntIcon.szTip, 128, atip.GetString());
    m_ntIcon.uCallbackMessage = MY_WM_NOTIFYICON;   //应用程序定义的消息ID号
    m_ntIcon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP; //图标的属性：设置成员uCallbackMessage、hIcon、szTip有效

    OnRefreshConnectionList();
    OpenTaskBarWnd();
    if (!m_worker.Start(GetSafeHwnd()))
    {
        AfxMessageBox(CCommon::LoadText(IDS_HARDWARE_INFO_ACQUIRE_FAILED_ERROR), MB_ICONERROR);
        PostMessage(WM_CLOSE);
        return FALSE;
    }
    SetTimer(MAIN_TIMER, 1000, nullptr);
    SetTimer(MONITOR_TIMER, theApp.m_general_data.monitor_time_span, nullptr);
    SetTimer(TASKBAR_TIMER, 100, nullptr);
    m_worker.Request(theApp.m_general_data);
    return FALSE;
}

void CTrafficMonitorDlg::AutoSelect()
{
    size_t best = 0;
    bool found = false;
    ULONGLONG max_bytes = 0;
    for (size_t i = 0; i < m_connections.size(); ++i)
    {
        const auto& item = m_connections[i];
        const auto bytes = item.rate.last.received + item.rate.last.sent;
        if (item.connected && (!found || bytes > max_bytes))
        {
            best = i;
            max_bytes = bytes;
            found = true;
        }
    }
    m_connection_selected = static_cast<int>(best);
    if (!m_connections.empty()) theApp.m_cfg_data.m_connection_name = m_connections[best].description;
    m_idle_since = 0;
}

void CTrafficMonitorDlg::OnRefreshConnectionList()
{
    if (auto table = CAdapterCommon::ReadTable())
        RefreshConnections(*table, ::GetTickCount64());
}

void CTrafficMonitorDlg::RefreshConnections(const MIB_IF_TABLE2& table, ULONGLONG ticks)
{
    auto& cfg = theApp.m_cfg_data;
    auto list = CAdapterCommon::List(table, theApp.m_general_data);
    for (auto& adapter : list)
        for (const auto& old : m_connections)
            if (old.luid == adapter.luid) adapter.initial = old.initial;
    m_connections = std::move(list);
    m_interface_count = table.NumEntries;
    m_last_ticks = ticks;
    m_idle_since = 0;
    m_connection_selected = 0;
    if (theApp.m_general_data.show_all_interface && cfg.m_select_all)
    {
        cfg.m_select_all = false;
        cfg.m_auto_select = true;
    }
    if (cfg.m_auto_select)
        AutoSelect();
    else
    {
        for (size_t i = 0; i < m_connections.size(); ++i)
            if (m_connections[i].description == cfg.m_connection_name)
            {
                m_connection_selected = static_cast<int>(i);
                break;
            }
    }
    for (auto* menu : {&theApp.m_main_menu, &theApp.m_taskbar_menu, &theApp.m_taskbar_menu_plugin})
        IniConnectionMenu(menu->GetSubMenu(0)->GetSubMenu(0));
}

void CTrafficMonitorDlg::UpdateTraffic(const MIB_IF_TABLE2* table, ULONGLONG ticks)
{
    auto& cfg = theApp.m_cfg_data;
    NetworkRate::Counters total{};
    // An older in-flight snapshot can arrive after a manual refresh or resume.
    if (ticks <= m_last_ticks) return;
    const auto elapsed = ticks - m_last_ticks;
    bool refresh = table && (m_interface_count != table->NumEntries || (m_connections.empty() && ticks - m_last_ticks >= 5000));
    if (table && !m_connections.empty())
    {
        for (size_t i = 0; i < m_connections.size(); ++i)
        {
            auto& adapter = m_connections[i];
            const auto* row = CAdapterCommon::Find(*table, adapter.index);
            if (!row || row->InterfaceLuid.Value != adapter.luid)
            {
                refresh = true;
                continue;
            }
            adapter.connected = row->OperStatus == IfOperStatusUp;
            const auto delta = adapter.rate.Update({row->InOctets, row->OutOctets});
            if (cfg.m_select_all || i == m_connection_selected)
            {
                total.received += delta.received;
                total.sent += delta.sent;
            }
        }
        m_last_ticks = ticks;
        if (cfg.m_auto_select)
        {
            if (total.received || total.sent) m_idle_since = 0;
            else if (!m_idle_since) m_idle_since = ticks;
            else if (ticks - m_idle_since >= 30000) AutoSelect();
        }
    }
    if (refresh)
    {
        RefreshConnections(*table, ticks);
    }
    theApp.m_in_speed = NetworkRate::PerSecond(total.received, elapsed);
    theApp.m_out_speed = NetworkRate::PerSecond(total.sent, elapsed);

    SYSTEMTIME now{};
    GetLocalTime(&now);
    const bool changed_day = m_history_traffic.Record(total.sent, total.received, now);
    theApp.m_today_up_traffic = m_history_traffic.GetTodayUpTraffic();
    theApp.m_today_down_traffic = m_history_traffic.GetTodayDownTraffic();
    const auto kb = (theApp.m_today_up_traffic + theApp.m_today_down_traffic) / 1024;
    if (changed_day || (ticks >= m_last_save_ticks + 30000 && (m_history_save_failed || kb >= m_saved_kb + 100)))
        SaveHistoryTraffic(changed_day);
}

void CTrafficMonitorDlg::IniConnectionMenu(CMenu* pMenu)
{
    ASSERT(pMenu != nullptr);
    if (pMenu != nullptr)
    {
        int start_pos = CCommon::GetMenuItemPosition(pMenu, ID_SELECT_ALL_CONNECTION) + 1;
        if (start_pos <= 0) return;
        while (pMenu->GetMenuItemCount() > start_pos)
        {
            pMenu->DeleteMenu(start_pos, MF_BYPOSITION);
        }

        CString connection_descr;
        for (size_t i{}; i < m_connections.size() && i < ID_SELETE_CONNECTION_MAX - ID_SELECT_ALL_CONNECTION; i++)
        {
            connection_descr = CCommon::StrToUnicode(m_connections[i].description.c_str()).c_str();
            pMenu->AppendMenu(MF_STRING | MF_ENABLED, ID_SELECT_ALL_CONNECTION + i + 1, connection_descr);
        }

        pMenu->AppendMenu(MF_SEPARATOR);
        pMenu->AppendMenu(MF_STRING | MF_ENABLED, ID_REFRESH_CONNECTION_LIST, CCommon::LoadText(IDS_REFRESH_CONNECTION_LIST));
    }
}

void CTrafficMonitorDlg::SetConnectionMenuState(CMenu* pMenu)
{
    const UINT count = static_cast<UINT>((std::min)(m_connections.size(), static_cast<size_t>(ID_SELETE_CONNECTION_MAX - ID_SELECT_ALL_CONNECTION)));
    const auto& cfg = theApp.m_cfg_data;
    const UINT chosen = static_cast<UINT>(m_connection_selected);
    const UINT checked = cfg.m_select_all ? 1u : (cfg.m_auto_select || chosen >= count ? 0u : chosen + 2);
    pMenu->CheckMenuRadioItem(0, count + 1, checked, MF_BYPOSITION);
    pMenu->SetDefaultItem(!cfg.m_select_all && chosen < count ? chosen + 2 : UINT(-1), TRUE);
}

void CTrafficMonitorDlg::CloseTaskBarWnd()
{
    if (IsTaskbarWndValid()) m_tBarDlg->OnCancel();
    m_tBarDlg.reset();
}

void CTrafficMonitorDlg::OpenTaskBarWnd()
{
    if (m_closing) return;
    if (IsTaskbarWndValid() && (m_tBarDlg->IsMenuOpen() || !m_tBarDlg->IsWindowEnabled()))
    {
        SetTimer(RESTART_TASKBAR_TIMER, 500, nullptr);
        return;
    }
    CloseTaskBarWnd();
    if (!theApp.m_win_version.IsWine() && !::FindWindow(L"Shell_TrayWnd", nullptr))
    {
        SyncNotifyIcon();
        return;
    }
    theApp.CheckWindows11Taskbar();
    if (theApp.m_win_version.IsWine())
        m_tBarDlg = std::make_unique<CWineTaskbarDlg>();
    else if (theApp.IsWindows11Taskbar())
        m_tBarDlg = std::make_unique<CWin11TaskbarDlg>();
    else
        m_tBarDlg = std::make_unique<CClassicalTaskbarDlg>();

    CSupportedRenderEnums supported{};
    CTaskBarDlg::DisableRenderFeatureIfNecessary(supported);
    const bool dcomp = supported.GetAutoFitEnum() == DrawCommonHelper::RenderType::D2D1_WITH_DCOMPOSITION;
    const UINT id = dcomp ? IDD_TASK_BAR_DIALOG_NOREDIRECTIONBITMAP : IDD_TASK_BAR_DIALOG;
    if (m_tBarDlg->Create(id, this) && !m_tBarDlg->GetCannotInsertToTaskBar())
        m_tBarDlg->ShowWindow(SW_SHOWNOACTIVATE);
    else
        CloseTaskBarWnd();
    SyncNotifyIcon();
}

void CTrafficMonitorDlg::SyncNotifyIcon()
{
    const bool want = theApp.m_general_data.show_notify_icon || theApp.IsForceShowNotifyIcon() || m_balloon;
    if (want != m_icon_added && ::Shell_NotifyIcon(want ? NIM_ADD : NIM_DELETE, &m_ntIcon))
        m_icon_added = want;
}

void CTrafficMonitorDlg::ShowNotifyTip(const wchar_t* title, const wchar_t* message)
{
    m_balloon = true;
    SyncNotifyIcon();
    m_ntIcon.uFlags |= NIF_INFO;
    CCommon::WStringCopy(m_ntIcon.szInfo, _countof(m_ntIcon.szInfo), message);
    CCommon::WStringCopy(m_ntIcon.szInfoTitle, _countof(m_ntIcon.szInfoTitle), title);
    ::Shell_NotifyIcon(NIM_MODIFY, &m_ntIcon);
    m_ntIcon.uFlags &= ~NIF_INFO;
    SetTimer(DELETE_NOTIFY_ICON_TIMER, 8000, nullptr);
}

void CTrafficMonitorDlg::UpdateNotifyIconTip()
{
    CString strTip;         //鼠标指向图标时显示的提示
#ifdef _DEBUG
    strTip = CCommon::LoadText(IDS_TRAFFICMONITOR, _T(" (Debug)"));
#else
    strTip = CCommon::LoadText(IDS_TRAFFICMONITOR);
#endif

    CString in_speed = CCommon::DataSizeToString(theApp.m_in_speed);
    CString out_speed = CCommon::DataSizeToString(theApp.m_out_speed);

    strTip += CCommon::StringFormat(_T("\r\n<%1%>: <%2%>/s"), { CCommon::LoadText(IDS_UPLOAD), out_speed });
    strTip += CCommon::StringFormat(_T("\r\n<%1%>: <%2%>/s"), { CCommon::LoadText(IDS_DOWNLOAD), in_speed });
    strTip += CCommon::StringFormat(_T("\r\nCPU: <%1%> %"), { theApp.m_cpu_usage });
    strTip += CCommon::StringFormat(_T("\r\n<%1%>: <%2%> %"), { CCommon::LoadText(IDS_MEMORY), theApp.m_memory_usage });
    if (IsTemperatureNeeded())
    {
        if (theApp.m_general_data.IsHardwareEnable(HI_GPU) && theApp.m_gpu_usage >= 0)
            strTip += CCommon::StringFormat(_T("\r\n<%1%>: <%2%> %"), { CCommon::LoadText(IDS_GPU_USAGE), theApp.m_gpu_usage });
        if (theApp.m_general_data.IsHardwareEnable(HI_CPU) && theApp.m_cpu_temperature > 0)
            strTip += CCommon::StringFormat(_T("\r\n<%1%>: <%2%> °C"), { CCommon::LoadText(IDS_CPU_TEMPERATURE), static_cast<int>(theApp.m_cpu_temperature) });
        if (theApp.m_general_data.IsHardwareEnable(HI_GPU) && theApp.m_gpu_temperature > 0)
            strTip += CCommon::StringFormat(_T("\r\n<%1%>: <%2%> °C"), { CCommon::LoadText(IDS_GPU_TEMPERATURE), static_cast<int>(theApp.m_gpu_temperature) });
        if (theApp.m_general_data.IsHardwareEnable(HI_HDD) && theApp.m_hdd_temperature > 0)
            strTip += CCommon::StringFormat(_T("\r\n<%1%>: <%2%> °C"), { CCommon::LoadText(IDS_HDD_TEMPERATURE), static_cast<int>(theApp.m_hdd_temperature) });
        if (theApp.m_general_data.IsHardwareEnable(HI_MBD) && theApp.m_main_board_temperature > 0)
            strTip += CCommon::StringFormat(_T("\r\n<%1%>: <%2%> °C"), { CCommon::LoadText(IDS_MAINBOARD_TEMPERATURE), static_cast<int>(theApp.m_main_board_temperature) });
        if (theApp.m_general_data.IsHardwareEnable(HI_HDD) && theApp.m_hdd_usage >= 0)
            strTip += CCommon::StringFormat(_T("\r\n<%1%>: <%2%> %"), { CCommon::LoadText(IDS_HDD_USAGE), theApp.m_hdd_usage });
    }

    if (strTip == m_ntIcon.szTip) return;
    CCommon::WStringCopy(m_ntIcon.szTip, _countof(m_ntIcon.szTip), strTip);
    if (!::Shell_NotifyIcon(NIM_MODIFY, &m_ntIcon)) m_icon_added = false;

}

void CTrafficMonitorDlg::SaveHistoryTraffic(bool backup)
{
    if (!m_history_traffic.Save())
    {
        if (!m_history_save_failed)
            CCommon::WriteLog(L"Could not save history_traffic.dat. Original file preserved.", theApp.m_log_path.c_str());
        m_history_save_failed = true;
        m_last_save_ticks = GetTickCount64();
        return;
    }
    m_history_save_failed = false;
    m_last_save_ticks = GetTickCount64();
    m_saved_kb = (theApp.m_today_up_traffic + theApp.m_today_down_traffic) / 1024;
    if (backup)
    {
        auto copy = m_history_traffic;
        copy.SetFilePath(theApp.m_history_traffic_path + L".bak");
        copy.Save();
    }
}

void CTrafficMonitorDlg::LoadHistoryTraffic()
{
    m_history_traffic.Load();
    CHistoryTrafficFile backup(theApp.m_history_traffic_path + L".bak");
    backup.Load();
    m_history_traffic.Merge(backup, true);
    theApp.m_today_up_traffic = m_history_traffic.GetTodayUpTraffic();
    theApp.m_today_down_traffic = m_history_traffic.GetTodayDownTraffic();
    m_saved_kb = (theApp.m_today_up_traffic + theApp.m_today_down_traffic) / 1024;
    m_last_save_ticks = GetTickCount64();
}

void CTrafficMonitorDlg::OnOptions()
{
    // The owner outlives the taskbar, even when Apply changes rendering modes.
    COptionsDlg optionsDlg(0, this);
    optionsDlg.m_tab2_dlg.m_data = theApp.m_taskbar_data;
    optionsDlg.m_tab3_dlg.m_data = theApp.m_general_data;
    if (optionsDlg.DoModal() == IDOK)
        ApplySettings(optionsDlg);
}

void CTrafficMonitorDlg::ApplySettings(COptionsDlg& optionsDlg)
{
    bool is_show_notify_icon_changed = (optionsDlg.m_tab3_dlg.m_data.show_notify_icon != theApp.m_general_data.show_notify_icon);
    bool is_connections_hide_changed = (optionsDlg.m_tab3_dlg.m_data.connections_hide.data() != theApp.m_general_data.connections_hide.data());
    bool d2d_turned_on = (theApp.m_taskbar_data.disable_d2d && !optionsDlg.m_tab2_dlg.m_data.disable_d2d);
    bool taskbar_changed = (theApp.m_taskbar_data.show_taskbar_wnd_in_secondary_display != optionsDlg.m_tab2_dlg.m_data.show_taskbar_wnd_in_secondary_display
        || theApp.m_taskbar_data.secondary_display_index != optionsDlg.m_tab2_dlg.m_data.secondary_display_index
        || theApp.m_taskbar_data.disable_d2d != optionsDlg.m_tab2_dlg.m_data.disable_d2d
        || theApp.m_taskbar_data.IsTaskbarTransparent() != optionsDlg.m_tab2_dlg.m_data.IsTaskbarTransparent()
        || theApp.m_taskbar_data.auto_set_background_color != optionsDlg.m_tab2_dlg.m_data.auto_set_background_color
        );
    theApp.m_taskbar_data = optionsDlg.m_tab2_dlg.m_data;
    theApp.m_general_data = optionsDlg.m_tab3_dlg.m_data;
    theApp.SendSettingsToPlugin();

    CGeneralSettingsDlg::CheckTaskbarDisplayItem();
    if (d2d_turned_on)
    {
        theApp.m_taskbar_data.SetTaskabrTransparent(true);
        theApp.m_taskbar_data.auto_set_background_color = false;
    }

    if (taskbar_changed || !IsTaskbarWndValid())
        OpenTaskBarWnd();
    else
    {
        m_tBarDlg->ApplySettings();
        m_tBarDlg->WidthChanged();
        m_tBarDlg->ApplyWindowTransparentColor();
    }
    if (is_show_notify_icon_changed) SyncNotifyIcon();
    if (optionsDlg.m_tab3_dlg.IsAutoRunModified())
    {
        if (!theApp.SetAutoRun(theApp.m_general_data.auto_run))
            MessageBox(CCommon::LoadText(IDS_SET_AUTO_RUN_FAILED_WARNING), NULL, MB_ICONWARNING | MB_OK);
    }

    if (optionsDlg.m_tab3_dlg.IsShowAllInterfaceModified() || is_connections_hide_changed)
        OnRefreshConnectionList();

    if (optionsDlg.m_tab3_dlg.IsMonitorTimeSpanModified())      //如果监控时间间隔改变了，则重设定时器
    {
        KillTimer(MONITOR_TIMER);
        SetTimer(MONITOR_TIMER, theApp.m_general_data.monitor_time_span, NULL);
    }
    theApp.SaveConfig();
    theApp.SaveGlobalConfig();
}

bool CTrafficMonitorDlg::IsTaskbarWndValid() const
{
    return m_tBarDlg && ::IsWindow(m_tBarDlg->GetSafeHwnd());
}

bool CTrafficMonitorDlg::IsTemperatureNeeded() const
{

    return theApp.m_taskbar_data.display_item.Contains(TDI_MEMORY_TEMP)
        || theApp.m_general_data.IsHardwareEnable(HI_CPU) || theApp.m_general_data.IsHardwareEnable(HI_GPU)
        || theApp.m_general_data.IsHardwareEnable(HI_HDD) || theApp.m_general_data.IsHardwareEnable(HI_MBD);
}

void CTrafficMonitorDlg::CheckAlerts()
{
    auto checkNotifyTip = [&](GeneralSettingData::NotifyTipSettings setting_data, int value, int& last_value, int& notify_time, LPCTSTR tip_str)
    {
        if (setting_data.enable)
        {
            if (last_value < setting_data.tip_value && value >= setting_data.tip_value && (m_timer_cnt - notify_time > static_cast<unsigned int>(theApp.m_notify_interval)))
            {
                ShowNotifyTip(CCommon::LoadText(L"TrafficMonitor ", IDS_NOTIFY, nullptr), tip_str);
                notify_time = m_timer_cnt;
            }
            last_value = value;
        }
    };

    CString info;
    info.Format(CCommon::LoadText(IDS_MEMORY_UDAGE_EXCEED, _T(" %d%%!")), theApp.m_memory_usage);
    static int last_memory_usage;
    static int memory_usage_notify_time{ -theApp.m_notify_interval };       //记录上次弹出提示时的时间
    checkNotifyTip(theApp.m_general_data.memory_usage_tip, theApp.m_memory_usage, last_memory_usage, memory_usage_notify_time, info.GetString());

    info.Format(CCommon::LoadText(IDS_CPU_TEMPERATURE_EXCEED, _T(" %d°C!")), static_cast<int>(theApp.m_cpu_temperature));
    static int last_cpu_temp;
    static int cpu_temp_notify_time{ -theApp.m_notify_interval };       //记录上次弹出提示时的时间
    checkNotifyTip(theApp.m_general_data.cpu_temp_tip, static_cast<int>(theApp.m_cpu_temperature), last_cpu_temp, cpu_temp_notify_time, info.GetString());

    info.Format(CCommon::LoadText(IDS_GPU_TEMPERATURE_EXCEED, _T(" %d°C!")), static_cast<int>(theApp.m_gpu_temperature));
    static int last_gpu_temp;
    static int gpu_temp_notify_time{ -theApp.m_notify_interval };       //记录上次弹出提示时的时间
    checkNotifyTip(theApp.m_general_data.gpu_temp_tip, static_cast<int>(theApp.m_gpu_temperature), last_gpu_temp, gpu_temp_notify_time, info.GetString());

    info.Format(CCommon::LoadText(IDS_HDD_TEMPERATURE_EXCEED, _T(" %d°C!")), static_cast<int>(theApp.m_hdd_temperature));
    static int last_hdd_temp;
    static int hdd_temp_notify_time{ -theApp.m_notify_interval };       //记录上次弹出提示时的时间
    checkNotifyTip(theApp.m_general_data.hdd_temp_tip, static_cast<int>(theApp.m_hdd_temperature), last_hdd_temp, hdd_temp_notify_time, info.GetString());

    info.Format(CCommon::LoadText(IDS_MBD_TEMPERATURE_EXCEED, _T(" %d°C!")), static_cast<int>(theApp.m_main_board_temperature));
    static int last_main_board_temp;
    static int main_board_temp_notify_time{ -theApp.m_notify_interval };        //记录上次弹出提示时的时间
    checkNotifyTip(theApp.m_general_data.mainboard_temp_tip, static_cast<int>(theApp.m_main_board_temperature), last_main_board_temp, main_board_temp_notify_time, info.GetString());

    if (theApp.m_general_data.traffic_tip_enable)
    {
        static __int64 last_today_traffic;
        __int64 traffic_tip_value;
        if (theApp.m_general_data.traffic_tip_unit == 0)
            traffic_tip_value = static_cast<__int64>(theApp.m_general_data.traffic_tip_value) * 1024 * 1024;
        else
            traffic_tip_value = static_cast<__int64>(theApp.m_general_data.traffic_tip_value) * 1024 * 1024 * 1024;

        __int64 today_traffic = theApp.m_today_up_traffic + theApp.m_today_down_traffic;
        if (last_today_traffic < traffic_tip_value && today_traffic >= traffic_tip_value)
        {
            CString info = CCommon::LoadText(IDS_TODAY_TRAFFIC_EXCEED, CCommon::DataSizeToString(today_traffic));
            ShowNotifyTip(CCommon::LoadText(L"TrafficMonitor ", IDS_NOTIFY, nullptr), info.GetString());
        }
        last_today_traffic = today_traffic;
    }

}

void CTrafficMonitorDlg::UpdateTheme()
{
    const bool wasTransparent = theApp.m_taskbar_data.IsTaskbarTransparent();
    CWindowsSettingHelper::CheckWindows10LightTheme();
    const bool light = CWindowsSettingHelper::IsWindows10LightTheme();
    auto& data = theApp.m_taskbar_data;
    if (theApp.m_last_light_mode != light)
    {
        theApp.m_last_light_mode = light;
        if (data.auto_adapt_light_theme)
            theApp.m_taskbar_default_style.ApplyDefaultStyle(light ? data.light_default_style : data.dark_default_style, data);
        else
            data.SetTaskabrTransparent(wasTransparent);
        if (IsTaskbarWndValid()) m_tBarDlg->ApplyWindowTransparentColor();
        if (theApp.m_cfg_data.m_notify_icon_auto_adapt)
        {
            theApp.AutoSelectNotifyIcon();
            m_ntIcon.hIcon = theApp.m_notify_icons[theApp.m_cfg_data.m_notify_icon_selected];
            if (m_icon_added) ::Shell_NotifyIcon(NIM_MODIFY, &m_ntIcon);
        }
        theApp.SaveConfig();
    }
    if (!data.auto_set_background_color || !data.disable_d2d || !data.transparent_color || !IsTaskbarWndValid()) return;

    // Sample the taskbar on its own monitor. Never sample the desktop while auto-hidden.
    const HWND window = m_tBarDlg->GetSafeHwnd();
    HMONITOR monitor = ::MonitorFromWindow(window, MONITOR_DEFAULTTONULL);
    MONITORINFO info{sizeof(MONITORINFO)};
    CRect rect;
    if (!monitor || !::GetMonitorInfo(monitor, &info) || !::GetWindowRect(window, &rect) ||
        CCommon::IsForegroundFullscreen(monitor)) return;
    CPoint point(rect.left - 1, rect.CenterPoint().y);
    if (data.tbar_wnd_on_left && m_tBarDlg->IsTasksbarOnTopOrBottom()) point.x = rect.right;
    if (!::PtInRect(&info.rcMonitor, point)) return;
    CWindowDC screen(nullptr);
    const COLORREF color = screen.GetPixel(point);
    if (color != CLR_INVALID && color != 0 && !CCommon::IsColorSimilar(color, data.back_color))
    {
        const bool transparent = data.IsTaskbarTransparent();
        data.SetTaskabrTransparent(transparent, color);
        if (transparent) m_tBarDlg->ApplyWindowTransparentColor();
    }
}

void CTrafficMonitorDlg::OnTimer(UINT_PTR timer)
{
    if (m_closing) return;
    switch (timer)
    {
    case MONITOR_TIMER:
        OnMonitorInfoUpdated(0, 0); // A full message queue must not stall sampling.
        m_worker.Request(theApp.m_general_data);
        break;
    case MAIN_TIMER:
        ++m_timer_cnt;
        if (!theApp.m_win_version.IsWine() && m_timer_cnt % 10 == 1 && theApp.IsForceShowNotifyIcon())
            OpenTaskBarWnd();
        CheckAlerts();
        UpdateTheme();
        SyncNotifyIcon();
        if (m_icon_added) UpdateNotifyIconTip();
        break;
    case TASKBAR_TIMER:
        ++m_taskbar_timer_cnt;
        if (IsTaskbarWndValid())
        {
            if (m_taskbar_timer_cnt % 10 == 0 && theApp.m_win_version.IsWindows8Point1OrLater())
            {
                CTaskBarDlg::CheckWindowMonitorDPIAndHandle(*m_tBarDlg, [this](UINT dpi, UINT) {
                    m_tBarDlg->SetDPI(dpi);
                    m_tBarDlg->SetTextFont();
                    m_tBarDlg->CalculateWindowSize();
                });
            }
            m_tBarDlg->AdjustWindowPos();
            // An auto-hidden taskbar can sit entirely outside the display. Keep chart
            // history advancing when graphs are enabled, skip off-screen animation otherwise.
            if (theApp.m_taskbar_data.cm_graph_type ||
                ::MonitorFromWindow(m_tBarDlg->GetSafeHwnd(), MONITOR_DEFAULTTONULL))
                m_tBarDlg->Invalidate(FALSE);
        }
        break;
    case RESTART_TASKBAR_TIMER:
        KillTimer(timer);
        OpenTaskBarWnd();
        break;
    case INIT_CONNECT_TIMER:
        KillTimer(timer);
        OnRefreshConnectionList();
        break;
    case DELETE_NOTIFY_ICON_TIMER:
        KillTimer(timer);
        m_balloon = false;
        SyncNotifyIcon();
        break;
    default:
        CDialog::OnTimer(timer);
    }
}

void CTrafficMonitorDlg::OnNetworkInfo()
{
    if (m_connections.empty())
    {
        MessageBox(CCommon::LoadText(IDS_NO_CONNECTION));
        return;
    }
    CNetworkInfoDlg dlg(m_connections, m_connection_selected, this);
    dlg.m_start_time = m_start_time;
    dlg.DoModal();
}

void CTrafficMonitorDlg::OnClose()
{
    if (m_closing) return;
    m_closing = true;
    theApp.SaveConfig();
    theApp.SaveGlobalConfig();
    SaveHistoryTraffic(true);
    m_worker.Stop();
    OnMonitorInfoUpdated(0, 0);
    CloseTaskBarWnd();
    for (const auto& item : CBaseDialog::AllUniqueHandels())
        if (::IsWindow(item.second))
            ::SendMessage(item.second, WM_COMMAND, IDCANCEL, 0);
    EndDialog(0);
}

BOOL CTrafficMonitorDlg::OnCommand(WPARAM wParam, LPARAM lParam)
{
    const UINT id = LOWORD(wParam);
    if (id == ID_APP_EXIT)
    {
        PostMessage(WM_CLOSE);
        return TRUE;
    }
    auto& cfg = theApp.m_cfg_data;
    if (id == ID_SELECT_ALL_CONNECTION || id == ID_SELETE_CONNECTION)
    {
        cfg.m_select_all = id == ID_SELECT_ALL_CONNECTION;
        cfg.m_auto_select = !cfg.m_select_all;
        if (cfg.m_auto_select) AutoSelect();
    }
    else if (id > ID_SELECT_ALL_CONNECTION && id <= ID_SELETE_CONNECTION_MAX &&
             id - ID_SELECT_ALL_CONNECTION <= m_connections.size())
    {
        m_connection_selected = id - ID_SELECT_ALL_CONNECTION - 1;
        cfg.m_connection_name = m_connections[m_connection_selected].description;
        cfg.m_auto_select = cfg.m_select_all = false;
    }
    else
        return CDialog::OnCommand(wParam, lParam);
    theApp.SaveConfig();
    return TRUE;
}

void CTrafficMonitorDlg::OnInitMenu(CMenu* pMenu)
{
    CDialog::OnInitMenu(pMenu);
    SetConnectionMenuState(theApp.m_main_menu.GetSubMenu(0)->GetSubMenu(0));
    pMenu->EnableMenuItem(ID_SELECT_ALL_CONNECTION, MF_BYCOMMAND | (theApp.m_general_data.show_all_interface ? MF_GRAYED : MF_ENABLED));

    pMenu->EnableMenuItem(ID_CHECK_UPDATE, MF_BYCOMMAND | (theApp.IsCheckingForUpdate() ? MF_GRAYED : MF_ENABLED));

}

LRESULT CTrafficMonitorDlg::OnNotifyIcon(WPARAM, LPARAM message)
{
    if (message != WM_LBUTTONDOWN && message != WM_RBUTTONUP && message != WM_LBUTTONDBLCLK)
        return 0;
    for (const auto& item : CBaseDialog::AllUniqueHandels())
        if (::IsWindow(item.second))
        {
            ::SetForegroundWindow(item.second);
            return 0;
        }
    if (message == WM_RBUTTONUP)
    {
        CPoint point;
        ::GetCursorPos(&point);
        SetForegroundWindow();
        auto menu = theApp.m_main_menu.GetSubMenu(0);
        menu->SetDefaultItem(ID_OPTIONS);
        menu->TrackPopupMenu(TPM_LEFTALIGN | TPM_RIGHTBUTTON, point.x, point.y, this);
        PostMessage(WM_NULL);
    }
    else if (message == WM_LBUTTONDBLCLK)
        PostMessage(WM_COMMAND, ID_OPTIONS);
    return 0;
}

void CTrafficMonitorDlg::OnDestroy()
{
    m_worker.Stop();
    CloseTaskBarWnd();
    if (m_icon_added) ::Shell_NotifyIcon(NIM_DELETE, &m_ntIcon);
    for (auto& icon : theApp.m_notify_icons)
    {
        if (icon) ::DestroyIcon(icon);
        icon = nullptr;
    }
    CDialog::OnDestroy();
}

void CTrafficMonitorDlg::OnShowCpuMemory2()
{
    if (IsTaskbarWndValid())
    {
        bool show_cpu_memory = (theApp.m_taskbar_data.display_item.Contains(TDI_CPU) || theApp.m_taskbar_data.display_item.Contains(TDI_MEMORY));
        if (show_cpu_memory)
        {
            theApp.m_taskbar_data.display_item.Remove(TDI_CPU);
            theApp.m_taskbar_data.display_item.Remove(TDI_MEMORY);
        }
        else
        {
            theApp.m_taskbar_data.display_item.Add(TDI_CPU);
            theApp.m_taskbar_data.display_item.Add(TDI_MEMORY);
        }
        CGeneralSettingsDlg::CheckTaskbarDisplayItem();
        m_tBarDlg->WidthChanged();
        theApp.SaveConfig();
    }
}

void CTrafficMonitorDlg::OnAppAbout()
{
    CAboutDlg aDlg;
    aDlg.DoModal();
}

LRESULT CTrafficMonitorDlg::OnTaskBarCreated(WPARAM, LPARAM)
{
    m_icon_added = false;
    SyncNotifyIcon();
    SetTimer(RESTART_TASKBAR_TIMER, 500, nullptr);
    return 0;
}

void CTrafficMonitorDlg::OnTrafficHistory()
{
    auto snapshot = m_history_traffic.GetTraffics();
    CHistoryTrafficDlg historyDlg(snapshot);
    historyDlg.DoModal();
}

void CTrafficMonitorDlg::OnChangeNotifyIcon()
{
    CIconSelectDlg dlg(theApp.m_cfg_data.m_notify_icon_selected);
    dlg.SetAutoAdaptNotifyIcon(theApp.m_cfg_data.m_notify_icon_auto_adapt);
    if (dlg.DoModal() == IDOK)
    {
        theApp.m_cfg_data.m_notify_icon_selected = dlg.GetIconSelected();
        theApp.m_cfg_data.m_notify_icon_auto_adapt = dlg.AutoAdaptNotifyIcon();
        if (theApp.m_cfg_data.m_notify_icon_auto_adapt)
            theApp.AutoSelectNotifyIcon();
        m_ntIcon.hIcon = theApp.m_notify_icons[theApp.m_cfg_data.m_notify_icon_selected];

        if (m_icon_added) ::Shell_NotifyIcon(NIM_MODIFY, &m_ntIcon);
        theApp.SaveConfig();
    }
}

void CTrafficMonitorDlg::OnCheckUpdate()
{
    theApp.CheckUpdateInThread(true);
}

LRESULT CTrafficMonitorDlg::OnTaskbarMenuPopedUp(WPARAM wParam, LPARAM lParam)
{
    SetConnectionMenuState(theApp.m_taskbar_menu.GetSubMenu(0)->GetSubMenu(0));
    SetConnectionMenuState(theApp.m_taskbar_menu_plugin.GetSubMenu(0)->GetSubMenu(0));
    return 0;
}

BOOL CTrafficMonitorDlg::OnQueryEndSession()
{
    if (!CDialog::OnQueryEndSession())
        return FALSE;

    theApp.SaveConfig();
    theApp.SaveGlobalConfig();

    SaveHistoryTraffic(true);
    return TRUE;
}

LRESULT CTrafficMonitorDlg::OnMonitorInfoUpdated(WPARAM, LPARAM)
{
    MonitorWorker::Sample sample;
    if (!m_worker.Take(sample)) return 0;
    UpdateTraffic(sample.interfaces.get(), sample.ticks);
    if (m_closing)
    {
        SaveHistoryTraffic(true);
        return 0;
    }
    if (!sample.error.empty() && sample.error != m_last_sample_error)
        CCommon::WriteLog(sample.error.c_str(), theApp.m_log_path.c_str());
    m_last_sample_error = std::move(sample.error);
    m_get_disk_usage_by_pdh = sample.disk_by_pdh;
    theApp.m_cpu_usage = sample.cpu_usage;
    theApp.m_gpu_usage = sample.gpu_usage;
    theApp.m_hdd_usage = sample.hdd_usage;
    theApp.m_memory_usage = sample.memory_usage;
    theApp.m_used_memory = sample.used_memory;
    theApp.m_total_memory = sample.total_memory;
    theApp.m_cpu_freq = sample.cpu_freq;
    theApp.m_dimms = sample.dimms;
    theApp.m_cpu_temperature = sample.cpu_temperature;
    theApp.m_gpu_temperature = sample.gpu_temperature;
    theApp.m_hdd_temperature = sample.hdd_temperature;
    theApp.m_main_board_temperature = sample.main_board_temperature;

    // Keep plug-in callbacks on the window thread with a coherent view of this sample.
    ITMPlugin::MonitorInfo info{};
    info.up_speed = theApp.m_out_speed;
    info.down_speed = theApp.m_in_speed;
    info.cpu_usage = theApp.m_cpu_usage;
    info.memory_usage = theApp.m_memory_usage;
    info.gpu_usage = theApp.m_gpu_usage;
    info.hdd_usage = theApp.m_hdd_usage;
    info.cpu_temperature = static_cast<int>(theApp.m_cpu_temperature);
    info.gpu_temperature = static_cast<int>(theApp.m_gpu_temperature);
    info.hdd_temperature = static_cast<int>(theApp.m_hdd_temperature);
    info.main_board_temperature = static_cast<int>(theApp.m_main_board_temperature);
    info.cpu_freq = static_cast<int>(theApp.m_cpu_freq);
    for (const auto& entry : theApp.m_plugins.GetPlugins())
    {
        if (!entry.plugin) continue;
        entry.plugin->DataRequired();
        entry.plugin->OnMonitorInfo(info);
    }
    if (IsTaskbarWndValid()) m_tBarDlg->UpdateToolTips();
    return 0;
}

LRESULT CTrafficMonitorDlg::OnDisplaychange(WPARAM, LPARAM)
{
    SetTimer(RESTART_TASKBAR_TIMER, 500, nullptr);
    return 0;
}

void CTrafficMonitorDlg::OnPluginManage()
{
    CPluginManagerDlg dlg;
    dlg.DoModal();
}

LRESULT CTrafficMonitorDlg::OnReopenTaksbarWnd(WPARAM wParam, LPARAM lParam)
{
    OpenTaskBarWnd();
    return 0;
}

void CTrafficMonitorDlg::OnOpenTaskManager()
{
    ShellExecuteW(NULL, _T("open"), (theApp.m_system_dir + L"\\Taskmgr.exe").c_str(), NULL, NULL, SW_NORMAL);       //打开任务管理器
}

LRESULT CTrafficMonitorDlg::OnSettingsApplied(WPARAM wParam, LPARAM lParam)
{
    COptionsDlg* pOptionsDlg = (COptionsDlg*)wParam;
    if (pOptionsDlg != nullptr)
    {
        ApplySettings(*pOptionsDlg);
    }
    return 0;
}

void CTrafficMonitorDlg::OnDisplaySettings()
{
    CSetItemOrderDlg dlg;
    dlg.SetItemOrder(theApp.m_taskbar_data.item_order.GetItemOrderConst());
    dlg.SetDisplayItem(theApp.m_taskbar_data.display_item);
    dlg.SetPluginDisplayItem(theApp.m_taskbar_data.plugin_display_item);
    if (dlg.DoModal() == IDOK)
    {
        theApp.m_taskbar_data.item_order.SetOrder(dlg.GetItemOrder());
        theApp.m_taskbar_data.display_item = dlg.GetDisplayItem();
        theApp.m_taskbar_data.plugin_display_item = dlg.GetPluginDisplayItem();
        theApp.SaveConfig();
        if (IsTaskbarWndValid())
            m_tBarDlg->WidthChanged();
    }
}

void CTrafficMonitorDlg::OnPluginOptionsTaksbar()
{
    if (IsTaskbarWndValid() && m_tBarDlg->GetClickedItem().IsPlugin())
    {
        ITMPlugin* plugin = theApp.m_plugins.GetPluginByItem(m_tBarDlg->GetClickedItem().PluginItem());
        if (plugin != nullptr)
        {
            auto rtn = plugin->ShowOptionsDialog(GetSafeHwnd());
            if (rtn == ITMPlugin::OR_OPTION_CHANGED && IsTaskbarWndValid())    //选项设置有更改，重新打开任务栏窗口
            {
                m_tBarDlg->WidthChanged();
            }
            if (rtn == ITMPlugin::OR_OPTION_NOT_PROVIDED)
                MessageBox(CCommon::LoadText(IDS_PLUGIN_NO_OPTIONS_INFO), nullptr, MB_ICONINFORMATION | MB_OK);
        }
    }
}

void CTrafficMonitorDlg::OnPluginDetailTaksbar()
{
    if (IsTaskbarWndValid() && m_tBarDlg->GetClickedItem().IsPlugin())
    {
        ITMPlugin* plugin = theApp.m_plugins.GetPluginByItem(m_tBarDlg->GetClickedItem().PluginItem());
        if (plugin != nullptr)
        {
            int index = theApp.m_plugins.GetPluginIndex(plugin);
            CPluginInfoDlg dlg(index);
            dlg.DoModal();
        }
    }
}

UINT CTrafficMonitorDlg::OnPowerBroadcast(UINT event, LPARAM data)
{
    if (event == PBT_APMRESUMESUSPEND || event == PBT_APMRESUMEAUTOMATIC)
        SetTimer(INIT_CONNECT_TIMER, 2000, nullptr);
    return CDialog::OnPowerBroadcast(event, data);
}

void CTrafficMonitorDlg::OnColorizationColorChanged(DWORD dwColorizationColor, BOOL bOpacity)
{

    static DWORD last_color;
    if (last_color != dwColorizationColor)
    {
        last_color = dwColorizationColor;
        BYTE red = (dwColorizationColor >> 16) & 0xFF;
        BYTE green = (dwColorizationColor >> 8) & 0xFF;
        BYTE blue = dwColorizationColor & 0xFF;
        COLORREF theme_color = RGB(red, green, blue);
        theApp.SetThemeColor(theme_color);
    }
    CDialog::OnColorizationColorChanged(dwColorizationColor, bOpacity);
}
