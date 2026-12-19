#pragma once

class CUpdateHelper
{
public:
    enum class UpdateSource
    {
        GitHubSource,
        GiteeSource
    };

    std::map<std::wstring, std::wstring> companions;
    bool CheckForUpdate();
    bool HasNewerRelease() const { return m_has_newer_release; }
    const std::wstring& GetVersion() const { return m_version; }
    const std::wstring& GetReleaseUrl() const { return m_release_url; }

private:
    std::wstring m_version;
    std::wstring m_release_url;
    bool m_has_newer_release{};
};
