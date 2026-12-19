#include "ludex_dx12/log.h"
#include "ludex_dx12/config.h"

#include <windows.h>

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <string>

namespace ldx {
namespace {

std::atomic<bool> g_log_enabled{true};
std::mutex g_log_mutex;
HANDLE g_log_file = INVALID_HANDLE_VALUE;
bool g_log_tried = false;

// Opened with full sharing so the file can be read (or deleted) while the game runs.
HANDLE OpenLogFile() {
    if (g_log_tried) return g_log_file;
    g_log_tried = true;
    std::wstring path = std::wstring(GetModuleDirectory()) + L"ludex-dx12.log";
    g_log_file = CreateFileW(path.c_str(), FILE_APPEND_DATA,
                             FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_ALWAYS,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
    return g_log_file;
}

} // namespace

void SetLogEnabled(bool enabled) {
    g_log_enabled.store(enabled, std::memory_order_relaxed);
}

void Log(const char* fmt, ...) {
    std::lock_guard<std::mutex> lock(g_log_mutex);
    if (!g_log_enabled.load(std::memory_order_relaxed)) return;

    SYSTEMTIME st{};
    GetLocalTime(&st);
    char line[1024];
    int n = std::snprintf(line, sizeof(line), "[%02u:%02u:%02u.%03u][%5lu] ",
                          st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
                          static_cast<unsigned long>(GetCurrentThreadId()));
    if (n < 0) n = 0;

    va_list args;
    va_start(args, fmt);
    int m = std::vsnprintf(line + n, sizeof(line) - static_cast<size_t>(n), fmt, args);
    va_end(args);
    if (m < 0) m = 0;

    n += m;
    if (n > static_cast<int>(sizeof(line)) - 2) n = static_cast<int>(sizeof(line)) - 2;
    line[n++] = '\n';
    line[n] = '\0';

    OutputDebugStringA(line);
    HANDLE f = OpenLogFile();
    if (f != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(f, line, static_cast<DWORD>(n), &written, nullptr);
    }
}

} // namespace ldx
