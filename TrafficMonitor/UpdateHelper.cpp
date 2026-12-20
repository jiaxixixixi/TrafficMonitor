#include "stdafx.h"
#include "UpdateHelper.h"
#include "Common.h"
#include <array>
#include <optional>
#include <string_view>

namespace {
using ReleaseVersion = std::array<unsigned, 4>;

constexpr std::optional<ReleaseVersion> ParseRelease(std::wstring_view tag)
{
    ReleaseVersion version{};
    size_t pos = !tag.empty() && (tag.front() == L'v' || tag.front() == L'V') ? 1 : 0;
    for (size_t part = 0; part < version.size(); ++part) {
        const auto start = pos;
        while (pos < tag.size() && tag[pos] >= L'0' && tag[pos] <= L'9') {
            if (pos - start >= 9) return std::nullopt;
            version[part] = version[part] * 10 + (tag[pos++] - L'0');
        }
        if (pos == start || (pos - start > 1 && tag[start] == L'0')) return std::nullopt;
        if (pos == tag.size()) {
            if (part < 2) return std::nullopt;
            return version;
        }
        if (tag[pos++] != L'.') return std::nullopt;
    }
    return std::nullopt;
}

constexpr auto current = ParseRelease(VERSION);
static_assert(current.has_value());
static_assert(ParseRelease(L"v2.0.10").value()[2] == 10);
static_assert(ParseRelease(L"2.0.9").value()[3] == 0);
static_assert(ParseRelease(L"V2.0.7.2").value()[3] == 2);
static_assert(!ParseRelease(L"2.0") && !ParseRelease(L"2.0.11-rc") && !ParseRelease(L"2.0.1.2.3"));
}

bool CUpdateHelper::CheckForUpdate()
{
    std::wstring body;
    if (!CCommon::GetURL(L"https://api.github.com/repos/jiaxixixixi/TrafficMonitor/releases/latest",
                         body, true, L"TrafficMonitor/" VERSION)) return false;
    const auto tag = CCommon::GetJsonValueSimple(body, L"tag_name");
    const auto latest = ParseRelease(tag);
    if (!latest) return false;
    m_version = tag;
    m_release_url = L"https://github.com/jiaxixixixi/TrafficMonitor/releases/tag/" + tag;
    m_has_newer_release = *current < *latest;
    return true;
}
