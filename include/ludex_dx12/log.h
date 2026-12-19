#pragma once

namespace ldx {

// Writes one line to the log file (if enabled) and to the debugger output.
void Log(const char* fmt, ...);

// Must not depend on GetConfig(): Log() is called while the config is loading.
void SetLogEnabled(bool enabled);

} // namespace ldx
