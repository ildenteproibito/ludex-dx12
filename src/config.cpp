#include "ludex_dx12/config.h"
#include "ludex_dx12/log.h"

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cwctype>
#include <mutex>
#include <string>

namespace ldx {
namespace {

std::once_flag g_config_once;
std::once_flag g_dir_once;
Config g_config;
std::wstring g_dir;

std::wstring GetEnvW(const wchar_t* name) {
    DWORD n = GetEnvironmentVariableW(name, nullptr, 0);
    if (n == 0) return {};
    std::wstring value(n, L'\0');
    DWORD got = GetEnvironmentVariableW(name, value.data(), n);
    value.resize(got);
    return value;
}

std::string Trim(const std::string& s) {
    size_t a = 0;
    size_t b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

void ApplyLine(const std::string& raw) {
    size_t comment = raw.find_first_of("#;");
    std::string line = (comment == std::string::npos) ? raw : raw.substr(0, comment);
    size_t eq = line.find('=');
    if (eq == std::string::npos) return; // section headers and blank lines

    std::string key = Trim(line.substr(0, eq));
    std::string value = Trim(line.substr(eq + 1));
    for (char& c : key) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    int ival = std::atoi(value.c_str());

    if (key == "enabled") g_config.enabled = ival != 0;
    else if (key == "log") g_config.log = ival != 0;
    else if (key == "max_frames_in_flight") g_config.max_frames_in_flight = ival < 0 ? 0 : ival;
    else if (key == "fps_cap") g_config.fps_cap = ival < 0 ? 0 : ival;
    else if (key == "spin_us") g_config.spin_us = ival < 0 ? 0 : ival;
    else if (key == "present_sync_interval") g_config.present_sync_interval = ival < -1 ? -1 : ival;
    else if (key == "force_tearing") g_config.force_tearing = ival != 0;
    else if (key == "fence_timeout_ms") g_config.fence_timeout_ms = ival < 50 ? 50 : ival;
    else if (key == "clamp_swapchain_latency") g_config.clamp_swapchain_latency = ival != 0;
    else if (key == "stats_interval_s") g_config.stats_interval_s = ival < 0 ? 0 : ival;
    else if (key == "hitch_ms") g_config.hitch_ms = ival < 0 ? 0 : ival;
    else if (key == "adaptive_spin") g_config.adaptive_spin = ival != 0;
    else if (key == "spin_max_us") g_config.spin_max_us = ival < 0 ? 0 : ival;
    else if (key == "auto_fps_cap") g_config.auto_fps_cap = ival != 0;
    else if (key == "auto_fps_cap_margin") g_config.auto_fps_cap_margin = ival < 0 ? 0 : ival;
    else if (key == "boost_present_thread") g_config.boost_present_thread = ival != 0;
}

void LoadConfigOnce() {
    std::wstring path = GetEnvW(L"LUDEX_DX12_INI");
    if (path.empty()) path = std::wstring(GetModuleDirectory()) + L"ludex-dx12.ini";

    FILE* f = nullptr;
    bool loaded = false;
    if (_wfopen_s(&f, path.c_str(), L"rb") == 0 && f) {
        char buf[512];
        while (fgets(buf, sizeof(buf), f)) ApplyLine(buf);
        fclose(f);
        loaded = true;
    }

    SetLogEnabled(g_config.log);
    if (loaded) Log("config loaded from %ls", path.c_str());
    else Log("config file not found (%ls), using defaults", path.c_str());
    Log("config: enabled=%d log=%d max_frames_in_flight=%d fps_cap=%d spin_us=%d "
        "present_sync_interval=%d force_tearing=%d fence_timeout_ms=%d clamp_swapchain_latency=%d "
        "stats_interval_s=%d hitch_ms=%d",
        g_config.enabled ? 1 : 0, g_config.log ? 1 : 0, g_config.max_frames_in_flight,
        g_config.fps_cap, g_config.spin_us, g_config.present_sync_interval,
        g_config.force_tearing ? 1 : 0, g_config.fence_timeout_ms,
        g_config.clamp_swapchain_latency ? 1 : 0, g_config.stats_interval_s, g_config.hitch_ms);
    Log("config: adaptive_spin=%d spin_max_us=%d auto_fps_cap=%d auto_fps_cap_margin=%d boost_present_thread=%d",
        g_config.adaptive_spin ? 1 : 0, g_config.spin_max_us, g_config.auto_fps_cap ? 1 : 0,
        g_config.auto_fps_cap_margin, g_config.boost_present_thread ? 1 : 0);
}

} // namespace

const wchar_t* GetModuleDirectory() {
    std::call_once(g_dir_once, [] {
        HMODULE mod = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&GetModuleDirectory), &mod);
        wchar_t buf[MAX_PATH * 2];
        DWORD n = GetModuleFileNameW(mod, buf, static_cast<DWORD>(sizeof(buf) / sizeof(buf[0])));
        g_dir.assign(buf, n);
        size_t slash = g_dir.find_last_of(L"\\/");
        if (slash != std::wstring::npos) g_dir.resize(slash + 1);
        else g_dir.clear();
    });
    return g_dir.c_str();
}

const Config& GetConfig() {
    std::call_once(g_config_once, LoadConfigOnce);
    return g_config;
}

} // namespace ldx
