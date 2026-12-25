# Technical notes

Details for testers and developers. To play, start with the [README](../README.md).

## How it runs

An x86 `d3d9.dll` hook runs inside the game. A separate x64 OpenXR host tracks
your headset and hands, and presents both eyes. The hook and the host must come
from the same package.

The launcher checks the game executable before installing the hook, backs up
existing DLLs, stages the whole update and rolls back if it cannot finish.
**Uninstall VR.cmd** restores those files while their installed hashes still
match. Your saves and imported model stay.

Supported executable SHA-256:

```text
872dc676e8fd77ad3351dd9dfcc99e89353aae0ed9857272a65fd47f298fb0b1
```

## OpenXR runtimes

Automatic selection respects `XR_RUNTIME_JSON` when it is set, otherwise the
registered 64-bit runtime. A runtime saved in VR settings overrides Automatic,
and the command line overrides both:

```powershell
.\scripts\launch_vr.ps1 -RuntimeJson "C:\path\to\runtime.json"
```

Check the setup without starting the game:

```powershell
.\scripts\launch_vr.ps1 -CheckOnly
```

BLVR never changes the system runtime. See the
[runtime test procedure](RUNTIME_TESTING.md).

## Preparing the new opening and Eddie's sayings

Both are built from your own installation and stay on your PC. The setup
utility does not run these steps yet.

The opening needs `ffmpeg` on `PATH`:

```powershell
python scripts/import_opening.py "D:/SteamLibrary/steamapps/common/BrutalLegend"
```

The sayings need `vgmstream-cli` and the English game:

```powershell
python scripts/import_eddie_sayings.py "D:/SteamLibrary/steamapps/common/BrutalLegend" --decoder "path/to/vgmstream-cli.exe"
```

Run it after `Setup VR.cmd`, which prepares Eddie's model.

Two checks play the opening without a headset or the game:

```powershell
.\tools\blvr_xr_host.exe --opening-test
```

```powershell
.\tools\blvr_xr_host.exe --opening-check 6 --steps-per-second 240
```

The first writes a still of every moment to `artifacts/eddie-rig-visual`. The
second plays the opening as six different people and fails on a jump in the
picture, a hand that slips back, a player who gets stuck or a blank screen.

Set `BLVR_MOVIE_ROOM=0` to watch story movies the original way.

## Input behaviour

- Saved control changes reload within 250 ms. Invalid edits keep the last
  working layout.
- If a controller loses tracking, its arm follows the game's own animation and
  its generated inputs release.
- Wrist and guitar panels appear only when their geometry matches both
  submitted eyes. `native UI geometry missing` in the host log means they were
  withheld.
- Physical guitar strokes trigger the game's own attacks and notes. BLVR adds
  no guitar sound of its own.

The full list is in [VR controls](VR_CONTROLS.md).

## Performance and diagnostics

These are off in ordinary play. Set them before launching:

| Variable | Effect |
| --- | --- |
| `BLVR_PERF=1` | CPU and GPU timings as CSV |
| `BLVR_TELEMETRY=1` | Diagnostic telemetry and the input log |

Each file stops at 32 MiB. Summarise host timings with
`scripts/analyze_frame_perf.py <csv-or-csv.gz>`; `--mode 1 --activity 1`
selects frames on foot, `--activity 2` driving, and `--refresh-hz` sets the
headset rate. The report gives p95, p99 and budget overruns. Current results are in
[physical feedback validation](PHYSICAL_FEEDBACK_2026-10-24.md).

## Building a release

`scripts/package_release.ps1` packages a runtime ZIP. Its optional `-DxvkDll`
accepts the official DXVK 3.0.2 x86 D3D9 DLL, which the tested release includes.
MinHook is vendored and the OpenXR SDK is a pinned submodule.
