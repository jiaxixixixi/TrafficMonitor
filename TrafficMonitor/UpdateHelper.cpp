#include "stdafx.h"
#include "UpdateHelper.h"
#include "Common.h"
#include "PluginUpdateHelper.h"

namespace {
bool ValidTag(const std::wstring& tag)
{
    size_t pos = !tag.empty() && (tag.front() == L'v' || tag.front() == L'V') ? 1 : 0;
    for (int part = 1; part <= 4; ++part) {
        const auto start = pos;
        while (pos < tag.size() && tag[pos] >= L'0' && tag[pos] <= L'9') ++pos;
        if (pos == start || pos - start > 9 || (pos - start > 1 && tag[start] == L'0')) return false;
        if (pos == tag.size()) return part >= 3;
        if (tag[pos++] != L'.') return false;
    }
    return false;
}
}

bool CUpdateHelper::CheckForUpdate()
{
    std::wstring body;
    if (!CCommon::GetURL(L"https://api.github.com/repos/jiaxixixixi/TrafficMonitor/releases/latest",
                         body, true, L"TrafficMonitor/" VERSION)) return false;
    m_version = CCommon::GetJsonValueSimple(body, L"tag_name");
    if (!ValidTag(m_version)) return false;
    m_release_url = L"https://github.com/jiaxixixixi/TrafficMonitor/releases/tag/" + m_version;
    m_has_newer_release = PluginVersion(std::string(TM_RELEASE_VERSION)) < PluginVersion(m_version);
    // Only consume numeric companion versions. No credentials, external links or executable content.
    const auto notes = body.find(L"\"body\"");
    for (auto& item : companions) {
        const std::wstring marker = L"[TM:" + item.first + L"=";
        const auto found = body.find(marker, notes);
        if (found == std::wstring::npos) continue;
        const auto start = found + marker.size();
        const auto end = body.find(L']', start);
        if (end == std::wstring::npos || end - start > 40) continue;
        const auto tag = body.substr(start, end - start);
        if (ValidTag(tag)) item.second = tag;
    }
    return true;
}
