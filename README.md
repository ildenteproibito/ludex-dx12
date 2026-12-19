# Ludex DX12 Latency Layer (experimental)

A compatibility and latency-control layer for DirectX 12: a proxy `dxgi.dll` (the layer itself)
and an optional proxy `d3d12.dll` (pass-through only), copied next to the game executable.
Every export is forwarded to the system DLLs (`System32\dxgi.dll` and `System32\d3d12.dll`).
The layer adds only a few hooks on the presentation path (swapchain). The game keeps using the
real runtime and drivers, so the COM interfaces, the DRM and the rest of the API stay native.

> Status: experimental. The build and the hooks are verified with a headless test and with
> **Persona 3 Reload** (see below). For Persona 3 Reload you need **only `dxgi.dll`**: a local
> `d3d12.dll`, even the original one from Windows, stops the game's DX12 startup.

![Persona 3 Reload running with the layer (school hallway, 4/7 Early Morning)](docs/img/p3r-gameplay-school-4-7.png)

The screenshot above comes from the P3R test run on 19 December 2026. Full notes, log and data:
[`docs/P3R-TEST.md`](docs/P3R-TEST.md).

## What it does

| Module | Content |
| --- | --- |
| `dxgi.dll` | **Required.** 19 of 19 exports forwarded. `CreateDXGIFactory`, `CreateDXGIFactory1` and `CreateDXGIFactory2` are hooked: the returned factory is hooked on `CreateSwapChain`, `CreateSwapChainForHwnd` and `CreateSwapChainForComposition`; the created swapchain is hooked on `Present` and `Present1`. |
| `d3d12.dll` | **Optional.** 18 of 18 exports forwarded 1:1 to the system runtime. The layer does not need it: all hooks live in `dxgi.dll`. Use it only with games that accept a local `d3d12.dll`. **Do not use it with Persona 3 Reload**: with any `d3d12.dll` next to `P3R.exe` the game shows "DX12 is not supported on your system". |

After the hook, before each `Present` / `Present1`:

1. **In-flight frame limit** (`max_frames_in_flight`): the layer creates its own D3D12 fence on
   the device of the queue passed to the swapchain. On every frame it signals the fence and waits
   until the oldest frame above the limit is done on the GPU. With `1` the frame is fully rendered
   before `Present` (lowest latency); with `2` one CPU/GPU overlap frame stays. After
   `fence_timeout_ms` the layer logs once and continues without waiting: the game never blocks.
2. **Frame limiter** (`fps_cap`): paces the `Present` time with a high-resolution timer
   (`CREATE_WAITABLE_TIMER_HIGH_RESOLUTION`) and a final busy spin of `spin_us` microseconds.
   It makes frame times steadier (1% lows). After a long stall the limiter resyncs instead of
   bursting frames.
3. **VSync override** (`present_sync_interval`) and **tearing** (`force_tearing`).
4. **DXGI frame latency clamp** (`clamp_swapchain_latency`): if the game calls
   `SetMaximumFrameLatency(N)` with N > 1, the layer passes 1. This cuts the CPU-side queue.
5. **Frame-time statistics** (`stats_interval_s`, `hitch_ms`): every N seconds the log reports
   `avg`, `sd` (standard deviation), `p99`, `p99.9`, `max` and the number of frames above the
   threshold (`hitch>Xms=...`). With `hitch_ms=0` the threshold is automatic and uses the
   **measured real period**: 1.5 times the exponential average of the intervals between
   `Present` calls (for example 25 ms at 60 FPS, 12.5 ms at 120 FPS). Outlier frames do not move
   the average, so one spike cannot hide the next one. Before any measurement the threshold is
   25 ms. With `hitch_ms>0` the explicit value is used. The statistics work with pacing off too:
   they are the way to measure before/after inside the game.
6. **Automatic cap from the refresh rate** (`auto_fps_cap`, `auto_fps_cap_margin`): if
   `fps_cap=0`, at swapchain creation the layer reads the refresh rate of the connected monitor
   and uses `refresh - margin` (default 3). If the refresh rate cannot be read, the automatic cap
   stays off.
7. **Adaptive spin** (`adaptive_spin`, `spin_max_us`): if a wait wakes up more than 0.3 ms late,
   the spin part grows by 100 us; if the wakes are on time, it drops by 25 us down to `spin_us`.
   The grown spin has a cap: `min(spin_max_us, 5% of the real frame period)`, never below
   `spin_us`. Default `spin_max_us=500`. So at 120 FPS the spin stays under ~416 us and at 60 FPS
   under 500 us: the timer sleeps as much as possible without burning CPU at high frame rates.
8. **Percentiles in the log**: `p99` and `p99.9` come from a 0.25 ms histogram; they give the
   "1% lows" as the tail of the frame times.
9. **Present thread boost** (`boost_present_thread`): on the first Present the calling thread
   goes to `THREAD_PRIORITY_HIGHEST`. Off by default.
10. **TLS cache in the hot path**: the hooked-object lookup on every Present uses a per-thread
    cache, so mutex and map are touched only on the first frame.

### How the hooks work

For each hooked object the vtable is copied to private memory (256 slots) and only the vtable
pointer inside the object is replaced. The COM object stays the same: `QueryInterface`,
`AddRef`/`Release` and derived interfaces (`IDXGIFactory7`, `IDXGISwapChain4`, ...) are not
touched. The copy must include the private slots past the public interface: the internal DXGI
`Release` calls a slot at offset `0x100` (slot 32). A 32-slot copy crashes; 256 slots do not.
The indices are verified on Windows SDK 10.0.26100:

| Interface | Slot | Method |
| --- | --- | --- |
| `IDXGIFactory` | 10 | `CreateSwapChain` |
| `IDXGIFactory2` | 15 | `CreateSwapChainForHwnd` |
| `IDXGIFactory2` | 24 | `CreateSwapChainForComposition` |
| `IDXGISwapChain` | 8 | `Present` |
| `IDXGISwapChain1` | 22 | `Present1` |
| `IDXGISwapChain2` | 31 | `SetMaximumFrameLatency` |

## Verified and not verified

Verified on this PC (RTX 5070 Ti, Windows 10, Windows SDK 10.0.26100) with the headless test
`dx12_proxy_smoke`:

- Release build of both DLLs;
- proxy loading and export presence;
- `D3D12CreateDevice` through the `d3d12.dll` proxy;
- `CreateDXGIFactory2` through the `dxgi.dll` proxy and creation of a hidden swapchain;
- log with `factory hooked`, `swapchain hooked`, `pacing ready`;
- 30 `Present` intervals with `fps_cap=60`: **498.9 ms** (about 500 ms expected);
- `Present1` working through the hook;
- stats line in the log with `fps_cap=60`: three runs in a row gave
  `avg=16.67ms sd=0.25-0.26ms p99=17.12ms p999=17.12ms max=17.10-17.19ms hitch>25.0ms=0 (0.00%)
  cap=60.0fps spin=325-525us`. One earlier run had 1 isolated 26.9 ms hitch (sd=1.73ms): system
  noise during the test, not a limiter error;
- monitor refresh read at swapchain creation: the test reports `display 200.00 Hz` (monitor on
  this PC);
- adaptive spin active during the test (the spin window grows from 200 us to ~325-550 us when
  the timer wakes ~400-500 us late);
- `dx12_proxy_smoke_auto` (second test, `hitch_ms=0`, `spin_us=50`, adaptive spin on): log shows
  `hitch>25.0ms=0 (0.00%) cap=60.0fps spin=450us`;
- the `SetMaximumFrameLatency` clamp cannot be verified with the hidden test swapchain: even the
  real DXGI, without hooks, rejects the call with `DXGI_ERROR_INVALID_CALL` on that swapchain.
  In a real game the call is valid and is passed as 1.

Verified with **Persona 3 Reload** (Unreal Engine 4.27.2, D3D12 only, Denuvo) on this PC
(200 Hz display), with only the `dxgi.dll` proxy in the game folder. Full notes, log and
screenshot: [`docs/P3R-TEST.md`](docs/P3R-TEST.md).

- the game loads our `dxgi.dll` from its own folder; `d3d12.dll` and `D3D12Core.dll` stay the
  system ones (`C:\Windows\System32`);
- log: 6 factories hooked, swapchain hooked, `pacing ready`, `display 200.00 Hz`;
- opening movie and prologue played to free control; then 5 minutes of play (dorm and school,
  22,307 frames):
  - 60 FPS (game limit): `avg=16.66-16.78ms sd=0.30-0.65ms p99=17.1-19.1ms max=19-22ms`;
  - 120 FPS (school): `avg=8.33ms sd=0.23-0.29ms p99=8.6-8.9ms max=10.8-12.0ms`, one 70.8 ms
    spike;
  - game spikes: 482 ms on the day change, 100-118 ms on the school load, 34 ms;
- **local `d3d12.dll` and P3R**: with the `d3d12.dll` proxy in the game folder (alone too, and
  with `enabled=0` too) P3R shows "DX12 is not supported on your system". The same error appears
  with a genuine copy of `C:\Windows\System32\d3d12.dll` in the folder: it is not a bug in our
  code, P3R does not accept a local `d3d12.dll`. For this reason the `d3d12.dll` proxy is
  optional and P3R is installed with `-DxgiOnly`;
- Denuvo in P3R accepts the local `dxgi.dll` (against the earlier doubt).

Not verified:

- no A/B run with `config/ludex-dx12-baseline.ini` in a real session: the 5-minute test ran
  only with the active preset;
- no latency or 1% low measurement in combat or in Tartarus (a new profile needs much more
  prologue); the stuttering reduction is not measured and **not guaranteed** (see the
  Stuttering section);
- `D3D12GetInterface(CLSID_D3D12DeviceFactory)` returns `E_NOINTERFACE` (`0x80004002`) on this
  runtime even in the system runtime: it does not depend on the proxy.

Known limits:

- if the game gets the DXGI factory from `IDXGIDevice::GetAdapter()->GetParent()` instead of
  `CreateDXGIFactory*`, the swapchain is not hooked: no harm, but no effect either;
- **games that reject a local `d3d12.dll`** (tested with Persona 3 Reload): install only
  `dxgi.dll` with `-DxgiOnly`. The hooks do not need the `d3d12.dll` proxy;
- games with a local Agility SDK (`D3D12Core.dll` in the game folder): the proxy loads the
  system runtime, so a version conflict is possible;
- anti-cheat or DRM that check the integrity of loaded modules: not tested beyond Denuvo in
  P3R, which accepts the local `dxgi.dll`;
- do not use it together with other `dxgi.dll`/`d3d12.dll` proxies (DXVK, SpecialK, overlay
  wrappers);
- x64 only.

## Build

Requirements: Visual Studio 2022 Build Tools (C++ and MASM), Windows SDK, CMake 3.20+.

```bash
cmake -S ludex-dx12 -B ludex-dx12/build -G "Visual Studio 17 2022" -A x64
cmake --build ludex-dx12/build --config Release
ctest --test-dir ludex-dx12/build -C Release --output-on-failure
```

Output in `ludex-dx12/build/bin/`: `d3d12.dll`, `dxgi.dll`, `ludex-dx12.ini`, `dx12_proxy_smoke.exe`.

## Extra optimizations over standard DX12

DirectX 12 offers no control over any of this: the layer adds it above the API, DXGI and the
Windows scheduler.

| Optimization | Config | Effect |
| --- | --- | --- |
| Automatic cap from the monitor refresh rate | `auto_fps_cap=1`, `auto_fps_cap_margin=3` | frame pacing on its own, no number to pick by hand |
| Adaptive spin on timer wakes | `adaptive_spin=1`, `spin_max_us=500` | the timer sleeps a lot and the spin covers only the real delay; cap at 5% of the frame period |
| In-flight frame limit with its own fence | `max_frames_in_flight=1..2` | the CPU does not run ahead of the GPU |
| DXGI frame latency clamp | `clamp_swapchain_latency=1` | fewer presents queued on the CPU side |
| p99/p99.9 percentiles in the log | `stats_interval_s=10` | 1% lows measured inside the game |
| Present thread boost | `boost_present_thread=1` | less system preemption on the presenting thread |
| TLS cache in the hot path | always on | one lock per thread instead of one per frame |

The shipped `config/ludex-dx12.ini` is the "maximum optimizations" preset (except
`boost_present_thread`, off because it raises the priority of a game thread: turn it on if you
need it).

## Stuttering: what it can remove, what it cannot, how to measure

The layer acts only on the `Present` call. It can remove:

- jitter and frame bursts caused by irregular presents (frame limiter + resync);
- stalls caused by the CPU running 2-4 frames ahead of the GPU (in-flight limit, frame latency
  clamp);
- micro-hitches caused by too many presents queued after a spike.

It cannot remove:

- **shader / PSO compilation** stalls (Persona 3 Reload on UE 4.27 has them when a scene or an
  effect appears for the first time);
- **asset loading or disk I/O** stalls;
- game logic or DRM/anti-cheat stalls.

So nobody can promise "-85% stuttering" before measuring: the possible percentage depends on
how much of the stutter comes from the present and the queue. The layer does measure the frames
above the threshold (`hitch`) by itself, so the comparison uses its own logs:

1. Baseline: use `config/ludex-dx12-baseline.ini` (hooks on, pacing off, statistics on). Copy it
   into the game folder as `ludex-dx12.ini`. Play the same scene for 2-3 minutes. The log has a
   `config:` line with the values in use: check that it says `max_frames_in_flight=0 fps_cap=0`.
2. Active: put `config/ludex-dx12.ini` back (maximum optimizations preset). Same scene, same
   length. For a second comparison try `max_frames_in_flight=1`.
3. Add up the `hitch>...=` values of the `stats` lines of the two logs. Reduction % =
   `(1 - hitch_active / hitch_baseline) * 100`. If more than 15% of the starting hitches remain,
   the cause is almost always shaders, assets or the CPU, not the present: the layer cannot help
   there.

## Use with Persona 3 Reload (Steam)

`P3R.exe` is in `...\Steam\steamapps\common\P3R\Binaries\Win64`.

```powershell
# from PowerShell, in the ludex-dx12 folder
.\tools\install.ps1 -GameDir "D:\Games\Persona 3 Reload\P3R\Binaries\Win64" -DxgiOnly
```

With `-DxgiOnly` the script copies only `dxgi.dll` and `ludex-dx12.ini` (and removes an old copy
of our `d3d12.dll` proxy, if present). **Do not drop `-DxgiOnly` for P3R**: any `d3d12.dll` in
the game folder stops DX12 startup. Without `-DxgiOnly` the script also copies the `d3d12.dll`
proxy, as for other games. Start the game: the log is in `ludex-dx12.log` in the same folder.
To uninstall, delete `dxgi.dll`, `d3d12.dll` (if copied), `ludex-dx12.ini` and
`ludex-dx12.log`.

Reasonable starting values (then measure with CapFrameX/PresentMon):

- `fps_cap`: 162 on 165 Hz, 141 on 144 Hz, 117 on 120 Hz, 177 on 180 Hz, 237 on 240 Hz;
- `max_frames_in_flight`: 2, then try 1 for the lowest latency;
- `present_sync_interval`: -1 (set 0 if the game has V-Sync on and you want to isolate the
  effect);
- `clamp_swapchain_latency`: 1; `adaptive_spin`: 1; `auto_fps_cap`: 1;
- `boost_present_thread`: 0 (try 1 if the PC stays responsive);
- `stats_interval_s`: 10, `hitch_ms`: 0 (auto);
- `spin_us`: 200.

## Layout

```text
ludex-dx12/
├── CMakeLists.txt
├── config/
│   ├── ludex-dx12.ini          maximum optimizations preset (copied next to the DLLs)
│   └── ludex-dx12-baseline.ini baseline for the before/after comparison
├── docs/
│   ├── P3R-TEST.md             Persona 3 Reload test notes (19 Dec 2026)
│   ├── img/                    test screenshot
│   └── logs/                   full P3R run log
├── include/ludex_dx12/         config.h, log.h
├── src/
│   ├── dllmain.cpp, exports.asm, exports.def            d3d12.dll proxy (pass-through)
│   ├── dxgi_main.cpp, dxgi_exports.asm, dxgi_exports.def dxgi.dll proxy
│   ├── dxgi_hooks.cpp          factory/swapchain hooks, fence, frame limiter
│   ├── vtable.cpp/.h           private vtable copy per object
│   ├── config.cpp, log.cpp     ini and log
├── tests/smoke.cpp             headless test
└── tools/install.ps1           copies the DLLs into a game folder
```

## Next steps

- measure latency and frame times in game, with and without the layer (use the `stats` lines);
- hook `GetFrameLatencyWaitableObject` (slot 33) if the clamp causes problems with waitable
  swapchains used by some games;
- hook the factory obtained through `GetParent`;
- Agility SDK support (forward to the game's local `D3D12Core.dll`);
- adaptive cap based on GPU time instead of present time only.

## Issues welcome

So far this was tested on one PC only (RTX 5070 Ti, Windows 10, Persona 3 Reload). If you try
it on another GPU or another game, open an issue with the `config:` and `stats` lines from
`ludex-dx12.log` and tell me what happened. Bug reports, compatibility results and ideas are
all welcome.
