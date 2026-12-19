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
                size_t used = 0;
                double max_value = 0;
                for (const auto& item : valueItems) {
                    std::wstring_view key(item.name);
                    const auto pos = key.find(L"luid_");
                    if (pos != std::wstring_view::npos) key.remove_prefix(pos);
                    size_t i = 0;
                    while (i < used && std::wstring_view(engines[i].key) != key) ++i;
                    if (i == used) {
                        if (used == engines.size()) engines.emplace_back();
                        engines[i].key.assign(key.data(), key.size());
                        engines[i].usage = 0;
                        ++used;
                    }
                    engines[i].usage += item.value;
                    max_value = (std::max)(max_value, engines[i].usage);
                }

                usage = std::clamp(max_value, 0.0, 100.0);
                return true;
            }
        }
    }

    return false;
}
