#include "stdafx.h"
#include "UpdateHelper.h"
#include "Common.h"
#include "tinyxml2/tinyxml2.h"

#include <array>
#include <charconv>
#include <optional>
#include <string_view>

namespace
{
    constexpr char CurrentRelease[] = "1.8.6-taskbar-only.13";
    constexpr wchar_t ReleaseFeed[] = L"https://github.com/jiaxixixixi/TrafficMonitor/releases.atom";
    constexpr std::string_view ReleasePage = "https://github.com/jiaxixixixi/TrafficMonitor/releases/tag/";
    constexpr std::string_view ChannelSeparator = "-taskbar-only.";
    using ReleaseVersion = std::array<unsigned int, 4>;

    std::optional<ReleaseVersion> ParseReleaseVersion(std::string_view tag)
    {
        ReleaseVersion version{};
        for (size_t i = 0; i < version.size(); ++i)
        {
            const auto separator = (i == 2) ? ChannelSeparator : std::string_view(".");
            const size_t end = (i == 3) ? tag.size() : tag.find(separator);
            if (end == 0 || end == std::string_view::npos)
                return std::nullopt;
            const auto* last = tag.data() + end;
            const auto result = std::from_chars(tag.data(), last, version[i]);
            if (result.ec != std::errc{} || result.ptr != last)
                return std::nullopt;
            if (i != 3)
                tag.remove_prefix(end + separator.size());
        }
        return version;
    }
}

bool CUpdateHelper::CheckForUpdate()
{
    m_version.clear();
    m_release_url.clear();
    m_has_newer_release = false;

    std::string feed_data;
    if (!CCommon::GetURL(ReleaseFeed, feed_data, L"TrafficMonitor/" VERSION))
        return false;

    tinyxml2::XMLDocument document;
    if (document.Parse(feed_data.data(), feed_data.size()) != tinyxml2::XML_SUCCESS)
        return false;
    const auto* feed = document.FirstChildElement("feed");
    const auto current = ParseReleaseVersion(CurrentRelease);
    if (feed == nullptr || !current)
        return false;

    std::optional<ReleaseVersion> newest;
    for (const auto* entry = feed->FirstChildElement("entry"); entry; entry = entry->NextSiblingElement("entry"))
    {
        for (const auto* link = entry->FirstChildElement("link"); link; link = link->NextSiblingElement("link"))
        {
            const char* href = link->Attribute("href");
            if (!link->Attribute("rel", "alternate") || href == nullptr)
                continue;
            const std::string_view url(href);
            if (url.substr(0, ReleasePage.size()) != ReleasePage)
                continue;
            const auto tag = url.substr(ReleasePage.size());
            const auto version = ParseReleaseVersion(tag);
            if (version && (!newest || *version > *newest))
            {
                newest = version;
                m_version.assign(tag.begin(), tag.end());
                m_release_url.assign(url.begin(), url.end());
            }
        }
    }
    if (!newest)
        return false;
    m_has_newer_release = *newest > *current;
    return true;
}
