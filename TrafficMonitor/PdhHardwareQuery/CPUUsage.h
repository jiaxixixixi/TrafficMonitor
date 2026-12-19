#pragma once
#include <Pdh.h>
#include <PdhMsg.h>
#include "PdhQuery.h"

class CPdhCPUUsage : public CPdhQuery
{
public:
    CPdhCPUUsage();

    ~CPdhCPUUsage()
    {
    }

    bool GetCPUUsage(double& cpu_usage);

};

//////////////////////////////////////////////////////////////////////////////////
class CCPUUsage
{
public:
    CCPUUsage();

    ~CCPUUsage()
    {}

    double GetCpuUsage(bool use_cpu_time);

private:
    double GetCpuUsageByGetSystemTimes();

private:

    bool baseline{};
    int previousSource{-1};
    FILETIME m_preidleTime{};
    FILETIME m_prekernelTime{};
    FILETIME m_preuserTime{};

    CPdhCPUUsage m_pdh_cup_usage_query;
};
