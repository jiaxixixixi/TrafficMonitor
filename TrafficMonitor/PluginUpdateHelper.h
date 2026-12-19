#pragma once

class PluginVersion
{
public:
    PluginVersion();
    PluginVersion(const std::wstring& version);
    PluginVersion(const std::string& version);

    bool operator<(const PluginVersion& another) const;
    bool operator==(const PluginVersion& another) const;

    std::string GetVersionString() const;
    std::wstring GetVersionWString() const;

protected:
    int GetSubVersion(size_t index) const;

private:
    std::vector<int> m_version;
    std::string m_version_str;
};

class CPluginUpdateHelper
{
public:
    struct Entry {
        PluginVersion version;
        std::wstring checked;
        bool failed{};
    };
    void Store(const std::wstring& file, const std::wstring& tag);
    Entry GetPluginLatestVersions(const std::wstring& file) const;
private:
    std::map<std::wstring, Entry> m_latest_versions;
};
