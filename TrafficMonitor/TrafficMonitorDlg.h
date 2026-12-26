
// TrafficMonitorDlg.h : 头文件
//

#pragma once
#pragma comment (lib, "iphlpapi.lib")

#include "NetworkInfoDlg.h"
#include "afxwin.h"
#include "StaticEx.h"
#include "Common.h"
#include "TaskBarDlg.h"
#include <mutex>
#include <memory>
#include "CommonData.h"
#include "OptionsDlg.h"
#include "DrawCommon.h"
#include "IniHelper.h"
#include "LinkStatic.h"
#include "AdapterCommon.h"
#include "AboutDlg.h"
#include "PdhHardwareQuery/CPUUsage.h"
#include "PdhHardwareQuery/CpuFreq.h"
#include "PdhHardwareQuery/GpuUsage.h"
#include "PdhHardwareQuery/DiskUsage.h"

// Hidden controller for acquisition, taskbar integration, and application messages.
class CTrafficMonitorDlg : public CDialog
{
    // 构造
public:
    CTrafficMonitorDlg(CWnd* pParent = NULL);   // 标准构造函数
    ~CTrafficMonitorDlg();
    CTaskBarDlg* GetTaskbarWindow() const;

    static CTrafficMonitorDlg* Instance();

    // 对话框数据
#ifdef AFX_DESIGN_TIME
    enum { IDD = IDD_MONITOR_CONTROLLER };
#endif


    CPdhDiskUsage& GetPdhDiskUsageHelper() { return m_disk_usage_helper; }

protected:


// 实现
protected:
    NOTIFYICONDATA m_ntIcon{};
    bool m_icon_added{};
    void OnSettingChange(UINT flags, LPCTSTR section);
    bool m_theme_dirty{true};
    bool m_closing{};
    ULONGLONG m_shutdown_start{};
    void ScheduleTaskbarTimer();
    CTaskBarDlg* m_tBarDlg{};     //任务栏窗口的指针

    vector<NetWorkConection> m_connections; //保存获取到的要显示到“选择网卡”菜单项中的所有网络连接
    MIB_IFTABLE* m_pIfTable{};
    int m_connection_selected{ 0 }; //要显示流量的连接的序号
    struct NetCounters { ULONGLONG id, incoming, outgoing; };
    std::mutex m_network_lock;
    vector<DWORD> m_selected_interfaces;
    vector<ULONGLONG> m_known_interfaces, m_current_interfaces;
    std::shared_ptr<const GeneralSettingData> m_sampling_settings;
    struct Sample {
        ULONGLONG received{}, sent{};
        DWORD switchTo{};
        unsigned generation{};
        int m_cpu_usage{ -1 };
        int m_memory_usage{ -1 };
        double m_cpu_usage_precise{ -1 };
        double m_memory_usage_precise{ -1 };
        double m_gpu_usage_precise{ -1 };
        double m_hdd_usage_precise{ -1 };
        int m_used_memory{};
        int m_total_memory{};
        float m_cpu_temperature{ -1 };
        float m_cpu_freq{ -1 };
        float m_gpu_temperature{ -1 };
        float m_hdd_temperature{ -1 };
        float m_main_board_temperature{ -1 };
        int m_gpu_usage{ -1 };
        int m_hdd_usage{ -1 };
    } m_latest;
    unsigned m_pending_flags{};
    bool m_update_posted{};
    vector<NetCounters> m_last_network, m_next_network;
    ULONGLONG m_network_tick{}, m_last_topology_check{};
    unsigned m_selection_generation{}, m_challenge_count{};
    DWORD m_auto_challenger{}, m_active_index{};
    bool m_auto_network{};
    void PublishSelection();

    CCPUUsage m_cpu_usage_helper;
    CPdhCpuFreq m_cpu_freq_helper;
    CPdhGPUUsage m_gpu_usage_helper;
    CPdhDiskUsage m_disk_usage_helper;


    bool m_first_start{ true };     //初始时为true，在定时器第一次启动后置为flase

    int m_restart_cnt{ -1 };    //重新初始化次数
    unsigned int m_timer_cnt{};     //定时器触发次数（自程序启动以来的秒数）
    unsigned int m_taskbar_timer_cnt{0}; //适用于TaskBarDlg的定时器触发次数（自程序启动以来的秒数）
    ULONGLONG m_last_taskbar_refresh{};
    int m_insert_to_taskbar_cnt{};  //用来统计尝试嵌入任务栏的次数
    int m_cannot_insert_to_task_bar_warning{ true };   //指示是否会在无法嵌入任务栏时弹出提示框

    static unsigned int m_WM_TASKBARCREATED;    //任务栏重启消息


    SYSTEMTIME m_start_time;    //程序启动时的时间



    HDC m_desktop_dc;

    string m_connection_name_preferd{ theApp.m_cfg_data.m_connection_name };          //保存用户手动选择的网络连接名称

    void DoMonitorAcquisition();    //获取一次监控信息
    static UINT MonitorThreadCallback(LPVOID dwUser);   //获取监控信息的线程函数
    CEvent m_monitor_sample_requested; // Auto-reset. Consecutive ticks coalesce while sampling.
    CEvent m_monitor_stop_requested{ FALSE, TRUE };
    CEvent m_monitor_thread_exited;
    bool m_monitor_thread_started{ false };
public:
    void ExitMonitorThread();       //停止监控线程

protected:
public:
protected:

    void AutoSelect();
    //void UpdateConnections();
    //自动选择连接
    void IniConnection();   //初始化连接

    MIB_IFROW GetConnectIfTable(int connection_index);    //获取当前选择的网络连接的MIB_IFROW对象。connection_index为m_connections中的索引
    NetWorkConection GetConnection(int connection_index); //获取当前选择的网络连接的NetWorkConection对象。connection_index为m_connections中的索引

    void IniConnectionMenu(CMenu* pMenu);   //初始化“选择网络连接”菜单
    void IniTaskBarConnectionMenu();        //初始化任务栏窗口的“选择网络连接”菜单
    void SetConnectionMenuState(CMenu* pMenu);      //设置“选择网络连接”菜单中选中的项目

    void CloseTaskBarWnd(); //关闭任务栏窗口
    void OpenTaskBarWnd();  //打开任务栏窗口

    void AddNotifyIcon();       //添加通知区图标
    void DeleteNotifyIcon();
public:
    void ShowNotifyTip(const wchar_t* title, const wchar_t* message);       //显示通知区提示
protected:
    void UpdateNotifyIconTip();     //更新通知区图标的鼠标提示


    void _OnOptions(int tab, CWnd* pParent);   //打开“选项”对话框的处理，tab：打开时切换的标签

    void ApplySettings(COptionsDlg& optionsDlg);
public:
    bool IsTaskbarWndValid() const;
    bool IsTemperatureNeeded() const;       //判断是否需要显示温度信息

protected:
    // 生成的消息映射函数
    virtual BOOL OnInitDialog();
    DECLARE_MESSAGE_MAP()
public:
    afx_msg void OnTimer(UINT_PTR nIDEvent);
    afx_msg void OnNetworkInfo();
    afx_msg void OnClose();
    virtual BOOL OnCommand(WPARAM wParam, LPARAM lParam);
protected:
    afx_msg LRESULT OnNotifyIcon(WPARAM wParam, LPARAM lParam);
public:
    afx_msg void OnShowNotifyIcon();
    afx_msg void OnDestroy();
    afx_msg void OnShowTaskBarWnd();
    afx_msg void OnAppAbout();
    afx_msg void OnShowCpuMemory2();
    afx_msg LRESULT OnTaskBarCreated(WPARAM wParam, LPARAM lParam);
    afx_msg void OnOptions();
    afx_msg void OnCheckUpdate();
protected:
    afx_msg LRESULT OnTaskbarMenuPopedUp(WPARAM wParam, LPARAM lParam);
public:
    afx_msg BOOL OnQueryEndSession();
protected:
    afx_msg LRESULT OnTaskbarWndClosed(WPARAM wParam, LPARAM lParam);
    afx_msg LRESULT OnMonitorInfoUpdated(WPARAM wParam, LPARAM lParam);
    afx_msg LRESULT OnDisplaychange(WPARAM wParam, LPARAM lParam);
    afx_msg LRESULT OnReopenTaksbarWnd(WPARAM wParam, LPARAM lParam);
public:
    afx_msg void OnPluginManage();
    afx_msg void OnOpenTaskManager();
protected:
    afx_msg LRESULT OnSettingsApplied(WPARAM wParam, LPARAM lParam);
public:
    afx_msg void OnDisplaySettings();
    afx_msg void OnRefreshConnectionList();
    afx_msg void OnPluginOptionsTaksbar();
    afx_msg void OnPluginDetailTaksbar();
    afx_msg UINT OnPowerBroadcast(UINT nPowerEvent, LPARAM nEventData);
    afx_msg void OnColorizationColorChanged(DWORD dwColorizationColor, BOOL bOpacity);
};
