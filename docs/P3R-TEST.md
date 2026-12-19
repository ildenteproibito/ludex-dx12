# Persona 3 Reload: layer test, 19 December 2026

Working notes from the test session. This is not a clean report: the failed attempts are here
too, because they are what led to today's decisions.

## Machine and game

- GPU: RTX 5070 Ti. Windows 11, Windows SDK 10.0.26100, MSVC 14.44.
- Monitor: 2560x1440 at 200 Hz.
- Game: Persona 3 Reload (Unreal Engine 4.27.2, D3D12 only, Denuvo), installed in
  `D:\Games\Persona 3 Reload\P3R\Binaries\Win64`.
- New profile, no saves. The game starts from zero, so I had to start a New Game.
- Layer build: Release, folder `build/bin`.
- In the game folder: `dxgi.dll` and `ludex-dx12.ini` (active preset). No `d3d12.dll`.

Config used for the test (active preset from `config/ludex-dx12.ini`):

```
enabled=1
max_frames_in_flight=2
fps_cap=0
auto_fps_cap=1
auto_fps_cap_margin=3
adaptive_spin=1
clamp_swapchain_latency=1
present_sync_interval=-1
stats_interval_s=10
hitch_ms=0
```

## The trouble with d3d12.dll

First try: I copied both proxies (`d3d12.dll` and `dxgi.dll`) and the ini. P3R died after half a
second. The layer log only had `dxgi proxy attached` and one `factory hooked`, then nothing:
no swapchain, no error message in the Event Viewer.

Without the two proxy files the game starts fine, so the problem was in the added files. With
`enabled=0` (proxies loaded, hooks off) the game shows a window:

> DX12 is not supported on your system. Try running without the -dx12 or -d3d12 command line argument.

So I split the two pieces:

| In the game folder | Result |
| --- | --- |
| `d3d12.dll` + `dxgi.dll`, `enabled=0` | DX12 error |
| `dxgi.dll` only | starts and reaches the title screen |
| `d3d12.dll` only | DX12 error |
| only a genuine copy of `C:\Windows\System32\d3d12.dll` | DX12 error |

The last row settles it: even the Windows DLL next to `P3R.exe` gives the same error. It is
not our code. I compared the exports: the `d3d12.dll` proxy has 18 of them, same names as the
system file. P3R (or Denuvo, or the delay-load of `d3d12.dll` inside the exe) rejects a
`d3d12.dll` that is not the one in System32.

So P3R does not need the `d3d12.dll` proxy and I left it out. All hooks live in `dxgi.dll`,
which works alone. `install.ps1` now has `-DxgiOnly` for this case.

Modules loaded by P3R during the test (from `Get-Process P3R`):

```
dxgi.dll       D:\Games\Persona 3 Reload\P3R\Binaries\Win64\dxgi.dll
dxgi.dll       C:\Windows\system32\dxgi.dll
d3d12.dll      C:\Windows\SYSTEM32\d3d12.dll
D3D12Core.dll  C:\Windows\SYSTEM32\D3D12Core.dll
```

Log: 6 factories hooked, `swapchain 00000000340D2FD0: display 200.00 Hz`,
`hooked (queue ...)`, `pacing ready`.

One odd thing seen once: a launch, the first one with the "This game supports online
features..." window in front, hooked 5 factories but no swapchain, and the game went on anyway
(without statistics). On the next restart the hook worked as usual. I could not reproduce it;
worth a look if it comes back.

## How the in-game test went

I let the opening movie play to the end without skipping it: it lasts almost 5 minutes. Then
the prologue: contract signature (the name came out garbled, never mind), arrival at the dorm,
4/6 Late Night, dialogue with Yukari and Mitsuru up to "Life in the dorms starts today...".
Free control in the room from there.

Measurement window: 06:56:05 to 07:01:05, five minutes exactly, 31 `stats` lines (one every
10 seconds), 22,307 frames. Inside: walking around the room with WASD, the change to the next
day (4/7 Tue Early Morning), then the school hallway.

![Persona 3 Reload in game, school hallway, 4/7 Tue Early Morning](img/p3r-gameplay-school-4-7.png)

Screenshot taken with the layer active during the test (in this frame the game's own FPS
overlay is not visible; in other screenshots from the same afternoon it showed `FPS 120 |
GPU 28% | CPU 9%`).

Full log of that run: [`logs/p3r-run-2026-12-19.log`](logs/p3r-run-2026-12-19.log)
(126 `stats` lines, from 06:41 to 07:01).

## Numbers

60 FPS period (dorm room, most of the test):

| metric | typical value | peak |
| --- | --- | --- |
| avg | 16.66 - 16.78 ms | 19.09 ms (window with a load) |
| sd | 0.30 - 0.65 ms | 27.01 ms (day change) |
| p99 | 17.1 - 19.1 ms | 68.6 ms |
| max | 19 - 22 ms | 482 ms |

120 FPS period (school):

| metric | typical value | peak |
| --- | --- | --- |
| avg | 8.33 ms | 8.38 ms |
| sd | 0.23 - 0.29 ms | 1.88 ms |
| p99 | 8.6 - 8.9 ms | 11.1 ms |
| max | 10.8 - 12.0 ms | 70.8 ms |

Single spikes, with the time of the `stats` line:

- 06:56:47 and 06:56:57: 106 ms and 91 ms (dorm transition, scene change)
- 06:58:27: **482 ms** (4/6 -> 4/7 day change, the biggest one)
- 06:59:07: 100 ms; 06:59:27-47: 118, 61, 89 ms (school load and streaming while moving)
- 07:00:07: 33.9 ms (entering the school dialogue, the game switches to 120 FPS)
- 07:00:47: 70.8 ms (one isolated spike at 120 FPS)

How I read it: at 60 FPS the layer keeps frames within ~1 ms of the average (sd 0.3-0.65 ms,
p99 17-19 ms) until the game loads something. The big spikes all line up with scene changes or
loads, not with the present, and they land exactly when the game reads data (present timing
has nothing to do with them).

Note on the FPS limit: P3R has `FrameRateLimit=120` and `bUseVSync=True` in its
`GameUserSettings.ini`. In the first scenes it stayed at 60 (scene limit), at school it went to
120. Our automatic cap (200 - 3 = 197) was never reached, so it did not touch anything in the
game.

## What I fixed after this test

1. **`d3d12.dll` optional** (see above): `install.ps1 -DxgiOnly` copies only `dxgi.dll` and the
   ini, and removes an old copy of our `d3d12.dll` proxy. README updated.
2. **Wrong automatic hitch threshold.** With `hitch_ms=0` the threshold was `1500 / cap`: with
   cap 197 it gave 7.6 ms, and at 60 FPS (16.7 ms per frame) every frame counted as a hitch. The
   first log lines said `hitch>7.6ms=600 (100.00%)`, useless. Now the threshold is 1.5 times
   the measured real period (exponential average of the intervals between Present calls;
   outliers do not move it). After the fix, same scene at 60 FPS: `hitch>25.0ms=0 (0.00%)`.
3. **Cap on the adaptive spin.** At 120 FPS the spin grew to 1000 us (the old maximum), 12% of a
   frame. Now the cap is `min(spin_max_us, 5% of the real period)` and the default
   `spin_max_us` is 500. At 120 FPS it stays under ~416 us.

## What I did not verify

- No before/after run in game with `config/ludex-dx12-baseline.ini`. The baseline is ready but
  I did not play it: the numbers above are with the layer active only.
- Tartarus and combat: a new profile needs a couple of hours of prologue. The test covers the
  dorm and the school, not the heavy scenes.
- True latency (click-to-photon): PresentMon or CapFrameX with GPU latency would be needed.
- Games with a factory from `GetParent`, and anti-cheat: not touched.

## How to redo the test

```powershell
cmake -S ludex-dx12 -B ludex-dx12/build -G "Visual Studio 17 2022" -A x64
cmake --build ludex-dx12/build --config Release
ctest --test-dir ludex-dx12/build -C Release --output-on-failure

# dxgi.dll only for P3R
.\tools\install.ps1 -GameDir "D:\Games\Persona 3 Reload\P3R\Binaries\Win64" -DxgiOnly
```

Then start the game, play the scene, and read `ludex-dx12.log` next to the exe. For the
before/after, copy `config/ludex-dx12-baseline.ini` as `ludex-dx12.ini` and repeat the same
scene: the log must show `max_frames_in_flight=0 fps_cap=0`.
