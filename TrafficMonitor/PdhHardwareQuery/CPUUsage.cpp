#include "stdafx.h"
#include "CPUUsage.h"
#include "Common.h"
#include "TrafficMonitor.h"
#include <powerbase.h>
#include <sysinfoapi.h>


///////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////
CPdhCPUUsage::CPdhCPUUsage()
    : CPdhQuery(theApp.m_win_version.GetMajorVersion() >= 10 ? _T("\\Processor Information(_Total)\\% Processor Utility") : _T("\\Processor Information(_Total)\\% Processor Time"))
{
}

bool CPdhCPUUsage::GetCPUUsage(double& cpu_usage)
{
    double value{};
    if (QueryValue(value))
    {
        cpu_usage = std::clamp(value, 0.0, 100.0);
        return true;
    }
    return false;
}

///////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////
CCPUUsage::CCPUUsage()
{
}

double CCPUUsage::GetCpuUsage(bool use_cpu_time)
{
    const int source = use_cpu_time ? 1 : 0;
    const bool changed = previousSource != source;
    previousSource = source;
    if (changed) baseline = false;
    double value{};
    if (!use_cpu_time && m_pdh_cup_usage_query.GetCPUUsage(value)) {
        baseline = false;
        return changed ? -1.0 : value;
    }
    return GetCpuUsageByGetSystemTimes();
}

double CCPUUsage::GetCpuUsageByGetSystemTimes()
{
    double cpu_usage{};
    FILETIME idleTime;
    FILETIME kernelTime;
    FILETIME userTime;
    if (!GetSystemTimes(&idleTime, &kernelTime, &userTime)) {
        baseline = false;
        return -1;
    }
    if (!baseline) {
        m_preidleTime = idleTime;
        m_prekernelTime = kernelTime;
        m_preuserTime = userTime;
        baseline = true;
        return -1;
    }

    __int64 idle = CCommon::CompareFileTime2(m_preidleTime, idleTime);
    __int64 kernel = CCommon::CompareFileTime2(m_prekernelTime, kernelTime);
    __int64 user = CCommon::CompareFileTime2(m_preuserTime, userTime);

    if (kernel + user == 0)
    {
        cpu_usage = 0;
    }
    else
    {
        //（总的时间-空闲时间）/总的时间=占用cpu的时间就是使用率
        cpu_usage = std::clamp(std::abs((kernel + user - idle) * 100.0 / (kernel + user)), 0.0, 100.0);
    }
    m_preidleTime = idleTime;
    m_prekernelTime = kernelTime;
    m_preuserTime = userTime;

    return cpu_usage;
}
