# OBS Music Visualizer

An OBS Studio plugin (Windows) that:

1. **Visualizes sound** — an audio-reactive FFT bar visualizer you can attach
   as a filter to Desktop Audio, any app audio source, or a media source.
2. **Captures music metadata** — reads Windows SMTC (System Media Transport
   Controls) to show **Track, Artist, Album and source app** for:
   - Spotify
   - Apple Music
   - Amazon Music
   - Windows Media Player / Media Player (new)
   - …and any other app that registers SMTC transport controls.

## Requirements

- Windows 10 (build 19041+) or Windows 11
- OBS Studio 30+
- Visual Studio 2022 with the *Desktop development with C++* workload
- CMake 3.16+
- OBS source (to build against `libobs`), or prebuilt `obs-studio` libobs
  dev package

## Building

```powershell
git clone https://github.com/gamercorpse/obs-music-visualizer
cd obs-music-visualizer
cmake -B build -DCMAKE_PREFIX_PATH="C:/obs-studio/deps/w64/lib/cmake" \
    -DENABLE_FRONTEND=OFF
cmake --build build --config RelWithDebInfo
```

The result is `obs-music-visualizer.obs-plugin` — rename/keep the extension
and copy it into `%APPDATA%/obs-studio/plugins/obs-music-visualizer/bin/64bit/`.

## Using

- **Sources → Music Now Playing**: adds the track/artist/album overlay.
  Metadata updates automatically whenever the playing track changes in any
  SMTC app. When several apps are active, Spotify wins, then Apple Music,
  Amazon Music, Windows Media Player.
- **Filters → Music Visualizer**: attach to Desktop Audio or any audio
  source. Renders log-spaced FFT bars with configurable count, color,
  smoothing and mirroring.

## Architecture

| File | Purpose |
|---|---|
| `src/smtc-monitor.cpp/.h` | Background thread polling `GlobalSystemMediaTransportControlsSessionManager` (WinRT) every 500 ms; publishes UTF-8 snapshots via C API. |
| `src/music-text-source.c` | Custom drawn source that owns four FT2 text children (track/artist/album/app) and refreshes them lazily per frame. |
| `src/visualizer-filter.c` | Source filter: ring-buffer of audio, self-contained radix-2 FFT (2048-pt, Hann window), log-spaced bar magnitudes with exponential smoothing. |
| `src/plugin-main.cpp` | Module load/unload, source/filter registration. |

## License

MIT
