#include "stdafx.h"
#include "DiskUsage.h"
#include <algorithm>
#include <cmath>

CPdhDiskUsage::CPdhDiskUsage() : CPdhQuery(_T("\\PhysicalDisk(*)\\% Idle Time")) {}

std::vector<CString> CPdhDiskUsage::GetDiskNames() const
{
    std::lock_guard<std::mutex> guard(m_lock);
    return m_names;
}

bool CPdhDiskUsage::GetDiskUsage(const std::wstring& preferred, double& usage)
{
    usage = -1;
    const auto now = GetTickCount64();
    if (now < m_retry) return false;
    if (!Initialize() || !QueryValues(m_values, true)) {
        if (++m_failures >= 3) {
            if (query) PdhCloseQuery(query);
            query = nullptr;
            counter = nullptr;
            isInitialized = false;
            m_failures = 0;
            m_retry = now + 5000;
        }
        return false;
    }
    m_failures = 0;
    // A warming counter is still an enumerated disk.
    {
        std::lock_guard<std::mutex> guard(m_lock);
        const bool same = m_names.size() == m_values.size() &&
            std::equal(m_names.begin(), m_names.end(), m_values.begin(),
                [](const CString& a, const CounterValueItem& b){return b.name == a.GetString();});
        if (!same) {
            m_names.clear();
            for (const auto& v : m_values) m_names.emplace_back(v.name.c_str());
        }
    }
    const auto target = preferred.empty() ? L"_Total" : preferred.c_str();
    for (const auto& v : m_values) {
        if (v.name != target) continue;
        if (!std::isfinite(v.value)) return false;
        usage = 100.0 - std::clamp(v.value, 0.0, 100.0);
        return true;
    }
    return false;
}
