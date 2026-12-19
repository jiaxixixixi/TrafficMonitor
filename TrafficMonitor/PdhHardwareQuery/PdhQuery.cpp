#include "stdafx.h"
#include "PdhQuery.h"
#include <limits>

CPdhQuery::CPdhQuery(LPCTSTR _fullCounterPath)
    : fullCounterPath(_fullCounterPath)
{
    Initialize();
}

CPdhQuery::~CPdhQuery()
{
    //关闭查询
    if (query) PdhCloseQuery(query);
}

bool CPdhQuery::Initialize()
{
    if (isInitialized)
        return true;

    PDH_STATUS status;
    //打开查询
    status = PdhOpenQuery(NULL, NULL, &query);
    if (status != ERROR_SUCCESS)
        return false;

    //添加计数器
    status = PdhAddCounter(query, fullCounterPath.GetString(), NULL, &counter);
    //先调用PdhAddCounter，如果失败使用PdhAddEnglishCounter再试一次
    if (status != ERROR_SUCCESS)
    {
        status = PdhAddEnglishCounter(query, fullCounterPath.GetString(), NULL, &counter);
        if (status != ERROR_SUCCESS)
        {
            PdhCloseQuery(query);
            query = nullptr;
            return false;
        }
    }

    //初始化计数器
    PdhCollectQueryData(query);
    isInitialized = true;
    return true;
}

bool CPdhQuery::QueryValue(double& value)
{
    if (!isInitialized)
        return false;

    //更新数据
    if (PdhCollectQueryData(query) != ERROR_SUCCESS) return false;
    PDH_FMT_COUNTERVALUE pdhValue;
    DWORD dwValue;
    PDH_STATUS status = PdhGetFormattedCounterValue(counter, PDH_FMT_DOUBLE, &dwValue, &pdhValue);
    if (status != ERROR_SUCCESS || (pdhValue.CStatus != PDH_CSTATUS_VALID_DATA && pdhValue.CStatus != PDH_CSTATUS_NEW_DATA))
    {
        return false;
    }
    value = pdhValue.doubleValue;
    return true;
}

bool CPdhQuery::QueryValues(std::vector<CounterValueItem>& values, bool includeInvalid)
{
    if (!isInitialized || PdhCollectQueryData(query) != ERROR_SUCCESS) return false;
    for (int attempt=0; attempt<3; ++attempt) {
        DWORD bytes = static_cast<DWORD>(m_buffer.size() * sizeof(ULONGLONG)), count=0;
        auto* items = m_buffer.empty() ? nullptr : reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM*>(m_buffer.data());
        const auto status = PdhGetFormattedCounterArray(counter, PDH_FMT_DOUBLE, &bytes, &count, items);
        if (status == PDH_MORE_DATA) {
            if (!bytes || bytes > 64u*1024*1024) return false;
            m_buffer.resize((bytes + 7) / 8 + 64);
            continue;
        }
        if (status != ERROR_SUCCESS || !items) return false;
        size_t used=0;
        for (DWORD i=0; i<count; ++i) {
            const auto& v = items[i].FmtValue;
            const bool valid = v.CStatus == PDH_CSTATUS_VALID_DATA || v.CStatus == PDH_CSTATUS_NEW_DATA;
            if (!items[i].szName || (!valid && !includeInvalid)) continue;
            if (used == values.size()) values.emplace_back();
            values[used].name = items[i].szName;
            values[used++].value = valid ? v.doubleValue : std::numeric_limits<double>::quiet_NaN();
        }
        values.resize(used);
        return used != 0;
    }
    return false;
}
