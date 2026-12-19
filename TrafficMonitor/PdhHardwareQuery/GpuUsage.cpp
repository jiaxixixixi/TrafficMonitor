#include "stdafx.h"
#include "GpuUsage.h"
#include <string_view>

///////////////////////////////////////////////////////////////////////////////////////////
// CPdhGPUUsage 实现
///////////////////////////////////////////////////////////////////////////////////////////
CPdhGPUUsage::CPdhGPUUsage()
: CPdhQuery(_T("\\GPU Engine(*)\\Utilization Percentage"))
{
}

CPdhGPUUsage::~CPdhGPUUsage()
{
}

bool CPdhGPUUsage::GetGpuUsage(double& usage)
{
    if (isInitialized)
    {
        auto& valueItems = m_values;
        if (QueryValues(valueItems))
        {
            if (!valueItems.empty())
            {
                //获取所有类型的利用率
                // Drop only the process prefix. Preserve adapter, physical GPU and engine number.
                std::map<std::wstring_view, double> gpu_usage_map;
                for (const auto& item : valueItems) {
                    std::wstring_view key(item.name);
                    auto pos = key.find(L"luid_");
                    if (pos != std::wstring_view::npos) key.remove_prefix(pos);
                    gpu_usage_map[key] += item.value;
                }
                //查找所有类型中最大的值作为总利用率（同Windows任务管理器的处理）
                double max_value = 0;
                for (const auto& item : gpu_usage_map)
                {
                    if (item.second > max_value)
                        max_value = item.second;
                }

                usage = std::clamp(max_value, 0.0, 100.0);
                return true;
            }
        }
    }

    return false;
}
