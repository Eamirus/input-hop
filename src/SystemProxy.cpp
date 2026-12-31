#include "SystemProxy.h"

#include <windows.h>
#include <wininet.h>
#include <iterator>
#include <vector>

namespace
{
constexpr wchar_t BackupKey[] = L"Software\\InputHop\\SavedProxy";

struct Options
{
    DWORD flags = PROXY_TYPE_DIRECT;
    std::wstring server, bypass, script;
};

bool Read(Options& out)
{
    INTERNET_PER_CONN_OPTIONW items[4]{};
    items[0].dwOption = INTERNET_PER_CONN_FLAGS;
    items[1].dwOption = INTERNET_PER_CONN_PROXY_SERVER;
    items[2].dwOption = INTERNET_PER_CONN_PROXY_BYPASS;
    items[3].dwOption = INTERNET_PER_CONN_AUTOCONFIG_URL;
    INTERNET_PER_CONN_OPTION_LISTW list{};
    list.dwSize = sizeof(list);
    list.dwOptionCount = static_cast<DWORD>(std::size(items));
    list.pOptions = items;
    DWORD size = sizeof(list);
    if (!InternetQueryOptionW(nullptr, INTERNET_OPTION_PER_CONNECTION_OPTION, &list, &size)) return false;

    out.flags = items[0].Value.dwValue;
    const auto take = [](INTERNET_PER_CONN_OPTIONW& item)
    {
        const std::wstring text = item.Value.pszValue ? item.Value.pszValue : L"";
        if (item.Value.pszValue) GlobalFree(item.Value.pszValue);
        return text;
    };
    out.server = take(items[1]);
    out.bypass = take(items[2]);
    out.script = take(items[3]);
    return true;
}

bool Apply(Options options)
{
    INTERNET_PER_CONN_OPTIONW items[4]{};
    items[0].dwOption = INTERNET_PER_CONN_FLAGS;
    items[0].Value.dwValue = options.flags;
    items[1].dwOption = INTERNET_PER_CONN_PROXY_SERVER;
    items[1].Value.pszValue = options.server.data();
    items[2].dwOption = INTERNET_PER_CONN_PROXY_BYPASS;
    items[2].Value.pszValue = options.bypass.data();
    items[3].dwOption = INTERNET_PER_CONN_AUTOCONFIG_URL;
    items[3].Value.pszValue = options.script.data();
    INTERNET_PER_CONN_OPTION_LISTW list{};
    list.dwSize = sizeof(list);
    list.dwOptionCount = static_cast<DWORD>(std::size(items));
    list.pOptions = items;
    if (!InternetSetOptionW(nullptr, INTERNET_OPTION_PER_CONNECTION_OPTION, &list, sizeof(list))) return false;
    InternetSetOptionW(nullptr, INTERNET_OPTION_SETTINGS_CHANGED, nullptr, 0);
    InternetSetOptionW(nullptr, INTERNET_OPTION_REFRESH, nullptr, 0);
    return true;
}

bool SaveText(const wchar_t* name, const std::wstring& text)
{
    return RegSetKeyValueW(HKEY_CURRENT_USER, BackupKey, name, REG_SZ, text.c_str(),
                           static_cast<DWORD>((text.size() + 1) * sizeof(wchar_t)))
        == ERROR_SUCCESS;
}

std::wstring LoadText(const wchar_t* name)
{
    DWORD size = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, BackupKey, name, RRF_RT_REG_SZ, nullptr, nullptr, &size) != ERROR_SUCCESS) return {};
    std::vector<wchar_t> buf(size / sizeof(wchar_t) + 1);
    if (RegGetValueW(HKEY_CURRENT_USER, BackupKey, name, RRF_RT_REG_SZ, nullptr, buf.data(), &size) != ERROR_SUCCESS) return {};
    return buf.data();
}

// The flags are written last, so their presence means that the copy is complete.
bool LoadFlags(DWORD& flags)
{
    DWORD size = sizeof(flags);
    return RegGetValueW(HKEY_CURRENT_USER, BackupKey, L"flags", RRF_RT_REG_DWORD, nullptr, &flags, &size) == ERROR_SUCCESS;
}

bool Backup()
{
    DWORD flags;
    if (LoadFlags(flags)) return true; // The real settings are already saved, and ours are active now.
    Options current;
    if (!Read(current)) return false;
    return SaveText(L"server", current.server) && SaveText(L"bypass", current.bypass) && SaveText(L"script", current.script)
        && RegSetKeyValueW(HKEY_CURRENT_USER, BackupKey, L"flags", REG_DWORD, &current.flags, sizeof(current.flags))
               == ERROR_SUCCESS;
}
}

void SystemProxy::Set(const std::wstring& server)
{
    if (!Backup()) return;
    Options options;
    options.flags = PROXY_TYPE_DIRECT | PROXY_TYPE_PROXY;
    options.server = server;
    options.bypass = L"<local>;127.*;192.168.137.*";
    Apply(options);
}

void SystemProxy::Restore()
{
    Options saved;
    if (!LoadFlags(saved.flags)) return;
    saved.server = LoadText(L"server");
    saved.bypass = LoadText(L"bypass");
    saved.script = LoadText(L"script");
    if (Apply(saved)) RegDeleteTreeW(HKEY_CURRENT_USER, BackupKey);
}
