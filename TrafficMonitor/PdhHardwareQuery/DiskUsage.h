#pragma once
#include "PdhQuery.h"
#include <mutex>

class CPdhDiskUsage : public CPdhQuery {
public:
    CPdhDiskUsage();
    bool GetDiskUsage(const std::wstring& preferred, double& usage);
    std::vector<CString> GetDiskNames() const;
private:
    mutable std::mutex m_lock;
    std::vector<CString> m_names;
    ULONGLONG m_retry{};
    unsigned m_failures{};
};
