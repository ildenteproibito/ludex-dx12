#pragma once

namespace ldx {

// Runtime settings of the latency layer. Loaded once from LUDEX_DX12_INI or
// from "ludex-dx12.ini" next to dxgi.dll.
struct Config {
    bool enabled = true;               // 0 = pure pass-through proxy
    bool log = true;                   // write ludex-dx12.log next to the DLL
    int max_frames_in_flight = 2;      // 0 = off, 1 = lowest latency, 2 = balanced
    int fps_cap = 0;                   // 0 = off, else frames per second
    int spin_us = 200;                 // busy-spin tail of every wait
    int present_sync_interval = -1;    // -1 = keep game value, 0 = off, 1 = on
    bool force_tearing = false;        // add ALLOW_TEARING when sync interval is 0
    int fence_timeout_ms = 2000;       // guard time for GPU fence waits
    bool clamp_swapchain_latency = false; // cap SetMaximumFrameLatency to 1
    int stats_interval_s = 10;         // frame-time stats line every N seconds, 0 = off
    int hitch_ms = 0;                  // hitch threshold in ms, 0 = auto (1.5x real frame period)
    bool adaptive_spin = true;         // grow spin when the timer wakes late
    int spin_max_us = 500;             // upper bound of the adaptive spin (also capped at 5% of the frame)
    bool auto_fps_cap = true;          // cap = display refresh - margin when fps_cap is 0
    int auto_fps_cap_margin = 3;
    bool boost_present_thread = false; // THREAD_PRIORITY_HIGHEST for the presenting thread
};

const Config& GetConfig();

// Directory that contains this DLL, with a trailing backslash.
const wchar_t* GetModuleDirectory();

} // namespace ldx
